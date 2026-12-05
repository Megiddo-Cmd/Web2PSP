#ifndef WEB2PSP_PAGE_LOADER_H
#define WEB2PSP_PAGE_LOADER_H
#include "project_bundle.h"
#include <stddef.h>

/* Prefix supported external <link rel=stylesheet> contents as an inline style block. */
int project_page_load_css(const ProjectBundle *bundle, const char *html,
                          size_t html_size, char *out, size_t out_capacity,
                          size_t *out_size);

#endif
