#include <assert.h>
#include <stdint.h>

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

int main(void)
{
    test_depth();
    return 0;
}
