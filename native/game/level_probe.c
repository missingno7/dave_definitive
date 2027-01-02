#include "level_probe.h"

enum { TILE_PIXELS = 16, MAP_TOP = TILE_PIXELS };

int8_t level_byte(const struct game *g, int32_t offset)
{
    const int32_t at = level_start(g) + offset;
    return at >= 0 && at < LEVEL_BYTES ? g->levels[at] : 0;
}

/* The map is one run of cells. Beside it lies the end of the neighboring
 * row, and left of the first row the monster path. */
static int8_t tile_at(const struct game *g, int x, int y)
{
    const int column = x / TILE_PIXELS + g->level.scroll_x;
    const int row = (y - MAP_TOP) / TILE_PIXELS;
    if (row > LEVEL_ROWS)
        return 0;
    /* The original has a table for row * 100 that ends with the last row.
     * A shot fired while Dave drops through the floor takes the next word. */
    const int start = row < LEVEL_ROWS ? row * LEVEL_COLS : 640;
    return level_byte(g, LEVEL_PATH_BYTES + start + column);
}

static int8_t tile_at_dave(const struct game *g, int dx, int dy)
{
    const int y = g->dave.y + dy;
    return y >= MAP_TOP && y < MAP_TOP + LEVEL_ROWS * TILE_PIXELS ? tile_at(g, g->dave.x + dx, y) : 0;
}

int tile_attr_at(const struct game *g, const struct resources *r, int16_t dx, int16_t dy)
{
    return r->collision[(uint8_t)tile_at_dave(g, dx, dy)];
}

int tile_attr_at_offset(const struct game *g, const struct resources *r,
                        int16_t x, int16_t y, int16_t dx, int16_t dy)
{
    return r->collision[(uint8_t)tile_at(g, x + dx, y + dy)];
}

int player_ladder_at(const struct game *g, const struct resources *r, int16_t dx, int16_t dy)
{
    return r->climbable[(uint8_t)tile_at_dave(g, dx, dy)];
}
