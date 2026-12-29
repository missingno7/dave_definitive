/* Pure native program. game_step advances to exactly one retrace boundary,
 * preserving all nested continuations in game.seq. Input is sampled only at
 * the original poll sites. out->key_taken acknowledges BIOS-buffer reads;
 * sound_busy is supplied by the presentation scheduler for WaitSound.
 * game_tick is the synchronous pipeline-only compatibility driver used by
 * subsystem/tick verification; game_program_tick includes main's outer loop. */
#ifndef DAVE_GAME_H
#define DAVE_GAME_H

#include "output.h"
#include "player.h"
#include "resources.h"
#include "state.h"
#include "world.h"
#include "lifecycle.h"

enum tick_status {
    TICK_CONTINUE = 0,   /* the pass completed and g_game_over is 0: the inner loop goes on */
    TICK_GAME_OVER,      /* the pass completed with g_game_over set: the inner loop ends
                            (main() then clears it and runs check_high_score, mode 3) */
    TICK_MENU,           /* reserved legacy value; menu sequences now run inside the pass */
};

struct tick_result {
    enum tick_status status;
    enum menu_request menu;        /* reserved compatibility field (MENU_NONE) */
};

struct tick_result game_tick(struct game *g, const struct resources *r, const struct world_io *io,
                             struct frame_output *out);

void game_program_tick(struct game *g, const struct resources *r, const struct world_io *io,
                       struct frame_output *out);
typedef void (*game_step_observer)(void *context, const struct game *state,
                                   const struct frame_output *output,
                                   uint16_t draw_begin, uint16_t sound_begin, uint8_t tick_completed);

// The observer borrows state and output until the callback returns.
void game_step_observed(struct game *g, const struct resources *r, const struct frame_input *input,
                        struct frame_output *out, game_step_observer observer, void *context);
void game_step(struct game *g, const struct resources *r, const struct frame_input *input,
               struct frame_output *out);

#endif
