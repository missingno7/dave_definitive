#include "internal.h"

#include <string.h>

static void load_words(const uint8_t *from, int16_t *words, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        words[i] = data_i16(from + 2 * i);
}

void data_load_constants(const uint8_t *image, struct data_constants *c)
{
    const uint8_t *data = image + IMAGE_DATA;
#define WORDS(field, place) load_words(data + (place), (int16_t *)&c->field, sizeof c->field / sizeof(int16_t))
    WORDS(g_spr_warp_left, 0x01BA);
    WORDS(g_spr_warp_right, 0x01C0);
    WORDS(g_spr_shot_b1, 0x01C6);
    WORDS(g_spr_shot_b0, 0x01CC);
    WORDS(g_spr_jump_left, 0x01D2);
    WORDS(g_spr_jump_right, 0x01D8);
    WORDS(g_mask_jump_left, 0x01DE);
    WORDS(g_mask_jump_right, 0x01E4);
    WORDS(g_tile_digit0, 0x01EA);
    WORDS(g_title_anim_tiles, 0x01F0);
    WORDS(g_status_row_len, 0x0208);
    WORDS(g_status_tiles, 0x020A);
    WORDS(g_spr_dave_front, 0x0336);
    WORDS(g_mask_dave_front, 0x033C);
    WORDS(g_spr_meter_label, 0x0342);
    WORDS(g_spr_meter_bar, 0x0348);
    WORDS(g_sprite_sets, 0x035E);
#undef WORDS
    memcpy(c->g_scan_ascii, data + 0x0F12, sizeof c->g_scan_ascii);
    memcpy(c->BarPattern, data + 0x1419, sizeof c->BarPattern);
    memcpy(c->g_vga_palette, data + 0x143A, sizeof c->g_vga_palette);
    for (size_t i = 0; i < sizeof c->vga_rows / sizeof c->vga_rows[0]; ++i)
        c->vga_rows[i] = data_u16(image + IMAGE_VGA_ROWS + 2 * i);
}

static void load_level_rules(const uint8_t *data, int level, struct level_rules *rules)
{
    const int word = 2 * level;
    /* Firing looks up sizes at level - 2. Import the original adjacent
     * words too, for the first two levels and the invalid warp. */
    rules->monster_width = data_i16(data + (0x014A + word - 4));
    rules->monster_height = data_i16(data + (0x015A + word - 4));
    if (level >= 0) {
        rules->warp.target = (int16_t)(data_i16(data + (0x016A + word)) - 1);
        rules->warp.tube_tile = data_i16(data + (0x017E + word));
        rules->warp.scroll = data_i16(data + (0x0192 + word));
        rules->warp.x = data_i16(data + (0x01A6 + word));
    } else {
        rules->warp.target = -1;
    }

    /* The original stores ten arrays per level. Only the first five
     * carry spawn data. The preceding block is read by the invalid warp. */
    enum { MONSTER_FIELD_BYTES = 2 * MONSTER_COUNT, MONSTER_BLOCK_BYTES = 10 * MONSTER_FIELD_BYTES };
    const uint8_t *block = data + (0x0496 + level * MONSTER_BLOCK_BYTES);
    for (int i = 0; i < MONSTER_COUNT; ++i) {
        const uint8_t *slot = block + 2 * i;
        rules->monsters[i] = (struct monster_start) {
            data_i16(slot), data_i16(slot + MONSTER_FIELD_BYTES),
            data_i16(slot + 2 * MONSTER_FIELD_BYTES), data_u16(slot + 3 * MONSTER_FIELD_BYTES),
            data_i16(slot + 4 * MONSTER_FIELD_BYTES)
        };
    }
}

void data_load_rules(const uint8_t *image, struct resources *resources)
{
    const uint8_t *data = image + IMAGE_DATA;
    memset(resources, 0, sizeof *resources);
    memcpy(resources->levels, image + IMAGE_LEVELS, sizeof resources->levels);
    memcpy(resources->demos, image + IMAGE_DEMOS, sizeof resources->demos);
    for (int level = 0; level < LEVEL_COUNT; ++level)
        load_level_rules(data, level, &resources->level_rules[level]);
    load_level_rules(data, -1, &resources->invalid_warp);
    resources->invalid_warp_start = (struct player_start) {
        data[0x0117], data_i16(data + 0x0120), data_i16(data + 0x0134)
    };
    for (int i = 0; i < ANIMATED_TILE_KINDS; ++i) {
        resources->tile_cycles[i].first = data_i16(data + 0x034E + 2 * i);
        resources->tile_cycles[i].frames = data_i16(data + 0x0356 + 2 * i);
    }
    /* A flat probe can return a signed byte from a path or record trailer.
     * The original reads the words beside the two property tables in that
     * case. Decode the properties once, including those neighboring words. */
    for (int tile = -128; tile <= 127; ++tile) {
        resources->collision[(uint8_t)tile] = data_u16(data + (0x02CC + 2 * tile));
        resources->climbable[(uint8_t)tile] = data_u16(data + (0x0262 + 2 * tile)) == 1;
    }
}
