#ifndef WEB2PSP_RENDER_H
#define WEB2PSP_RENDER_H
#include "layout.h"
#include <stdint.h>
void renderer_init(void);
void renderer_set_canvas_pixels(const uint32_t *pixels);
void renderer_frame(const TextLayout *layout,int scroll_y);
#endif
