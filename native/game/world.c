/*
 * check_collisions (DAVE.C cs 0x35ED, census F_37ED): Dave against monsters,
 * Dave's shot against monsters, monster shots against Dave.
 *
 * Quirks reproduced on purpose:
 *  - box tests use UNSIGNED 16-bit differences (state-model section 6):
 *    `d < w` covers 0 <= d < w and `-d < w` covers -w < d < 0; the monster
 *    size tables are int16 values compared as unsigned (`width > -a`);
 *  - pass 1 does not stop at the first hit: once Dave's state is masked to
 *    0xC0 the loop goes on, so two overlapping monsters both die and Dave
 *    gets two explosions (the second re-arms the death timer);
 *  - pass 3 re-reads the alive bit, so a monster touch in pass 1 prevents a
 *    shot hit in the same tick; passes 2 and 3 stop at the first hit;
 *  - a monster touch leaves Dave's state 0 (alive bit and movement cleared,
 *    0x40 kept if set), a monster shot sets exactly 0x40 (U-G1);
 *  - monsters at x >= 320 (off the right of the view) are never hit; there is
 *    no left-edge test.
 */
#include "monsters.h"
#include "world.h"

#define VIEW_WIDTH 0x140
#define DAVE_W 13            /* Dave's box: 0 <= dx < 13 / 16 tall */
#define DAVE_H 16
#define DAVE_SHOT_W 6
#define MONSTER_SHOT_W 16
#define SHOT_H 3
#define COLLISION_SOUND 8

static int overlaps_axis(int a, int b, uint16_t size_a, uint16_t size_b)
{
    const uint16_t delta = (uint16_t)(b - a);
    return delta < size_a || (uint16_t)-delta < size_b;
}

void check_collisions(struct game *g, const struct resources *r, struct frame_output *out)
{
    const struct level_rules *rules = rules_for_level(r, g->level.index);
    const uint16_t width = (uint16_t)rules->monster_width;
    const uint16_t height = (uint16_t)rules->monster_height;
    /* 1. Dave touches a monster: both die */
    if (g->level.index >= 2 && (g->dave.state & DAVE_ALIVE)) {
        for (int i = 0; i < MONSTER_COUNT; i++) {
            struct monster *m = &g->monsters[i];
            if (m->active == 0 || m->x >= VIEW_WIDTH)
                continue;
            if (overlaps_axis(g->dave.x, m->x, DAVE_W, width) &&
                overlaps_axis(g->dave.y, m->y, DAVE_H, height)) {
                g->dave.state &= 0xC0;
                out_draw(out, DRAW_XOR_SPRITE, m->x, m->y, SPRITE_MONSTER,
                         monster_sprite_index(g->level.index, m->shown_frame));
                m->active = 0;
                out_draw(out, DRAW_ERASE_DAVE, 0, 0, 0, 0);
                spawn_dave_explosion(g, out);
                spawn_explosion(g, m->x, m->y, out);
                out_sound_at(out, COLLISION_SOUND, dave_origin(g, MONSTER_VISUAL_SLOT + (unsigned)i,
                    dave_actor_key(out->visual_mode, 24 + g->level.index), m->x + width / 2, m->y));
            }
        }
    }
    /* 2. Dave's shot hits a monster: 100 points per level number */
    struct shot *dave_shot = shot_for_owner(g, SHOT_OWNER_DAVE);
    if (dave_shot) {
        for (int i = 0; i < MONSTER_COUNT; i++) {
            struct monster *m = &g->monsters[i];
            if (m->active != 1 || m->x >= VIEW_WIDTH)
                continue;
            if (overlaps_axis(m->x, dave_shot->x, width, DAVE_SHOT_W) &&
                overlaps_axis(m->y, dave_shot->y, height, SHOT_H)) {
                out_draw(out, DRAW_XOR_SPRITE, m->x, m->y, SPRITE_MONSTER,
                         monster_sprite_index(g->level.index, m->shown_frame));
                shot_draw(dave_shot, out);
                dave_shot->active = 0;
                m->active = 0;
                spawn_explosion(g, m->x, m->y, out);
                out_sound_at(out, COLLISION_SOUND, dave_origin(g, MONSTER_VISUAL_SLOT + (unsigned)i,
                    dave_actor_key(out->visual_mode, 24 + g->level.index), m->x + width / 2, m->y));
                g->score += (uint32_t)((g->level.index + 1) * 100);
                update_score(g, out);
                break;
            }
        }
    }
    /* 3. a monster's shot hits Dave */
    if (g->dave.state & DAVE_ALIVE) {
        for (int i = 0; i < MONSTER_COUNT; i++) {
            struct shot *s = shot_for_owner(g, (int16_t)(i + 1));
            if (!s)
                continue;
            if (overlaps_axis(g->dave.x, s->x, DAVE_W, MONSTER_SHOT_W) &&
                overlaps_axis(g->dave.y, s->y, DAVE_H, SHOT_H)) {
                shot_draw(s, out);
                s->active = 0;
                out_sound_at(out, COLLISION_SOUND, dave_origin(g, DAVE_VISUAL_SLOT,
                    dave_actor_key(out->visual_mode, 20), g->dave.x + DAVE_W / 2, g->dave.y));
                out_draw(out, DRAW_ERASE_DAVE, 0, 0, 0, 0);
                spawn_dave_explosion(g, out);
                g->dave.state = DAVE_KILLED;
                break;
            }
        }
    }
}
