#ifndef FLXTR_SOM_GRAPHICS_H
#define FLXTR_SOM_GRAPHICS_H

#include <stddef.h>
#include <stdint.h>
#include "som_graphics_map.h"

typedef struct {
    SomGraphicsMap map;
    uint64_t pixels, terrain, relief, projected_frames;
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

/* The backend gives us the 256px Mode 1 scanlines it just rasterized.
 * A zero depth encodes coverage independently of the pixel's color. */
static void som_graphics_compose(void *context, unsigned first, unsigned rows,
                                 uint16_t *scene, const uint16_t *terrain, size_t pitch,
                                 uint8_t *scene_depth, const uint8_t *terrain_depth,
                                 size_t depth_pitch, uint16_t backdrop)
{
    SomGraphics *graphics = context;
    const size_t stride = pitch / sizeof(*scene);
    unsigned visible = 0;
    (void)first;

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
        scene += stride;
        terrain += stride;
        scene_depth += depth_pitch;
        terrain_depth += depth_pitch;
    }
    graphics->pixels += (uint64_t)rows * 256u;
    graphics->terrain += visible;
}

#endif
