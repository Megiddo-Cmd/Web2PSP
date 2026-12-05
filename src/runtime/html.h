#ifndef WEB2PSP_HTML_H
#define WEB2PSP_HTML_H
#include <stddef.h>
#include <stdint.h>
#define HTML_MAX_RUNS 2048
#define HTML_TEXT_CAP 256
#define HTML_MAX_ERRORS 32
typedef enum { ALIGN_LEFT=0, ALIGN_CENTER=1, ALIGN_RIGHT=2 } TextAlign;
typedef struct { uint32_t color; uint16_t font_size; uint16_t weight; TextAlign align; uint8_t margin,padding,underline; } TextStyle;
typedef struct { char text[HTML_TEXT_CAP]; TextStyle style; uint8_t block, line_break, list_item; } HtmlRun;
typedef struct { HtmlRun runs[HTML_MAX_RUNS]; size_t count; char errors[HTML_MAX_ERRORS][96]; size_t error_count; } HtmlDocument;
void html_parse(const char *utf8, HtmlDocument *doc);
#endif
