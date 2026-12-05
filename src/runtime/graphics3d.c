#include "graphics3d.h"
#include <math.h>
#include <stdint.h>

static float edge(float ax, float ay, float bx, float by, float px, float py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static unsigned mix_channel(unsigned a, unsigned b, float t) {
    float value = (float)a + ((float)b - (float)a) * t;
    if (value < 0.0f) value = 0.0f;
    if (value > 255.0f) value = 255.0f;
    return (unsigned)(value + 0.5f);
}

static uint32_t sample_texture(const uint32_t *pixels, int width, int height,
                               float u, float v) {
    float x, y, fx, fy;
    int x0, y0, x1, y1;
    uint32_t p[4];
    unsigned channels[4];
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    x = u * (float)(width - 1);
    y = v * (float)(height - 1);
    x0 = (int)floorf(x); y0 = (int)floorf(y);
    x1 = x0 + 1 < width ? x0 + 1 : x0;
    y1 = y0 + 1 < height ? y0 + 1 : y0;
    fx = x - (float)x0; fy = y - (float)y0;
    p[0] = pixels[(size_t)y0 * (size_t)width + (size_t)x0];
    p[1] = pixels[(size_t)y0 * (size_t)width + (size_t)x1];
    p[2] = pixels[(size_t)y1 * (size_t)width + (size_t)x0];
    p[3] = pixels[(size_t)y1 * (size_t)width + (size_t)x1];
    for (int c = 0; c < 4; ++c) {
        unsigned shift = (unsigned)(24 - c * 8);
        float top = (float)((p[0] >> shift) & 255u) +
                    ((float)((p[1] >> shift) & 255u) - (float)((p[0] >> shift) & 255u)) * fx;
        float bottom = (float)((p[2] >> shift) & 255u) +
                       ((float)((p[3] >> shift) & 255u) - (float)((p[2] >> shift) & 255u)) * fx;
        channels[c] = mix_channel((unsigned)(top + 0.5f),
                                  (unsigned)(bottom + 0.5f), fy);
    }
    return (channels[0] << 24) | (channels[1] << 16) |
           (channels[2] << 8) | channels[3];
}

void graphics3d_clear_depth(float *depth, size_t count) {
    if (!depth) return;
    for (size_t i = 0; i < count; ++i) depth[i] = 0.0f;
}

int graphics3d_draw_triangle(GraphicsContext *ctx, float *depth,
                             size_t depth_count,
                             const Graphics3DVertex tri[3],
                             const uint32_t *texture,
                             int texture_width, int texture_height) {
    float area, min_x, min_y, max_x, max_y;
    int left, top, right, bottom;
    size_t required;
    if (!ctx || !ctx->surface.pixels || !depth || !tri ||
        ctx->surface.width <= 0 || ctx->surface.height <= 0 ||
        ctx->surface.stride < ctx->surface.width ||
        (size_t)ctx->surface.width > SIZE_MAX / (size_t)ctx->surface.height)
        return 0;
    required = (size_t)ctx->surface.width * (size_t)ctx->surface.height;
    if (depth_count < required) return 0;
    if (texture && (texture_width <= 0 || texture_height <= 0 ||
                    texture_width > 4096 || texture_height > 4096 ||
                    (size_t)texture_width > SIZE_MAX / (size_t)texture_height / sizeof(uint32_t)))
        return 0;
    for (int i = 0; i < 3; ++i) {
        if (!isfinite(tri[i].x) || !isfinite(tri[i].y) ||
            !isfinite(tri[i].inverse_z) || tri[i].inverse_z <= 0.0f ||
            !isfinite(tri[i].u) || !isfinite(tri[i].v)) return 0;
    }
    area = edge(tri[0].x, tri[0].y, tri[1].x, tri[1].y,
                tri[2].x, tri[2].y);
    if (!isfinite(area) || fabsf(area) < 1.0e-7f) return 1;
    min_x = fminf(tri[0].x, fminf(tri[1].x, tri[2].x));
    max_x = fmaxf(tri[0].x, fmaxf(tri[1].x, tri[2].x));
    min_y = fminf(tri[0].y, fminf(tri[1].y, tri[2].y));
    max_y = fmaxf(tri[0].y, fmaxf(tri[1].y, tri[2].y));
    if (max_x < 0.0f || max_y < 0.0f ||
        min_x >= (float)ctx->surface.width || min_y >= (float)ctx->surface.height)
        return 1;
    if (min_x < 0.0f) min_x = 0.0f;
    if (min_y < 0.0f) min_y = 0.0f;
    if (max_x > (float)(ctx->surface.width - 1)) max_x = (float)(ctx->surface.width - 1);
    if (max_y > (float)(ctx->surface.height - 1)) max_y = (float)(ctx->surface.height - 1);
    left = (int)floorf(min_x); top = (int)floorf(min_y);
    right = (int)ceilf(max_x); bottom = (int)ceilf(max_y);
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float w0 = edge(tri[1].x, tri[1].y, tri[2].x, tri[2].y, px, py) / area;
            float w1 = edge(tri[2].x, tri[2].y, tri[0].x, tri[0].y, px, py) / area;
            float w2 = 1.0f - w0 - w1;
            float inv_z, u, v;
            size_t offset = (size_t)y * (size_t)ctx->surface.width + (size_t)x;
            uint32_t source;
            if (w0 < -1.0e-6f || w1 < -1.0e-6f || w2 < -1.0e-6f) continue;
            inv_z = w0 * tri[0].inverse_z + w1 * tri[1].inverse_z + w2 * tri[2].inverse_z;
            if (!(inv_z > depth[offset])) continue;
            depth[offset] = inv_z;
            if (texture) {
                u = (w0 * tri[0].u * tri[0].inverse_z +
                     w1 * tri[1].u * tri[1].inverse_z +
                     w2 * tri[2].u * tri[2].inverse_z) / inv_z;
                v = (w0 * tri[0].v * tri[0].inverse_z +
                     w1 * tri[1].v * tri[1].inverse_z +
                     w2 * tri[2].v * tri[2].inverse_z) / inv_z;
                source = sample_texture(texture, texture_width, texture_height, u, v);
            } else {
                source = 0xffffffffu;
            }
            ctx->surface.pixels[(size_t)y * (size_t)ctx->surface.stride + (size_t)x] =
                graphics_blend_pixel(ctx->surface.pixels[(size_t)y * (size_t)ctx->surface.stride + (size_t)x], source);
        }
    }
    return 1;
}
