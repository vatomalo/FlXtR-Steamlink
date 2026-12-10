#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "../src/som_graphics_projection.h"

enum { WIDTH = SOM_GRAPHICS_PROJECT_WIDTH, ROWS = SOM_GRAPHICS_PROJECT_ROWS, PITCH = WIDTH + 3 };
static SomGraphicsPlanes planes;
static uint16_t flat[ROWS][PITCH];
static uint16_t output[ROWS][WIDTH];
static uint8_t depth[ROWS][WIDTH];

static void set_scene(unsigned y, unsigned x, uint16_t color, uint8_t priority)
{
    planes.scene[y][x] = color;
    planes.scene_depth[y][x] = priority;
}

static void set_terrain(unsigned y, unsigned x, uint16_t color, uint8_t priority)
{
    planes.terrain[y][x] = color;
    planes.terrain_depth[y][x] = priority;
}

static void make_flat(unsigned rows)
{
    SomGraphics graphics = {0};
    uint8_t composed_depth[WIDTH];
    for (unsigned y = 0; y < rows; ++y) {
        planes.backdrop[y] = 0x2222;
        memcpy(flat[y], planes.scene[y], sizeof(planes.scene[y]));
        memcpy(composed_depth, planes.scene_depth[y], sizeof(composed_depth));
        /* The backdrop can differ after the core applies native color math. */
        som_graphics_compose(&graphics, y, 1, flat[y], planes.terrain[y], sizeof(flat[0]),
                             composed_depth, planes.terrain_depth[y], WIDTH, 0x4444);
    }
}

static unsigned project(const SomGraphicsMap *map, unsigned rows)
{
    make_flat(rows);
    return som_graphics_project(&planes, map, flat[0], sizeof(flat[0]), rows, output[0], depth[0]);
}

static void test_raised_top_and_face(void)
{
    SomGraphicsMap map = {.x = -16, .y = -16};
    map.height[1][1] = 6;
    memset(&planes, 0, sizeof(planes));
    set_terrain(6, 0, 0xf800, 42);
    set_scene(0, 0, 0xffe0, 16);     /* Foreground actor beats terrain. */
    set_terrain(6, 1, 0, 10);        /* Opaque black moves with the raised tile. */
    set_terrain(6, 2, 0xffff, 0);    /* An uncovered texel leaves the layer behind visible. */
    set_scene(0, 2, 0x001f, 36);
    set_terrain(0, 3, 0x1234, 10);   /* A vacated pixel can expose the row's backdrop. */
    set_terrain(15, 5, 0, 46);
    set_scene(10, 5, 0xffff, 4);
    set_terrain(15, 6, 0, 46);
    set_scene(10, 6, 0xf800, 17);    /* Foreground layer in front of the face. */
    set_terrain(15, 7, 0, 0);
    set_scene(10, 7, 0xf81f, 4);     /* Cutout at the cliff edge continues onto the face. */
    set_terrain(16, 5, 0x07e0, 10);  /* Lower top begins under the face. */
    set_terrain(0, 16, 0x07e0, 10);  /* Neighbor has no elevation. */

    assert(project(&map, 33) == 11);
    assert(output[0][0] == 0xffe0 && depth[0][0] == 16);
    assert(output[0][1] == 0 && depth[0][1] == 10);
    assert(output[0][2] == 0x001f && depth[0][2] == 36);
    assert(output[0][3] == 0x2222 && depth[0][3] == 0);
    assert(output[0][4] == 0x4444 && depth[0][4] == 0);
    assert(output[0][16] == 0x07e0 && depth[0][16] == 10);
    assert(output[10][5] == 0x39e7 && depth[10][5] == 46);
    assert(output[10][6] == 0xf800 && depth[10][6] == 17);
    assert(output[10][7] == 0xf81f && depth[10][7] == 4);
    assert(output[16][5] == 0x07e0 && depth[16][5] == 10);
}

static void test_rise_and_frame_edge(void)
{
    SomGraphicsMap map = {.x = -16, .y = -16};
    map.height[2][1] = 6;
    map.height[3][1] = 6;
    memset(&planes, 0, sizeof(planes));
    set_terrain(10, 0, 0x1234, 42);
    set_terrain(16, 0, 0x5678, 10);  /* Equal priority. The nearer top wins. */
    set_terrain(10, 1, 0xabcd, 46);
    set_terrain(16, 1, 0x5678, 10);  /* Higher-priority far top survives. */
    set_terrain(32, 0, 0x9abc, 10);
    set_scene(32, 0, 0x1111, 6);     /* Texture beyond the frame edge is unavailable. */

    assert(project(&map, 33) == 0);
    assert(output[10][0] == 0x5678 && depth[10][0] == 10);
    assert(output[10][1] == 0xabcd && depth[10][1] == 46);
    assert(output[26][0] == 0x9abc && depth[26][0] == 10);
    assert(output[32][0] == 0x1111 && depth[32][0] == 6);
}

static void test_bottom_overscan(void)
{
    SomGraphicsMap map = {.x = -16, .y = -31};
    map.height[SOM_GRAPHICS_MAP_ROWS - 1][1] = 6;
    memset(&planes, 0, sizeof(planes));
    set_terrain(ROWS - 1, 0, 0xabcd, 10);

    assert(project(&map, ROWS) == 0);
    assert(output[ROWS - 7][0] == 0xabcd && depth[ROWS - 7][0] == 10);
    assert(output[ROWS - 1][0] == 0x2222 && depth[ROWS - 1][0] == 0);
}

int main(void)
{
    test_raised_top_and_face();
    test_rise_and_frame_edge();
    test_bottom_overscan();
    return 0;
}
