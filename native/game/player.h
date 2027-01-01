/*
 * Dave: input handling, movement, jetpack fuel, death and restart.
 *
 * Input latches a direction and handles fire and the jetpack toggle. Movement
 * consumes the latch when its branch is due. Movement and respawn may span
 * retraces and resume inside the same call on the next step.
 *
 * Quirks reproduced on purpose (ledger references in docs/UNDERSTANDING_LEDGER.md):
 *  - y is 8-bit in jump and fall steps: y = (y + t) & 0xFF (U-G2); landing
 *    snaps with & 0xF0; climbing and the jetpack use plain int y.
 *  - Movement throttle (U-G2, "g_death_pause"): decremented every alive
 *    call, reloaded with 3 after a move: walk every 3rd, jump/climb every
 *    2nd, fall/jetpack every call (the fall test `> 3` can never hold).
 *  - Branch order 0x04, 0x08, 0x10, 0x02, 0x01, 0x40: several movement bits
 *    may be set at once (a ladder grabbed on a jump's last step sets 0x02
 *    and 0x08) and only the first branch runs (U-G9 a).
 *  - The killed bit 0x40 is only acted on when no movement bit is set, and
 *    that path waits for no retrace (two pipeline ticks in one retrace).
 *  - Walking left does not record prev_dir at the end; walking right does.
 *  - A walk step that starts a fall still animates and moves 2 px more.
 *  - The fall's landing probe ORs two attributes: 3 (solid + deadly) does
 *    nothing at all; the jetpack's sideways probe treats 3 as free.
 *  - Demo bytes are signed: the jump button is `byte >> 6`, so a byte with
 *    the fire bit set gives -1 / -2 and leaves the jetpack counter alone.
 *  - Fire / jetpack act when their counter reaches 0: on the release tick,
 *    or after 30 held calls (signed 8-bit counters, U-G9 b).
 *  - Ladder probes accept rows 10 and 11, which spill into the drawing
 *    stride table. See level_probe.c.
 *  - The 16-bit death timer wraps through -1 if it was never armed.
 */
#ifndef DAVE_PLAYER_H
#define DAVE_PLAYER_H

#include "input.h"
#include "output.h"
#include "resources.h"
#include "state.h"
#include "world.h"

/* A sound Dave makes himself, heard from the middle of his body. */
static inline void dave_sound(const struct game *g, struct frame_output *out, int sound)
{
    out_sound_at(out, sound, dave_origin(g, DAVE_VISUAL_SLOT, dave_actor_key(out->visual_mode, 20),
                                       g->dave.x + 6, g->dave.y));
}

/* process_input(): `in` is this call's device sample (input.h). */
void player_process_input(struct game *g, const struct resources *r,
                                       const struct frame_input *in, struct frame_output *out);

/* move_dave() */
void player_move(struct game *g, const struct resources *r, struct frame_output *out);

/* Movement cadence in ticks. Combined movement bits still affect the throttle. */
int player_move_interval(const struct player *d);

/* Whether touch stick Up should use Dave's ladder movement. */
int player_accepts_climb_input(const struct game *g, const struct resources *r);

void player_reset_position(struct game *g, const struct resources *r, struct frame_output *out);

/* update_jetpack() */
void player_update_jetpack(struct game *g, struct frame_output *out);

/* Resolves death and waits for input after a respawn. */
void player_handle_death(struct game *g, const struct resources *r,
                                      struct frame_input *input, struct frame_output *out);

/* Dave's sprite choice (g_dave_sprite / g_dave_mask = pose, frame; D3):
 * sets game.dave.pose and emits DRAW_SET_DAVE_SPRITE. Every module that
 * picks Dave's sprite goes through it (player.c, level.c, transitions.c). */
void dave_set_pose(struct game *g, int pose, int frame, struct frame_output *out);


#endif
