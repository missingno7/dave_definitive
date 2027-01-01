/*
 * Immutable game resources the simulation reads (never writes).
 *
 * Level records come from the original g_levels array (docs/data-layout.md,
 * codec tools/levels.py): per level a 256-byte monster path (signed dx,dy
 * pairs, 0xEA restarts the path) and the pristine 10x100 tile map. The live,
 * editable maps are struct game.level_maps (D8, seeded from these at program
 * start by level_maps_init). Each load backs up that visit's live map so
 * further pickups can be undone when Dave leaves.
 *
 * Who fills it: the platform layer from the user's DAVE.EXE data (via the
 * resource readers), or the test bridge from an oracle snapshot.
 */
#ifndef DAVE_RESOURCES_H
#define DAVE_RESOURCES_H

#include <stdint.h>
#include "state.h"

#define LEVEL_PATH_BYTES 256
#define LEVEL_TRAILER_BYTES 24
#define LEVEL_RECORD_BYTES (LEVEL_PATH_BYTES + LEVEL_ROWS * LEVEL_COLS + LEVEL_TRAILER_BYTES)  /* 0x500 */

struct level_record {
    int8_t path[LEVEL_PATH_BYTES];
    int8_t map[LEVEL_ROWS][LEVEL_COLS];
    int8_t trailer[LEVEL_TRAILER_BYTES]; /* the record's 24 trailing bytes: never read in
                                            range; tile probes past row 9 column 99 and
                                            monster paths without 0xEA reach them (U-M1 item 2),
                                            and so do tile_at's rows 10/11 (N2-1) */
};

/* Paired collision probes combine the original words with OR. */
enum tile_collision { ATTR_FREE, ATTR_SOLID, ATTR_DEADLY };
#define TILE_BYTE_COUNT 256

#define ANIMATED_TILE_KINDS 4
struct tile_cycle { int16_t first, frames; };

struct monster_start {
    int16_t active, x, y;
    uint16_t path_pos;
    int16_t reload;
};

struct warp_entrance {
    int16_t target, tube_tile, scroll, x;
};

struct player_start {
    uint16_t state;
    int16_t x, y;
};

struct level_rules {
    int16_t monster_width, monster_height;
    struct monster_start monsters[MONSTER_COUNT];
    struct warp_entrance warp;
};

/* The attract-mode demo bank (format:demo_stream, docs/data-layout.md far
 * segment 0x0B31, codec tools/demos.py): u32 count, u32 offsets[count], then
 * per demo the start level byte and the input stream. */
#define DEMO_BANK_BYTES 4368
/* What a demo position past the bank reads (U-M1 item 4: the out-of-range
 * demo choice starts at 0x2002 and plays on from there): the load-module
 * bytes that follow the bank, i.e. the start of the CGA tileset segment,
 * which the game never modifies. Deterministic constant data (D4). */
#define DEMO_OVERRUN_BYTES 0x3000

struct resources {
    struct level_record levels[LEVEL_COUNT];
    struct level_rules level_rules[LEVEL_COUNT];
    struct level_rules invalid_warp;
    struct player_start invalid_warp_start;
    struct tile_cycle tile_cycles[ANIMATED_TILE_KINDS];
    uint16_t collision[TILE_BYTE_COUNT]; /* spill reads can use bits beyond the normal attributes */
    uint8_t climbable[TILE_BYTE_COUNT];
    uint8_t demos[DEMO_BANK_BYTES];   /* demo bank, byte image */
    uint8_t demo_overrun[DEMO_OVERRUN_BYTES];   /* the bytes after it (see above) */
};

static inline const struct level_rules *rules_for_level(const struct resources *r, int index)
{
    return valid_level(index) ? &r->level_rules[index] : &r->invalid_warp;
}

#endif
