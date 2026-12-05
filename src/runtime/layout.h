#ifndef WEB2PSP_LAYOUT_H
#define WEB2PSP_LAYOUT_H
#include "html.h"
#define LAYOUT_MAX_GLYPHS 12000
typedef struct { uint32_t codepoint,color; int32_t x,y; uint8_t size,bold,underline,align; } LayoutGlyph;
typedef struct { LayoutGlyph glyphs[LAYOUT_MAX_GLYPHS]; size_t count; int content_height, overflow; } TextLayout;
void layout_document(const HtmlDocument *doc,TextLayout *out,int width);
#endif
