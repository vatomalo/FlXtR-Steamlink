#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "../src/som_graphics.h"

enum { WIDTH = 256, ROWS = 9, STRIDE = 263, DEPTH_STRIDE = 270 };

typedef struct {
    uint16_t scene[ROWS][STRIDE];
    uint16_t terrain[ROWS][STRIDE];
    uint8_t scene_depth[ROWS][DEPTH_STRIDE];
    uint8_t terrain_depth[ROWS][DEPTH_STRIDE];
} Planes;

static void compose(SomGraphics *graphics, Planes *planes, unsigned offset,
                    unsigned first, unsigned rows)
{
    som_graphics_compose(graphics, first, rows, planes->scene[offset],
                         planes->terrain[offset], sizeof planes->scene[0],
                         planes->scene_depth[offset], planes->terrain_depth[offset],
                         sizeof planes->scene_depth[0], 0x1234u);
}

static void test_depth(void)
{
    Planes planes = {0};
    SomGraphics graphics = {0};
    planes.terrain[0][0] = 0xFFFFu;          /* Garbage in an uncovered texel. */
    planes.scene[0][1] = 0x1234u;
    planes.scene_depth[0][1] = 6;
    planes.terrain_depth[0][1] = 10;         /* Covered BG1 black wins. */
    planes.scene[0][2] = 0xABCDu;
    planes.scene_depth[0][2] = 16;
    planes.terrain[0][2] = 0xFEEDu;
    planes.terrain_depth[0][2] = 14;
    planes.scene_depth[0][3] = 4;            /* Covered OBJ black survives. */
    planes.terrain_depth[0][3] = 0;
    planes.scene[0][WIDTH] = 0xCAFEu;
    planes.scene_depth[0][WIDTH] = 0xFFu;
    planes.terrain[0][WIDTH] = 0xBABEu;
    planes.terrain_depth[0][WIDTH] = 0xFFu;

    compose(&graphics, &planes, 0, 0, 1);
    assert(planes.scene[0][0] == 0x1234u && planes.scene_depth[0][0] == 0);
    assert(planes.scene[0][1] == 0 && planes.scene_depth[0][1] == 10);
    assert(planes.scene[0][2] == 0xABCDu && planes.scene_depth[0][2] == 16);
    assert(planes.scene[0][3] == 0 && planes.scene_depth[0][3] == 4);
    assert(planes.scene[0][WIDTH] == 0xCAFEu && planes.scene_depth[0][WIDTH] == 0xFFu);
    assert(planes.terrain[0][WIDTH] == 0xBABEu && planes.terrain_depth[0][WIDTH] == 0xFFu);
    assert(graphics.pixels == WIDTH && graphics.terrain == 1 && graphics.relief == 0);
}

static void test_relief(void)
{
    Planes whole = {0};
    SomGraphics graphics = {0};
    graphics.map.x = -2;
    graphics.map.y = -8;                    /* First visible drop starts at y=8. */
    graphics.map.height[0][0] = 6;
    graphics.map.height[1][0] = 2;          /* Four pixels of exposed face. */
    graphics.map.height[0][16] = 6;         /* Clip a face at the right edge. */
    graphics.map.height[0][17] = 6;         /* Offscreen face. */

    for (unsigned row = 0; row < ROWS; ++row)
        for (unsigned col = 0; col < WIDTH; ++col) {
            whole.terrain[row][col] = 0xFFFFu;
            whole.terrain_depth[row][col] = 10;
        }
    whole.terrain_depth[1][2] = 0;           /* Transparent gap at the lip. */
    whole.scene_depth[1][3] = 17;            /* BG3 retains the pixel above the face. */
    whole.scene[1][3] = 0xF800u;

    Planes bands = whole;
    SomGraphics split_graphics = graphics;
    compose(&graphics, &whole, 0, 7, ROWS);
    compose(&split_graphics, &bands, 0, 7, 3);
    compose(&split_graphics, &bands, 3, 10, ROWS - 3);
    assert(graphics.pixels == WIDTH * ROWS && graphics.pixels == split_graphics.pixels);
    assert(graphics.terrain == WIDTH * ROWS - 2 && graphics.terrain == split_graphics.terrain);
    assert(graphics.relief == 66 && graphics.relief == split_graphics.relief);
    assert(memcmp(whole.scene, bands.scene, sizeof whole.scene) == 0);
    assert(memcmp(whole.scene_depth, bands.scene_depth, sizeof whole.scene_depth) == 0);
    assert(whole.scene[0][0] == 0xFFFFu);    /* Terrain top remains unchanged. */
    assert(whole.scene[1][0] == 0x7BEFu);    /* White at half strength. */
    assert(whole.scene[1][2] == 0x1234u);
    assert(whole.scene[1][3] == 0xF800u);
    assert(whole.scene[1][14] == 0xFFFFu);   /* Adjacent tile has no drop. */
    assert(whole.scene[1][255] == 0x7BEFu);
    assert(whole.scene[4][0] == 0xBDF7u);    /* Last face row at 6/8 strength. */
    assert(whole.scene[5][0] == 0xFFFFu);
    assert(whole.scene_depth[1][0] == 10 && whole.scene_depth[1][3] == 17);
}

static void test_relief_clipped_above_viewport(void)
{
    Planes planes = {0};
    SomGraphics graphics = {0};
    graphics.map.x = -16;
    graphics.map.y = -18;
    graphics.map.height[0][1] = 6;
    planes.terrain[0][0] = 0xffffu;
    planes.terrain_depth[0][0] = 10;

    compose(&graphics, &planes, 0, 0, 1);
    assert(planes.scene[0][0] == 0x9cf3u && graphics.relief == 1);
}

int main(void)
{
    test_depth();
    test_relief();
    test_relief_clipped_above_viewport();
    return 0;
}
