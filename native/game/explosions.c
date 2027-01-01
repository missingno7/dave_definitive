#include "explosions.h"
#include "level_probe.h"

#define EXPLOSION_FALL_STEP 2      /* pixels sunk per frame change */
#define EXPLOSION_FLOOR_Y 0x98     /* no sinking from here down */
#define DEATH_TIMER_TICKS 300

static int start_explosion(struct game *g, int16_t x, int16_t y, struct frame_output *out)
{
    for (int i = 0; i < EXPLOSION_COUNT; ++i) {
        struct explosion *e = &g->explosions[i];
        if (e->active)
            continue;
        *e = (struct explosion){.active = 1, .x = x, .y = y, .life = EXPLOSION_LIFE,
                                 .anim = EXPLOSION_FRAME_TICKS};
        if (out) out->spawned_explosions |= (uint8_t)(1u << i);
        out_draw(out, DRAW_XOR_SPRITE, x, y, SPRITE_EXPLOSION, 0);
        return 1;
    }
    return 0;
}

void spawn_explosion(struct game *g, int16_t x, int16_t y, struct frame_output *out)
{
    start_explosion(g, x, y, out);
}

void spawn_dave_explosion(struct game *g, struct frame_output *out)
{
    /* A full pool also drops the death timer request. */
    if (start_explosion(g, g->dave.x, (int16_t)(g->dave.y + 3), out))
        g->dave.death_timer = DEATH_TIMER_TICKS;
}

void explosions_step(struct game *g, const struct resources *r, struct frame_output *out)
{
    for (int i = 0; i < EXPLOSION_COUNT; i++) {
        struct explosion *e = &g->explosions[i];
        if (e->active != 1)
            continue;
        if (--e->life <= 0) {
            e->active = 0;
            out_draw(out, DRAW_XOR_SPRITE, e->x, e->y, SPRITE_EXPLOSION, e->frame);   /* erase */
            continue;
        }
        out_draw(out, DRAW_XOR_SPRITE, e->x, e->y, SPRITE_EXPLOSION, e->frame);   /* erase */
        if (--e->anim == 0) {
            e->frame = (int16_t)((e->frame + 1) & (EXPLOSION_FRAMES - 1));
            e->anim = EXPLOSION_FRAME_TICKS;
        }
        if (e->anim == EXPLOSION_FRAME_TICKS && e->y < EXPLOSION_FLOOR_Y &&
            tile_attr_at_offset(g, r, e->x, e->y, 4, 14) != ATTR_SOLID &&
            tile_attr_at_offset(g, r, e->x, e->y, 14, 14) != ATTR_SOLID)
            e->y = (int16_t)(e->y + EXPLOSION_FALL_STEP);
        out_draw(out, DRAW_XOR_SPRITE, e->x, e->y, SPRITE_EXPLOSION, e->frame);
    }
}
