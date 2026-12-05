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
    Graphics3DVertex tri[3] = {
        {1.0f, 1.0f, 0.5f, 0.0f, 0.0f},
        {7.0f, 1.0f, 0.5f, 1.0f, 0.0f},
        {1.0f, 7.0f, 0.5f, 0.0f, 1.0f}
    };
    assert(graphics_init(&g, pixels, 8, 8, 8));
    graphics3d_clear_depth(depth, 64);
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, tex, 2, 2));
    assert(pixels[2 * 8 + 2] != 0);
    assert(pixels[7 * 8 + 7] == 0);

    /* A closer surface wins even when a farther triangle is submitted later. */
    graphics_clear(&g, 0);
    graphics3d_clear_depth(depth, 64);
    tri[0].inverse_z = tri[1].inverse_z = tri[2].inverse_z = 0.75f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &red, 1, 1));
    tri[0].inverse_z = tri[1].inverse_z = tri[2].inverse_z = 0.25f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &blue, 1, 1));
    assert(pixels[2 * 8 + 2] == red);
    tri[0].inverse_z = tri[1].inverse_z = tri[2].inverse_z = 0.9f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &green, 1, 1));
    assert(pixels[2 * 8 + 2] == green);

    /* Partially off-screen geometry is clipped to the supplied surface. */
    graphics_clear(&g, 0);
    graphics3d_clear_depth(depth, 64);
    tri[0].x = -100.0f; tri[0].y = -100.0f;
    tri[1].x = 8.0f; tri[1].y = -100.0f;
    tri[2].x = 4.0f; tri[2].y = 8.0f;
    tri[0].inverse_z = tri[1].inverse_z = tri[2].inverse_z = 0.5f;
    assert(graphics3d_draw_triangle(&g, depth, 64, tri, &blue, 1, 1));
    assert(pixels[0] != 0 || pixels[1] != 0 || pixels[8] != 0);
    assert(!graphics3d_draw_triangle(&g, depth, 63, tri, &blue, 1, 1));
    puts("graphics3d rasterizer tests passed");
    return 0;
}
