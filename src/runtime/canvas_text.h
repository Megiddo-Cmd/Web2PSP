#ifndef WEB2PSP_CANVAS_TEXT_H
#define WEB2PSP_CANVAS_TEXT_H
#include "graphics.h"
#include <stdint.h>
void canvas_text_draw(GraphicsContext *ctx, const char *text, float x, float baseline,
                      unsigned size, uint32_t color, int align, int bold);
#endif
