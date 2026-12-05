#include "page_loader.h"
#include <string.h>

static int ci_eq(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x >= 'A' && x <= 'Z') x = (unsigned char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (unsigned char)(y + 32);
        if (x != y) return 0;
    }
    return 1;
}
static const char *find_ci(const char *p, const char *end, const char *needle) {
    size_t n = strlen(needle);
    while (p + n <= end) { if (ci_eq(p, needle, n)) return p; p++; }
    return NULL;
}
static void attr(const char *p, const char *end, const char *name, char *out, size_t cap) {
    size_t nn = strlen(name); out[0] = 0;
    while (p < end) {
        const char *k, *v; size_t kn; char quote = 0;
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '/')) p++;
        k = p; while (p < end && ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '-' || *p == '_')) p++;
        kn = (size_t)(p - k); while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (p >= end || *p != '=') { while (p < end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++; continue; }
        p++; while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (p < end && (*p == '\'' || *p == '"')) quote = *p++;
        v = p; while (p < end && (quote ? *p != quote : *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && *p != '>')) p++;
        if (kn == nn && ci_eq(k, name, nn)) { size_t n = (size_t)(p - v); if (n >= cap) n = cap - 1; memcpy(out, v, n); out[n] = 0; return; }
        if (quote && p < end) p++;
    }
}
static int rel_stylesheet(const char *rel) {
    const char *p = rel;
    while (*p) {
        const char *s; size_t n;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        s = p; while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
        n = (size_t)(p - s);
        if (n == 10 && ci_eq(s, "stylesheet", n)) return 1;
    }
    return 0;
}
static int normalize_relative(const char *path, char *out, size_t cap) {
    const char *p = path; size_t used = 0;
    if (!path[0] || path[0] == '/' || strchr(path, ':') || strchr(path, '\\')) return 0;
    while (*p) {
        const char *s; size_t n;
        while (*p == '/') p++;
        if (!*p) break;
        s = p; while (*p && *p != '/') p++; n = (size_t)(p - s);
        if (n == 1 && s[0] == '.') continue;
        if (n == 2 && s[0] == '.' && s[1] == '.') return 0;
        if (used && used + 1 < cap) out[used++] = '/';
        if (used + n >= cap) return 0;
        memcpy(out + used, s, n); used += n;
    }
    if (!used || used >= cap) return 0;
    out[used] = 0;
    return 1;
}
static int append(char *out, size_t cap, size_t *used, const void *data, size_t n) {
    if (*used > cap || n > cap - *used) return 0;
    memcpy(out + *used, data, n); *used += n; return 1;
}

int project_page_load_css(const ProjectBundle *bundle, const char *html,
                          size_t html_size, char *out, size_t cap, size_t *out_size) {
    const char *p = html, *end = html + html_size;
    size_t used = 0; int any = 0;
    static const char open[] = "<style>\n", close[] = "\n</style>\n";
    if (!bundle || !bundle->valid || !html || !out || !out_size) return 0;
    *out_size = 0;
    while (p < end) {
        const char *tag = find_ci(p, end, "<link");
        const char *gt; char rel[64], href[256];
        if (!tag) break;
        gt = memchr(tag, '>', (size_t)(end - tag)); if (!gt) return 0;
        attr(tag + 5, gt, "rel", rel, sizeof(rel));
        if (rel_stylesheet(rel)) {
            const uint8_t *css; size_t css_size; char *query; char normalized[256];
            attr(tag + 5, gt, "href", href, sizeof(href));
            query = strpbrk(href, "?#"); if (query) *query = 0;
            if (!strncmp(href, "//", 2) || !strncmp(href, "http://", 7) || !strncmp(href, "https://", 8) || !strncmp(href, "data:", 5)) { p = gt + 1; continue; }
            if (!normalize_relative(href, normalized, sizeof(normalized)) || !project_bundle_find(bundle, normalized, &css, &css_size)) return 0;
            if (find_ci((const char *)css, (const char *)css + css_size, "</style")) return 0;
            if (!any && !append(out, cap, &used, open, sizeof(open) - 1)) return 0;
            if (!append(out, cap, &used, css, css_size) || !append(out, cap, &used, "\n", 1)) return 0;
            any = 1;
        }
        p = gt + 1;
    }
    if (any && !append(out, cap, &used, close, sizeof(close) - 1)) return 0;
    if (!append(out, cap, &used, html, html_size)) return 0;
    *out_size = used;
    return 1;
}
