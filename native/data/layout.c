#include "internal.h"

#include <stdlib.h>
#include <string.h>

#define DOS_HEADER_PARAGRAPH 16u
#define FIXED_DGROUP_PARAGRAPH 0x254Du
#define LEVEL_RECORDS LEVEL_COUNT
#define LEVEL_RECORD_SIZE LEVEL_RECORD_BYTES
#define DEMO_BANK_SIZE DEMO_BANK_BYTES
#define DEMO_OVERRUN_SIZE DEMO_OVERRUN_BYTES

static int has_relocation(const uint8_t *exe, size_t exe_size, size_t site)
{
    uint16_t count;
    uint16_t table;
    size_t i;
    if (exe_size < 26u) {
        return 0;
    }
    count = data_u16(exe + 6u);
    table = data_u16(exe + 24u);
    if ((size_t)table > exe_size || (size_t)count > (exe_size - (size_t)table) / 4u) {
        return 0;
    }
    for (i = 0u; i < (size_t)count; ++i) {
        const uint8_t *entry = exe + (size_t)table + 4u * i;
        size_t target = (size_t)data_u16(entry + 2u) * DOS_HEADER_PARAGRAPH +
                        (size_t)data_u16(entry);
        if (target == site) {
            return 1;
        }
    }
    return 0;
}

static int relocated_values(const uint8_t *exe, size_t exe_size,
                            uint16_t *values, size_t capacity, size_t *count)
{
    uint16_t relocation_count;
    uint16_t table;
    size_t i;
    size_t found = 0u;
    if (exe_size < 26u) {
        return 0;
    }
    relocation_count = data_u16(exe + 6u);
    table = data_u16(exe + 24u);
    if ((size_t)table > exe_size ||
        (size_t)relocation_count > (exe_size - (size_t)table) / 4u) {
        return 0;
    }
    for (i = 0u; i < (size_t)relocation_count; ++i) {
        const uint8_t *entry = exe + (size_t)table + 4u * i;
        size_t target = (size_t)data_u16(entry + 2u) * DOS_HEADER_PARAGRAPH +
                        (size_t)data_u16(entry);
        size_t file_at;
        uint16_t value;
        size_t j;
        int duplicate = 0;
        if (target > exe_size || exe_size - target < 2u ||
            (size_t)data_u16(exe + 8u) * DOS_HEADER_PARAGRAPH > exe_size) {
            return 0;
        }
        file_at = (size_t)data_u16(exe + 8u) * DOS_HEADER_PARAGRAPH + target;
        if (file_at > exe_size || exe_size - file_at < 2u) {
            return 0;
        }
        value = data_u16(exe + file_at);
        for (j = 0u; j < found; ++j) {
            if (values[j] == value) {
                duplicate = 1;
                break;
            }
        }
        if (!duplicate) {
            if (found >= capacity) {
                return 0;
            }
            values[found] = value;
            found += 1u;
        }
    }
    *count = found;
    return 1;
}

static int paragraph_in_values(const uint16_t *values, size_t count, uint16_t value)
{
    size_t i;
    for (i = 0u; i < count; ++i) {
        if (values[i] == value) {
            return 1;
        }
    }
    return 0;
}

static void sort_paragraphs(uint16_t *values, size_t count)
{
    size_t i;
    for (i = 1u; i < count; ++i) {
        uint16_t value = values[i];
        size_t j = i;
        while (j > 0u && values[j - 1u] > value) {
            values[j] = values[j - 1u];
            j -= 1u;
        }
        values[j] = value;
    }
}

int data_find_layout(const uint8_t *exe, size_t exe_size,
                     struct data_layout *layout,
                     char *error, size_t error_size)
{
    static const uint8_t levels_prefix[] = {0xA3u, 0xACu, 0x13u, 0xB8u};
    static const uint8_t levels_suffix[] = {0xA3u, 0xAEu, 0x13u, 0xC3u};
    uint16_t paragraphs[32];
    size_t paragraph_count = 0u;
    size_t header_size;
    size_t entry;
    uint16_t ip;
    uint16_t cs;
    uint16_t dgroup;
    uint16_t init_paragraph = 0u;
    size_t init_hits = 0u;
    size_t i;
    uint16_t far_paragraphs[7];
    size_t far_count = 0u;
    size_t levels_hits = 0u;
    uint16_t levels_ds = 0u;

    if (exe == NULL || layout == NULL || exe_size < 32u ||
        exe[0] != (uint8_t)'M' || exe[1] != (uint8_t)'Z') {
        data_set_error(error, error_size, "unpacked image is not a valid MZ executable");
        return 0;
    }
    header_size = (size_t)data_u16(exe + 8u) * DOS_HEADER_PARAGRAPH;
    if (header_size > exe_size || exe_size < 24u) {
        data_set_error(error, error_size, "MZ header points outside the unpacked image");
        return 0;
    }
    ip = data_u16(exe + 0x14u);
    cs = data_u16(exe + 0x16u);
    entry = header_size + (size_t)cs * DOS_HEADER_PARAGRAPH + (size_t)ip;
    if (entry > exe_size || exe_size - entry < 3u || exe[entry] != 0xBAu ||
        !has_relocation(exe, exe_size, entry + 1u - header_size)) {
        data_set_error(error, error_size, "C0S entry does not load relocated DGROUP");
        return 0;
    }
    dgroup = data_u16(exe + entry + 1u);
    if (dgroup != FIXED_DGROUP_PARAGRAPH) {
        data_set_error(error, error_size, "unexpected DGROUP paragraph 0x%04X", dgroup);
        return 0;
    }
    if (!relocated_values(exe, exe_size, paragraphs,
                          sizeof(paragraphs) / sizeof(paragraphs[0]),
                          &paragraph_count)) {
        data_set_error(error, error_size, "invalid MZ relocation table");
        return 0;
    }

    for (i = entry; i < exe_size && i - entry < 0x200u; ++i) {
        if (exe_size - i >= 12u && exe[i] == 0xB8u &&
            exe[i + 3u] == 0x8Eu && exe[i + 4u] == 0xD8u &&
            exe[i + 5u] == 0xBEu && exe[i + 8u] == 0xBFu &&
            exe[i + 11u] == 0xE8u) {
            uint16_t candidate = data_u16(exe + i + 1u);
            if (paragraph_in_values(paragraphs, paragraph_count, candidate)) {
                if (init_hits == 0u) {
                    init_paragraph = candidate;
                    init_hits = 1u;
                } else if (candidate != init_paragraph) {
                    init_hits = 2u;
                }
            }
        }
    }
    if (init_hits != 1u || init_paragraph >= dgroup) {
        data_set_error(error, error_size, "could not identify the unique _INIT_ paragraph");
        return 0;
    }
    for (i = 0u; i < paragraph_count; ++i) {
        if (paragraphs[i] > 0u && paragraphs[i] < init_paragraph) {
            if (far_count >= 7u) {
                data_set_error(error, error_size, "too many far resource segments");
                return 0;
            }
            far_paragraphs[far_count] = paragraphs[i];
            far_count += 1u;
        }
    }
    sort_paragraphs(far_paragraphs, far_count);
    if (far_count != 7u) {
        data_set_error(error, error_size, "expected seven far resource segments, found %zu", far_count);
        return 0;
    }
    memset(layout, 0, sizeof(*layout));
    layout->header_size = header_size;
    layout->dgroup_paragraph = dgroup;
    for (i = 0u; i < 7u; ++i) {
        uint16_t end_paragraph = (i + 1u < 7u) ? far_paragraphs[i + 1u] : init_paragraph;
        size_t start = header_size + (size_t)far_paragraphs[i] * DOS_HEADER_PARAGRAPH;
        size_t end = header_size + (size_t)end_paragraph * DOS_HEADER_PARAGRAPH;
        if (start > exe_size || end > exe_size || end < start) {
            data_set_error(error, error_size, "far resource extent lies outside the unpacked image");
            return 0;
        }
        layout->far[i].start = start;
        layout->far[i].end = end;
    }

    for (i = 3u; i + sizeof(levels_prefix) <= exe_size; ++i) {
        size_t stub = i - 3u;
        size_t relocation_site;
        uint16_t segment_word;
        if (memcmp(exe + i, levels_prefix, sizeof(levels_prefix)) != 0 ||
            stub < header_size || exe[stub] != 0xB8u ||
            stub + 9u > exe_size || exe_size - (stub + 9u) < sizeof(levels_suffix) ||
            memcmp(exe + stub + 9u, levels_suffix, sizeof(levels_suffix)) != 0) {
            continue;
        }
        segment_word = data_u16(exe + stub + 7u);
        relocation_site = stub + 7u - header_size;
        if (segment_word != dgroup || !has_relocation(exe, exe_size, relocation_site)) {
            continue;
        }
        levels_ds = data_u16(exe + stub + 1u);
        levels_hits += 1u;
    }
    if (levels_hits != 1u) {
        data_set_error(error, error_size, "expected one g_levels load stub, found %zu", levels_hits);
        return 0;
    }
    layout->levels_offset = header_size + (size_t)dgroup * DOS_HEADER_PARAGRAPH +
                            (size_t)levels_ds;
    if (layout->levels_offset > exe_size ||
        exe_size - layout->levels_offset < LEVEL_RECORDS * LEVEL_RECORD_SIZE) {
        data_set_error(error, error_size, "level records lie outside the unpacked image");
        return 0;
    }
    return 1;
}

static int load_i16_array(const uint8_t *exe, size_t exe_size, size_t base,
                          size_t offset, int16_t *destination, size_t count)
{
    size_t i;
    size_t start = base + offset;
    if (start > exe_size || count > (exe_size - start) / 2u) {
        return 0;
    }
    for (i = 0u; i < count; ++i) {
        uint16_t value = data_u16(exe + start + 2u * i);
        int32_t signed_value = (value <= 0x7FFFu)
            ? (int32_t)value : (int32_t)value - 0x10000;
        destination[i] = (int16_t)signed_value;
    }
    return 1;
}

static int load_i8_array(const uint8_t *exe, size_t exe_size, size_t base,
                         size_t offset, int8_t *destination, size_t count)
{
    size_t i;
    size_t start = base + offset;
    if (start > exe_size || count > exe_size - start) {
        return 0;
    }
    for (i = 0u; i < count; ++i) {
        uint8_t value = exe[start + i];
        destination[i] = (value <= 0x7Fu)
            ? (int8_t)value : (int8_t)((int16_t)value - 0x100);
    }
    return 1;
}

static int copy_bytes(const uint8_t *exe, size_t exe_size, size_t base,
                      size_t offset, void *destination, size_t count)
{
    size_t start = base + offset;
    if (start > exe_size || count > exe_size - start) {
        return 0;
    }
    memcpy(destination, exe + start, count);
    return 1;
}

int data_load_constants(const uint8_t *exe, size_t exe_size,
                        uint16_t dgroup_paragraph,
                        struct data_constants *c,
                        char *error, size_t error_size)
{
    size_t base;
    size_t palette_index;
    int good = 1;
    if (exe == NULL || c == NULL || dgroup_paragraph != FIXED_DGROUP_PARAGRAPH) {
        data_set_error(error, error_size, "invalid DGROUP constants destination");
        return 0;
    }
    base = (size_t)data_u16(exe + 8u) * DOS_HEADER_PARAGRAPH +
           (size_t)dgroup_paragraph * DOS_HEADER_PARAGRAPH;
#define I16(field, ds, n) good = good && load_i16_array(exe, exe_size, base, (ds), (int16_t *)(void *)&(c)->field[0], (n))
#define I8(field, ds, n) good = good && load_i8_array(exe, exe_size, base, (ds), (int8_t *)(void *)&(c)->field[0], (n))
#define RAW(field, ds, n) good = good && copy_bytes(exe, exe_size, base, (ds), &(c)->field[0], (n))
    memset(c, 0, sizeof(*c));
    I16(g_jump_dy, 0x00BAu, 47u);
    I16(g_spr_warp_left, 0x01BAu, 3u);
    I16(g_spr_warp_right, 0x01C0u, 3u);
    I16(g_spr_shot_b1, 0x01C6u, 3u);
    I16(g_spr_shot_b0, 0x01CCu, 3u);
    I16(g_spr_jump_left, 0x01D2u, 3u);
    I16(g_spr_jump_right, 0x01D8u, 3u);
    I16(g_mask_jump_left, 0x01DEu, 3u);
    I16(g_mask_jump_right, 0x01E4u, 3u);
    I16(g_tile_digit0, 0x01EAu, 3u);
    I16(g_title_anim_tiles, 0x01F0u, 12u);
    good = good && load_i16_array(exe, exe_size, base, 0x0208u,
                                  &c->g_status_row_len, 1u);
    I16(g_status_tiles, 0x020Au, 24u);
    I16(g_pickup_tile_ids, 0x023Au, 10u);
    I16(g_pickup_points, 0x024Eu, 10u);
    I16(g_spr_dave_front, 0x0336u, 3u);
    I16(g_mask_dave_front, 0x033Cu, 3u);
    I16(g_spr_meter_label, 0x0342u, 3u);
    I16(g_spr_meter_bar, 0x0348u, 3u);
    I16(g_sprite_sets, 0x035Eu, 13u * 3u * 4u);
    I8(redraw_screen_logo_image, 0x07D4u, 70u);
    I8(level_complete_msg_image, 0x081Au, 105u);
    RAW(init_game_once_default_scores_image, 0x0883u, 45u);
    RAW(dave_c_strings, 0x08B0u, 1618u);
    I16(g_panel_rows, 0x0F02u, 4u);
    I16(g_panel_cols, 0x0F0Au, 4u);
    I8(g_scan_ascii, 0x0F12u, 128u);
    RAW(config_c_strings, 0x0F92u, 861u);
    RAW(hardware_c_strings, 0x131Eu, 15u);
    RAW(BarPattern, 0x1419u, 32u);
    RAW(g_vga_palette, 0x143Au, 768u);
#undef I16
#undef I8
#undef RAW
    if (!good) {
        data_set_error(error, error_size, "DGROUP constant table extends outside the unpacked image");
        return 0;
    }
    for (palette_index = 0u; palette_index < sizeof(c->g_vga_palette); ++palette_index) {
        if (c->g_vga_palette[palette_index] > 63u) {
            data_set_error(error, error_size, "VGA palette contains a value outside 0..63");
            return 0;
        }
    }
    return 1;
}

static int16_t signed_word_at(const uint8_t *bytes)
{
    const uint16_t bits = data_u16(bytes);
    return (int16_t)(bits <= INT16_MAX ? bits : (int32_t)bits - 65536);
}

static void decode_level_rules(struct level_rules *rules, const uint8_t *data, int level)
{
    const int word = 2 * level;
    /* Firing looks up sizes at level - 2. Import the original adjacent
     * words too, for the first two levels and the invalid warp. */
    rules->monster_width = signed_word_at(data + (0x014A + word - 4));
    rules->monster_height = signed_word_at(data + (0x015A + word - 4));
    if (level >= 0) {
        rules->warp.target = (int16_t)(signed_word_at(data + (0x016A + word)) - 1);
        rules->warp.tube_tile = signed_word_at(data + (0x017E + word));
        rules->warp.scroll = signed_word_at(data + (0x0192 + word));
        rules->warp.x = signed_word_at(data + (0x01A6 + word));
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
            signed_word_at(slot), signed_word_at(slot + MONSTER_FIELD_BYTES),
            signed_word_at(slot + 2 * MONSTER_FIELD_BYTES), data_u16(slot + 3 * MONSTER_FIELD_BYTES),
            signed_word_at(slot + 4 * MONSTER_FIELD_BYTES)
        };
    }
}

int data_load_game_from_image(const uint8_t *exe, size_t exe_size,
                              const struct data_layout *layout,
                              struct resources *resources,
                              char *error, size_t error_size)
{
    size_t demos_size;
    size_t cga_size;
    if (layout == NULL || resources == NULL || exe == NULL) {
        data_set_error(error, error_size, "invalid game-resource destination");
        return 0;
    }
    demos_size = layout->far[0].end - layout->far[0].start;
    cga_size = layout->far[1].end - layout->far[1].start;
    if (demos_size < DEMO_BANK_SIZE || cga_size < DEMO_OVERRUN_SIZE ||
        layout->levels_offset > exe_size ||
        exe_size - layout->levels_offset < LEVEL_RECORDS * LEVEL_RECORD_SIZE) {
        data_set_error(error, error_size, "game resource segment is smaller than its native buffer");
        return 0;
    }
    memset(resources, 0, sizeof(*resources));
    memcpy(resources->levels, exe + layout->levels_offset,
           LEVEL_RECORDS * LEVEL_RECORD_SIZE);
    memcpy(resources->demos, exe + layout->far[0].start, DEMO_BANK_SIZE);
    memcpy(resources->demo_overrun, exe + layout->far[1].start, DEMO_OVERRUN_SIZE);

    /* A flat probe can return a signed byte from a path or record trailer.
     * The original reads the words beside the two property tables in that
     * case. Decode the properties once, including those neighboring words. */
    const int climb_words = 0x0262;
    const int collision_words = 0x02CC;
    const size_t base = DOS_HEADER_PARAGRAPH *
        ((size_t)data_u16(exe + 8u) + layout->dgroup_paragraph);
    const size_t rules_end = 0x0496u + LEVEL_COUNT * 10u * MONSTER_COUNT * 2u;
    if (base > exe_size || exe_size - base < rules_end) {
        data_set_error(error, error_size, "level rule tables extend outside the unpacked image");
        return 0;
    }
    const uint8_t *data = exe + base;
    for (int level = 0; level < LEVEL_COUNT; ++level)
        decode_level_rules(&resources->level_rules[level], data, level);
    decode_level_rules(&resources->invalid_warp, data, -1);
    resources->invalid_warp_start = (struct player_start) {
        data[0x0117], signed_word_at(data + 0x0120), signed_word_at(data + 0x0134)
    };
    for (int i = 0; i < ANIMATED_TILE_KINDS; ++i) {
        resources->tile_cycles[i].first = signed_word_at(data + 0x034Eu + 2 * i);
        resources->tile_cycles[i].frames = signed_word_at(data + 0x0356u + 2 * i);
    }
    for (int tile = -128; tile <= 127; ++tile) {
        uint16_t attr = data_u16(data + (collision_words + 2 * tile));
        resources->collision[(uint8_t)tile] = attr <= ATTR_DEADLY ? (uint8_t)attr : ATTR_OTHER;
        resources->climbable[(uint8_t)tile] = data_u16(data + (climb_words + 2 * tile)) == 1;
    }
    return 1;
}
