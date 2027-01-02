/*
 * What one game step produces besides the new state (state-model.md D1):
 * the ordered list of draw commands and the sound requests, exactly in the
 * order the original issued the corresponding calls. The game layer never
 * draws or plays anything itself; port/present applies draw commands to its
 * persistent logical framebuffer, and the sound scheduler consumes requests.
 *
 * Commands are LOGICAL: sprites are named by (set, index) into the original
 * per-mode sprite tables, not by a mode-specific id (D3); the presentation
 * layer resolves them for the selected video mode. Each op documents the
 * original routine it mirrors and the meaning of its arguments.
 */
#ifndef DAVE_OUTPUT_H
#define DAVE_OUTPUT_H

#include <stdint.h>
#include <definitive/sound_origin.h>
#include "state.h"

enum draw_op {
    DRAW_TILE = 1,        /* DrawTile(view_col, row, tile): a = view column, b = row, c = tile id */
    DRAW_XOR_SPRITE = 2,  /* xor_sprite(x, y, sprite) (DAVE.C -> DrawXor{CGA,EGA,VGA}): XOR-blit,
                             so the same command both draws and erases. a = x, b = y (view
                             pixels), c = sprite set (enum sprite_set), d = index in the set */
    /* Further ops are added with the subsystem that first needs them; each
     * must name its original routine (C function or asm proc) and arguments. */

    /* --- world (N3): collisions, items, levels, warps, attract mode --- */
    DRAW_PIC = 20,        /* draw_tile(x, y, tile) -> DrawPic*: a = x px, b = y px,
                             c = enum pic_table, d = index (digits, title animation) */
    DRAW_ERASE_DAVE = 22, /* erase_dave(): restore the background saved under Dave */
    DRAW_DAVE = 23,       /* draw_dave(): a = x, b = y; save-under, then Dave's current sprite
                             (the last DRAW_SET_DAVE_SPRITE) */
    DRAW_SET_DAVE_SPRITE = 24, /* g_dave_sprite/g_dave_mask assignment (presentation, D3):
                             a = sprite set of the image (mask = set a + 1), b = frame;
                             a = -1: the front-facing pose g_spr_dave_front/g_mask_dave_front;
                             a = -2 / -3: g_spr_jump_left / g_spr_jump_right (+ their masks).
                             Emitted together with game.dave.pose by dave_set_pose (player.c) */
    DRAW_LEVEL_VIEW = 25, /* DrawLevelView(): a = level index, b = scroll column (diagnostic);
                             c indexes frame_output.views, the 20x10 tiles at the call. Later calls in the
                             same step can edit the live map (e.g. pick_up_items). */
    DRAW_VIEW_BORDERS = 26, /* DrawViewBorders() */
    DRAW_SET_VIDEO_MODE = 27, /* set_video_mode(g_video_mode) (+ CacheEGATiles in EGA):
                             clears the screen */
    DRAW_TEXT_CURSOR = 28,/* g_text_x = a, g_text_y = b, g_text_left = c; -1 = unchanged */
    DRAW_TEXT_XOR = 29,   /* XorMask = a (0 or -1) */
    DRAW_PRINT_STRING = 30, /* print_string(text): a = enum text_id, b = parameter
                             (TEXT_GOOD_WORK: the digit of "N more to go") */
    DRAW_CENTERED_WINDOW = 31, /* draw_centered_window(w, h): a = w, b = h */
    DRAW_TEXT_WINDOW = 32, /* draw_text_window(x1,y1,x2,y2): a,b,c,d */
    DRAW_CHAR = 34,       /* DrawChar(x,y,ch): a,b,c; -1 coordinates = current cursor */
    DRAW_MASKED_SPRITE = 35, /* draw_masked_sprite(x,y,set,frame); mask = set + 1 */
    DRAW_KEY_NAME = 40, /* print_key_name(a): original scan-code name */
    DRAW_CLEAR_TEXT_WINDOW = 39, /* clear_text_window() */
    DRAW_HISCORE_ROW = 33,/* show_high_scores' row a: c indexes frame_output.score_rows,
                             the DSCORES.DAV record at the call; print stored digits in file order */
};

/* Picture tables addressed by DRAW_PIC (c). */
enum pic_table {
    PIC_DIGIT = 0,        /* g_tile_digit0[mode] + index */
    PIC_CONFIG = 2,       /* control panel DrawPic icons */
    PIC_TITLE_ANIM = 1,   /* g_title_anim_tiles[mode * 4 + index] */
};

/* Texts printed by DRAW_PRINT_STRING (DAVE.C string pool, in order of use). */
enum text_id {
    TEXT_GOOD_WORK = 1,   /* "good work! only N more to go!" (b = N) */
    TEXT_LAST_LEVEL,      /* "  this is the last level!!!" */
    TEXT_FINISHED,        /* " yes! you finished the game!" */
    TEXT_CONGRATS_1,      /* the ending's 10 strings, "         congratulations!..." */
    TEXT_CONGRATS_2, TEXT_CONGRATS_3, TEXT_CONGRATS_4, TEXT_CONGRATS_5,
    TEXT_CONGRATS_6, TEXT_CONGRATS_7, TEXT_CONGRATS_8, TEXT_CONGRATS_9,
    TEXT_CONGRATS_10,     /* "           press space" */
    TEXT_TITLE_BY,        /* "     BY JOHN ROMERO\n\r" */
    TEXT_TITLE_COPYRIGHT, /* " (C) 1990 SOFTDISK, INC.\n\r" */
    TEXT_TITLE_HELP,      /* "PRESS THE F1 KEY FOR HELP" */
    TEXT_HIGH_SCORES,     /* "High Scores\r\n\nScore  Name  Level\r\n-----  ----  -----\r\n" */
    TEXT_ROW_BREAK,
    TEXT_HIGH_SCORE_PROMPT, TEXT_GAME_OVER, TEXT_RESTART, TEXT_QUIT, TEXT_PAUSE,
    TEXT_HELP_0,
    TEXT_HELP_1,
    TEXT_HELP_2,
    TEXT_HELP_3,
    TEXT_HELP_4,
    TEXT_HELP_5,
    TEXT_HELP_6,
    TEXT_HELP_7,
    TEXT_HELP_8,
    TEXT_HELP_9,
    TEXT_HELP_10,
    TEXT_HELP_11,
    TEXT_HELP_12,
    TEXT_HELP_13,
    TEXT_HELP_14,
    TEXT_HELP_15,
    TEXT_HELP_16,
    TEXT_HELP_17,
    TEXT_HELP_18,
    TEXT_HELP_19,
    TEXT_HELP_20,
    TEXT_HELP_21,
    TEXT_HELP_22,
    TEXT_HELP_23,
    TEXT_HELP_24,
    TEXT_HELP_25,
    TEXT_HELP_26,
    TEXT_HELP_27,
    TEXT_HELP_28,
    TEXT_HELP_29,
    TEXT_HELP_30,
    TEXT_HELP_31,
    TEXT_HELP_32,
    TEXT_HELP_33,
    TEXT_HELP_34,
    TEXT_HELP_35,
    TEXT_HELP_36,
    TEXT_HELP_37,
    TEXT_HELP_38,
    TEXT_HELP_39,
    TEXT_HELP_40,
    TEXT_HELP_41,
    TEXT_KEYBOARD_0,
    TEXT_KEYBOARD_1,
    TEXT_KEYBOARD_2,
    TEXT_KEYBOARD_3,
    TEXT_KEYBOARD_4,
    TEXT_KEYBOARD_5,
    TEXT_KEYBOARD_6,
    TEXT_KEYBOARD_7,
    TEXT_KEYBOARD_8,
    TEXT_KEYBOARD_9,
    TEXT_KEYBOARD_10,
    TEXT_KEYBOARD_11,
    TEXT_KEYBOARD_12,
    TEXT_KEYBOARD_13,
    TEXT_KEYBOARD_14,
    TEXT_KEYBOARD_15,
    TEXT_PANEL_0,
    TEXT_PANEL_1,
    TEXT_PANEL_2,
    TEXT_PANEL_3,
    TEXT_PANEL_4,
    TEXT_PANEL_5,
    TEXT_PANEL_6,
    TEXT_MOUSE_0,
    TEXT_MOUSE_1,
    TEXT_MOUSE_2,
    TEXT_MOUSE_3,
    TEXT_MOUSE_4,
    TEXT_JOYSTICK_0,
    TEXT_JOYSTICK_1,
    TEXT_JOYSTICK_2,
    TEXT_JOYSTICK_3,
    TEXT_JOYSTICK_4,
    TEXT_JOYSTICK_5,
    TEXT_JOYSTICK_6,
    TEXT_JOYSTICK_7,

       /* "\n\n\r" */
};

const char *game_text(int text_id); /* immutable source string for DRAW_PRINT_STRING */

/* Sound control requests (out_sound with a negative code), in call order
 * among the PlaySound(n >= 0) requests. */
enum sound_control {
    SOUND_STOP = -1,      /* StopSound() */
    SOUND_PAUSE = -2,     /* PauseSound() */
    SOUND_RESUME = -3,    /* ResumeSound() */
    SOUND_WAIT = -4,      /* WaitSound(): run one sound-driver tick immediately, then wait
                             until SoundPtr is empty; sound_busy supplies completion */
};

/* Logical sprite names for DRAW_XOR_SPRITE (D3): (set, index) resolved per
 * video mode by the presentation layer.
 *   0..12           = row of g_sprite_sets[13][3][4]; index = frame 0..3,
 *                     id = g_sprite_sets[set][mode][index]
 *   SPRITE_SHOT_B0/1 = g_spr_shot_b0[mode] / g_spr_shot_b1[mode]; index 0
 *   SPRITE_MONSTER  = the monster sprites move_monsters computes; index =
 *                     (level - 2) * 4 + frame, id = base[mode] + step[mode] *
 *                     index with base {0x7D, 0xC5, 0x59}, step {2, 4, 1}
 *                     (CGA, EGA, VGA) */
enum sprite_set {
    SPRITE_EXPLOSION = 0,     /* g_sprite_sets[0]: explosion actors */
    SPRITE_SHOT_RIGHT = 1,    /* g_sprite_sets[1]: kind-0 (monster) shot, dir != 0 */
    SPRITE_SHOT_LEFT = 2,     /* g_sprite_sets[2]: kind-0 (monster) shot, dir 0 */
    SPRITE_SHOT_B0 = 13,      /* g_spr_shot_b0: kind-1 (Dave's) shot, dir 0 */
    SPRITE_SHOT_B1 = 14,      /* g_spr_shot_b1: kind-1 (Dave's) shot, dir != 0 */
    SPRITE_MONSTER = 15,      /* per-level monster frames (move_monsters, redraw_screen, load_level) */
    /* world (N3): status bar and warp tube */
    SPRITE_STATUS = 16,       /* g_status_tiles[mode * g_status_row_len + index]: 0 jetpack,
                                 1 gun, 2..4 labels, 5 trophy ("go thru the door"), 6 life */
    SPRITE_WARP_LEFT = 17,    /* g_spr_warp_left[mode] (index 0) */
    SPRITE_WARP_RIGHT = 18,   /* g_spr_warp_right[mode] */
    SPRITE_METER_LABEL = 19,  /* g_spr_meter_label[mode]: jetpack fuel meter frame */
    SPRITE_METER_BAR = 20,    /* g_spr_meter_bar[mode]: one fuel unit */
};

struct draw_cmd {
    uint8_t op;           /* enum draw_op */
    int16_t a, b, c, d;
};

#define OUTPUT_MAX_DRAWS 4096
#define OUTPUT_MAX_SOUNDS 64
/* Per-retrace payload budgets: scroll/respawn/transition views are separated
 * by waits; allow a resumed view plus attract/menu redraws in the same batch.
 * Two complete score tables cover a menu redraw and lifecycle entry. Unlike
 * the draw array, these pools are not intended to retain synchronous calls
 * spanning many retraces. Consume/reset each retrace batch before resuming. */
#define OUTPUT_MAX_VIEWS 4
#define OUTPUT_MAX_SCORE_ROWS (2 * SCORE_ENTRIES)

struct frame_output {
    uint16_t retraces;    /* vertical retraces the original waited for during this
                             call (WaitVBL count); explicit so the per-retrace
                             restructuring (state-model.md D2) stays mechanical */
    uint16_t idle_retraces; /* elapsed frames in BIOS/sound waits; not WaitVBL calls */
    uint8_t key_taken, keyboard_flush, player_input_read, reset_mouse;
    uint8_t quit_requested, scores_dirty, settings_changed;
    uint16_t tick_heads;  /* completed pipeline passes in this step */
    uint16_t n_draws;
    uint16_t n_sounds;
    uint16_t n_views, n_score_rows;
    struct draw_cmd draws[OUTPUT_MAX_DRAWS];
    int16_t sounds[OUTPUT_MAX_SOUNDS];    /* PlaySound(n) requests, in order */
    /* Owned snapshots; slot indices remain valid when frame_output is copied. */
    int8_t views[OUTPUT_MAX_VIEWS][LEVEL_ROWS][VIEW_COLUMNS];
    struct score_record score_rows[OUTPUT_MAX_SCORE_ROWS];
    /* Detect slot reuse even when two passes complete between retraces. */
    uint8_t spawned_shots, spawned_explosions;
    uint8_t visual_mode;
    DefSoundOrigin sources[OUTPUT_MAX_SOUNDS];
};

static inline void out_reset_draws(struct frame_output *o)
{
    o->n_draws = o->n_views = o->n_score_rows = 0;
}

static inline void out_draw(struct frame_output *o, uint8_t op, int a, int b, int c, int d)
{
    if (o && o->n_draws < OUTPUT_MAX_DRAWS) {
        struct draw_cmd *cmd = &o->draws[o->n_draws++];
        cmd->op = op;
        cmd->a = (int16_t)a; cmd->b = (int16_t)b; cmd->c = (int16_t)c; cmd->d = (int16_t)d;
    }
}

static inline void out_sound_at(struct frame_output *o, int n, DefSoundOrigin origin)
{
    if (o && o->n_sounds < OUTPUT_MAX_SOUNDS) {
        o->sources[o->n_sounds] = origin;
        o->sounds[o->n_sounds++] = (int16_t)n;
    }
}

static inline void out_sound(struct frame_output *o, int n)
{
    out_sound_at(o, n, def_sound_origin(DEF_SOUND_UNKNOWN));
}

static inline void out_interface_sound(struct frame_output *o, int n)
{
    out_sound_at(o, n, def_sound_origin(DEF_SOUND_INTERFACE));
}

enum { DAVE_VISUAL_SLOT = 1, MONSTER_VISUAL_SLOT = 2, TILE_VISUAL_SLOT = 100 };

static inline uint64_t dave_actor_key(unsigned mode, unsigned id)
{
    return (UINT64_C(1) << 61) | (mode << 8) | id;
}

static inline DefSoundOrigin dave_origin(const struct game *g, unsigned slot, uint64_t definition, int x, int y)
{
    return def_sound_object(slot, g->level_instance, g->level_instance, definition, x, y);
}

static inline void out_level_view(struct frame_output *o, const struct game *g)
{
    /* Level -1 is drawn from the word in front of the original's table of
     * record offsets: level 8 from row 2, column 89. */
    const int map = (g->level.index >= 0 ? level_start(g) : LEVEL_RECORD_BYTES + 0x2421) + LEVEL_PATH_BYTES;
    if (o && o->n_draws < OUTPUT_MAX_DRAWS && o->n_views < OUTPUT_MAX_VIEWS) {
        unsigned slot = o->n_views++;
        out_draw(o, DRAW_LEVEL_VIEW, g->level.index, g->level.scroll_x, (int)slot, 0);
        if (g->level.scroll_x < 0 || g->level.scroll_x > LEVEL_COLS - VIEW_COLUMNS)
            return; /* presentation rejects the invalid scroll without reading a map */
        for (int row = 0; row < LEVEL_ROWS; row++)
            for (int col = 0; col < VIEW_COLUMNS; col++)
                o->views[slot][row][col] = g->levels[map + row * LEVEL_COLS + g->level.scroll_x + col];
    }
}

static inline void out_hiscore_row(struct frame_output *o, const struct game *g, int row)
{
    if (o && o->n_draws < OUTPUT_MAX_DRAWS && o->n_score_rows < OUTPUT_MAX_SCORE_ROWS) {
        unsigned slot = o->n_score_rows++;
        out_draw(o, DRAW_HISCORE_ROW, row, 0, (int)slot, 0);
        o->score_rows[slot] = g->score_file[row];
    }
}

#endif
