/*
 * attract_mode (DAVE.C cs 0x07DE, census F_09DE): the first call of every
 * pipeline pass. In the high-score state it shows the table for up to 1000
 * retraces, in the title state the title for up to 200 x 6 retraces; a key
 * or the fire button starts a game, otherwise a demo chosen with
 * srand(time(NULL)); rand() starts (game mode 1). In the play and demo
 * states it does nothing.
 *
 * Quirks reproduced on purpose:
 *  - the high-score state falls through into the title state when it times
 *    out (mode 2 -> 3 inside the same call);
 *  - init_game_state runs on BOTH title outcomes, before the key test;
 *  - the demo choice is `(long)rand() * count / 32767`: it is `count` (one
 *    past the table) when rand() returns 32767, i.e. for time() & 0xFFFF in
 *    {3501, 7002} (U-M1 item 4); the original then reads offsets[5] = the
 *    first word of demo 0 (0x2002) as the stream position, and the level
 *    byte at 0x2002 lies in the far segment after the bank (the CGA tileset):
 *    it is 2, kept as the named constant below;
 *  - `time(NULL)` is an input (state-model D7): io->clock, Borland time_t;
 *    srand takes its low 16 bits;
 *  - the title animation counter j is an uninitialised stack word in the
 *    original (U-R5, open); it only selects which of the two animated title
 *    tiles' 4 frames is drawn. Its start value is TITLE_J_START here.
 *  - handle_menu_key is polled every 6 retraces on the title, and every
 *    retrace on the scores screen; its continuation resumes this same loop.
 */
#include "rng.h"
#include "sequence.h"
#include "lifecycle.h"
#include "world.h"

#define SCORES_RETRACES 1000
#define TITLE_STEPS 200
#define TITLE_RETRACES_PER_STEP 6
#define TITLE_J_START 0              /* U-R5: unknown in the original */
/* offsets[5], read past the table (U-M1 item 4), is 0x2002: demo_byte reads it from resources.demo_overrun */

/* *(char far *)(g_demo_data + pos): signed bytes of the bank */
int8_t demo_byte(const struct resources *r, int32_t pos)
{
    if (pos >= 0 && pos < DEMO_BANK_BYTES)
        return (int8_t)r->demos[pos];
    if (pos >= DEMO_BANK_BYTES && pos < DEMO_BANK_BYTES + DEMO_OVERRUN_BYTES)
        return (int8_t)r->demo_overrun[pos - DEMO_BANK_BYTES];   /* CGA tileset bytes (U-M1 item 4):
                                                                    0x2002 holds 2 = level 3 */
    return 0;   /* further: never reached (D4) */
}

/* *(int far *)(g_demo_data + pos) */
static int16_t demo_word(const struct resources *r, int32_t pos)
{
    return (int16_t)((uint8_t)demo_byte(r, pos) | (uint8_t)demo_byte(r, pos + 1) << 8);
}

static int16_t any_input(const struct world_io *io, uint32_t retrace)
{
    struct frame_input s = io->player(io->ctx, retrace);
    return io->key_peek(io->ctx, retrace) != 0 || s.fire;
}

static void start_game(struct game *g, const struct resources *r, const struct world_io *io,
                       struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.start;
    switch (s->pc) {
    case 51: goto resume_51;
    case 21: goto resume_21;
    default: break;
    }

    g->mode = MODE_PLAY;
    load_level(g, r, out);
    SEQ_CALL(51, redraw_screen(g, io, out));
    SEQ_CALL(21, wait_for_input(g, io, out));
    s->pc = 0;
}

void attract_mode(struct game *g, const struct resources *r, const struct world_io *io,
                  struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.attract;
    switch (s->pc) {
    case 51: goto resume_51;
    case 52: goto resume_52;
    case 30: goto resume_30;
    case 31: goto resume_31;
    case 32: goto resume_32;
    case 1: goto resume_1;
    case 21: goto resume_21;
    case 2: goto resume_2;
    case 22: goto resume_22;
    default: break;
    }

    s->n = 0;

    if (g->mode == MODE_SCORES) {
        SEQ_CALL(30, show_high_scores(g, io, 1, out));
        for (s->i = 0; s->i < SCORES_RETRACES; s->i++) {
            SEQ_WAIT(1);
            SEQ_CALL(31, game_handle_menu(g, r, io, out));
            if (g->seq.quit) SEQ_DONE();
            if ((s->n = any_input(io, sequence_time(out))) != 0)
                break;
        }
        if (s->n) {
            init_game_state(g, out);
            SEQ_CALL(21, start_game(g, r, io, out));
            SEQ_DONE();
        }
        g->mode++;                      /* falls through into the title */
    }
    if (g->mode != MODE_TITLE)
        SEQ_DONE();

    SEQ_CALL(51, redraw_screen(g, io, out));
    s->j = TITLE_J_START;
    for (s->i = 0; s->i < TITLE_STEPS; s->i++) {
        for (s->k = 0; s->k < TITLE_RETRACES_PER_STEP; s->k++)
            SEQ_WAIT(2);
        SEQ_CALL(32, game_handle_menu(g, r, io, out));
        if (g->seq.quit) SEQ_DONE();
        out_draw(out, DRAW_PIC, 0x68, 0, PIC_TITLE_ANIM, s->i & 3);
        s->j++;
        out_draw(out, DRAW_TILE, 8, 7, (s->j & 3) + 6, 0);
        out_draw(out, DRAW_TILE, 0xD, 9, (s->j & 3) + 6, 0);
        if ((s->n = any_input(io, sequence_time(out))) != 0)
            break;
    }
    init_game_state(g, out);
    if (s->n) {
        SEQ_CALL(22, start_game(g, r, io, out));
        SEQ_DONE();
    }

    /* no input: a random demo */
    rng_srand(g, (uint16_t)io->clock(io->ctx, sequence_time(out)));
    int16_t count = demo_byte(r, 0);
    int16_t pick = rng_scaled(g, count);
    g->demo.pos = demo_word(r, (int32_t)pick * 4 + 4);
    g->mode = MODE_DEMO;
    g->level.index = demo_byte(r, (uint16_t)g->demo.pos);
    g->demo.pos++;
    load_level(g, r, out);
    SEQ_CALL(52, redraw_screen(g, io, out));
    s->pc = 0;
}
