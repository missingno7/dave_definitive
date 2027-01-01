/*
 * Shots: the monsters' bullets (kind 0) and Dave's (kind 1), g_shots.
 *
 * Originals (src/DAVE.C):
 *   move_bullets   (census F_301B) -> shots_step
 *   draw_object    (F_3205)        -> shot_draw
 *   object_exists  (F_483F)        -> shot_for_owner
 *   spawn_object   (F_4886)        -> shot_spawn
 *
 * Quirks reproduced on purpose:
 * - One animation countdown for all shots (g_shot_anim_count, U-G6): it is
 *   decremented once per moving shot, so with two shots alive each animates
 *   at a different phase and every frame step goes to whichever shot
 *   reaches the 0.
 * - Only kind-1 shots (Dave's) are dropped when they leave the view
 *   (x < 0 or x > 320, tested after the move, without an erase at the new
 *   position because none was drawn); monster shots fly on off-screen until
 *   a probe finds a solid tile (U-G6, U-M1 item 2: those probes may leave
 *   the map, see level_probe.h).
 * - A blocked shot is deactivated first and then erased (draw_object does
 *   not look at .active).
 * - draw_object indexes g_sprite_sets[set][0][mode * 4 + frame] flat: frame
 *   is always 0..3 (spawned 0, advanced & 3), so it is set[mode][frame].
 */
#ifndef DAVE_SHOTS_H
#define DAVE_SHOTS_H

#include "output.h"
#include "resources.h"
#include "state.h"

enum { SHOT_LEFT = 0, SHOT_RIGHT = 1 };
#define SHOT_OWNER_DAVE 5
#define SHOT_ANIM_TICKS 3

/* move_bullets(): one step of every active shot. */
void shots_step(struct game *g, const struct resources *r, struct frame_output *out);

struct shot_picture { int set, frame; };
struct shot_picture shot_sprite(const struct shot *shot);
void shot_draw(const struct shot *shot, struct frame_output *out);

struct shot *shot_for_owner(struct game *g, int16_t owner);

/* Fill the first free slot unless the tile at (x, y + 1) is solid. */
void shot_spawn(struct game *g, const struct resources *r, int16_t x, int16_t y,
                int16_t dir, int16_t owner, struct frame_output *out);

#endif
