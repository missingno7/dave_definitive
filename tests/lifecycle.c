/* Help, prompts, control panel, high scores and ending, one retrace at a time and without game data. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#undef assert
#define assert(expr) do { if (!(expr)) { fprintf(stderr, "check failed: %s at %d\n", #expr, __LINE__); exit(1); } } while (0)
#include <string.h>
#include "game.h"
#include "lifecycle.h"

static struct resources r;
static struct game g, other;
static struct frame_output out, out2;
static struct settings set;
static struct frame_input in;

static const uint8_t default_record[9] = {1,0,0,1,0,0,'J','O','N'};

static void reset(void)
{
    memset(&out, 0, sizeof out);
    memset(&in, 0, sizeof in);
    in.dir = DIR_NONE;
    in.dos_seconds = 662706000;
    settings_default(&set);
    in.settings = &set;
    game_init(&g, &r, NULL, &out);
    assert(out.scores_dirty);
    assert(memcmp(&g.score_file[0], default_record, sizeof default_record) == 0);
}
static void step(void)
{
    game_step(&g, &r, &in, &out);
    assert(g.seq.quit || out.retraces + out.idle_retraces == 1);
    assert(out.n_draws < OUTPUT_MAX_DRAWS && out.n_sounds < OUTPUT_MAX_SOUNDS);
    assert(out.n_views < OUTPUT_MAX_VIEWS && out.n_score_rows < OUTPUT_MAX_SCORE_ROWS);
    if (out.key_taken) in.key = 0;
    if (out.keyboard_flush) in.held_scan = 0;
}
static void frames(int n) { while (n--) step(); }
static void key(int word) { in.key = (int16_t)word; frames(8); }
static int has_draw(int op, int a)
{
    for (int i = 0; i < out.n_draws; i++)
        if (out.draws[i].op == op && out.draws[i].a == a) return 1;
    return 0;
}
static void test_help_pause_quit(void)
{
    reset();
    key(SCAN_F1 << 8);
    assert(g.seq.menu.pc && out.idle_retraces);
    key(0x3920); key(0x3920); key(0x3920);
    assert(g.seq.menu.pc == 0 && g.mode == MODE_TITLE);
    key(SCAN_F9 << 8);
    assert(g.seq.menu.pc);
    key(SCAN_F9 << 8);
    assert(g.seq.menu.pc == 0);
    key(SCAN_ESC << 8 | 27);
    assert(g.seq.menu.pc);
    key(0x1579); /* y */
    assert(g.seq.quit && out.quit_requested);
    step(); assert(out.quit_requested && out.retraces == 0 && out.n_draws == 0);
}
static void test_sound_wait(void)
{
    reset(); g.mode = MODE_SCORES; in.sound_busy = 1;
    step(); assert(out.n_sounds == 1 && out.sounds[0] == SOUND_WAIT && !out.n_draws);
    frames(10); assert(!out.n_draws && out.idle_retraces == 1);
    in.sound_busy = 0; step(); assert(has_draw(DRAW_HISCORE_ROW, 0));
    in.sound_busy = 1; frames(10); assert(!out.n_draws);
    in.sound_busy = 0; step(); assert(has_draw(DRAW_HISCORE_ROW, 1));
}
/* F3 and Y on the score screen restart nothing. The screen runs out, and the title counts on without its picture. */
static void test_restart_on_scores(void)
{
    reset(); g.mode = MODE_SCORES;
    int flames = 0, logo = 0, demo = 0;
    frames(30);
    assert(g.seq.attract.pc && g.mode == MODE_SCORES);
    key(SCAN_F3 << 8); key(0x1579);
    assert(!g.seq.menu.pc && g.mode == MODE_TITLE);
    for (int i = 0; i < 2400 && !demo; i++) {
        step();
        flames += has_draw(DRAW_PIC, 0x68);
        logo |= has_draw(DRAW_PRINT_STRING, TEXT_TITLE_BY);
        demo = g.mode == MODE_DEMO;
    }
    assert(flames == 200 && !logo && demo);
}
static void test_panel(void)
{
    reset();
    key(SCAN_F2 << 8); key(0x5000); key(0x4B00); key(0x1C0D); key(0x011B);
    assert(!set.sound_enabled && !g.seq.panel.pc);
    key(SCAN_F2 << 8); key(0x5000); key(0x5000); key(0x1C0D);
    assert(g.seq.config.pc);
    key(0x0332); /* choose action 2, east */
    in.held_scan = 0x1D; step(); /* raw modifier key is accepted */
    assert(set.keys[2] == 0x1D && out.settings_changed);
    key(0x011B); key(0x011B);
    assert(!g.seq.panel.pc);
    /* The control row has nothing but the keyboard to move to. */
    key(SCAN_F2 << 8); key(0x4B00); key(0x5000); key(0x5000); key(0x4D00); key(0x1C0D);
    assert(g.seq.config.pc);
    key(0x011B); key(0x011B);
    assert(!g.seq.panel.pc && set.video_mode == 3);
}
static void test_game_over_without_score(void)
{
    reset(); g.mode = MODE_PLAY; g.game_over = 1;
    g.dave.x = 32; g.dave.y = 144;
    g.dave.state = DAVE_ALIVE | DAVE_WALK; g.dave.move_throttle = 100;
    int prompt = 0;
    for (int i = 0; i < 8; i++) { step(); prompt |= has_draw(DRAW_PRINT_STRING, TEXT_GAME_OVER); }
    assert(prompt && g.seq.high_score.pc);
    in.key = 0x1E61; step();
    assert(!g.seq.high_score.pc && g.mode == MODE_TITLE && !g.game_over);
}
static void test_high_score(void)
{
    reset();
    g.mode = MODE_PLAY; g.game_over = 1; g.score = 70000;
    g.dave.x = 32; g.dave.y = 144;
    g.dave.state = DAVE_ALIVE | DAVE_WALK; g.dave.move_throttle = 100;
    frames(12);
    assert(g.seq.high_score.pc && memcmp(g.score_file[0].digits, (uint8_t[]){7,0,0,0,0}, 5) == 0);
    assert(memcmp(&g.score_file[1], default_record, sizeof default_record) == 0);
    key(0x1E61); key(0x3062); key(0x2E63); key(0x4B00); /* ABC, left */
    key(0x2064); /* replace C with D */
    in.key = 0x1C0D;
    int dirty = 0;
    for (int i = 0; i < 6; i++) { step(); dirty |= out.scores_dirty; }
    assert(dirty && g.mode == MODE_TITLE && !g.seq.high_score.pc);
    assert(memcmp(&g.score_file[0], (uint8_t[]){1,7,0,0,0,0,'A','B','D'}, 9) == 0);
    /* Reading the file image preserves full digits. */
    memset(&out2, 0xFF, sizeof out2);
    game_init(&other, &r, (const uint8_t *)g.score_file, &out2);
    assert(!out2.scores_dirty && out2.n_draws == 1);
    assert(memcmp(other.score_file, g.score_file, sizeof g.score_file) == 0);

    /* 70000 points count as 4464 when a later score is compared with them. */
    static const int scores[2] = {4464, 4465};
    for (int i = 0; i < 2; i++) {
        other.seq = (struct sequence){0};
        other.score = (uint32_t)scores[i];
        in.key = 0;
        game_check_high_score(&other, &r, &in, &out2);
        assert(other.seq.high_score.i == (i ? 0 : 1));
        assert(memcmp(other.score_file[1].digits, i ? (uint8_t[]){7,0,0,0,0} : (uint8_t[]){0,4,4,6,4}, 5) == 0);
    }
}
static void test_ending(void)
{
    reset(); g.mode = MODE_PLAY; g.level.index = 9; g.level.done = 1;
    g.dave.state = DAVE_ALIVE | DAVE_WALK; g.dave.move_throttle = 100;
    int text = 0;
    for (int i = 0; i < 440; i++) { step(); text |= has_draw(DRAW_PRINT_STRING, TEXT_CONGRATS_10); }
    assert(text && g.seq.ending.pc && g.level.index == 10);
    key(0x3920);
    assert(g.mode == MODE_TITLE && !g.seq.ending.pc && !g.game_over);
}
static void test_headless(void)
{
    reset();
    game_init(&other, &r, NULL, &out2);
    for (int i = 0; i < 10000; i++) {
        game_step(&g, &r, &in, &out);
        game_step(&other, &r, &in, &out2);
        assert(memcmp(&g, &other, sizeof g) == 0);
        assert(memcmp(&out, &out2, sizeof out) == 0);
        assert(out.retraces + out.idle_retraces == 1);
        assert(out.n_views < OUTPUT_MAX_VIEWS && out.n_score_rows < OUTPUT_MAX_SCORE_ROWS);
    }
    assert(g.seq.tick_heads > 0);
}
int main(void)
{
    /* Tiny valid demo bank: one stream, idle then end. Maps are empty test data. */
    r.demos[0] = 1; r.demos[4] = 8; r.demos[8] = 0;
    r.demos[9] = ' '; r.demos[10] = 127; r.demos[11] = '0';
    test_help_pause_quit(); test_sound_wait(); test_restart_on_scores(); test_panel();
    test_game_over_without_score(); test_high_score(); test_ending(); test_headless();
    puts("game_step: lifecycle, settings, WaitSound, persistence, ending, 10000 interleaved steps passed");
    return 0;
}
