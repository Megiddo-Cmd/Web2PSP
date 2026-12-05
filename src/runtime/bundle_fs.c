#include "project_bundle.h"
#include <string.h>

#define ZIP_EOCD 0x06054b50u
#define ZIP_CENTRAL 0x02014b50u
#define ZIP_LOCAL 0x04034b50u

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static int normalize_name(const char *s, char *out, size_t cap) {
    const char *p = s; size_t used = 0;
    if (!s || !*s || *s == '/' || strchr(s, '\\') || strchr(s, ':')) return 0;
    while (*p) {
        const char *start; size_t n;
        while (*p == '/') p++;
        if (!*p) break;
        start = p; while (*p && *p != '/') p++; n = (size_t)(p - start);
        if (n == 1 && start[0] == '.') continue;
        if (n == 2 && start[0] == '.' && start[1] == '.') return 0;
        if (used && used + 1 < cap) out[used++] = '/';
        if (used + n >= cap) return 0;
        memcpy(out + used, start, n); used += n;
    }
    if (!used || used >= cap) return 0;
    out[used] = 0;
    return 1;
}

int project_bundle_init(ProjectBundle *b, const uint8_t *data, size_t size) {
    size_t start;
    if (!b) return 0;
    memset(b, 0, sizeof(*b));
    if (!data || size < 22 || size > 0xffffffffu) return 0;
    start = size > 65557u ? size - 65557u : 0;
    for (size_t pos = size - 22u;; pos--) {
        if (u32(data + pos) == ZIP_EOCD) {
            uint16_t comment = u16(data + pos + 20);
            if (pos + 22u + comment == size) {
                uint16_t disk = u16(data + pos + 4);
                uint16_t cd_disk = u16(data + pos + 6);
                uint16_t disk_entries = u16(data + pos + 8);
                uint16_t entries = u16(data + pos + 10);
                uint32_t cd_size = u32(data + pos + 12);
                uint32_t cd_off = u32(data + pos + 16);
                if (disk || cd_disk || disk_entries != entries || cd_off > pos || cd_size > pos - cd_off) return 0;
                b->data = data; b->size = size; b->central_offset = cd_off; b->entries = entries; b->valid = 1;
                return 1;
            }
        }
        if (pos == start) break;
    }
    return 0;
}

int project_bundle_find(const ProjectBundle *b, const char *path,
                        const uint8_t **out, size_t *out_size) {
    size_t pos; char normalized[512];
    if (out) *out = NULL;
    if (out_size) *out_size = 0;
    if (!b || !b->valid || !out || !out_size || !normalize_name(path, normalized, sizeof(normalized))) return 0;
    pos = b->central_offset;
    for (uint16_t i = 0; i < b->entries; i++) {
        uint16_t flags, method, name_len, extra_len, comment_len;
        uint32_t comp_size, uncomp_size, local_off;
        size_t next;
        const uint8_t *e;
        if (pos > b->size || b->size - pos < 46) return 0;
        e = b->data + pos;
        if (u32(e) != ZIP_CENTRAL) return 0;
        flags = u16(e + 8); method = u16(e + 10);
        comp_size = u32(e + 20); uncomp_size = u32(e + 24);
        name_len = u16(e + 28); extra_len = u16(e + 30); comment_len = u16(e + 32);
        local_off = u32(e + 42);
        next = pos + 46u + name_len + extra_len + comment_len;
        if (next > b->size) return 0;
        if (strlen(normalized) == name_len && !memcmp(e + 46, normalized, name_len)) {
            size_t data_off;
            const uint8_t *lh;
            if ((flags & 1u) || method != 0 || comp_size != uncomp_size || local_off > b->size || b->size - local_off < 30) return 0;
            lh = b->data + local_off;
            if (u32(lh) != ZIP_LOCAL) return 0;
            data_off = (size_t)local_off + 30u + u16(lh + 26) + u16(lh + 28);
            if (data_off > b->size || comp_size > b->size - data_off) return 0;
            *out = b->data + data_off; *out_size = uncomp_size;
            return 1;
        }
        pos = next;
    }
    return 0;
}
