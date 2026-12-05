#ifndef WEB2PSP_CANVAS2D_H
#define WEB2PSP_CANVAS2D_H
#include "graphics.h"
#include <stdint.h>
#define CANVAS2D_WIDTH 480
#define CANVAS2D_HEIGHT 272
/* Canvas storage and rendering are fixed to the native PSP display size. */
#define CANVAS2D_TEXTURE_STRIDE 512
#define CANVAS2D_TEXTURE_HEIGHT 512
void canvas2d_init(void);
/* Accepts only 480x272; successful calls clear the fixed-size surface. */
int canvas2d_set_size(int width, int height);
int canvas2d_width(void);
int canvas2d_height(void);
GraphicsContext *canvas2d_context(void);
const uint32_t *canvas2d_pixels(void);
#endif
