/* One pass of main()'s inner loop (see game.h). */
#include "game.h"
#include <string.h>
#include "sequence.h"
#include "lifecycle.h"
#include "anim.h"
#include "explosions.h"
#include "monsters.h"
#include "shots.h"

/* process_input's device sample at its place in the pass: get_player_input(1)
 * and the waiting BIOS key (bioskey(1) >> 8, read by handle_menu_key). */
static struct frame_input sample_input(const struct world_io *io, const struct frame_output *out)
{
    struct frame_input in = io->player(io->ctx, sequence_time(out));
    in.menu_key = (int16_t)((uint16_t)io->key_peek(io->ctx, sequence_time(out)) >> 8);
    return in;
}

struct tick_result game_tick(struct game *g, const struct resources *r, const struct world_io *io,
                             struct frame_output *out)
{
    struct tick_result res = {TICK_CONTINUE, MENU_NONE};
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

    SEQ_CALL_VALUE(21, attract_mode(g, r, io, out), res);
    if (g->seq.quit) { s->pc = 0; return res; }
    struct frame_input in = sample_input(io, out);
    (void)player_process_input(g, r, &in, out);
    SEQ_CALL_VALUE(40, game_handle_menu(g, r, io, out), res);
    if (g->seq.quit) { s->pc = 0; return res; }
    SEQ_CALL_VALUE(22, player_move(g, r, out), res);
    explosions_step(g, r, out);
    monsters_step(g, r, out);
    shots_step(g, r, out);
    anim_step(&g->anim, g->level.scroll_x, out);
    check_collisions(g, r, out);
    pick_up_items(g, r, out);
    SEQ_CALL_VALUE(23, level_complete(g, r, io, out), res);
    SEQ_CALL_VALUE(24, check_warp_transition(g, r, io, out), res);
    player_update_jetpack(g, out);
    SEQ_CALL_VALUE(30, (void)player_handle_death(g, r, io, out), res);

    if (g->game_over != 0)              /* `while (g_game_over == 0)` */
        res.status = TICK_GAME_OVER;
    s->pc = 0;
    return res;
}

/* main's outer loop, up to the next pipeline head. This is also the driver
 * used by lifecycle replay; the compatibility game_tick keeps its old scope. */
void game_program_tick(struct game *g, const struct resources *r, const struct world_io *io,
                       struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.program;
    switch (s->pc) {
    case 1: goto resume_1;
    case 2: goto resume_2;
    default: break;
    }
    SEQ_CALL(1, (void)game_tick(g, r, io, out));
    if (g->seq.quit) { out->quit_requested = 1; SEQ_DONE(); }
    if (g->game_over) {
        g->game_over = 0;
        SEQ_CALL(2, game_check_high_score(g, r, io, out));
        g->mode = MODE_TITLE;
    }
    g->seq.tick_heads++;
    out->tick_heads++;
    s->pc = 0;
}

struct step_io { const struct frame_input *input; struct frame_output *out; int16_t key; uint8_t flushed; };
static struct frame_input step_player(void *ctx, uint32_t retrace)
{
    (void)retrace;
    struct step_io *io = ctx;
    struct frame_input in = *io->input;
    if (io->flushed) { in.dir = DIR_NONE; in.fire = in.jump = in.held_scan = 0; }
    return in;
}
static int16_t step_peek(void *ctx, uint32_t retrace)
{
    (void)retrace;
    return ((struct step_io *)ctx)->key;
}
static void step_take(void *ctx, uint32_t retrace)
{
    (void)retrace;
    struct step_io *io = ctx;
    io->key = 0;
    io->out->key_taken = 1;
}
static uint32_t step_clock(void *ctx, uint32_t retrace)
{
    (void)retrace;
    return ((struct step_io *)ctx)->input->dos_seconds;
}
static void step_flush(void *ctx)
{
    struct step_io *io = ctx;
    io->key = 0; io->flushed = 1; io->out->key_taken = 1;
}
static int step_sound_busy(void *ctx, uint32_t retrace)
{
    (void)retrace;
    return ((struct step_io *)ctx)->input->sound_busy;
}

void game_step_observed(struct game *g, const struct resources *r, const struct frame_input *input,
                        struct frame_output *out, game_step_observer observer, void *context)
{
    memset(out, 0, sizeof *out);
    out->visual_mode = input->settings ? (uint8_t)(input->settings->video_mode - 1) : 2;
    struct step_io sample = {input, out, input->key ? input->key : (int16_t)((uint16_t)input->menu_key << 8), 0};
    const struct world_io io = {&sample, step_player, step_peek, step_take, step_clock, input->settings, step_flush, step_sound_busy};
    g->seq.stepping = 1;
    g->seq.yielded = 0;
    if (g->seq.quit) { out->quit_requested = 1; g->seq.stepping = 0; return; }
    uint16_t published = 0, draw_begin = 0, sound_begin = 0;
    do {
        game_program_tick(g, r, &io, out);
        const uint8_t tick_completed = out->tick_heads > published;
        if (observer) observer(context, g, out, draw_begin, sound_begin, tick_completed);
        published = out->tick_heads;
        draw_begin = out->n_draws;
        sound_begin = out->n_sounds;
    } while (!g->seq.yielded && !g->seq.quit);
    g->seq.stepping = 0;
}

void game_step(struct game *g, const struct resources *r, const struct frame_input *input,
               struct frame_output *out)
{
    game_step_observed(g, r, input, out, NULL, NULL);
}
