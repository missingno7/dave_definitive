/*
 * Leaving a level: level_complete (DAVE.C cs 0x39A3, census F_3BA3) and
 * check_warp_transition (cs 0x32CB, census F_34CB).
 *
 * Both are long multi-retrace sequences inside one pipeline call; every
 * WaitVBL is counted in out->retraces at its place, and the loops are
 * written per retrace so that the D2 restructuring (one game step per
 * retrace) is mechanical.
 *
 * Quirks reproduced on purpose:
 *  - the left exit requires Dave above the map. The right exit accepts any
 *    height. On levels without a warp zone, the original target decodes to
 *    level -1, which uses the stand-in described in level.c;
 *  - the warp checks g_level_visited[level] BEFORE the level changes: a
 *    warp zone, once used, bounces Dave back (x = 4 or 0x130) instead;
 *  - level_complete restores the pristine map before anything else and
 *    advances the level BEFORE the warp-zone fix-up (draw_level_number is
 *    called for the intermediate level too);
 *  - the "N more to go" digit is 9 - level, printed only outside warp zones;
 *  - the ending's chasing light runs over 55 border positions where entry 47
 *    (the bottom-left corner) is overwritten by the left column's (0, 8): the
 *    corner is never lit (U-G8).
 */
#include "world.h"
#include "sequence.h"
#include "player.h"   /* dave_set_pose */

#define TUBE_FALL_END 180
#define CORRIDOR_START_X 0x10
#define CORRIDOR_END_X 0x130
#define LAST_LEVEL (LEVEL_COUNT - 1)

enum {
    BEFORE_TRANSITION_WIPE = 1,
    BORDER_RIGHT = VIEW_COLUMNS - 1,
    BORDER_BOTTOM = LEVEL_ROWS - 1,
    SIDE_LENGTH = LEVEL_ROWS - 2,
    BOTTOM_START = VIEW_COLUMNS + SIDE_LENGTH,
    LEFT_START = BOTTOM_START + BORDER_RIGHT,
    BORDER_PATH = LEFT_START + SIDE_LENGTH
};

enum { STATUS_TROPHY = 5 };

enum game_playfield game_playfield_phase(const struct game *g)
{
    const struct sequence *seq = &g->seq;
    /* Keep the old view until the wipe. Arrival waits already show the new map. */
    const int transition = seq->complete.pc > BEFORE_TRANSITION_WIPE || seq->warp.pc > BEFORE_TRANSITION_WIPE;
    if (seq->ending.pc || (transition && !seq->wait_input.pc))
        return PLAYFIELD_HIDDEN;
    if ((g->mode == MODE_PLAY || g->mode == MODE_DEMO) &&
        !seq->menu.pc && !seq->panel.pc && !seq->high_score.pc && !seq->config.pc)
        return PLAYFIELD_ACTIVE;
    return PLAYFIELD_STATIC;
}

static void blank_view(struct frame_output *out)
{
    for (int y = 0; y < LEVEL_ROWS; y++)
        for (int x = 0; x < VIEW_COLUMNS; x++)
            out_draw(out, DRAW_TILE, x, y, 0, 0);
}

void check_warp_transition(struct game *g, const struct resources *r, struct frame_input *input,
                           struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.warp;
    switch (s->pc) {
    case BEFORE_TRANSITION_WIPE: goto resume_BEFORE_TRANSITION_WIPE;
    case 2: goto resume_2;
    case 3: goto resume_3;
    case 4: goto resume_4;
    case 5: goto resume_5;
    case 6: goto resume_6;
    case 7: goto resume_7;
    case 21: goto resume_21;
    default: break;
    }

    s->n = g->level.index;
    int at_left_exit = g->dave.y < 16 && g->level.scroll_x == 0 && g->dave.x < 2;
    int at_right_exit = g->level.scroll_x == 80 && g->dave.x > 0x132;
    if (!at_left_exit && !at_right_exit)
        SEQ_DONE();
    /* g_level_visited[-1] would be the word in front of the table (a near
     * pointer, never 1): level -1 counts as unvisited */
    int visited = valid_level(s->n) && g->level.warp_used[s->n] == 1;
    if (g->level.in_warp_zone == 1 || visited) {
        g->dave.x = g->dave.x < 2 ? 4 : 0x130;
        SEQ_DONE();
    }

    /* the tube: Dave falls from the top to y = 180 between two tube columns */
    out_draw(out, DRAW_ERASE_DAVE, 0, 0, 0, 0);
    dave_set_pose(g, POSE_FRONT, 0, out);
    SEQ_WAIT(BEFORE_TRANSITION_WIPE);
    blank_view(out);
    SEQ_WAIT(2);
    const int tube_tile = rules_for_level(r, s->n)->warp.tube_tile;
    for (int y = 0; y < LEVEL_ROWS; y++) {
        out_draw(out, DRAW_TILE, 8, y, tube_tile, 0);
        out_draw(out, DRAW_TILE, 10, y, tube_tile, 0);
    }
    out_draw(out, DRAW_XOR_SPRITE, 0x20, 0x5A, SPRITE_WARP_LEFT, 0);
    out_draw(out, DRAW_XOR_SPRITE, 0xC8, 0x5A, SPRITE_WARP_RIGHT, 0);
    g->dave.y = 0;
    g->dave.x = 0x90;
    out_draw(out, DRAW_DAVE, g->dave.x, g->dave.y, 0, 0);
    for (s->i = 0; s->i < 30; s->i++) { SEQ_WAIT(3); }
    out_interface_sound(out, 2);
    while (g->dave.y < TUBE_FALL_END) {
        SEQ_WAIT(4);
        out_draw(out, DRAW_ERASE_DAVE, 0, 0, 0, 0);
        out_draw(out, DRAW_DAVE, g->dave.x, g->dave.y, 0, 0);
        g->dave.y++;
    }
    for (s->i = 0; s->i < 30; s->i++) { SEQ_WAIT(5); }
    SEQ_WAIT(6);
    blank_view(out);
    if (g->inv.got_trophy == 1)
        out_draw(out, DRAW_XOR_SPRITE, 0x48, 0xB8, SPRITE_STATUS, STATUS_TROPHY);

    /* leave the level (pristine map back) and load the target */
    restore_level_map(g);
    if (valid_level(s->n))
        g->level.warp_used[s->n] = 1;
    g->level.warp_return = s->n;
    const struct warp_entrance *warp = &rules_for_level(r, s->n)->warp;
    g->level.index = warp->target;
    load_level(g, r, out);
    g->level.scroll_x = warp->scroll;
    g->dave.x = warp->x;
    g->dave.y = 16;
    for (int k = 0; k < MONSTER_COUNT; k++)
        if (g->monsters[k].active == 1)
            g->monsters[k].x = (int16_t)(g->monsters[k].x - g->level.scroll_x * 16);
    SEQ_WAIT(7);
    out_level_view(out, g);
    draw_actors(g, out);
    g->dave.state = (uint16_t)((g->dave.state & 0xE0) | DAVE_FALL);
    SEQ_CALL(21, wait_for_input(g, input, out));
    g->level.in_warp_zone = 1;
    s->pc = 0;
}

static void draw_ending_light(struct frame_output *out, int position, int frame)
{
    int x, y;
    if (position < VIEW_COLUMNS) {
        x = position;
        y = 0;
    } else if (position < BOTTOM_START) {
        x = BORDER_RIGHT;
        y = 1 + position - VIEW_COLUMNS;
    } else if (position < LEFT_START) {
        x = BORDER_RIGHT - (position - BOTTOM_START);
        y = BORDER_BOTTOM;
    } else {
        /* The left side overwrites the bottom-left corner in the DOS path. */
        x = 0;
        y = BORDER_BOTTOM - 1 - (position - LEFT_START);
    }
    out_draw(out, DRAW_TILE, x, y, frame + 10, 0);
}

/* The ending after level 10: a lit tile chasing round the border until Space. */
static void ending(struct game *g, struct frame_input *input, struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.ending;
    switch (s->pc) {
    case 1: goto resume_1;
    default: break;
    }

    out_draw(out, DRAW_SET_VIDEO_MODE, 0, 0, 0, 0);
    for (int i = 0; i < VIEW_COLUMNS; i++) {
        out_draw(out, DRAW_TILE, i, 0, 10, 0);
        out_draw(out, DRAW_TILE, i, BORDER_BOTTOM, 10, 0);
        if (i >= 1 && i < BORDER_BOTTOM) {
            out_draw(out, DRAW_TILE, 0, i, 10, 0);
            out_draw(out, DRAW_TILE, BORDER_RIGHT, i, 10, 0);
        }
    }
    out_draw(out, DRAW_TEXT_XOR, -1, 0, 0, 0);
    out_draw(out, DRAW_TEXT_CURSOR, 3, 5, 3, 0);
    for (int t = TEXT_CONGRATS_1; t <= TEXT_CONGRATS_10; t++)
        out_draw(out, DRAW_PRINT_STRING, t, 0, 0, 0);
    out_draw(out, DRAW_TEXT_XOR, 0, 0, 0, 0);
    s->frame = 0; s->pos = 0;
    uint8_t key;
    do {
        if (s->frame % 4 == 0)
            SEQ_WAIT(1);
        key = (uint8_t)input->key;
        if (++s->frame > 3)
            s->frame = 0;
        draw_ending_light(out, s->pos, s->frame);
        if (++s->pos == BORDER_PATH)
            s->pos = 0;
    } while (key != ' ');
    take_key(input, out);
    g->game_over = 1;
    s->pc = 0;
}

void level_complete(struct game *g, const struct resources *r, struct frame_input *input,
                    struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.complete;
    switch (s->pc) {
    case BEFORE_TRANSITION_WIPE: goto resume_BEFORE_TRANSITION_WIPE;
    case 2: goto resume_2;
    case 3: goto resume_3;
    case 21: goto resume_21;
    case 22: goto resume_22;
    default: break;
    }

    if (g->level.done != 1)
        SEQ_DONE();
    out_draw(out, DRAW_XOR_SPRITE, 0x48, 0xB8, SPRITE_STATUS, STATUS_TROPHY);
    restore_level_map(g);
    SEQ_WAIT(BEFORE_TRANSITION_WIPE);

    /* the between-levels corridor */
    blank_view(out);
    out_draw(out, DRAW_TILE, 0, 4, 2, 0);
    for (int x = 0; x < 20; x++) {
        out_draw(out, DRAW_TILE, x, 3, 5, 0);
        out_draw(out, DRAW_TILE, x, 5, 5, 0);
    }
    out_draw(out, DRAW_TEXT_XOR, -1, 0, 0, 0);
    out_draw(out, DRAW_TEXT_CURSOR, 6, 7, -1, 0);
    int msg = -1;                       /* uninitialised in the original; levels 0..9 set it */
    int digit = 0;
    if (g->level.index < 8) {
        msg = TEXT_GOOD_WORK;
        digit = 9 - g->level.index;
    }
    if (g->level.index == 8)
        msg = TEXT_LAST_LEVEL;
    if (g->level.index == LAST_LEVEL)
        msg = TEXT_FINISHED;
    if (g->level.in_warp_zone == 0 && msg >= 0)
        out_draw(out, DRAW_PRINT_STRING, msg, digit, 0, 0);
    out_draw(out, DRAW_TEXT_XOR, 0, 0, 0, 0);

    /* Dave walks right across the corridor, 2 px per 3 retraces */
    g->dave.x = CORRIDOR_START_X;
    g->dave.y = 0x50;
    dave_set_pose(g, POSE_WALK_RIGHT, g->dave.anim_frame, out);
    out_draw(out, DRAW_DAVE, g->dave.x, g->dave.y, 0, 0);
    out_interface_sound(out, 10);
    for (g->dave.x = CORRIDOR_START_X; g->dave.x < CORRIDOR_END_X; g->dave.x += 2) {
        for (s->i = 0; s->i < 3; s->i++) { SEQ_WAIT(2); }
        out_draw(out, DRAW_ERASE_DAVE, 0, 0, 0, 0);
        if (g->dave.x % 3 == 2) {
            g->dave.anim_frame++;
            if (g->dave.anim_frame > 3)
                g->dave.anim_frame = 0;
        }
        dave_set_pose(g, POSE_WALK_RIGHT, g->dave.anim_frame, out);
        out_draw(out, DRAW_DAVE, g->dave.x, g->dave.y, 0, 0);
        if (g->dave.x % 5 == 4)
            out_interface_sound(out, 4);
    }
    out_sound(out, SOUND_STOP);

    g->level.index++;
    draw_level_number(g, out);
    if (g->level.in_warp_zone == 1) {     /* a warp zone resumes at the level it was entered from */
        g->level.in_warp_zone = 0;
        g->level.index = g->level.warp_return;
    }
    if (g->level.index < LEVEL_COUNT) {
        draw_level_number(g, out);
        load_level(g, r, out);
        SEQ_WAIT(3);
        out_level_view(out, g);
        draw_actors(g, out);
        SEQ_CALL(21, wait_for_input(g, input, out));
    } else {
        SEQ_CALL(22, ending(g, input, out));
    }
    s->pc = 0;
}
