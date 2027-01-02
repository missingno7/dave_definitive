#ifndef DAVE_LEVEL_PROBE_H
#define DAVE_LEVEL_PROBE_H

#include "resources.h"

/* A byte of the current level record. Offsets outside it read its neighbors. */
int8_t level_byte(const struct game *g, int32_t offset);

/* Collision attributes under a pixel of the view. Dave meets nothing above
 * and below the map. Shots and explosions have no such limit. */
int tile_attr_at(const struct game *g, const struct resources *r, int16_t dx, int16_t dy);
int tile_attr_at_offset(const struct game *g, const struct resources *r,
                        int16_t x, int16_t y, int16_t dx, int16_t dy);
int player_ladder_at(const struct game *g, const struct resources *r, int16_t dx, int16_t dy);

#endif
