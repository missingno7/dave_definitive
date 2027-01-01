#include "level_probe.h"

int8_t level_record_byte(const struct game *g, const struct resources *r, int32_t offset)
{
    const int64_t flat = (int32_t)g->level.index * LEVEL_RECORD_BYTES + (int64_t)offset;
    if (flat < 0 || flat >= LEVEL_COUNT * LEVEL_RECORD_BYTES)
        return 0;
    const int level = (int)flat / LEVEL_RECORD_BYTES;
    const int at = (int)flat % LEVEL_RECORD_BYTES;
    if (at < LEVEL_PATH_BYTES)
        return r->levels[level].path[at];
    const int cell = at - LEVEL_PATH_BYTES;
    if (cell < LEVEL_ROWS * LEVEL_COLS)
        return g->level_maps[level][cell / LEVEL_COLS][cell % LEVEL_COLS];
    return r->levels[level].trailer[cell - LEVEL_ROWS * LEVEL_COLS];
}

int8_t map_byte(const struct game *g, const struct resources *r, int32_t offset)
{
    if (offset > INT32_MAX - LEVEL_PATH_BYTES)
        return 0;
    return level_record_byte(g, r, LEVEL_PATH_BYTES + offset);
}

static int signed_word(int value)
{
    const uint16_t bits = (uint16_t)value;
    return bits <= INT16_MAX ? bits : (int)bits - 65536;
}

enum { TILE_PIXELS = 16, MAP_TOP = TILE_PIXELS };

static int8_t probe(const struct game *g, const struct resources *r, int x, int y)
{
    const int column = signed_word(signed_word(x) / TILE_PIXELS + g->level.scroll_x);
    const int row = signed_word(y - MAP_TOP) / TILE_PIXELS;
    int start;
    if (row >= 0 && row < LEVEL_ROWS)
        start = row * LEVEL_COLS;
    /* Outside RowTimes100, the original reads LevelOfs before it and the
     * CGA/EGA and VGA drawing strides after it (tiles.asm). */
    else if (row >= LEVEL_ROWS && row < 2 * LEVEL_ROWS)
        start = (row - LEVEL_ROWS + 1) * 640;
    else if (row >= 2 * LEVEL_ROWS && row < 3 * LEVEL_ROWS)
        start = signed_word((row - 2 * LEVEL_ROWS + 1) * TILE_PIXELS * 320);
    else if (row >= -LEVEL_COUNT && row < 0)
        start = (row + LEVEL_COUNT) * LEVEL_RECORD_BYTES;
    else
        return 0;
    return map_byte(g, r, start + column);
}

int tile_attr_at_offset(const struct game *g, const struct resources *r,
                        int16_t x, int16_t y, int16_t dx, int16_t dy)
{
    return r->collision[(uint8_t)probe(g, r, x + dx, y + dy)];
}

int tile_attr_at(const struct game *g, const struct resources *r, int16_t dx, int16_t dy)
{
    const int y = signed_word(g->dave.y + dy);
    if (y < MAP_TOP || y >= MAP_TOP + LEVEL_ROWS * TILE_PIXELS)
        return ATTR_FREE;
    return r->collision[(uint8_t)probe(g, r, g->dave.x + dx, y)];
}

int player_ladder_at(const struct game *g, const struct resources *r, int16_t dx, int16_t dy)
{
    const int y = signed_word(g->dave.y + dy);
    /* The original tile-id probe also accepts rows 10 and 11. */
    if (y < MAP_TOP || y >= MAP_TOP + (LEVEL_ROWS + 2) * TILE_PIXELS)
        return 0;
    return r->climbable[(uint8_t)probe(g, r, g->dave.x + dx, y)];
}
