#ifndef FLXTR_SOM_GRAPHICS_PROJECTION_H
#define FLXTR_SOM_GRAPHICS_PROJECTION_H

#include <string.h>

#include "som_graphics.h"

enum { SOM_GRAPHICS_PROJECT_WIDTH = 256, SOM_GRAPHICS_PROJECT_ROWS = 239 };

typedef struct {
    uint16_t terrain[SOM_GRAPHICS_PROJECT_ROWS][SOM_GRAPHICS_PROJECT_WIDTH];
    uint16_t scene[SOM_GRAPHICS_PROJECT_ROWS][SOM_GRAPHICS_PROJECT_WIDTH];
    uint8_t terrain_depth[SOM_GRAPHICS_PROJECT_ROWS][SOM_GRAPHICS_PROJECT_WIDTH];
    uint8_t scene_depth[SOM_GRAPHICS_PROJECT_ROWS][SOM_GRAPHICS_PROJECT_WIDTH];
    uint16_t backdrop[SOM_GRAPHICS_PROJECT_ROWS];
} SomGraphicsPlanes;

/* Source-over with 3/4 coverage, from a darkened section of the upper tile. */
static inline uint16_t som_graphics_face_over(uint16_t color, uint16_t surface)
{
    const uint32_t mask = UINT32_C(0x07e0f81f);
    const uint32_t base = (color | ((uint32_t)color << 16)) & mask;
    const uint32_t face = (surface | ((uint32_t)surface << 16)) & mask;
    const uint32_t mixed = ((base * 2u + face * 6u) >> 3) & mask;
    return (uint16_t)(mixed | (mixed >> 16));
}

static inline void som_graphics_project_top(uint16_t *output, uint8_t *depth, const uint16_t *top,
                                           const uint8_t *top_depth, unsigned count)
{
    for (unsigned x = 0; x < count; ++x) {
        const unsigned priority = top_depth[x] & 31u;
        /* Native color math adds 32 to the depths on affected scanlines. */
        if (priority && priority >= (depth[x] & 31u)) {
            output[x] = top[x];
            depth[x] = top_depth[x];
        }
    }
}

static inline unsigned som_graphics_project_face(uint16_t *output, uint8_t *depth,
                                                const uint16_t *edge, const uint8_t *edge_depth,
                                                unsigned count)
{
    unsigned blended = 0;
    for (unsigned x = 0; x < count; ++x) {
        const unsigned priority = edge_depth[x] & 31u;
        if (priority && priority >= (depth[x] & 31u)) {
            output[x] = som_graphics_face_over(output[x], som_graphics_shade(edge[x], 5u));
            depth[x] = edge_depth[x];
            ++blended;
        }
    }
    return blended;
}

/* Orthographic terrain with an unshifted horizontal axis and screen Y =
 * ground Y - elevation. Height is less than one tile, so each destination
 * span can receive two tops, from the current and next ground tile rows.
 * A gap between the tops exposes the vertical face of the higher tile. */
static inline unsigned som_graphics_project(const SomGraphicsPlanes *planes, const SomGraphicsMap *map,
                                           const uint16_t *flat, size_t flat_pitch, unsigned rows,
                                           uint16_t *output, uint8_t *output_depth)
{
    if (!rows || rows > SOM_GRAPHICS_PROJECT_ROWS)
        return 0;

    const size_t flat_stride = flat_pitch / sizeof(*flat);
    unsigned blended = 0;
    for (unsigned y = 0; y < rows; ++y) {
        const uint8_t *terrain_depth = planes->terrain_depth[y];
        const uint8_t *scene_depth = planes->scene_depth[y];
        const uint16_t *scene = planes->scene[y];
        memcpy(output, flat, SOM_GRAPHICS_PROJECT_WIDTH * sizeof(*output));
        for (unsigned x = 0; x < SOM_GRAPHICS_PROJECT_WIDTH; ++x)
            output_depth[x] = terrain_depth[x] > scene_depth[x] ? terrain_depth[x] : scene_depth[x];

        const int map_y = (int)y - map->y;
        const unsigned tile_y = (unsigned)map_y >> 4;
        if (map->x < 0 && tile_y < SOM_GRAPHICS_MAP_ROWS) {
            const int edge_y = (int)y + 16 - (map_y & 15);
            for (unsigned col = 0; col < SOM_GRAPHICS_MAP_COLUMNS; ++col) {
                const unsigned height = map->height[tile_y][col];
                const unsigned next_height = tile_y + 1u < SOM_GRAPHICS_MAP_ROWS ?
                                             map->height[tile_y + 1u][col] : 0u;
                const unsigned far_y = y + height;
                const unsigned near_y = y + next_height;
                const int far = far_y < (unsigned)edge_y && far_y < rows;
                const int near = near_y >= (unsigned)edge_y && near_y < rows;
                const int face = far_y >= (unsigned)edge_y && near_y < (unsigned)edge_y &&
                                 edge_y <= (int)rows;
                if (!height && !near)
                    continue;

                int left = map->x + (int)col * 16;
                int right = left + 16;
                if (left < 0)
                    left = 0;
                if (right > SOM_GRAPHICS_PROJECT_WIDTH)
                    right = SOM_GRAPHICS_PROJECT_WIDTH;
                if (left >= right)
                    continue;

                if (height)
                    for (int x = left; x < right; ++x) {
                        /* Use the captured lower plane when moving a BG1
                         * pixel. Uncovered native backdrop stays untouched. */
                        if (terrain_depth[x] > scene_depth[x]) {
                            output[x] = scene_depth[x] ? scene[x] : planes->backdrop[y];
                            output_depth[x] = scene_depth[x];
                        }
                    }

                const unsigned count = (unsigned)(right - left);
                if (far && height)
                    som_graphics_project_top(output + left, output_depth + left, planes->terrain[far_y] + left,
                                             planes->terrain_depth[far_y] + left, count);
                if (near)
                    som_graphics_project_top(output + left, output_depth + left, planes->terrain[near_y] + left,
                                             planes->terrain_depth[near_y] + left, count);
                if (face)
                    blended += som_graphics_project_face(output + left, output_depth + left,
                                                         planes->terrain[edge_y - 1] + left,
                                                         planes->terrain_depth[edge_y - 1] + left, count);
            }
        }

        output += SOM_GRAPHICS_PROJECT_WIDTH;
        output_depth += SOM_GRAPHICS_PROJECT_WIDTH;
        flat += flat_stride;
    }
    return blended;
}

#endif
