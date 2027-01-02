#include "internal.h"

#include <stdlib.h>

/* Pictures and glyphs are packed pixels, or four one-bit planes on EGA. */
struct picture_source {
    const uint8_t *data;
    size_t plane_bytes;
    unsigned bits, planes;
};

static void decode_pixels(const struct picture_source *from, size_t offset,
                          unsigned row_bytes, unsigned height, uint8_t *pixels, size_t stride)
{
    const unsigned per_byte = 8 / from->bits, width = row_bytes * per_byte;
    const unsigned mask = (1u << from->bits) - 1;
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x) {
            const size_t at = offset + y * row_bytes + x / per_byte;
            const unsigned shift = 8 - from->bits * (x % per_byte + 1);
            unsigned value = 0;
            for (unsigned plane = 0; plane < from->planes; ++plane)
                value |= (from->data[plane * from->plane_bytes + at] >> shift & mask) << plane;
            pixels[y * stride + x] = (uint8_t)value;
        }
}

static uint32_t far_address(const uint8_t *pointer)
{
    return data_u16(pointer) + 16u * data_u16(pointer + 2);
}

int data_decode_picfile(const uint8_t *file, unsigned mode, struct data_picfile *picfile)
{
    enum { PICTURE_TABLE = 0x28, PICTURE_ENTRY = 16, GLYPHS = 128 };
    static const unsigned mode_bits[DATA_MODE_COUNT] = {2, 1, 8};
    /* The file keeps the far pointers of the original: glyphs, their end,
     * pictures, their end, and at 0x18 the planes inside the file. */
    const uint32_t glyphs = far_address(file), pictures = far_address(file + 8);
    const struct picture_source from = {
        file + far_address(file + 0x18), far_address(file + 12) - glyphs,
        mode_bits[mode], mode == DATA_MODE_EGA ? 4 : 1
    };

    picfile->font_pixel_count = DATA_FONT_WIDTH * DATA_FONT_HEIGHT;
    picfile->font_pixels = malloc(picfile->font_pixel_count);
    picfile->picture_count = DATA_PICFILE_PICTURE_COUNT;
    picfile->pictures = calloc(picfile->picture_count, sizeof *picfile->pictures);
    if (!picfile->font_pixels || !picfile->pictures)
        return 0;
    for (unsigned i = 0; i < GLYPHS; ++i)
        decode_pixels(&from, 8 * from.bits * i, from.bits, 8,
                      picfile->font_pixels + i / 16 * 8 * DATA_FONT_WIDTH + i % 16 * 8, DATA_FONT_WIDTH);
    for (size_t i = 0; i < picfile->picture_count; ++i) {
        const uint8_t *entry = file + PICTURE_TABLE + PICTURE_ENTRY * i;
        const unsigned row_bytes = data_u16(entry), height = data_u16(entry + 2);
        const unsigned width = row_bytes * (8 / from.bits);
        struct data_image *image = &picfile->pictures[i].image;
        *image = (struct data_image){
            .width = (uint16_t)width, .height = (uint16_t)height,
            .stored_width = (uint16_t)width, .stored_height = (uint16_t)height,
            .kind = DATA_IMAGE_SPRITE, .pixels = malloc(width * height), .pixel_count = width * height
        };
        if (!image->pixels)
            return 0;
        decode_pixels(&from, pictures - glyphs + data_u32(entry + 4), row_bytes, height, image->pixels, width);
    }
    return 1;
}
