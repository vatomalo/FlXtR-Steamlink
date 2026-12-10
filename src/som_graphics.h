#ifndef FLXTR_SOM_GRAPHICS_H
#define FLXTR_SOM_GRAPHICS_H

#include <stddef.h>
#include <stdint.h>
#include "som_graphics_map.h"

typedef struct {
    SomGraphicsMap map;
    uint64_t pixels, terrain, relief;
} SomGraphics;

typedef void (*SomGraphicsCompose)(void *context, unsigned first, unsigned rows,
                                   uint16_t *scene, const uint16_t *terrain, size_t pitch,
                                   uint8_t *scene_depth, const uint8_t *terrain_depth,
                                   size_t depth_pitch, uint16_t backdrop);

/* Source-over a black face onto opaque RGB565. Space the three channels
 * apart so a single multiply scales each independently. */
static inline uint16_t som_graphics_shade(uint16_t color, unsigned keep)
{
    const uint32_t mask = UINT32_C(0x07e0f81f);
    const uint32_t packed = (color | ((uint32_t)color << 16)) & mask;
    const uint32_t shaded = ((packed * keep) >> 3) & mask;
    return (uint16_t)(shaded | (shaded >> 16));
}

/* Blend the projection of each south-facing height step onto visible BG1.
 * The tile top stays aligned with its world position. The genuine native
 * priority result remains available for actors and effects drawn later. */
static inline unsigned som_graphics_faces(const SomGraphicsMap *map, unsigned y,
                                         uint16_t *scene, const uint8_t *scene_depth,
                                         const uint8_t *terrain_depth)
{
    const int map_y = (int)y - map->y;
    const unsigned row = (unsigned)map_y >> 4;
    const unsigned face_y = (unsigned)map_y & 15u;
    if (row == 0 || row >= SOM_GRAPHICS_MAP_ROWS || face_y >= 6u)
        return 0;

    /* Keep 4/8 of the underlying color at the lip and 7/8 at the foot. */
    static const uint8_t keep[] = {4, 5, 5, 6, 6, 7};
    unsigned shaded = 0;
    for (unsigned col = 0; col < SOM_GRAPHICS_MAP_COLUMNS; ++col) {
        const int drop = (int)map->height[row - 1][col] - map->height[row][col];
        if (drop <= (int)face_y)
            continue;
        int left = map->x + 16 * (int)col;
        int right = left + 16;
        if (left < 0)
            left = 0;
        if (right > 256)
            right = 256;
        for (int x = left; x < right; ++x) {
            /* BG1 depths are distinct from the other Mode 1 layers. */
            if (terrain_depth[x] && scene_depth[x] == terrain_depth[x]) {
                scene[x] = som_graphics_shade(scene[x], keep[face_y]);
                ++shaded;
            }
        }
    }
    return shaded;
}

/* The backend gives us the 256px Mode 1 scanlines it just rasterized.
 * A zero depth encodes coverage independently of the pixel's color. */
static void som_graphics_compose(void *context, unsigned first, unsigned rows,
                                 uint16_t *scene, const uint16_t *terrain, size_t pitch,
                                 uint8_t *scene_depth, const uint8_t *terrain_depth,
                                 size_t depth_pitch, uint16_t backdrop)
{
    SomGraphics *graphics = context;
    const size_t stride = pitch / sizeof(*scene);
    const int has_relief = graphics->map.x < 0;
    unsigned visible = 0;
    unsigned shaded = 0;

    for (unsigned i = 0; i < rows; ++i) {
        for (unsigned x = 0; x < 256u; ++x) {
            if (terrain_depth[x] > scene_depth[x]) {
                scene[x] = terrain[x];
                scene_depth[x] = terrain_depth[x];
                ++visible;
            } else if (!scene_depth[x]) {
                scene[x] = backdrop;
            }
        }
        if (has_relief)
            shaded += som_graphics_faces(&graphics->map, first + i,
                                         scene, scene_depth, terrain_depth);
        scene += stride;
        terrain += stride;
        scene_depth += depth_pitch;
        terrain_depth += depth_pitch;
    }
    graphics->pixels += (uint64_t)rows * 256u;
    graphics->terrain += visible;
    graphics->relief += shaded;
}

#endif
