#include "internal.h"

#include <stdlib.h>
#include <string.h>

/* A map byte can be any number. The original finds a tile by its number
 * alone, so behind the real tiles it cuts more of them out of the sprites.
 * Level -1 shows some. They follow the other images of a tileset. */
enum { TILE_SIDE = 16, TILE_NUMBERS = 256 };

/* RleExpandCore counts emitted bytes separately from the write position.
 * At a bank boundary the next block writes from the preceding paragraph.
 * In the original VGA bank this overwrites the extra byte the encoder emitted. */
static uint8_t *expand_tileset(const uint8_t *packed, size_t count)
{
    enum { BANK_END = 0xFF00, PARAGRAPH = 16, MAX_PACKET = 130 };
    uint8_t *tiles = malloc(count + MAX_PACKET);
    if (!tiles)
        return NULL;
    size_t write = 0, bank = 0;
    for (size_t emitted = 0; emitted < count;) {
        if (write - bank >= BANK_END) {
            write -= write % PARAGRAPH;
            bank = write;
        }
        const uint8_t control = *packed++;
        const size_t amount = control >= 0x80 ? control - 0x7Fu : control + 3u;
        if (control >= 0x80) {
            memcpy(tiles + write, packed, amount);
            packed += amount;
        } else {
            memset(tiles + write, *packed++, amount);
        }
        write += amount;
        emitted += amount;
    }
    return tiles;
}

static int allocate_pixels(struct data_image *image)
{
    image->pixel_count = (size_t)image->stored_width * image->stored_height;
    image->pixels = malloc(image->pixel_count);
    return image->pixels != NULL;
}

/* Packed pixels, the leftmost in the high bits. */
static void unpack_pixels(const uint8_t *packed, unsigned bpp, const struct data_image *image)
{
    const unsigned per_byte = 8 / bpp;
    for (size_t i = 0; i < image->pixel_count; ++i)
        image->pixels[i] = (uint8_t)(packed[i / per_byte] >> (8 - bpp * (i % per_byte + 1)) & ((1u << bpp) - 1));
}

int data_decode_rle_tileset(const uint8_t *segment, unsigned bpp, struct data_tileset *tileset)
{
    const size_t size = data_u32(segment), tile_bytes = TILE_SIDE * TILE_SIDE * bpp / 8;
    const unsigned per_byte = 8 / bpp;
    uint8_t *tiles = expand_tileset(segment + 4, size);
    if (!tiles)
        return 0;
    const size_t count = data_u32(tiles), first = data_u32(tiles + 4);
    /* The tiles come first. Each sprite starts with its size. */
    size_t tile_count = 0;
    while (tile_count + 1 < count && data_u32(tiles + 8 + 4 * tile_count) == first + (tile_count + 1) * tile_bytes)
        ++tile_count;
    const size_t total = tile_count ? count + TILE_NUMBERS - tile_count : count;
    tileset->resources = calloc(total, sizeof *tileset->resources);
    tileset->resource_count = tileset->resources ? total : 0;
    int ok = tileset->resources != NULL;
    for (size_t i = 0; ok && i < total; ++i) {
        const int is_tile = i < tile_count || i >= count;
        const uint8_t *from = tiles + (i < count ? data_u32(tiles + 4 + 4 * i) :
                                                   first + (tile_count + i - count) * tile_bytes);
        struct data_image *image = &tileset->resources[i];
        image->kind = is_tile ? DATA_IMAGE_TILE : DATA_IMAGE_SPRITE;
        image->width = is_tile ? TILE_SIDE : data_u16(from);
        image->height = image->stored_height = is_tile ? TILE_SIDE : data_u16(from + 2);
        image->stored_width = (uint16_t)((image->width + per_byte - 1) / per_byte * per_byte);
        ok = allocate_pixels(image);
        if (ok)
            unpack_pixels(from + (is_tile ? 0 : 4), bpp, image);
    }
    free(tiles);
    return ok;
}

/* Each row holds four one-bit planes, the highest first. */
static void unpack_planes(const uint8_t *planar, const struct data_image *image)
{
    const size_t row_bytes = image->stored_width / 8u;
    for (size_t y = 0; y < image->stored_height; ++y, planar += 4 * row_bytes)
        for (size_t x = 0; x < image->stored_width; ++x) {
            unsigned value = 0;
            for (unsigned plane = 0; plane < 4; ++plane)
                value = value << 1 | (planar[plane * row_bytes + x / 8] >> (7 - x % 8) & 1);
            image->pixels[y * image->stored_width + x] = (uint8_t)value;
        }
}

int data_decode_ega(const uint8_t *file, size_t file_size,
                    struct data_image **images, size_t *image_count)
{
    enum { TILE_BYTES = TILE_SIDE * TILE_SIDE / 2, MAX_IMAGES = 4096 };
    const size_t count = file_size < 4 ? 0 : data_u32(file);
    if (count == 0 || count > MAX_IMAGES || file_size < 4 + 4 * count)
        return 0;
    *images = calloc(count + TILE_NUMBERS, sizeof **images);
    *image_count = *images ? count : 0;
    size_t tile_count = 0;
    size_t start = 4 + 4 * count;
    for (size_t i = 0; i < *image_count; ++i) {
        const size_t end = i + 1 < count ? data_u32(file + 8 + 4 * i) : file_size;
        if (data_u32(file + 4 + 4 * i) != start || end < start + 4 || end > file_size)
            return 0;
        const int is_tile = end - start == TILE_BYTES;
        const uint8_t *from = file + start;
        struct data_image *image = &(*images)[i];
        image->kind = is_tile ? DATA_IMAGE_TILE : DATA_IMAGE_SPRITE;
        image->width = is_tile ? TILE_SIDE : data_u16(from);
        image->height = is_tile ? TILE_SIDE : data_u16(from + 2);
        /* Sprites carry one row more than they draw. */
        const size_t width = (image->width + 7u) / 8 * 8, rows = image->height + (is_tile ? 0u : 1u);
        if (width * rows / 2 != end - start - (is_tile ? 0 : 4))
            return 0;
        image->stored_width = (uint16_t)width;
        image->stored_height = (uint16_t)rows;
        if (!allocate_pixels(image))
            return 0;
        unpack_planes(from + (is_tile ? 0 : 4), image);
        tile_count += is_tile && tile_count == i;
        start = end;
    }
    /* EGA draws from a cache of the real tiles. The memory behind it is black. */
    for (; *image_count && tile_count < TILE_NUMBERS; ++tile_count) {
        struct data_image *image = &(*images)[(*image_count)++];
        *image = (struct data_image){TILE_SIDE, TILE_SIDE, TILE_SIDE, TILE_SIDE, DATA_IMAGE_TILE, NULL, 0};
        if (!allocate_pixels(image))
            return 0;
        memset(image->pixels, 0, image->pixel_count);
    }
    return *image_count != 0;
}
