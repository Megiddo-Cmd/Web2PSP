#include "graphics3d.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    uint32_t pixels[8 * 8] = {0};
    uint32_t tex[4] = {0xffff0000u, 0xff00ff00u, 0xff0000ffu, 0xffffffffu};
    uint32_t red = 0xffff0000u, blue = 0xff0000ffu, green = 0xff00ff00u;
    float depth[8 * 8];
    GraphicsContext g;
    Graphics3DMaterial material = {
        0xffffffffu, 0xffffffffu, GRAPHICS3D_SHADER_UNLIT, 0.2f, 0.8f,
        {0.0f, 0.0f, 1.0f}
    };
    Graphics3DVertex tri[3] = {
        {1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f},
        {7.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f},
        {1.0f, 7.0f, 0.5f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f}
    };
    assert(graphics_init(&g, pixels, 8, 8, 8));
    graphics3d_clear_depth(depth, 64);
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, tex, 2, 2, &material));
    assert(pixels[2 * 8 + 2] != 0);
    assert(pixels[7 * 8 + 7] == 0);

    /* A closer surface wins even when a farther triangle is submitted later. */
    graphics_clear(&g, 0);
    graphics3d_clear_depth(depth, 64);
    tri[0].inverse_z = tri[1].inverse_z = tri[2].inverse_z = 0.75f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &red, 1, 1, &material));
    tri[0].inverse_z = tri[1].inverse_z = tri[2].inverse_z = 0.25f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &blue, 1, 1, &material));
    assert(pixels[2 * 8 + 2] == red);
    tri[0].inverse_z = tri[1].inverse_z = tri[2].inverse_z = 0.9f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &green, 1, 1, &material));
    assert(pixels[2 * 8 + 2] == green);

    /* Lambert and toon shaders apply directional light and quantized diffuse bands. */
    graphics_clear(&g, 0);
    graphics3d_clear_depth(depth, 64);
    material.shader = GRAPHICS3D_SHADER_LAMBERT;
    material.ambient = 0.0f;
    material.diffuse = 1.0f;
    tri[0].normal_z = tri[1].normal_z = tri[2].normal_z = 1.0f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &red, 1, 1, &material));
    assert(pixels[2 * 8 + 2] == red);
    graphics_clear(&g, 0);
    graphics3d_clear_depth(depth, 64);
    material.shader = GRAPHICS3D_SHADER_TOON;
    tri[0].normal_x = tri[1].normal_x = tri[2].normal_x = 0.8660254f;
    tri[0].normal_z = tri[1].normal_z = tri[2].normal_z = 0.5f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &red, 1, 1, &material));
    assert(pixels[2 * 8 + 2] == 0xff730000u);
    material.shader = GRAPHICS3D_SHADER_LAMBERT;
    tri[0].normal_x = tri[1].normal_x = tri[2].normal_x = 0.0f;
    material.light_direction[0] = material.light_direction[1] = material.light_direction[2] = 0.0f;
    assert(!graphics3d_draw_triangle(&g, depth, 64, tri, &red, 1, 1, &material));

    /* Partially off-screen geometry is clipped to the supplied surface. */
    material.shader = GRAPHICS3D_SHADER_UNLIT;
    material.light_direction[2] = 1.0f;
    graphics_clear(&g, 0);
    graphics3d_clear_depth(depth, 64);
    tri[0].x = -100.0f; tri[0].y = -100.0f;
    tri[1].x = 8.0f; tri[1].y = -100.0f;
    tri[2].x = 4.0f; tri[2].y = 8.0f;
    tri[0].inverse_z = tri[1].inverse_z = tri[2].inverse_z = 0.5f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &blue, 1, 1, &material));
    assert(pixels[0] != 0 || pixels[1] != 0 || pixels[8] != 0);
    assert(!graphics3d_draw_triangle(&g, depth, 63, tri, &blue, 1, 1, &material));
    puts("graphics3d rasterizer tests passed");
    return 0;
}
