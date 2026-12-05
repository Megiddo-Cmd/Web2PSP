#include "canvas2d.h"
#include <string.h>

static uint32_t pixels[CANVAS2D_TEXTURE_STRIDE * CANVAS2D_TEXTURE_HEIGHT] __attribute__((aligned(64)));
static GraphicsContext context;

void canvas2d_init(void)
{
    memset(pixels, 0, sizeof(pixels));
    graphics_init(&context, pixels, CANVAS2D_WIDTH, CANVAS2D_HEIGHT, CANVAS2D_TEXTURE_STRIDE);
}

int canvas2d_set_size(int width, int height)
{
    if (width != CANVAS2D_WIDTH || height != CANVAS2D_HEIGHT)
        return 0;
    memset(pixels, 0, sizeof(pixels));
    return graphics_init(&context, pixels, CANVAS2D_WIDTH, CANVAS2D_HEIGHT, CANVAS2D_TEXTURE_STRIDE);
}

int canvas2d_width(void) { return CANVAS2D_WIDTH; }
int canvas2d_height(void) { return CANVAS2D_HEIGHT; }
GraphicsContext *canvas2d_context(void) { return &context; }
const uint32_t *canvas2d_pixels(void) { return pixels; }
