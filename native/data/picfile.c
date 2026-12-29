#include "internal.h"

#include <stdlib.h>
#include <string.h>

#define PIC_ENTRY_SIZE 16u
#define PIC_TABLE_OFFSET 0x28u
#define PIC_SPRITE_TABLE_OFFSET 0xF8u
#define PIC_PLANE_POINTERS 0x18u
#define PIC_FONT_CHARS 128u
#define PIC_CHAR_SIZE 8u

static uint32_t far_pointer_linear(const uint8_t *blob, size_t at)
{
    uint16_t offset = data_u16(blob + at);
    uint16_t segment = data_u16(blob + at + 2u);
    return (uint32_t)segment * 16u + (uint32_t)offset;
}

static int decode_picture_pixels(const uint8_t *const *planes, size_t plane_count,
                                 size_t plane_size, size_t offset,
                                 uint16_t width_bytes, uint16_t height,
                                 unsigned bpp, uint8_t *pixels)
{
    size_t width;
    size_t row_bytes;
    size_t pixel_bytes;
    size_t y;
    size_t x;
    if (bpp == 0u || bpp > 8u || (8u % bpp) != 0u) {
        return 0;
    }
    width = (size_t)width_bytes * 8u / (size_t)bpp;
    row_bytes = (size_t)width_bytes;
    pixel_bytes = row_bytes * (size_t)height;
    if (plane_count == 0u || offset > plane_size || pixel_bytes > plane_size - offset) {
        return 0;
    }
    if (plane_count == 1u) {
        size_t per_byte = 8u / (size_t)bpp;
        uint8_t mask = (uint8_t)((1u << bpp) - 1u);
        for (y = 0u; y < (size_t)height; ++y) {
            for (x = 0u; x < width; ++x) {
                uint8_t byte = planes[0][offset + y * row_bytes + x / per_byte];
                unsigned shift = 8u - bpp * ((unsigned)(x % per_byte) + 1u);
                pixels[y * width + x] = (uint8_t)((byte >> shift) & mask);
            }
        }
        return 1;
    }
    if (plane_count != 4u || bpp != 1u) {
        return 0;
    }
    for (y = 0u; y < (size_t)height; ++y) {
        for (x = 0u; x < width; ++x) {
            uint8_t value = 0u;
            size_t byte_index = offset + y * row_bytes + x / 8u;
            unsigned bit = 7u - (unsigned)(x % 8u);
            size_t p;
            for (p = 0u; p < plane_count; ++p) {
                uint8_t set = (uint8_t)((planes[p][byte_index] >> bit) & 1u);
                value = (uint8_t)(value | (uint8_t)(set << (unsigned)p));
            }
            pixels[y * width + x] = value;
        }
    }
    return 1;
}

static void picfile_clear(struct data_picfile *picfile)
{
    size_t i;
    if (picfile == NULL) {
        return;
    }
    free(picfile->font_pixels);
    if (picfile->pictures != NULL) {
        for (i = 0u; i < picfile->picture_count; ++i) {
            data_image_free(&picfile->pictures[i].image);
        }
    }
    free(picfile->pictures);
    memset(picfile, 0, sizeof(*picfile));
}

int data_decode_picfile(const uint8_t *blob, size_t blob_size, unsigned mode,
                        struct data_picfile *picfile,
                        char *error, size_t error_size)
{
    static const unsigned mode_bpp[DATA_MODE_COUNT] = {2u, 1u, 8u};
    static const size_t mode_planes[DATA_MODE_COUNT] = {1u, 4u, 1u};
    uint32_t pointers[6];
    uint32_t plane_ptrs[4];
    unsigned bpp;
    size_t expected_planes;
    uint32_t base;
    uint32_t font_end;
    uint32_t picture_start;
    uint32_t sprites_start;
    uint32_t table_start;
    uint32_t sprite_table_start;
    uint32_t plane_size32;
    size_t plane_size;
    size_t header_size;
    size_t plane_count;
    size_t i;
    size_t char_bytes;
    size_t char_count;
    size_t cursor = 0u;
    const uint8_t *planes[4] = {NULL, NULL, NULL, NULL};

    if (blob == NULL || picfile == NULL || mode >= DATA_MODE_COUNT || blob_size < 0x100u) {
        data_set_error(error, error_size, "invalid picfile input or mode");
        return 0;
    }
    bpp = mode_bpp[mode];
    expected_planes = mode_planes[mode];
    for (i = 0u; i < 6u; ++i) {
        pointers[i] = far_pointer_linear(blob, i * 4u);
    }
    for (i = 0u; i < 4u; ++i) {
        plane_ptrs[i] = far_pointer_linear(blob, PIC_PLANE_POINTERS + i * 4u);
    }
    base = pointers[0];
    font_end = pointers[1];
    picture_start = pointers[2];
    sprites_start = pointers[3];
    table_start = pointers[4];
    sprite_table_start = pointers[5];
    header_size = (size_t)plane_ptrs[0];
    if (font_end < base || picture_start != font_end || sprites_start < base ||
        table_start != PIC_TABLE_OFFSET || sprite_table_start != PIC_SPRITE_TABLE_OFFSET ||
        header_size > blob_size || header_size < 0x100u) {
        data_set_error(error, error_size, "picfile pointers do not match the original layout");
        return 0;
    }
    plane_size32 = sprites_start - base;
    plane_size = (size_t)plane_size32;
    if (plane_size == 0u || (size_t)(picture_start - base) > plane_size ||
        (blob_size - header_size) % plane_size != 0u) {
        data_set_error(error, error_size, "picfile plane data has an invalid extent");
        return 0;
    }
    plane_count = (blob_size - header_size) / plane_size;
    if (plane_count != expected_planes) {
        data_set_error(error, error_size, "picfile has %zu planes; mode %u expects %zu",
                       plane_count, mode, expected_planes);
        return 0;
    }
    for (i = 0u; i < expected_planes; ++i) {
        if (plane_ptrs[i] != (uint32_t)(header_size + i * plane_size)) {
            data_set_error(error, error_size, "picfile plane %zu pointer is not contiguous", i);
            return 0;
        }
        planes[i] = blob + header_size + i * plane_size;
    }
    char_bytes = PIC_CHAR_SIZE * PIC_CHAR_SIZE * (size_t)bpp / 8u;
    if (char_bytes == 0u || ((size_t)(font_end - base) % char_bytes) != 0u) {
        data_set_error(error, error_size, "picfile font extent is not a whole number of glyphs");
        return 0;
    }
    char_count = (size_t)(font_end - base) / char_bytes;
    if (char_count != PIC_FONT_CHARS) {
        data_set_error(error, error_size, "picfile has %zu font glyphs instead of 128", char_count);
        return 0;
    }
    if (sprite_table_start < table_start ||
        ((size_t)(sprite_table_start - table_start) % PIC_ENTRY_SIZE) != 0u) {
        data_set_error(error, error_size, "picfile picture table has an invalid extent");
        return 0;
    }
    memset(picfile, 0, sizeof(*picfile));
    memcpy(picfile->header, blob, DATA_PICFILE_HEADER_BYTES);
    picfile->picture_count = (size_t)(sprite_table_start - table_start) / PIC_ENTRY_SIZE;
    if (picfile->picture_count != DATA_PICFILE_PICTURE_COUNT) {
        data_set_error(error, error_size, "picfile has %zu pictures instead of 13", picfile->picture_count);
        picfile_clear(picfile);
        return 0;
    }
    picfile->font_pixel_count = DATA_FONT_WIDTH * DATA_FONT_HEIGHT;
    picfile->font_pixels = (uint8_t *)calloc(picfile->font_pixel_count, 1u);
    picfile->pictures = (struct data_picture *)calloc(picfile->picture_count,
                                                       sizeof(*picfile->pictures));
    if (picfile->font_pixels == NULL || picfile->pictures == NULL) {
        data_set_error(error, error_size, "out of memory decoding picfile");
        picfile_clear(picfile);
        return 0;
    }
    for (i = 0u; i < char_count; ++i) {
        size_t glyph_bytes = char_bytes;
        size_t glyph_offset = i * glyph_bytes;
        uint8_t glyph[64];
        size_t gx = (i % 16u) * 8u;
        size_t gy = (i / 16u) * 8u;
        size_t y;
        size_t x;
        if (!decode_picture_pixels(planes, plane_count, plane_size, glyph_offset,
                                   (uint16_t)(8u * (size_t)bpp / 8u), 8u,
                                   bpp, glyph)) {
            data_set_error(error, error_size, "failed decoding picfile font glyph %zu", i);
            picfile_clear(picfile);
            return 0;
        }
        for (y = 0u; y < 8u; ++y) {
            for (x = 0u; x < 8u; ++x) {
                picfile->font_pixels[(gy + y) * DATA_FONT_WIDTH + gx + x] = glyph[y * 8u + x];
            }
        }
    }
    for (i = 0u; i < picfile->picture_count; ++i) {
        size_t entry = (size_t)table_start + PIC_ENTRY_SIZE * i;
        uint16_t width_bytes = data_u16(blob + entry);
        uint16_t height = data_u16(blob + entry + 2u);
        uint32_t offset = data_u32(blob + entry + 4u);
        size_t width = (size_t)width_bytes * 8u / (size_t)bpp;
        size_t plane_bytes = (size_t)width_bytes * (size_t)height;
        struct data_picture *picture = &picfile->pictures[i];
        if ((size_t)offset != cursor || width > UINT16_MAX ||
            cursor > plane_size - (size_t)(picture_start - base) ||
            plane_bytes > plane_size - (size_t)(picture_start - base) - cursor) {
            data_set_error(error, error_size, "picfile picture %zu has invalid extent", i);
            picfile_clear(picfile);
            return 0;
        }
        if (!data_image_allocate(&picture->image, (uint16_t)width, height,
                            (uint16_t)width, height, DATA_IMAGE_SPRITE) ||
            !decode_picture_pixels(planes, plane_count, plane_size,
                                   (size_t)(picture_start - base) + cursor,
                                   width_bytes, height, bpp, picture->image.pixels)) {
            data_set_error(error, error_size, "failed decoding picfile picture %zu", i);
            picfile_clear(picfile);
            return 0;
        }
        memcpy(picture->name, blob + entry + 8u, sizeof(picture->name));
        cursor += plane_bytes;
    }
    if ((size_t)(picture_start - base) + cursor != plane_size) {
        data_set_error(error, error_size, "picfile pictures do not fill the plane data");
        picfile_clear(picfile);
        return 0;
    }
    return 1;
}
