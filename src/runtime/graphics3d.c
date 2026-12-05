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

static unsigned multiply_channel(unsigned a, unsigned b) {
    return (a * b + 127u) / 255u;
}

static uint32_t shade(uint32_t texel, const Graphics3DMaterial *material,
                      float nx, float ny, float nz) {
    float factor = 1.0f;
    unsigned out[4];
    if (material->shader != GRAPHICS3D_SHADER_UNLIT) {
        float length = sqrtf(nx * nx + ny * ny + nz * nz);
        float ndotl = 0.0f;
        if (length > 1.0e-8f) {
            float dot;
            nx /= length; ny /= length; nz /= length;
            dot = nx * material->light_direction[0] +
                  ny * material->light_direction[1] +
                  nz * material->light_direction[2];
            if (dot > 0.0f) ndotl = dot > 1.0f ? 1.0f : dot;
        }
        if (material->shader == GRAPHICS3D_SHADER_TOON) {
            ndotl = ndotl >= 0.66f ? 1.0f : ndotl >= 0.18f ? 0.45f : 0.0f;
        }
        factor = material->ambient + material->diffuse * ndotl;
        if (factor > 1.0f) factor = 1.0f;
        if (factor < 0.0f) factor = 0.0f;
    }
    out[0] = multiply_channel((texel >> 24) & 255u,
                              (material->color >> 24) & 255u);
    for (int c = 0; c < 3; ++c) {
        unsigned shift = (unsigned)(16 - 8 * c);
        unsigned tex = (texel >> shift) & 255u;
        unsigned base = (material->color >> shift) & 255u;
        unsigned light = material->shader == GRAPHICS3D_SHADER_UNLIT ?
                         255u : (material->light_color >> shift) & 255u;
        float value = (float)multiply_channel(multiply_channel(tex, base), light) * factor;
        if (value > 255.0f) value = 255.0f;
        out[c + 1] = (unsigned)(value + 0.5f);
    }
    return (out[0] << 24) | (out[1] << 16) | (out[2] << 8) | out[3];
}

void graphics3d_clear_depth(float *depth, size_t count) {
    if (!depth) return;
    for (size_t i = 0; i < count; ++i) depth[i] = 0.0f;
}

int graphics3d_draw_triangle(GraphicsContext *ctx, float *depth,
                             size_t depth_count,
                             const Graphics3DVertex tri[3],
                             const uint32_t *texture,
                             int texture_width, int texture_height,
                             const Graphics3DMaterial *input_material) {
    const Graphics3DMaterial default_material = {
        0xffffffffu, 0xffffffffu, GRAPHICS3D_SHADER_UNLIT, 0.2f, 0.8f,
        {0.0f, 0.0f, -1.0f}
    };
    const Graphics3DMaterial *material = input_material ? input_material : &default_material;
    float area, min_x, min_y, max_x, max_y;
    float light_length;
    Graphics3DMaterial normalized_material;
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
    if (material->shader < GRAPHICS3D_SHADER_UNLIT || material->shader > GRAPHICS3D_SHADER_TOON ||
        !isfinite(material->ambient) || !isfinite(material->diffuse) ||
        material->ambient < 0.0f || material->ambient > 1.0f ||
        material->diffuse < 0.0f || material->diffuse > 1.0f)
        return 0;
    normalized_material = *material;
    light_length = sqrtf(material->light_direction[0] * material->light_direction[0] +
                         material->light_direction[1] * material->light_direction[1] +
                         material->light_direction[2] * material->light_direction[2]);
    if (material->shader != GRAPHICS3D_SHADER_UNLIT) {
        if (!isfinite(light_length) || light_length < 1.0e-8f) return 0;
        for (int i = 0; i < 3; ++i)
            normalized_material.light_direction[i] /= light_length;
    }
    material = &normalized_material;
    for (int i = 0; i < 3; ++i) {
        if (!isfinite(tri[i].x) || !isfinite(tri[i].y) ||
            !isfinite(tri[i].inverse_z) || tri[i].inverse_z <= 0.0f ||
            !isfinite(tri[i].u) || !isfinite(tri[i].v) ||
            !isfinite(tri[i].normal_x) || !isfinite(tri[i].normal_y) ||
            !isfinite(tri[i].normal_z)) return 0;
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
            float inv_z, u, v, nx, ny, nz;
            size_t offset = (size_t)y * (size_t)ctx->surface.width + (size_t)x;
            uint32_t texel, source;
            if (w0 < -1.0e-6f || w1 < -1.0e-6f || w2 < -1.0e-6f) continue;
            inv_z = w0 * tri[0].inverse_z + w1 * tri[1].inverse_z + w2 * tri[2].inverse_z;
            if (!(inv_z > depth[offset])) continue;
            depth[offset] = inv_z;
            u = (w0 * tri[0].u * tri[0].inverse_z +
                 w1 * tri[1].u * tri[1].inverse_z +
                 w2 * tri[2].u * tri[2].inverse_z) / inv_z;
            v = (w0 * tri[0].v * tri[0].inverse_z +
                 w1 * tri[1].v * tri[1].inverse_z +
                 w2 * tri[2].v * tri[2].inverse_z) / inv_z;
            nx = (w0 * tri[0].normal_x * tri[0].inverse_z +
                  w1 * tri[1].normal_x * tri[1].inverse_z +
                  w2 * tri[2].normal_x * tri[2].inverse_z) / inv_z;
            ny = (w0 * tri[0].normal_y * tri[0].inverse_z +
                  w1 * tri[1].normal_y * tri[1].inverse_z +
                  w2 * tri[2].normal_y * tri[2].inverse_z) / inv_z;
            nz = (w0 * tri[0].normal_z * tri[0].inverse_z +
                  w1 * tri[1].normal_z * tri[1].inverse_z +
                  w2 * tri[2].normal_z * tri[2].inverse_z) / inv_z;
            texel = texture ? sample_texture(texture, texture_width, texture_height, u, v) : 0xffffffffu;
            source = shade(texel, material, nx, ny, nz);
            ctx->surface.pixels[(size_t)y * (size_t)ctx->surface.stride + (size_t)x] =
                graphics_blend_pixel(ctx->surface.pixels[(size_t)y * (size_t)ctx->surface.stride + (size_t)x], source);
        }
    }
    return 1;
}
