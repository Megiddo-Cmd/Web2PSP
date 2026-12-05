#ifndef WEB2PSP_PROJECT_BUNDLE_H
#define WEB2PSP_PROJECT_BUNDLE_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t central_offset;
    uint16_t entries;
    int valid;
} ProjectBundle;

/* Bind an embedded ZIP_STORED archive. No allocations or decompression occur. */
int project_bundle_init(ProjectBundle *bundle, const uint8_t *data, size_t size);
/* Find a relative path and return a pointer into the embedded archive. */
int project_bundle_find(const ProjectBundle *bundle, const char *path,
                        const uint8_t **data, size_t *size);

#endif
