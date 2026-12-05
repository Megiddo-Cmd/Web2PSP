#include "canvas_text.h"
#include "font_data.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>

static const FontGlyph *find_glyph(uint32_t cp, int bold) {
    const FontGlyph *fallback = NULL;
    for (unsigned i = 0; i < FONT_GLYPH_COUNT; ++i) {
        if (font_glyphs[i].cp == cp && font_glyphs[i].bold == (unsigned)bold)
            return &font_glyphs[i];
        if (font_glyphs[i].cp == cp) fallback = &font_glyphs[i];
    }
    if (fallback) return fallback;
    for (unsigned i = 0; i < FONT_GLYPH_COUNT; ++i)
        if (font_glyphs[i].cp == '?' && font_glyphs[i].bold == (unsigned)bold)
            return &font_glyphs[i];
    for (unsigned i = 0; i < FONT_GLYPH_COUNT; ++i)
        if (font_glyphs[i].cp == '?') return &font_glyphs[i];
    return NULL;
}

static uint32_t decode_utf8(const unsigned char **cursor) {
    const unsigned char *p = *cursor;
    uint32_t cp;
    if (p[0] < 0x80) { *cursor = p + 1; return p[0]; }
    if ((p[0] & 0xe0) == 0xc0 && p[1]) {
        cp = ((uint32_t)(p[0] & 0x1f) << 6) | (p[1] & 0x3f);
        *cursor = p + 2; return cp;
    }
    if ((p[0] & 0xf0) == 0xe0 && p[1] && p[2]) {
        cp = ((uint32_t)(p[0] & 0x0f) << 12) | ((uint32_t)(p[1] & 0x3f) << 6) | (p[2] & 0x3f);
        *cursor = p + 3; return cp;
    }
    if ((p[0] & 0xf8) == 0xf0 && p[1] && p[2] && p[3]) {
        cp = ((uint32_t)(p[0] & 7) << 18) | ((uint32_t)(p[1] & 0x3f) << 12) | ((uint32_t)(p[2] & 0x3f) << 6) | (p[3] & 0x3f);
        *cursor = p + 4; return cp;
    }
    *cursor = p + 1; return '?';
}

static float text_width(const char *text, float scale, int bold) {
    const unsigned char *p = (const unsigned char *)text;
    float total = 0;
    while (*p) {
        uint32_t cp = decode_utf8(&p);
        const FontGlyph *g = find_glyph(cp, bold);
        if (g) total += g->advance * scale;
    }
    return total;
}

void canvas_text_draw(GraphicsContext *ctx, const char *text, float x, float baseline,
                      unsigned size, uint32_t color, int align, int bold) {
    const unsigned char *p;
    float scale, cursor_x, width, top;
    if (!ctx || !text || !size) return;
    if (size > 96) size = 96;
    scale = (float)size / 18.0f;
    width = text_width(text, scale, bold);
    cursor_x = x - (align == 1 ? width * 0.5f : align == 2 ? width : 0.0f);
    top = baseline - size * 0.82f;
    p = (const unsigned char *)text;
    while (*p) {
        uint32_t cp = decode_utf8(&p);
        const FontGlyph *g = find_glyph(cp, bold);
        if (!g) continue;
        int dw = (int)ceilf(g->w * scale), dh = (int)ceilf(g->h * scale);
        int left = (int)floorf(cursor_x), y0 = (int)floorf(top);
        for (int dy = 0; dy < dh; ++dy) {
            int sy = (int)((float)dy / scale);
            int py = y0 + dy;
            if (py < 0 || py >= ctx->surface.height) continue;
            for (int dx = 0; dx < dw; ++dx) {
                int sx = (int)((float)dx / scale);
                int px = left + dx;
                uint32_t atlas = font_pixels[(size_t)(g->y + sy) * FONT_TEX_W + g->x + sx];
                unsigned coverage = atlas >> 24;
                uint32_t src, *dst;
                if (!coverage || px < 0 || px >= ctx->surface.width) continue;
                src = ((uint32_t)(((color >> 24) * coverage + 127) / 255) << 24) | (color & 0x00ffffffu);
                dst = ctx->surface.pixels + (size_t)py * ctx->surface.stride + px;
                *dst = graphics_blend_pixel(*dst, src);
            }
        }
        cursor_x += g->advance * scale;
    }
}
