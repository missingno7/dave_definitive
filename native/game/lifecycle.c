/* Program lifecycle translated from DAVE.C and CONFIG.C. All blocking reads
 * are resumable; file persistence and hardware capabilities are caller inputs.
 * Erasing initials does not clear their stored bytes. */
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
    memcpy(set->keys, keys, sizeof keys);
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
    for (int i = 0; i < SCORE_ENTRIES; i++)
        memcpy(&g->score_file[i], image ? image + 9 * i : default_record, sizeof default_record);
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

/* The panel has a row each for the adapter, the sound and the control. This
 * PC has all three adapters, and a keyboard but no mouse and no joysticks. */
enum { ROW_VIDEO, ROW_SOUND, ROW_CONTROL, PANEL_ROWS };
static const int panel_cols[4] = {14,20,26,32}, panel_rows[PANEL_ROWS] = {4,9,14};
static const int panel_choices[PANEL_ROWS] = {3, 2, 1};

static void draw_panel(struct game *g, struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.panel;
    static const int8_t icons[PANEL_ROWS][4] = {{0, 1, 2, -1}, {5, 6, -1, -1}, {7, 12, 11, 11}};
    const int *cols = panel_cols, *rows = panel_rows;
    out_draw(out, DRAW_TEXT_CURSOR, 8, 2, 1, 0);
    out_draw(out, DRAW_TEXT_XOR, 0, 0, 0, 0);
    out_draw(out, DRAW_PRINT_STRING, TEXT_PANEL_0, 0, 0, 0);
    for (int row = 0; row < PANEL_ROWS; row++) {
        out_draw(out, DRAW_TEXT_CURSOR, 2, rows[row] + 2, -1, 0);
        out_draw(out, DRAW_PRINT_STRING, TEXT_PANEL_1 + row, 0, 0, 0);
        for (int col = 0; col < 4 && icons[row][col] >= 0; col++)
            out_draw(out, DRAW_PIC, cols[col] * 8, rows[row] * 8, PIC_CONFIG, icons[row][col]);
    }
    out_draw(out, DRAW_CHAR, cols[s->i - 1] + 1, rows[ROW_VIDEO] + 3, 15, 0);
    out_draw(out, DRAW_CHAR, cols[s->j] + 1, rows[ROW_SOUND] + 3, 15, 0);
    out_draw(out, DRAW_CHAR, cols[0] + 1, rows[ROW_CONTROL] + 3, 15, 0);
    out_draw(out, DRAW_TEXT_CURSOR, 1, 21, -1, 0);
    for (int text = TEXT_PANEL_4; text <= TEXT_PANEL_6; text++)
        out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
}

static void configure_keys(struct game *g, struct frame_input *input, struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.config;
    struct settings *set = input->settings;
    switch (s->pc) {
    case 1: goto resume_1;
    case BINDING_SCAN: goto resume_BINDING_SCAN;
    default: break;
    }
    out_draw(out, DRAW_CENTERED_WINDOW, 22, 14, 0, 0);
    for (int text = TEXT_KEYBOARD_0; text <= TEXT_KEYBOARD_12; text++)
        out_draw(out, DRAW_PRINT_STRING, text, 0, 0, 0);
    for (int i = 0; i < 10; i++) {
        out_draw(out, DRAW_TEXT_CURSOR, 22, i + 7, -1, 0);
        out_draw(out, DRAW_KEY_NAME, set->keys[i], 0, 0, 0);
    }
    for (;;) {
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
    }
    out_draw(out, DRAW_CLEAR_TEXT_WINDOW, 0, 0, 0, 0);
    s->pc = 0;
}

static void control_panel(struct game *g, struct frame_input *input, struct frame_output *out)
{
    struct sequence_frame *s = &g->seq.panel;
    struct settings *set = input->settings;
    const int *cols = panel_cols, *rows = panel_rows;
    switch (s->pc) {
    case 1: goto resume_1;
    case 2: goto resume_2;
    case PANEL_REDRAW: goto resume_PANEL_REDRAW;
    default: break;
    }
    flush_keys(input, out);
    out_sound(out, SOUND_PAUSE);
    s->i = set->video_mode;
    s->j = set->sound_enabled;
    out_draw(out, DRAW_SET_VIDEO_MODE, 0, 0, 0, 0);
    out_draw(out, DRAW_TEXT_WINDOW, 0, 0, 39, 24);
    draw_panel(g, out);
    s->pos = 0; s->frame = (int16_t)(s->i - 1);
    do {
        out_draw(out, DRAW_TEXT_CURSOR, cols[s->frame] + 2, rows[s->pos] + 3, -1, 0);
        SEQ_CALL(1, wait_key_cursor(g, input, out));
        s->key = g->seq.cursor.key;
        const int scan = (uint16_t)s->key >> 8;
        if (scan == 0x48) s->pos = (int16_t)((s->pos + PANEL_ROWS - 1) % PANEL_ROWS);
        if (scan == 0x50) s->pos = (int16_t)((s->pos + 1) % PANEL_ROWS);
        const int choices = panel_choices[s->pos];
        if (s->frame >= choices) s->frame = (int16_t)(choices - 1);
        if (scan == 0x4B) s->frame = (int16_t)((s->frame + choices - 1) % choices);
        if (scan == 0x4D) s->frame = (int16_t)((s->frame + 1) % choices);
        if ((s->key & 255) == 13) {
            const int old = s->pos == ROW_VIDEO ? s->i - 1 : s->pos == ROW_SOUND ? s->j : 0;
            if (s->pos != ROW_VIDEO || old != s->frame) {
                out_draw(out, DRAW_CHAR, cols[old] + 1, rows[s->pos] + 3, ' ', 0);
                if (s->pos == ROW_VIDEO) {
                    s->i = (int16_t)(s->frame + 1);
                    set->video_mode = s->i;
                    out_draw(out, DRAW_SET_VIDEO_MODE, s->i, 0, 0, 0);
                    out_draw(out, DRAW_TEXT_WINDOW, 0, 0, 39, 24);
                    draw_panel(g, out);
                } else if (s->pos == ROW_SOUND) {
                    s->j = s->frame;
                } else {
                    SEQ_CALL(2, configure_keys(g, input, out));
                    draw_panel(g, out);
                }
            }
            out_draw(out, DRAW_CHAR, cols[s->frame] + 1, rows[s->pos] + 3, 15, 0);
        }
    } while ((s->key & 255) != 27);
    set->sound_enabled = s->j;
    out->settings_changed = 1;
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

/* The original compares the full new score with 16 bits of an old one, so
 * 70000 points in the table give way to 4465 (U-M1 item 7). */
static uint16_t score_to_beat(const struct score_record *record)
{
    int score = 0;
    for (int i = 0; i < 5; i++)
        score = score * 10 + (int8_t)record->digits[i];
    return (uint16_t)score;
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
        struct score_record *record = &g->score_file[s->i];
        if (score_to_beat(record) >= g->score) continue;
        memmove(record + 1, record, (size_t)(SCORE_ENTRIES - 1 - s->i) * sizeof *record);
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
                g->score_file[s->i].initials[s->n++] = (char)s->key;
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
    return g->score_file[entry->i].initials;
}
