#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) {                                                                                       \
            fprintf(stderr, "steps: check failed at %s:%d: %s\n", __FILE__, __LINE__, #expr);              \
            exit(1);                                                                                         \
        }                                                                                                    \
    } while (0)

static struct resources resources;
static struct game game;
static struct settings settings;
static struct frame_input input;
static struct frame_output output;

static void reset_game(void) {
    memset(&resources, 0, sizeof resources);
    memset(&output, 0, sizeof output);
    memset(&input, 0, sizeof input);
    input.dir = DIR_NONE;
    settings_default(&settings);
    input.settings = &settings;
    game_init(&game, &resources, NULL, &output);
    game.mode = MODE_PLAY;
    game.dave.x = 0x80;
    game.dave.y = 0x90;
    game.dave.state = DAVE_ALIVE | DAVE_WALK;
    game.dave.move_throttle = 1;
}

static void step(void) {
    game_step(&game, &resources, &input, &output);
    CHECK(output.n_draws < OUTPUT_MAX_DRAWS);
    CHECK(output.n_sounds < OUTPUT_MAX_SOUNDS);
    CHECK(output.retraces + output.idle_retraces == 1 || game.seq.quit);
}

static int8_t *record(int level) {
    return game.levels + (level + 1) * LEVEL_RECORD_BYTES;
}

static int8_t *cell(int level, int row, int column) {
    return record(level) + LEVEL_PATH_BYTES + row * LEVEL_COLS + column;
}

static int find_draw_from(unsigned start, int op) {
    for (unsigned i = start; i < output.n_draws; ++i)
        if (output.draws[i].op == op)
            return (int)i;
    return -1;
}

static void test_normal_tick_order(void) {
    reset_game();
    input.dir = DIR_E;
    game.dave.y = 64;
    step();
    int pose = find_draw_from(0, DRAW_SET_DAVE_SPRITE);
    int dave = find_draw_from(0, DRAW_DAVE);
    CHECK(pose >= 0 && dave > pose);
    CHECK(game.seq.tick_heads == 0);
    step();
    CHECK(game.seq.tick_heads == 1);
}

static void test_ladder_input(void) {
    reset_game();
    input.dir = DIR_N;
    CHECK(!player_accepts_climb_input(&game, &resources));
    resources.climbable[7] = 1;
    *cell(0, 7, 8) = 7; /* ladder just above Dave */
    CHECK(player_accepts_climb_input(&game, &resources));
    step();
    CHECK(game.dave.state == (DAVE_ALIVE | DAVE_CLIMB));
    *cell(0, 7, 8) = 0;
    CHECK(player_accepts_climb_input(&game, &resources)); /* Up leaves the top */
    game.dave.state |= DAVE_FALL;
    CHECK(!player_accepts_climb_input(&game, &resources)); /* Falling wins */
    CHECK(player_move_interval(&game.dave) == 2); /* Climb bit still throttles it */
}

static void test_flat_tile_probes(void) {
    reset_game();
    resources.collision[3] = ATTR_SOLID;
    resources.collision[4] = ATTR_DEADLY;
    const uint16_t spilled_attr = 0x101;
    resources.collision[(uint8_t)-7] = spilled_attr;
    resources.climbable[(uint8_t)-7] = 1;

    *cell(0, 0, 0) = 3;
    CHECK(tile_attr_at_offset(&game, &resources, -15, 16, 0, 0) == ATTR_SOLID);
    *cell(0, 1, 0) = 4;
    CHECK(tile_attr_at_offset(&game, &resources, 1600, 16, 0, 0) == ATTR_DEADLY);
    record(0)[LEVEL_PATH_BYTES - 1] = -7;
    CHECK(tile_attr_at_offset(&game, &resources, -16, 16, 0, 0) == spilled_attr);

    /* Only shots look under the floor. Row 10 takes the word behind the row table. */
    game.dave.x = 0;
    game.dave.y = 176;
    *cell(0, 6, 40) = -7;
    CHECK(tile_attr_at_offset(&game, &resources, 0, 176, 0, 0) == spilled_attr);
    CHECK(tile_attr_at(&game, &resources, 0, 0) == ATTR_FREE);
    CHECK(!player_ladder_at(&game, &resources, 0, 0));
    CHECK(tile_attr_at_offset(&game, &resources, 0, 192, 0, 0) == ATTR_FREE);
}

static void test_pickups_beside_the_map(void) {
    enum { TROPHY = 10, DOOR = 2 };
    /* Left of the first row Dave finds the last byte of the monster path. */
    reset_game();
    int8_t *hidden = record(0) + LEVEL_PATH_BYTES - 1;
    *hidden = TROPHY;
    game.dave.x = -16;
    game.dave.y = 17;
    pick_up_items(&game, &output);
    CHECK(game.inv.got_trophy && game.score == 1000 && *hidden == 0);
    pick_up_items(&game, &output);
    CHECK(game.score == 1000);
    restore_level_map(&game);
    CHECK(*hidden == 0);

    /* Two rows under the hole in level 8 lies the next record. */
    reset_game();
    game.level.index = 7;
    game.level.scroll_x = 30;
    game.dave.x = 3 * 16;
    game.dave.y = 160;
    record(8)[9] = DOOR;
    pick_up_items(&game, &output);
    CHECK(!game.level.done);
    game.inv.got_trophy = 1;
    pick_up_items(&game, &output);
    CHECK(game.level.done);
}

static void test_foot_on_wall_and_fire(void) {
    reset_game();
    enum { WALL = 5, FIRE = 25 };
    resources.collision[WALL] = ATTR_SOLID;
    resources.collision[FIRE] = ATTR_DEADLY;
    *cell(0, 9, 8) = WALL;
    *cell(0, 9, 9) = FIRE;
    game.dave.x = 137;
    game.dave.y = 144;
    game.dave.state = DAVE_ALIVE | DAVE_FALL;
    for (int i = 0; i < 20; ++i)
        step();
    CHECK(game.dave.x == 137 && game.dave.y == 144 && game.dave.state == (DAVE_ALIVE | DAVE_FALL));
    input.dir = DIR_E;
    for (int i = 0; i < 20 && !(game.dave.state & DAVE_KILLED); ++i)
        step();
    CHECK(game.dave.state & DAVE_KILLED);
}

/* A view and a score row keep what was drawn. Later changes in the same step do not reach them. */
static void test_drawn_copies(void) {
    reset_game();
    output.n_draws = output.n_views = output.n_score_rows = 0;
    game.level.index = 3;
    game.level.scroll_x = 80;
    *cell(3, 6, 82) = 1;
    out_level_view(&output, &game);
    *cell(3, 6, 82) = 0;
    out_level_view(&output, &game);
    game.score_file[1].digits[2] = 7;
    out_hiscore_row(&output, &game, 1);
    game.score_file[1].digits[2] = 0;
    out_hiscore_row(&output, &game, 1);
    CHECK(output.n_draws == 4 && output.n_views == 2 && output.n_score_rows == 2);
    CHECK(output.draws[0].c == 0 && output.views[0][6][2] == 1);
    CHECK(output.draws[1].c == 1 && output.views[1][6][2] == 0);
    CHECK(output.draws[2].c == 0 && output.score_rows[0].digits[2] == 7);
    CHECK(output.draws[3].c == 1 && output.score_rows[1].digits[2] == 0);
}

static void test_warp_to_nowhere(void) {
    reset_game();
    game.level.index = 5;
    game.dave.x = 1;
    game.dave.y = 0;
    resources.level_rules[6].warp.target = -1;
    record(7)[LEVEL_PATH_BYTES + 289] = 33; /* level 8, row 2, column 89 */
    int shown = -1;
    for (int i = 0; i < 400 && !game.seq.wait_input.pc; ++i) {
        step();
        const int view = find_draw_from(0, DRAW_LEVEL_VIEW);
        if (view >= 0)
            shown = output.views[output.draws[view].c][0][0];
    }
    CHECK(shown == 33 && game.level.index == -1);
    input.dir = DIR_E;
    for (int i = 0; i < 30 && game.seq.wait_input.pc; ++i)
        step();
    CHECK(!(game.dave.state & DAVE_ALIVE));
    for (int i = 0; i < 65500; ++i)
        step();
    CHECK(game.lives == 3);
    for (int i = 0; i < 100; ++i)
        step();
    CHECK(game.lives == 2 && game.level.index == -1 && (game.dave.state & DAVE_ALIVE));
}

static void test_flight_checks_spilled_solid_bit(void) {
    reset_game();
    record(0)[LEVEL_PATH_BYTES - 1] = -7;
    resources.collision[(uint8_t)-7] = 0x101;
    game.dave.x = -31;
    game.dave.y = 16;
    game.dave.state = DAVE_ALIVE | DAVE_JETPACK;
    game.dave.anim_delay = 4;
    input.dir = DIR_N;
    step();
    CHECK(game.dave.y == 16);
}

static void test_score_checks_life_before_clamping(void) {
    reset_game();
    game.lives = 1;
    update_score(&game, 105000, &output);
    CHECK(game.score == 99999);
    CHECK(game.next_extra_life == 100000);
    CHECK(game.lives == 2);
    CHECK(output.n_sounds == 1 && output.sounds[0] == 12);
}

static void test_animation_capacity_and_reload(void) {
    reset_game();
    resources.tile_cycles[0] = (struct tile_cycle){7, 4};
    memset(cell(0, 0, 0), 7, LEVEL_ROWS * LEVEL_COLS);
    load_level(&game, &resources, &output);
    CHECK(game.anim.size == ANIM_MAX_TILES);
    CHECK(game.anim.tiles[0].row == 0 && game.anim.tiles[0].col == 0);
    CHECK(game.anim.tiles[ANIM_MAX_TILES - 1].row == (ANIM_MAX_TILES - 1) / LEVEL_COLS);
    CHECK(game.anim.tiles[ANIM_MAX_TILES - 1].col == (ANIM_MAX_TILES - 1) % LEVEL_COLS);
    CHECK(game.rng_seed == 0x0CDDE5D8u); /* 200 tile draws and four monster draws */

    memset(cell(0, 0, 0), 0, LEVEL_ROWS * LEVEL_COLS);
    load_level(&game, &resources, &output);
    CHECK(game.anim.size == 0);
    CHECK(game.rng_seed == 0x92EECFE0u); /* four monster draws from seed 100 */
    game.anim.tick_divider = 1;
    output.n_draws = 0;
    anim_step(&game.anim, 0, &output);
    CHECK(output.n_draws == 0);
}

static void test_demo_seed(void) {
    for (unsigned maximum = 0; maximum < 2; ++maximum) {
        reset_game();
        resources.demos[0] = 1;
        resources.demos[4] = 16;
        resources.demos[8] = 24; /* the next word after the sole valid offset */
        resources.demos[16] = 0;
        resources.demos[24] = 1;
        resources.demos[17] = resources.demos[25] = ' ';
        resources.demos[18] = resources.demos[26] = 8;
        game.mode = MODE_TITLE;
        input.dos_seconds = maximum ? 65536u + 7002u : 0u;
        for (unsigned i = 0; i < 1210 && game.mode == MODE_TITLE; ++i)
            step();
        CHECK(game.mode == MODE_DEMO && game.level.index == (int)maximum);
        CHECK(game.demo.idle_run == 8);
    }
}

/* A demo byte is signed. With the fire bit its jump bit neither presses nor releases the button. */
static void test_demo_buttons(void) {
    static const struct { uint8_t byte; int fire, jump; } cases[] = {
        {0x08, 0, 0}, {0x48, 0, 11}, {0x88, 11, 12}, {0xC8, 11, 12}};
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        reset_game();
        game.dave.state = 0;
        game.mode = MODE_DEMO;
        game.demo.pos = 10;
        resources.demos[10] = cases[i].byte;
        game.buttons.fire_repeat = game.buttons.jetpack_repeat = 12;
        player_process_input(&game, &resources, &input, &output);
        CHECK(game.buttons.fire_repeat == cases[i].fire && game.buttons.jetpack_repeat == cases[i].jump);
    }
}

static void test_pickup_as_the_demo_ends(void) {
    reset_game();
    game.mode = MODE_DEMO;
    game.demo.pos = 10;
    resources.demos[10] = '0';
    game.level.backup[8][8] = 47;
    step();
    step();
    CHECK(game.mode == MODE_SCORES && game.score == 100);
    CHECK(*cell(0, 8, 8) == 0 && game.level.backup[8][8] == 47);
    load_level(&game, &resources, &output);
    CHECK(game.level.backup[8][8] == 0);
}

static void test_actor_slot_limits(void) {
    /* The most explosions at once: Dave touches all four monsters in one tick.
     * Each pair wants two slots and the last ones find none. */
    reset_game();
    game.level.index = 2;
    resources.level_rules[3].monster_width = resources.level_rules[3].monster_height = 16;
    for (int i = 0; i < MONSTER_COUNT; ++i)
        game.monsters[i] = (struct monster){.active = 1, .x = game.dave.x, .y = game.dave.y};
    check_collisions(&game, &resources, &output);
    for (int i = 0; i < EXPLOSION_COUNT; ++i)
        CHECK(game.explosions[i].active);
    for (int i = 0; i < MONSTER_COUNT; ++i)
        CHECK(!game.monsters[i].active);
    CHECK(!(game.dave.state & DAVE_ALIVE) && game.dave.death_timer == 300);

    game.dave.death_timer = 0;
    game.explosions[0].life = 1;
    explosions_step(&game, &resources, &output);
    CHECK(!game.explosions[0].active);
    output.spawned_explosions = 0;
    spawn_dave_explosion(&game, &output);
    CHECK(output.spawned_explosions == 1 && game.dave.death_timer == 300);
    CHECK(game.explosions[0].life == EXPLOSION_LIFE);

    shot_spawn(&game, &resources, 320, 80, SHOT_RIGHT, SHOT_OWNER_DAVE, &output);
    shot_spawn(&game, &resources, 320, 80, SHOT_RIGHT, 1, &output);
    CHECK(shot_for_owner(&game, SHOT_OWNER_DAVE) == &game.shots[0]);
    game.shot_anim_count = 1;
    shots_step(&game, &resources, &output);
    CHECK(!shot_for_owner(&game, SHOT_OWNER_DAVE) && game.shots[0].frame == 1);
    CHECK(game.shots[1].active && game.shots[1].x == 322 && game.shots[1].frame == 0);
    CHECK(game.shot_anim_count == SHOT_ANIM_TICKS - 1);
}

static void test_long_scroll_script(void) {
    reset_game();
    game.dave.x = 0x11a;
    game.dave.y = 0x10;
    input.dir = DIR_E;
    game.monsters[0].x = 900;
    game.shots[0].x = 800;
    step();
    CHECK(game.level.scroll_x == 1 && find_draw_from(0, DRAW_LEVEL_VIEW) < 0);
    CHECK(output.n_sounds && output.sounds[output.n_sounds - 1] == SOUND_PAUSE);
    for (int i = 1; i <= 15; ++i) {
        CHECK(game.monsters[0].x == 900 - 16 * i);
        CHECK(game.shots[0].x == 800 - 16 * i);
        step();
        int view = find_draw_from(0, DRAW_LEVEL_VIEW);
        CHECK(view >= 0 && output.draws[view].b == i);
        CHECK(find_draw_from((unsigned)view + 1, DRAW_DAVE) >= 0);
        CHECK(game.seq.tick_heads == 0);
        if (i < 15)
            CHECK(!output.n_sounds);
    }
    CHECK(game.level.scroll_x == 15);
    CHECK(output.n_sounds == 2 && output.sounds[0] == SOUND_RESUME && output.sounds[1] == 4);
    step();
    CHECK(game.seq.tick_heads == 1);
}

static void test_scroll_limits(void) {
    for (int dir = -1; dir <= 1; dir += 2) {
        reset_game();
        int limit = dir < 0 ? 0 : 80;
        game.level.scroll_x = (int16_t)(limit - 2 * dir);
        game.dave.x = dir < 0 ? 32 : 280;
        game.dave.y = 64;
        input.dir = dir < 0 ? DIR_W : DIR_E;
        step();
        CHECK(game.level.scroll_x == limit - dir && game.seq.scroll.pc);
        step();
        CHECK(game.level.scroll_x == limit && game.seq.scroll.pc);
        step();
        int view = find_draw_from(0, DRAW_LEVEL_VIEW);
        CHECK(view >= 0 && output.draws[view].b == limit);
        CHECK(!game.seq.scroll.pc && game.level.scroll_x == limit);
        CHECK(output.n_sounds >= 1 && output.sounds[0] == SOUND_RESUME);
    }
}

static void test_zero_retrace_quit(void) {
    reset_game();
    game.seq.quit = 1;
    step();
    CHECK(output.quit_requested);
    CHECK(output.retraces == 0 && output.idle_retraces == 0);
    CHECK(output.n_draws == 0 && output.n_sounds == 0);
}

static void test_ending_light(void) {
    reset_game();
    game.level.index = LEVEL_COUNT - 1;
    game.level.done = 1;
    for (unsigned i = 0; i < 440 && !game.seq.ending.pc; ++i)
        step();
    CHECK(game.seq.ending.pc && game_playfield_phase(&game) == PLAYFIELD_HIDDEN);
    unsigned position = 0;
    for (unsigned i = 0; i < 14; ++i) {
        step();
        for (unsigned j = 0; j < output.n_draws; ++j) {
            const struct draw_cmd *draw = &output.draws[j];
            CHECK(draw->op == DRAW_TILE);
            CHECK(draw->a != 0 || draw->b != LEVEL_ROWS - 1);
            CHECK(draw->c == 10 + (int)((position + 1) % 4));
            if (position == 46) CHECK(draw->a == 1 && draw->b == 9);
            if (position == 47) CHECK(draw->a == 0 && draw->b == 8);
            if (position == 55) CHECK(draw->a == 0 && draw->b == 0);
            ++position;
        }
    }
    CHECK(position == 56);
}

static void test_death_wait_repeated_polls(void) {
    reset_game();
    game.dave.state = 0;
    game.dave.death_timer = 1;
    game.lives = 2;
    step();
    step();
    CHECK(game.seq.death.pc != 0);
    CHECK(game.lives == 1);
    CHECK(output.retraces == 1 && output.idle_retraces == 0);
    step();
    CHECK(game.seq.wait_input.pc);
    for (int poll = 1; poll <= 39; ++poll) {
        step();
        CHECK(game.seq.wait_input.pc && game.seq.death.pc && game.lives == 1);
        CHECK((find_draw_from(0, DRAW_DAVE) >= 0) == (poll % 20 == 10));
    }
    input.key = 0x3920;
    step();
    CHECK(!game.seq.wait_input.pc && !game.seq.death.pc);
    CHECK(game.dave.state & DAVE_ALIVE);
    CHECK(game.lives == 1);
}

static void test_sound_wait_repoll_and_resume(void) {
    reset_game();
    game.mode = MODE_SCORES;
    input.sound_busy = 1;
    step();
    CHECK(output.n_sounds == 1 && output.sounds[0] == SOUND_WAIT);
    CHECK(output.n_draws == 0);
    for (unsigned poll = 0; poll < 8; ++poll) {
        step();
        CHECK(output.n_draws == 0);
        CHECK(output.retraces + output.idle_retraces == 1);
    }
    input.sound_busy = 0;
    step();
    int row = find_draw_from(0, DRAW_HISCORE_ROW);
    CHECK(row >= 0 && output.draws[row].a == 0);
    CHECK(row + 1 == (int)output.n_draws && output.n_score_rows == 1);
}

int main(void) {
    test_normal_tick_order();
    test_ladder_input();
    test_flat_tile_probes();
    test_pickups_beside_the_map();
    test_foot_on_wall_and_fire();
    test_drawn_copies();
    test_warp_to_nowhere();
    test_flight_checks_spilled_solid_bit();
    test_score_checks_life_before_clamping();
    test_animation_capacity_and_reload();
    test_demo_seed();
    test_demo_buttons();
    test_pickup_as_the_demo_ends();
    test_actor_slot_limits();
    test_long_scroll_script();
    test_scroll_limits();
    test_zero_retrace_quit();
    test_ending_light();
    test_death_wait_repeated_polls();
    test_sound_wait_repoll_and_resume();
    puts("steps: normal order, long scroll, zero-retrace quit, death polling, sound gate passed");
    return 0;
}
