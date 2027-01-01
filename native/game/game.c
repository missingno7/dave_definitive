/* One pass of main()'s inner loop (see game.h). */
#include "game.h"
#include <string.h>
#include "sequence.h"
#include "lifecycle.h"
#include "anim.h"
#include "explosions.h"
#include "monsters.h"
#include "shots.h"

static void run_pipeline(struct game *g, const struct resources *r, struct frame_input *input,
                         struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.tick;
    switch (s->pc) {
    case 40: goto resume_40;
    case 21: goto resume_21;
    case 22: goto resume_22;
    case 23: goto resume_23;
    case 24: goto resume_24;
    case 30: goto resume_30;
    default: break;
    }

    SEQ_CALL(21, attract_mode(g, r, input, out));
    if (g->seq.quit) SEQ_DONE();
    player_process_input(g, r, input, out);
    SEQ_CALL(40, game_handle_menu(g, r, input, out));
    if (g->seq.quit) SEQ_DONE();
    SEQ_CALL(22, player_move(g, r, out));
    explosions_step(g, r, out);
    monsters_step(g, r, out);
    shots_step(g, r, out);
    anim_step(&g->anim, g->level.scroll_x, out);
    check_collisions(g, r, out);
    pick_up_items(g, r, out);
    SEQ_CALL(23, level_complete(g, r, input, out));
    SEQ_CALL(24, check_warp_transition(g, r, input, out));
    player_update_jetpack(g, out);
    SEQ_CALL(30, player_handle_death(g, r, input, out));

    s->pc = 0;
}

/* Run to the next pipeline head or wait. */
static void run_program(struct game *g, const struct resources *r, struct frame_input *input,
                        struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.program;
    switch (s->pc) {
    case 1: goto resume_1;
    case 2: goto resume_2;
    default: break;
    }
    SEQ_CALL(1, run_pipeline(g, r, input, out));
    if (g->seq.quit) { out->quit_requested = 1; SEQ_DONE(); }
    if (g->game_over) {
        g->game_over = 0;
        SEQ_CALL(2, game_check_high_score(g, r, input, out));
        g->mode = MODE_TITLE;
    }
    g->seq.tick_heads++;
    out->tick_heads++;
    s->pc = 0;
}

void game_step_observed(struct game *g, const struct resources *r, const struct frame_input *input,
                        struct frame_output *out, game_step_observer observer, void *context)
{
    memset(out, 0, sizeof *out);
    out->visual_mode = input->settings ? (uint8_t)(input->settings->video_mode - 1) : 2;
    struct frame_input sample = *input;
    if (!sample.key)
        sample.key = (int16_t)((uint16_t)sample.menu_key << 8);
    g->seq.yielded = 0;
    if (g->seq.quit) { out->quit_requested = 1; return; }
    uint16_t published = 0, draw_begin = 0, sound_begin = 0;
    do {
        run_program(g, r, &sample, out);
        const uint8_t tick_completed = out->tick_heads > published;
        if (observer) observer(context, g, out, draw_begin, sound_begin, tick_completed);
        published = out->tick_heads;
        draw_begin = out->n_draws;
        sound_begin = out->n_sounds;
    } while (!g->seq.yielded && !g->seq.quit);
}

void game_step(struct game *g, const struct resources *r, const struct frame_input *input,
               struct frame_output *out)
{
    game_step_observed(g, r, input, out, NULL, NULL);
}
