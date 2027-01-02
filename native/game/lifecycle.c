/* Program lifecycle translated from DAVE.C and CONFIG.C. All blocking reads
 * are resumable; file persistence and hardware capabilities are caller inputs.
 * U-M1: the comparison table truncates scores to 16 bits; the file keeps all
 * five decimal digits. Erasing initials does not clear their stored bytes. */
#include <string.h>
#include "lifecycle.h"
#include "player.h"
#include "monsters.h"
#include "explosions.h"
#include "sequence.h"

enum {
    HELP_PAGE_KEY = 1,
    MENU_PANEL = 2,
    MENU_REPLY = 3,
    PANEL_REDRAW = 3,
    BINDING_SCAN = 2,
    SCORE_INITIALS = 2,
    GAME_OVER_KEY = 3
};

void settings_default(struct settings *set)
{
    static const uint8_t keys[10] = {0x48,0x49,0x4D,0x51,0x50,0x4F,0x4B,0x47,0x1D,0x38};
    memset(set, 0, sizeof *set);
    set->video_mode = 3;
    set->sound_enabled = 1;
    set->mouse_deadzone = 5;
    set->control[1] = 2;
    set->joy_xmin[0] = set->joy_ymin[0] = 20;
    set->joy_xmax[0] = 60; set->joy_ymax[0] = 50;
    memcpy(set->keys, keys, sizeof keys);
    set->available[0][0] = set->available[0][1] = set->available[0][2] = 1;
    set->available[1][0] = set->available[1][1] = set->available[2][0] = 1;
}

void game_init(struct game *g, const struct resources *r, const uint8_t *image,
               struct frame_output *out)
{
    static const uint8_t default_record[9] = {1,0,0,1,0,0,'J','O','N'};
    if (out) memset(out, 0, sizeof *out);
    memset(g, 0, sizeof *g);
    g->rng_seed = 1;                 /* Borland runtime's initial seed */
    g->buttons.fire_repeat = g->buttons.jetpack_repeat = 30;
    memcpy(g->levels, r->levels, sizeof g->levels);
    init_game_state(g, out);
    for (int i = 0; i < SCORE_ENTRIES; i++) {
        struct score_record *record = &g->score_file[i];
        memcpy(record, image ? image + 9 * i : default_record, sizeof *record);
        g->scores[i].level = (int8_t)record->level;
        uint16_t score = 0;
        for (int j = 0; j < 5; j++)
            score = (uint16_t)(score * 10u + (int8_t)record->digits[j]);
        g->scores[i].score16 = score;
        memcpy(g->scores[i].initials, record->initials, 3);
    }
    if (out && !image) out->scores_dirty = 1;
    g->mode = MODE_TITLE;           /* main's first outer-loop assignment */
}

static int upper_ascii(int key)
{
    int c = key & 255;
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

/* wait_key_cursor: five retraces for each of chars 9..12, then peek again.
 * The returned BIOS word is retained in seq.cursor.key for the caller. */
static void wait_key_cursor(struct game *g, struct frame_input *input, struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.cursor;
    switch (s->pc) {
    case 1: goto resume_1;
    default: break;
    }
    do {
        s->i = 9;
        while ((s->key = input->key) == 0 && s->i < 13) {
            out_draw(out, DRAW_CHAR, -1, -1, s->i++, 0);
            for (s->j = 0; s->j < 5; s->j++) { SEQ_WAIT(1); }
        }
    } while (s->key == 0);
    out_draw(out, DRAW_CHAR, -1, -1, ' ', 0);
    take_key(input, out);
    s->pc = 0;
}

static void prompt(struct frame_output *out, int width, int x, int text)
{
    for (int i = 2; i < width; i += 2)
        out_draw(out, DRAW_CENTERED_WINDOW, i, 2, 0, 0);
    out_draw(out, DRAW_TEXT_CURSOR, x, 12, -1, 0);
    out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
}

/* BIOS reads in show_help wait without WaitVBL. Keep them separate from the
 * blinking-cursor waits, so elapsed time never masquerades as WaitVBL calls. */
static void show_help_page(int page, struct frame_output *out)
{
    if (page == 1) {
        for (int i = 0; i < 29; i += 7)
            out_draw(out, DRAW_CENTERED_WINDOW, i, 20, 0, 0);
    } else {
        out_draw(out, DRAW_CENTERED_WINDOW, 28, 20, 0, 0);
    }
    int first = page == 1 ? TEXT_HELP_0 : page == 2 ? TEXT_HELP_13 : TEXT_HELP_28;
    int last = page == 1 ? TEXT_HELP_12 : page == 2 ? TEXT_HELP_27 : TEXT_HELP_41;
    int margin = page == 1 ? 8 : 7;
    out_draw(out, DRAW_TEXT_CURSOR, margin, 3, margin, 0);
    out_draw(out, DRAW_PRINT_STRING, first, 0, 0, 0);
    out_draw(out, DRAW_MASKED_SPRITE, 76, 16, page == 1 ? 11 : page == 2 ? 3 : 7, 0);
    out_draw(out, DRAW_MASKED_SPRITE, 240, 16, page == 1 ? 9 : page == 2 ? 5 : 7, page == 3 ? 2 : 0);
    if (page == 1)
        for (int i = 0; i < 13; i++) out_draw(out, DRAW_TILE, i + 4, 1, 3, 0);
    for (int text = first + 1; text <= last; text++)
        out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
}

static void draw_panel(struct game *g, const struct settings *set, struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.panel;
    static const int cols[4] = {14,20,26,32}, rows[3] = {4,9,14};
    out_draw(out, DRAW_TEXT_CURSOR, 8, 2, 1, 0);
    out_draw(out, DRAW_TEXT_XOR, 0, 0, 0, 0);
    out_draw(out, DRAW_PRINT_STRING, TEXT_PANEL_0, 0, 0, 0);
    for (int row = 0; row < 3; row++) {
        out_draw(out, DRAW_TEXT_CURSOR, 2, rows[row] + 2, -1, 0);
        out_draw(out, DRAW_PRINT_STRING, TEXT_PANEL_1 + row, 0, 0, 0);
        int count = row == 0 ? 3 : row == 1 ? 2 : 4;
        for (int col = 0; col < count; col++) {
            int available = set ? set->available[row][col] : col < (row == 0 ? 3 : row == 1 ? 2 : 1);
            int pic = row == 0 ? (available ? col : col + 2) : row == 1 ? col + 5 :
                      col == 0 ? 7 : col == 1 ? (available ? 10 : 12) : (available ? col + 6 : 11);
            out_draw(out, DRAW_PIC, cols[col] * 8, rows[row] * 8, PIC_CONFIG, pic);
        }
    }
    out_draw(out, DRAW_CHAR, cols[s->i - 1] + 1, rows[0] + 3, 15, 0);
    out_draw(out, DRAW_CHAR, cols[s->j] + 1, rows[1] + 3, 15, 0);
    out_draw(out, DRAW_CHAR, cols[s->k] + 1, rows[2] + 3, 15, 0);
    out_draw(out, DRAW_TEXT_CURSOR, 1, 21, -1, 0);
    for (int text = TEXT_PANEL_4; text <= TEXT_PANEL_6; text++)
        out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
}

static void calibrate_joystick(struct game *g, struct frame_input *input, struct frame_output *out)
{
    struct calibration_sequence *s = &g->seq.calibration;
    struct settings *set = input->settings;
    switch (s->pc) {
    case 1: goto resume_1; case 2: goto resume_2; case 3: goto resume_3;
    case 4: goto resume_4; case 5: goto resume_5; default: break;
    }
    s->stick = (int16_t)(g->seq.panel.k - 2);
    out_draw(out, DRAW_CENTERED_WINDOW, 24, 9, 0, 0);
    for (int text = TEXT_JOYSTICK_0; text <= TEXT_JOYSTICK_4; text++)
        out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
    s->color = 15;
    do {
        out_draw(out, DRAW_CHAR, -1, -1, s->color, 0);
        for (s->i = 0; s->i < 3; s->i++) { SEQ_WAIT(1); }
        if (++s->color == 23) s->color = 15;
        s->x1 = input->joystick[s->stick].x; s->y1 = input->joystick[s->stick].y;
        if (input->escape_down) goto done;
    } while (input->joystick[s->stick].fire != 1);
    out_draw(out, DRAW_CHAR, -1, -1, ' ', 0);
    while (input->joystick[s->stick].fire != 0) { SEQ_IDLE(2); }
    for (s->i = 0; s->i < 2; s->i++) { SEQ_WAIT(3); }
    for (int text = TEXT_JOYSTICK_5; text <= TEXT_JOYSTICK_7; text++)
        out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
    do {
        out_draw(out, DRAW_CHAR, -1, -1, s->color, 0);
        for (s->i = 0; s->i < 3; s->i++) { SEQ_WAIT(4); }
        if (++s->color == 23) s->color = 15;
        s->x2 = input->joystick[s->stick].x; s->y2 = input->joystick[s->stick].y;
        if (input->escape_down) goto done;
    } while (input->joystick[s->stick].fire != 1);
    out_draw(out, DRAW_CHAR, -1, -1, ' ', 0);
    while (input->joystick[s->stick].fire != 0) { SEQ_IDLE(5); }
    int dx = (int16_t)(s->x2 - s->x1) / 4, dy = (int16_t)(s->y2 - s->y1) / 4;
    set->joy_xmin[s->stick] = (int16_t)(s->x1 + dx);
    set->joy_xmax[s->stick] = (int16_t)(s->x2 - dx);
    set->joy_ymin[s->stick] = (int16_t)(s->y1 + dy);
    set->joy_ymax[s->stick] = (int16_t)(s->y2 - dy);
    out->settings_changed = 1;
done:
    flush_keys(input, out);
    out_draw(out, DRAW_CLEAR_TEXT_WINDOW, 0, 0, 0, 0);
    s->pc = 0;
}

static void configure_control(struct game *g, struct frame_input *input, struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.config;
    struct settings *set = input->settings;
    switch (s->pc) {
    case 1: goto resume_1;
    case BINDING_SCAN: goto resume_BINDING_SCAN;
    case 3: goto resume_3;
    case 4: goto resume_4;
    default: break;
    }
    if (!set) SEQ_DONE();
    if (g->seq.panel.k == 0) {
        out_draw(out, DRAW_CENTERED_WINDOW, 22, 14, 0, 0);
        for (int text = TEXT_KEYBOARD_0; text <= TEXT_KEYBOARD_12; text++)
            out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
        for (int i = 0; i < 10; i++) {
            out_draw(out, DRAW_TEXT_CURSOR, 22, i + 7, -1, 0);
            out_draw(out, DRAW_KEY_NAME, set->keys[i], 0, 0, 0);
        }
        do {
            out_draw(out, DRAW_TEXT_CURSOR, 29, 18, -1, 0); /* savex/savey after the prompt */
            SEQ_CALL(1, wait_key_cursor(g, input, out));
            s->key = g->seq.cursor.key & 255;
            if (s->key < '0' || s->key > '9') break;
            s->n = s->key - '0';
            out_draw(out, DRAW_CHAR, -1, -1, s->key, 0);
            out_draw(out, DRAW_PRINT_STRING, TEXT_KEYBOARD_13, 0, 0, 0);
            flush_keys(input, out);
            while ((s->key = input->held_scan) == 0) { SEQ_IDLE(BINDING_SCAN); }
            flush_keys(input, out);
            out_draw(out, DRAW_PRINT_STRING, TEXT_KEYBOARD_14, 0, 0, 0);
            set->keys[s->n] = (uint8_t)s->key;
            out->settings_changed = 1;
            out_draw(out, DRAW_TEXT_CURSOR, 22, s->n + 7, -1, 0);
            out_draw(out, DRAW_PRINT_STRING, TEXT_KEYBOARD_15, 0, 0, 0);
            out_draw(out, DRAW_TEXT_CURSOR, 22, -1, -1, 0);
            out_draw(out, DRAW_KEY_NAME, s->key, 0, 0, 0);
            s->key = '0';
        } while (s->key >= '0' && s->key <= '9');
    } else if (g->seq.panel.k == 1) {
        out_draw(out, DRAW_CENTERED_WINDOW, 24, 5, 0, 0);
        for (int text = TEXT_MOUSE_0; text <= TEXT_MOUSE_4; text++)
            out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
        do {
            SEQ_CALL(3, wait_key_cursor(g, input, out));
            s->key = g->seq.cursor.key & 255;
            if (s->key == 27) s->key = '5';
        } while (s->key < '1' || s->key > '9');
        set->mouse_deadzone = (int16_t)(15 - (s->key - '0'));
        out->settings_changed = out->reset_mouse = 1;
    } else {
        SEQ_CALL(4, calibrate_joystick(g, input, out));
        SEQ_DONE();
    }
    out_draw(out, DRAW_CLEAR_TEXT_WINDOW, 0, 0, 0, 0);
    s->pc = 0;
}

static void control_panel(struct game *g, struct frame_input *input, struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.panel;
    struct settings *set = input->settings;
    static const int cols[4] = {14,20,26,32}, rows[3] = {4,9,14};
    switch (s->pc) {
    case 1: goto resume_1;
    case 2: goto resume_2;
    case PANEL_REDRAW: goto resume_PANEL_REDRAW;
    default: break;
    }
    flush_keys(input, out);
    out_sound(out, SOUND_PAUSE);
    s->i = set ? set->video_mode : 3;
    s->j = set ? set->sound_enabled : 1;
    s->k = set ? set->control[0] : 0;
    out_draw(out, DRAW_SET_VIDEO_MODE, 0, 0, 0, 0);
    out_draw(out, DRAW_TEXT_WINDOW, 0, 0, 39, 24);
    draw_panel(g, set, out);
    s->pos = 0; s->frame = (int16_t)(s->i - 1);
    do {
        out_draw(out, DRAW_TEXT_CURSOR, cols[s->frame] + 2, rows[s->pos] + 3, -1, 0);
        SEQ_CALL(1, wait_key_cursor(g, input, out));
        s->key = g->seq.cursor.key;
        int scan = (uint16_t)s->key >> 8;
        if (scan == 0x48 && --s->pos < 0) s->pos = 2;
        if (scan == 0x50 && ++s->pos > 2) s->pos = 0;
        while (s->frame > 0 && set && !set->available[s->pos][s->frame]) s->frame--;
        if (scan == 0x4B || scan == 0x4D) {
            int delta = scan == 0x4B ? -1 : 1;
            do {
                s->frame = (int16_t)((s->frame + delta + 4) % 4);
            } while (set ? !set->available[s->pos][s->frame] : s->frame >= (s->pos == 0 ? 3 : s->pos == 1 ? 2 : 1));
        }
        if ((s->key & 255) == 13) {
            int old = s->pos == 0 ? s->i - 1 : s->pos == 1 ? s->j : s->k;
            if (s->pos != 0 || old != s->frame) {
                out_draw(out, DRAW_CHAR, cols[old] + 1, rows[s->pos] + 3, ' ', 0);
                if (s->pos == 0) {
                    s->i = (int16_t)(s->frame + 1);
                    if (set) set->video_mode = s->i;
                    out_draw(out, DRAW_SET_VIDEO_MODE, s->i, 0, 0, 0);
                    out_draw(out, DRAW_TEXT_WINDOW, 0, 0, 39, 24);
                    draw_panel(g, set, out);
                } else if (s->pos == 1) s->j = s->frame;
                else {
                    s->k = s->frame;
                    SEQ_CALL(2, configure_control(g, input, out));
                    draw_panel(g, set, out);
                }
            }
            out_draw(out, DRAW_CHAR, cols[s->frame] + 1, rows[s->pos] + 3, 15, 0);
        }
    } while ((s->key & 255) != 27);
    if (set) {
        set->video_mode = s->i; set->sound_enabled = s->j; set->control[0] = s->k;
        out->settings_changed = 1;
    }
    SEQ_CALL(PANEL_REDRAW, redraw_screen(g, input, out));
    out_sound(out, SOUND_RESUME);
    s->pc = 0;
}

void game_handle_menu(struct game *g, const struct resources *r, struct frame_input *input,
                      struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.menu;
    switch (s->pc) {
    case 51: goto resume_51; case 52: goto resume_52; case 53: goto resume_53;
    case HELP_PAGE_KEY: goto resume_HELP_PAGE_KEY;
    case MENU_PANEL: goto resume_MENU_PANEL;
    case MENU_REPLY: goto resume_MENU_REPLY;
    case 4: goto resume_4;
    default: break;
    }
    s->key = (int16_t)((uint16_t)input->key >> 8);
    switch (s->key) {
    case SCAN_F1:
        for (s->i = 1; s->i <= 3; s->i++) {
            show_help_page(s->i, out);
            do {
                while (!input->key) { SEQ_IDLE(HELP_PAGE_KEY); }
                s->key = (int16_t)(input->key & 255);
                take_key(input, out);
            } while (s->key != ' ' && s->key != 27);
            if (s->key == 27) break;
        }
        SEQ_CALL(51, redraw_screen(g, input, out));
        break;
    case SCAN_F2:
        SEQ_CALL(MENU_PANEL, control_panel(g, input, out));
        break;
    case SCAN_F3: case SCAN_ESC: case SCAN_F10: case SCAN_F9:
        s->n = s->key;
        out_sound(out, SOUND_PAUSE);
        prompt(out, s->n == SCAN_F3 ? 25 : s->n == SCAN_F9 ? 24 : 19,
               s->n == SCAN_F3 ? 8 : s->n == SCAN_F9 ? 9 : 12,
               s->n == SCAN_F3 ? TEXT_RESTART : s->n == SCAN_F9 ? TEXT_PAUSE : TEXT_QUIT);
        if (s->n == SCAN_F9) take_key(input, out);
        do {
            SEQ_CALL(MENU_REPLY, wait_key_cursor(g, input, out));
            s->key = (int16_t)upper_ascii(g->seq.cursor.key);
        } while (s->n == SCAN_F9 ? ((uint16_t)g->seq.cursor.key >> 8) != SCAN_F9 : s->key != 'Y' && s->key != 'N');
        if (s->n == SCAN_F3 && s->key == 'Y' && g->mode != MODE_TITLE) {
            restore_level_map(g); g->mode = MODE_TITLE; out_sound(out, SOUND_STOP);
        } else if (s->n != SCAN_F3 && s->n != SCAN_F9 && s->key == 'Y') {
            g->seq.quit = 1; out->quit_requested = 1;
        } else {
            if (s->n == SCAN_F9) out_draw(out, DRAW_SET_VIDEO_MODE, 0, 0, 0, 0);
            SEQ_CALL(52, redraw_screen(g, input, out)); out_sound(out, SOUND_RESUME);
        }
        break;
    default:
        if (g->mode == MODE_DEMO && s->key) {
            restore_level_map(g); g->mode = MODE_PLAY; out_sound(out, SOUND_STOP);
            init_game_state(g, out); load_level(g, r, out); SEQ_CALL(53, redraw_screen(g, input, out));
            SEQ_CALL(4, wait_for_input(g, input, out));
        }
    }
    s->pc = 0;
}

void game_check_high_score(struct game *g, const struct resources *r, struct frame_input *input,
                           struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.high_score;
    switch (s->pc) {
    case 1: goto resume_1;
    case SCORE_INITIALS: goto resume_SCORE_INITIALS;
    case GAME_OVER_KEY: goto resume_GAME_OVER_KEY;
    default: break;
    }
    for (s->i = 0; s->i < SCORE_ENTRIES; s->i++) {
        if (g->scores[s->i].score16 >= g->score) continue;
        for (int j = SCORE_ENTRIES - 1; j > s->i; j--) {
            g->scores[j] = g->scores[j - 1];
            g->score_file[j] = g->score_file[j - 1];
        }
        g->scores[s->i].score16 = (uint16_t)g->score;
        g->scores[s->i].level = (int16_t)(g->level.index + 1);
        memset(g->scores[s->i].initials, 0, 3);
        struct score_record *record = &g->score_file[s->i];
        memset(record->initials, 0, 3);
        record->level = (uint8_t)(g->level.index + 1);
        uint32_t score = g->score;
        for (int j = 4; j >= 0; j--) { record->digits[j] = (uint8_t)(score % 10); score /= 10; }
        SEQ_CALL(1, show_high_scores(g, input, 1, out));
        out_draw(out, DRAW_TEXT_WINDOW, 0, 22, 39, 24);
        out_draw(out, DRAW_TEXT_CURSOR, 10, 23, -1, 0);
        out_draw(out, DRAW_PRINT_STRING, TEXT_HIGH_SCORE_PROMPT, 0, 0, 0);
        out_draw(out, DRAW_TEXT_CURSOR, 19, s->i * 2 + 10, -1, 0);
        s->n = 0;
        if (input->key) take_key(input, out);
        do {
            SEQ_CALL(SCORE_INITIALS, wait_key_cursor(g, input, out));
            s->key = (int16_t)upper_ascii(g->seq.cursor.key);
            if (s->key >= ' ' && s->key <= 'Z' && s->n < 3) {
                g->scores[s->i].initials[s->n++] = (char)s->key;
                out_draw(out, DRAW_CHAR, 18 + s->n, s->i * 2 + 10, s->key, 0);
                out_draw(out, DRAW_TEXT_CURSOR, 19 + s->n, -1, -1, 0);
            }
            int scan = (uint16_t)g->seq.cursor.key >> 8;
            if ((scan == 0x4B || scan == 0x0E) && s->n > 0) {
                s->n--;
                out_draw(out, DRAW_CHAR, 19 + s->n, s->i * 2 + 10, ' ', 0);
                out_draw(out, DRAW_TEXT_CURSOR, 19 + s->n, -1, -1, 0);
            }
        } while (s->key != '\r');
        memcpy(g->score_file[s->i].initials, g->scores[s->i].initials, 3);
        out->scores_dirty = 1;
        SEQ_DONE();
    }
    if (g->level.index < 10) {
        out_draw(out, DRAW_TEXT_WINDOW, 0, 22, 39, 24);
        out_draw(out, DRAW_TEXT_CURSOR, 15, 23, -1, 0);
        out_draw(out, DRAW_PRINT_STRING, TEXT_GAME_OVER, 0, 0, 0);
        if (input->key) take_key(input, out);
        for (s->i = 0; s->i < 1000; s->i++) {
            SEQ_WAIT(GAME_OVER_KEY);
            out->player_input_read = 1;
            monsters_step(g, r, out); shots_step(g, r, out);
            anim_step(&g->anim, g->level.scroll_x, out); explosions_step(g, r, out);
            if (input->key || input->fire) break;
        }
    }
    s->pc = 0;
}

int game_panel_open(const struct game *g)
{
    return g->seq.panel.pc != 0;
}

int16_t game_back_key(const struct game *g)
{
    const struct sequence *seq = &g->seq;
    if (seq->menu.pc == HELP_PAGE_KEY)
        return 0x011b;
    if (seq->menu.pc == MENU_PANEL && seq->panel.pc != PANEL_REDRAW && seq->config.pc != BINDING_SCAN)
        return 0x011b;
    if (seq->menu.pc == MENU_REPLY)
        return seq->menu.n == SCAN_F9 ? 0x4300 : 0x316e;
    return 0;
}

int16_t game_picture_key(const struct game *g)
{
    const struct sequence *seq = &g->seq;
    if (seq->menu.pc == MENU_PANEL || seq->menu.pc == MENU_REPLY)
        return game_back_key(g);
    if (seq->menu.pc == HELP_PAGE_KEY || seq->wait_input.pc || seq->ending.pc ||
        seq->high_score.pc == GAME_OVER_KEY || g->mode != MODE_PLAY)
        return 0x3920;
    return 0;
}

int16_t game_ending_fire_key(const struct game *g)
{
    return g->seq.ending.pc ? 0x3920 : 0;
}

const char *game_initials(const struct game *g, int *row, int *length)
{
    const struct sequence_frame *entry = &g->seq.high_score;
    if (entry->pc != SCORE_INITIALS)
        return NULL;
    if (row) *row = entry->i;
    if (length) *length = entry->n;
    return g->scores[entry->i].initials;
}
