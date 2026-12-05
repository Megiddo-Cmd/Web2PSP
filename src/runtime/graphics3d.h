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
    float normal_x;
    float normal_y;
    float normal_z;
} Graphics3DVertex;

typedef enum Graphics3DShader {
    GRAPHICS3D_SHADER_UNLIT = 0,
    GRAPHICS3D_SHADER_LAMBERT = 1,
    GRAPHICS3D_SHADER_TOON = 2
} Graphics3DShader;

typedef struct Graphics3DMaterial {
    uint32_t color;       /* ARGB diffuse multiplier */
    uint32_t light_color; /* ARGB directional-light color */
    Graphics3DShader shader;
    float ambient;
    float diffuse;
    float light_direction[3]; /* direction from the surface toward the light */
} Graphics3DMaterial;

/* Depth values are reciprocal camera-space z; larger values are nearer. */
void graphics3d_clear_depth(float *depth, size_t count);
int graphics3d_draw_triangle(GraphicsContext *ctx, float *depth,
                             size_t depth_count,
                             const Graphics3DVertex triangle[3],
                             const uint32_t *texture,
                             int texture_width, int texture_height,
                             const Graphics3DMaterial *material);

#ifdef __cplusplus
}
#endif
#endif
