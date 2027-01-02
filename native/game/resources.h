/*
 * Immutable game resources the simulation reads (never writes).
 *
 * Level records come from the original g_levels array (docs/data-layout.md,
 * codec tools/levels.py): per level a 256-byte monster path (signed dx,dy
 * pairs, 0xEA restarts the path) and the pristine 10x100 tile map. The game
 * plays on its own copy (struct game.levels). Each load backs up that
 * visit's live map so further pickups can be undone when Dave leaves.
 *
 * Who fills it: the platform layer from the user's DAVE.EXE data (via the
 * resource readers), or the test bridge from an oracle snapshot.
 */
#ifndef DAVE_RESOURCES_H
#define DAVE_RESOURCES_H

#include <stdint.h>
#include "state.h"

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

struct level_rules {
    int16_t monster_width, monster_height;
    struct monster_start monsters[MONSTER_COUNT];
    struct warp_entrance warp;
};

/* The attract-mode demo bank (format:demo_stream, docs/data-layout.md far
 * segment 0x0B31, codec tools/demos.py): u32 count, u32 offsets[count], then
 * per demo the start level byte and the input stream. */
#define DEMO_BANK_BYTES 4368
/* The random choice can also be one past the last demo. That stream lies in
 * the CGA tileset behind the bank and ends at 0x25D6. */
#define DEMO_BYTES 0x25D7

struct resources {
    int8_t levels[LEVEL_BYTES];
    struct level_rules level_rules[LEVEL_COUNT + 1];   /* from level -1 on */
    struct tile_cycle tile_cycles[ANIMATED_TILE_KINDS];
    uint16_t collision[TILE_BYTE_COUNT]; /* spill reads can use bits beyond the normal attributes */
    uint8_t climbable[TILE_BYTE_COUNT];
    uint8_t demos[DEMO_BYTES];
};

static inline const struct level_rules *rules_for_level(const struct resources *r, int index)
{
    return &r->level_rules[index + 1];
}

#endif
