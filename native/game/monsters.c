#include "monsters.h"
#include "level_probe.h"
#include "shots.h"

#define MONSTER_ANIM_STEPS 2     /* the frame advances every 2nd step */
#define PATH_RESTART (-22)       /* 0xEA as a signed path byte */
#define FIRE_VIEW_RIGHT 0x154    /* a monster fires only while 0 <= x < 0x154 */

void monsters_step(struct game *g, const struct resources *r, struct frame_output *out)
{
    const int16_t level = g->level.index;
    const struct level_rules *rules = rules_for_level(r, level);
    for (int i = 0; i < MONSTER_COUNT; i++) {
        struct monster *m = &g->monsters[i];
        if (m->active == 0 || --m->move_count != 0)
            continue;
        m->move_count = MONSTER_MOVE_TICKS;
        out_draw(out, DRAW_XOR_SPRITE, m->x, m->y, SPRITE_MONSTER,
                 monster_sprite_index(level, m->shown_frame));          /* erase */

        uint16_t pos = m->path_pos;
        int8_t dx = level_record_byte(g, r, pos);
        if (dx == PATH_RESTART) {
            pos = 0;
            dx = level_record_byte(g, r, pos);
        }
        m->x = (int16_t)(m->x + dx);
        m->y = (int16_t)(m->y + level_record_byte(g, r, (int32_t)pos + 1));
        m->path_pos = (uint16_t)(pos + 2);

        m->shown_frame = m->anim_frame;
        out_draw(out, DRAW_XOR_SPRITE, m->x, m->y, SPRITE_MONSTER,
                 monster_sprite_index(level, m->shown_frame));          /* draw */
        if (--m->anim_count == 0) {
            m->anim_count = MONSTER_ANIM_STEPS;
            m->anim_frame = (int16_t)((m->anim_frame + 1) & 3);
        }

        if (m->x < FIRE_VIEW_RIGHT && m->x >= 0 && !shot_for_owner(g, (int16_t)(i + 1)) &&
            --m->fire_count < 1 && (g->dave.state & DAVE_ALIVE)) {
            m->fire_count = m->reload;
            int16_t y = (int16_t)(m->y + rules->monster_height / 2 - 2);
            if (m->x > g->dave.x)
                shot_spawn(g, r, (int16_t)(m->x - 16), y, SHOT_LEFT,
                           (int16_t)(i + 1), out);
            else
                shot_spawn(g, r, (int16_t)(m->x + rules->monster_width), y, SHOT_RIGHT,
                           (int16_t)(i + 1), out);
        }
    }
}
