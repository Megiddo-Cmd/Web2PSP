#ifndef WEB2PSP_GRAPHICS3D_H
#define WEB2PSP_GRAPHICS3D_H

#include "graphics.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Screen-space triangle vertex. inverse_z enables perspective-correct UVs. */
typedef struct Graphics3DVertex {
    float x;
    float y;
    float inverse_z;
    float u;
    float v;
} Graphics3DVertex;

/* Depth values are reciprocal camera-space z; larger values are nearer. */
void graphics3d_clear_depth(float *depth, size_t count);
int graphics3d_draw_triangle(GraphicsContext *ctx, float *depth,
                             size_t depth_count,
                             const Graphics3DVertex triangle[3],
                             const uint32_t *texture,
                             int texture_width, int texture_height);

#ifdef __cplusplus
}
#endif
#endif
