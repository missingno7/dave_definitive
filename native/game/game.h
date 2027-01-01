/* Pure native program. game_step advances to exactly one retrace boundary,
 * preserving all nested continuations in game.seq. Input is sampled only at
 * the original poll sites. out->key_taken acknowledges BIOS-buffer reads;
 * the logical speaker supplies sound_busy for WaitSound. */
#ifndef DAVE_GAME_H
#define DAVE_GAME_H

#include "output.h"
#include "player.h"
#include "resources.h"
#include "state.h"
#include "world.h"
#include "lifecycle.h"

typedef void (*game_step_observer)(void *context, const struct game *state,
                                   const struct frame_output *output,
                                   uint16_t draw_begin, uint16_t sound_begin, uint8_t tick_completed);

// The observer borrows state and output until the callback returns.
void game_step_observed(struct game *g, const struct resources *r, const struct frame_input *input,
                        struct frame_output *out, game_step_observer observer, void *context);
void game_step(struct game *g, const struct resources *r, const struct frame_input *input,
               struct frame_output *out);

#endif
