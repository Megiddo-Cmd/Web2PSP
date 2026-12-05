#ifndef WEB2PSP_GRAPHICS_H
#define WEB2PSP_GRAPHICS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Incremental, CPU-only 2D drawing adapter. This module deliberately makes
 * no GU calls and owns no display list, so it is safe alongside a renderer
 * that uses sceGuStart/sceGuFinish. It does not implement the DOM or the full
 * HTML Canvas API.
 *
 * Surface pixels use packed 0xAARRGGBB values. RGBA sprite source data is
 * tightly packed byte order R,G,B,A. Caller owns the backing memory and must
 * keep it alive for the lifetime of the surface/context.
 */
typedef struct GraphicsSurface {
    uint32_t *pixels;
    int width;
    int height;
    int stride; /* pixels per row; must be >= width */
} GraphicsSurface;

typedef struct GraphicsState {
    uint32_t fill_color;   /* 0xAARRGGBB */
    uint32_t stroke_color; /* 0xAARRGGBB */
    unsigned line_width;   /* clamped to implementation limit */
} GraphicsState;

typedef struct GraphicsContext {
    GraphicsSurface surface;
    GraphicsState state;
    GraphicsState saved[16];
    unsigned save_depth;
} GraphicsContext;

typedef struct GraphicsGradientStop {
    float offset;
    uint32_t color;
} GraphicsGradientStop;

/* Maximum dimension is 4096, stride is limited to 16384 pixels. */
int graphics_init(GraphicsContext *ctx, uint32_t *pixels,
                  int width, int height, int stride);
void graphics_set_fill_color(GraphicsContext *ctx, uint32_t argb);
void graphics_set_stroke_color(GraphicsContext *ctx, uint32_t argb);
void graphics_set_line_width(GraphicsContext *ctx, unsigned width);
int graphics_save(GraphicsContext *ctx);    /* returns 1 on success, 0 if full */
int graphics_restore(GraphicsContext *ctx); /* returns 1 on success, 0 if empty */

/* Coordinates are surface pixels. Negative/off-surface areas are clipped. */
void graphics_clear(GraphicsContext *ctx, uint32_t argb);
void graphics_clear_rect(GraphicsContext *ctx, int x, int y, int width, int height);
void graphics_fill_rect(GraphicsContext *ctx, int x, int y, int width, int height);
void graphics_fill_linear_gradient_rect(GraphicsContext *ctx, int x, int y,
                                        int width, int height,
                                        float x0, float y0, float x1, float y1,
                                        const GraphicsGradientStop *stops,
                                        size_t stop_count);
void graphics_fill_polygon(GraphicsContext *ctx, const int *xy, size_t point_count);
uint32_t graphics_blend_pixel(uint32_t destination, uint32_t source);
void graphics_stroke_rect(GraphicsContext *ctx, int x, int y, int width, int height);
void graphics_draw_line(GraphicsContext *ctx, int x1, int y1, int x2, int y2);

/* Draw already-decoded tightly packed RGBA8888 bytes with source-over alpha. */
void graphics_draw_rgba8888(GraphicsContext *ctx, int x, int y,
                            const uint8_t *rgba, int width, int height);
void graphics_draw_argb8888(GraphicsContext *ctx, int x, int y,
                            const uint32_t *argb, int width, int height);
void graphics_draw_argb8888_scaled(GraphicsContext *ctx, int dx, int dy,
                                   int dw, int dh, const uint32_t *argb,
                                   int image_width, int image_height,
                                   int sx, int sy, int sw, int sh);

/* Decode uncompressed BMP (24-bit BGR or 32-bit BGRA) to caller-owned ARGB.
 * Returns 1 on success. PNG/JPEG/GIF/WebP and palettes are not supported. */
int graphics_decode_bmp(const uint8_t *bytes, size_t length, uint32_t *argb,
                        size_t pixel_capacity, int *width, int *height);

#ifdef __cplusplus
}
#endif
#endif
