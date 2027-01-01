#ifndef DAVE_LEVEL_PROBE_H
#define DAVE_LEVEL_PROBE_H

#include "resources.h"

/* Flat reads preserve spill between rows, paths, trailers and level records. */
int8_t level_record_byte(const struct game *g, const struct resources *r, int32_t offset);
int8_t map_byte(const struct game *g, const struct resources *r, int32_t offset);

/* Objects probe the flat map. Dave's collision and ladder probes have
 * different vertical bounds in the original. */
int tile_attr_at_offset(const struct game *g, const struct resources *r,
                        int16_t x, int16_t y, int16_t dx, int16_t dy);
int tile_attr_at(const struct game *g, const struct resources *r, int16_t dx, int16_t dy);
int player_ladder_at(const struct game *g, const struct resources *r, int16_t dx, int16_t dy);

#endif
