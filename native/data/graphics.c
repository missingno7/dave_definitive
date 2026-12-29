#include "internal.h"

#include <stdlib.h>
#include <string.h>

#define RLE_OUTPUT_LIMIT (16u * 1024u * 1024u)
#define EGA_FIXED_TILE_BYTES 128u

static int size_multiply(size_t a, size_t b, size_t *result)
{
    if (a != 0u && b > SIZE_MAX / a) {
        return 0;
    }
    *result = a * b;
    return 1;
}

static int pixels_unpack(const uint8_t *packed, size_t packed_size,
                         uint16_t width, uint16_t height, unsigned bpp,
                         uint8_t *pixels)
{
    size_t row_bytes;
    size_t expected;
    size_t y;
    size_t x;
    unsigned per_byte;
    uint8_t mask;
    if (bpp == 0u || bpp > 8u || (8u % bpp) != 0u ||
        ((size_t)width * (size_t)bpp) % 8u != 0u) {
        return 0;
    }
    row_bytes = (size_t)width * (size_t)bpp / 8u;
    if (!size_multiply(row_bytes, (size_t)height, &expected) || expected != packed_size) {
        return 0;
    }
    per_byte = 8u / bpp;
    mask = (uint8_t)((1u << bpp) - 1u);
    for (y = 0u; y < (size_t)height; ++y) {
        for (x = 0u; x < (size_t)width; ++x) {
            size_t in = y * row_bytes + x / (size_t)per_byte;
            unsigned shift = 8u - bpp * ((unsigned)(x % (size_t)per_byte) + 1u);
            pixels[y * (size_t)width + x] = (uint8_t)((packed[in] >> shift) & mask);
        }
    }
    return 1;
}

void data_image_free(struct data_image *image)
{
    if (image == NULL) {
        return;
    }
    free(image->pixels);
    free(image->unread_tail);
    memset(image, 0, sizeof(*image));
}

int data_image_allocate(struct data_image *image, uint16_t width, uint16_t height,
                        uint16_t stored_width, uint16_t stored_height,
                        uint8_t kind)
{
    size_t count;
    if (!size_multiply((size_t)stored_width, (size_t)stored_height, &count)) {
        return 0;
    }
    image->width = width;
    image->height = height;
    image->stored_width = stored_width;
    image->stored_height = stored_height;
    image->kind = kind;
    image->pixel_count = count;
    if (count != 0u) {
        image->pixels = (uint8_t *)malloc(count);
        if (image->pixels == NULL) {
            return 0;
        }
    }
    return 1;
}

static int rle_decode_count(const uint8_t *src, size_t src_size, size_t count,
                            uint8_t **output, size_t *output_size,
                            size_t *input_used)
{
    uint8_t *decoded;
    size_t capacity;
    size_t length = 0u;
    size_t position = 0u;
    if (count > RLE_OUTPUT_LIMIT || count > SIZE_MAX - 130u) {
        return 0;
    }
    capacity = count + 130u;
    decoded = (uint8_t *)malloc(capacity == 0u ? 1u : capacity);
    if (decoded == NULL) {
        return 0;
    }
    while (length < count) {
        uint8_t control;
        size_t amount;
        if (position >= src_size) {
            free(decoded);
            return 0;
        }
        control = src[position];
        if (control >= 0x80u) {
            amount = (size_t)control - 0x7Fu;
            if (position + 1u > src_size || amount > src_size - position - 1u ||
                amount > capacity - length) {
                free(decoded);
                return 0;
            }
            memcpy(decoded + length, src + position + 1u, amount);
            position += amount + 1u;
        } else {
            amount = (size_t)control + 3u;
            if (position + 1u >= src_size || amount > capacity - length) {
                free(decoded);
                return 0;
            }
            memset(decoded + length, src[position + 1u], amount);
            position += 2u;
        }
        length += amount;
    }
    *output = decoded;
    *output_size = length;
    *input_used = position;
    return 1;
}

static int bytes_are_zero(const uint8_t *bytes, size_t count)
{
    size_t i;
    for (i = 0u; i < count; ++i) {
        if (bytes[i] != 0u) {
            return 0;
        }
    }
    return 1;
}

static int recover_source(const uint8_t *segment, size_t segment_size,
                          size_t input_used, uint8_t **source, size_t *source_size)
{
    uint8_t *decoded = NULL;
    size_t length = 0u;
    size_t capacity = 0u;
    size_t position = 4u;
    int ended = 0;

    while (position < segment_size) {
        uint8_t control = segment[position];
        size_t amount;
        size_t new_length;
        if (control >= 0x80u) {
            amount = (size_t)control - 0x7Fu;
            if (amount > segment_size - position - 1u) {
                free(decoded);
                return 0;
            }
            if (length > SIZE_MAX - amount) {
                free(decoded);
                return 0;
            }
            new_length = length + amount;
            if (new_length > capacity) {
                size_t next = (capacity == 0u) ? 8192u : capacity;
                uint8_t *grown;
                while (next < new_length) {
                    if (next > SIZE_MAX / 2u) {
                        free(decoded);
                        return 0;
                    }
                    next *= 2u;
                }
                grown = (uint8_t *)realloc(decoded, next);
                if (grown == NULL) {
                    free(decoded);
                    return 0;
                }
                decoded = grown;
                capacity = next;
            }
            memcpy(decoded + length, segment + position + 1u, amount);
            length = new_length;
            position += amount + 1u;
        } else {
            amount = (size_t)control + 3u;
            if (position + 1u >= segment_size || length > SIZE_MAX - amount) {
                free(decoded);
                return 0;
            }
            new_length = length + amount;
            if (new_length > capacity) {
                size_t next = (capacity == 0u) ? 8192u : capacity;
                uint8_t *grown;
                while (next < new_length) {
                    if (next > SIZE_MAX / 2u) {
                        free(decoded);
                        return 0;
                    }
                    next *= 2u;
                }
                grown = (uint8_t *)realloc(decoded, next);
                if (grown == NULL) {
                    free(decoded);
                    return 0;
                }
                decoded = grown;
                capacity = next;
            }
            memset(decoded + length, segment[position + 1u], amount);
            length = new_length;
            position += 2u;
        }
        if (position >= 4u && position - 4u >= input_used &&
            bytes_are_zero(segment + position, segment_size - position)) {
            ended = 1;
            break;
        }
    }
    if (!ended) {
        free(decoded);
        return 0;
    }
    /* The linked encoder normalises its source pointer at 0xFF00. Its stream
     * therefore contains the source byte at that address twice. Undo each
     * insertion to recover the original resource container. */
    {
        size_t at = 0xFF00u;
        while (at < length) {
            memmove(decoded + at, decoded + at + 1u, length - at - 1u);
            length -= 1u;
            if (at > SIZE_MAX - 0xFF00u) {
                break;
            }
            at += 0xFF00u;
        }
    }
    *source = decoded;
    *source_size = length;
    return 1;
}

static int parse_tileset_resources(const uint8_t *data, size_t data_size,
                                   unsigned bpp, struct data_image **resources,
                                   size_t *resource_count,
                                   char *error, size_t error_size)
{
    uint32_t count32;
    size_t count;
    size_t table_end;
    size_t tile_bytes;
    size_t fixed = 0u;
    size_t i;
    uint32_t *offsets;
    struct data_image *images;

    if (data_size < 4u) {
        data_set_error(error, error_size, "tileset container is shorter than its count");
        return 0;
    }
    count32 = data_u32(data);
    count = (size_t)count32;
    if (count == 0u || count > 4096u || count > (SIZE_MAX - 4u) / 4u) {
        data_set_error(error, error_size, "invalid tileset resource count");
        return 0;
    }
    table_end = 4u + count * 4u;
    if (table_end > data_size) {
        data_set_error(error, error_size, "tileset offset table extends past its data");
        return 0;
    }
    offsets = (uint32_t *)malloc(count * sizeof(*offsets));
    images = (struct data_image *)calloc(count, sizeof(*images));
    if (offsets == NULL || images == NULL) {
        free(offsets);
        free(images);
        data_set_error(error, error_size, "out of memory decoding tileset table");
        return 0;
    }
    for (i = 0u; i < count; ++i) {
        offsets[i] = data_u32(data + 4u + i * 4u);
        if ((i == 0u && offsets[i] != table_end) ||
            (i > 0u && offsets[i] <= offsets[i - 1u]) ||
            (size_t)offsets[i] > data_size) {
            free(offsets);
            free(images);
            data_set_error(error, error_size, "invalid tileset resource offset at index %zu", i);
            return 0;
        }
    }
    tile_bytes = 16u * 16u * (size_t)bpp / 8u;
    while (fixed < count) {
        size_t end = (fixed + 1u < count) ? (size_t)offsets[fixed + 1u] : data_size;
        if (end - (size_t)offsets[fixed] != tile_bytes) {
            break;
        }
        fixed += 1u;
    }
    for (i = 0u; i < count; ++i) {
        size_t start = (size_t)offsets[i];
        size_t end = (i + 1u < count) ? (size_t)offsets[i + 1u] : data_size;
        uint16_t width;
        uint16_t height;
        uint16_t stored_width;
        uint16_t stored_height;
        size_t pixel_bytes;
        size_t pixel_start;
        if (end < start) {
            data_set_error(error, error_size, "tileset resource %zu has negative extent", i);
            goto fail;
        }
        if (i < fixed) {
            width = 16u;
            height = 16u;
            stored_width = 16u;
            stored_height = 16u;
            pixel_bytes = tile_bytes;
            pixel_start = start;
            images[i].kind = DATA_IMAGE_TILE;
        } else {
            size_t pixels_per_byte = 8u / (size_t)bpp;
            size_t padded;
            if (end - start < 4u) {
                data_set_error(error, error_size, "sprite resource %zu has no size header", i);
                goto fail;
            }
            width = data_u16(data + start);
            height = data_u16(data + start + 2u);
            padded = ((size_t)width + pixels_per_byte - 1u) / pixels_per_byte * pixels_per_byte;
            if (padded > UINT16_MAX ||
                !size_multiply(padded, (size_t)height, &pixel_bytes) ||
                (pixel_bytes * (size_t)bpp) % 8u != 0u) {
                data_set_error(error, error_size, "sprite resource %zu has invalid geometry", i);
                goto fail;
            }
            pixel_bytes = pixel_bytes * (size_t)bpp / 8u;
            if (pixel_bytes > end - start - 4u) {
                data_set_error(error, error_size, "sprite resource %zu is shorter than its dimensions", i);
                goto fail;
            }
            stored_width = (uint16_t)padded;
            stored_height = height;
            pixel_start = start + 4u;
            images[i].kind = DATA_IMAGE_SPRITE;
        }
        if (!data_image_allocate(&images[i], width, height, stored_width, stored_height,
                            images[i].kind) ||
            !pixels_unpack(data + pixel_start, pixel_bytes,
                           stored_width, stored_height, bpp, images[i].pixels)) {
            data_set_error(error, error_size, "failed decoding pixels for resource %zu", i);
            goto fail;
        }
        if (pixel_start + pixel_bytes < end) {
            size_t tail = end - pixel_start - pixel_bytes;
            images[i].unread_tail = (uint8_t *)malloc(tail);
            if (images[i].unread_tail == NULL) {
                data_set_error(error, error_size, "out of memory retaining sprite tail");
                goto fail;
            }
            memcpy(images[i].unread_tail, data + pixel_start + pixel_bytes, tail);
            images[i].unread_tail_count = tail;
        }
    }
    free(offsets);
    *resources = images;
    *resource_count = count;
    return 1;

fail:
    for (i = 0u; i < count; ++i) {
        data_image_free(&images[i]);
    }
    free(images);
    free(offsets);
    return 0;
}

int data_decode_rle_tileset(const uint8_t *segment, size_t segment_size,
                            unsigned bpp, struct data_tileset *tileset,
                            char *error, size_t error_size)
{
    uint32_t wanted32;
    uint8_t *output = NULL;
    size_t output_size = 0u;
    size_t input_used = 0u;
    uint8_t *source = NULL;
    size_t source_size = 0u;
    if (segment == NULL || tileset == NULL || segment_size < 4u) {
        data_set_error(error, error_size, "compressed tileset segment is too short");
        return 0;
    }
    wanted32 = data_u32(segment);
    if (!rle_decode_count(segment + 4u, segment_size - 4u, (size_t)wanted32,
                          &output, &output_size, &input_used) ||
        !recover_source(segment, segment_size, input_used, &source, &source_size)) {
        free(output);
        data_set_error(error, error_size, "invalid or truncated tileset RLE stream");
        return 0;
    }
    if (source_size < (size_t)wanted32) {
        free(output);
        free(source);
        data_set_error(error, error_size, "recovered tileset source is shorter than its declared length");
        return 0;
    }
    memset(tileset, 0, sizeof(*tileset));
    tileset->rle_output = output;
    tileset->rle_output_size = output_size;
    tileset->source_bytes = source;
    tileset->source_size = source_size;
    tileset->encoder_overread_size = source_size - (size_t)wanted32;
    if (tileset->encoder_overread_size != 0u) {
        tileset->encoder_overread = (uint8_t *)malloc(tileset->encoder_overread_size);
        if (tileset->encoder_overread == NULL) {
            data_set_error(error, error_size, "out of memory retaining tileset encoder over-read");
            data_tileset_free(tileset);
            return 0;
        }
        memcpy(tileset->encoder_overread, source + (size_t)wanted32,
               tileset->encoder_overread_size);
    }
    tileset->rle_input_used = input_used;
    if (!parse_tileset_resources(source, (size_t)wanted32, bpp,
                                 &tileset->resources, &tileset->resource_count,
                                 error, error_size)) {
        data_tileset_free(tileset);
        return 0;
    }
    return 1;
}

static int decode_planar(const uint8_t *chunk, size_t chunk_size,
                         uint16_t width, uint16_t rows, unsigned planes,
                         uint8_t *pixels)
{
    size_t bytes_per_row;
    size_t expected;
    size_t row;
    size_t x;
    if ((width % 8u) != 0u || planes == 0u || planes > 8u) {
        return 0;
    }
    bytes_per_row = (size_t)width / 8u;
    if (!size_multiply(bytes_per_row, (size_t)planes, &expected) ||
        !size_multiply(expected, (size_t)rows, &expected) || expected != chunk_size) {
        return 0;
    }
    for (row = 0u; row < (size_t)rows; ++row) {
        size_t row_start = row * bytes_per_row * (size_t)planes;
        for (x = 0u; x < (size_t)width; ++x) {
            uint8_t value = 0u;
            unsigned plane;
            size_t byte_index = x / 8u;
            unsigned bit_index = 7u - (unsigned)(x % 8u);
            for (plane = 0u; plane < planes; ++plane) {
                uint8_t set = (uint8_t)((chunk[row_start + (size_t)plane * bytes_per_row + byte_index]
                                         >> bit_index) & 1u);
                value = (uint8_t)(value | (uint8_t)(set << (planes - 1u - plane)));
            }
            pixels[row * (size_t)width + x] = value;
        }
    }
    return 1;
}

int data_decode_ega(const uint8_t *blob, size_t blob_size,
                    struct data_image **images_out, size_t *image_count_out,
                    char *error, size_t error_size)
{
    uint32_t count32;
    size_t count;
    size_t table_end;
    uint32_t *offsets = NULL;
    struct data_image *images = NULL;
    size_t i;
    if (blob == NULL || images_out == NULL || image_count_out == NULL || blob_size < 4u) {
        data_set_error(error, error_size, "EGADAVE.DAV is shorter than its resource count");
        return 0;
    }
    count32 = data_u32(blob);
    count = (size_t)count32;
    if (count == 0u || count > 4096u || count > (SIZE_MAX - 4u) / 4u) {
        data_set_error(error, error_size, "invalid EGADAVE.DAV resource count");
        return 0;
    }
    table_end = 4u + count * 4u;
    if (table_end > blob_size) {
        data_set_error(error, error_size, "EGADAVE.DAV offset table extends past the file");
        return 0;
    }
    offsets = (uint32_t *)malloc(count * sizeof(*offsets));
    images = (struct data_image *)calloc(count, sizeof(*images));
    if (offsets == NULL || images == NULL) {
        data_set_error(error, error_size, "out of memory decoding EGADAVE.DAV");
        goto fail;
    }
    for (i = 0u; i < count; ++i) {
        offsets[i] = data_u32(blob + 4u + 4u * i);
        if ((i == 0u && offsets[i] != table_end) ||
            (i > 0u && offsets[i] <= offsets[i - 1u]) ||
            (size_t)offsets[i] > blob_size) {
            data_set_error(error, error_size, "invalid EGA resource offset at index %zu", i);
            goto fail;
        }
    }
    for (i = 0u; i < count; ++i) {
        size_t start = (size_t)offsets[i];
        size_t end = (i + 1u < count) ? (size_t)offsets[i + 1u] : blob_size;
        size_t size = end - start;
        uint16_t width;
        uint16_t height;
        uint16_t stored_width;
        uint16_t stored_rows;
        size_t header_bytes;
        size_t pixel_count;
        size_t planar_bytes;
        if (size == EGA_FIXED_TILE_BYTES) {
            width = 16u;
            height = 16u;
            stored_width = 16u;
            stored_rows = 16u;
            header_bytes = 0u;
            images[i].kind = DATA_IMAGE_TILE;
        } else {
            size_t padded;
            if (size < 4u) {
                data_set_error(error, error_size, "EGA resource %zu has no sprite header", i);
                goto fail;
            }
            width = data_u16(blob + start);
            height = data_u16(blob + start + 2u);
            padded = ((size_t)width + 7u) / 8u * 8u;
            if (padded > UINT16_MAX || (uint32_t)height + 1u > UINT16_MAX) {
                data_set_error(error, error_size, "EGA sprite %zu dimensions overflow", i);
                goto fail;
            }
            stored_width = (uint16_t)padded;
            stored_rows = (uint16_t)(height + 1u);
            header_bytes = 4u;
            images[i].kind = DATA_IMAGE_SPRITE;
        }
        if (!data_image_allocate(&images[i], width, height, stored_width, stored_rows,
                            images[i].kind) ||
            !size_multiply((size_t)stored_width, (size_t)stored_rows, &pixel_count) ||
            !size_multiply((size_t)stored_width / 8u, 4u, &planar_bytes) ||
            !size_multiply(planar_bytes, (size_t)stored_rows, &planar_bytes) ||
            planar_bytes != size - header_bytes ||
            !decode_planar(blob + start + header_bytes, planar_bytes,
                           stored_width, stored_rows, 4u, images[i].pixels)) {
            data_set_error(error, error_size, "invalid planar pixels in EGA resource %zu", i);
            goto fail;
        }
        (void)pixel_count;
    }
    free(offsets);
    *images_out = images;
    *image_count_out = count;
    return 1;

fail:
    if (images != NULL) {
        for (i = 0u; i < count; ++i) {
            data_image_free(&images[i]);
        }
    }
    free(images);
    free(offsets);
    return 0;
}

static void load_palettes(struct data_presentation *presentation,
                          const struct data_constants *constants)
{
    static const uint8_t cga[4][3] = {
        {0x00u, 0x00u, 0x00u}, {0x55u, 0xFFu, 0xFFu},
        {0xFFu, 0x55u, 0xFFu}, {0xFFu, 0xFFu, 0xFFu}
    };
    static const uint8_t ega[16][3] = {
        {0x00u, 0x00u, 0x00u}, {0x00u, 0x00u, 0xAAu},
        {0x00u, 0xAAu, 0x00u}, {0x00u, 0xAAu, 0xAAu},
        {0xAAu, 0x00u, 0x00u}, {0xAAu, 0x00u, 0xAAu},
        {0xAAu, 0x55u, 0x00u}, {0xAAu, 0xAAu, 0xAAu},
        {0x55u, 0x55u, 0x55u}, {0x55u, 0x55u, 0xFFu},
        {0x55u, 0xFFu, 0x55u}, {0x55u, 0xFFu, 0xFFu},
        {0xFFu, 0x55u, 0x55u}, {0xFFu, 0x55u, 0xFFu},
        {0xFFu, 0xFFu, 0x55u}, {0xFFu, 0xFFu, 0xFFu}
    };
    memcpy(presentation->palettes[DATA_MODE_CGA].rgb, cga, sizeof(cga));
    presentation->palettes[DATA_MODE_CGA].colour_count = 4u;
    memcpy(presentation->palettes[DATA_MODE_EGA].rgb, ega, sizeof(ega));
    presentation->palettes[DATA_MODE_EGA].colour_count = 16u;
    memcpy(presentation->palettes[DATA_MODE_VGA].rgb, constants->g_vga_palette,
           sizeof(constants->g_vga_palette));
    presentation->palettes[DATA_MODE_VGA].colour_count = 256u;
}

int data_load_presentation_from_image(const uint8_t *exe, size_t exe_size,
                                      const struct data_layout *layout,
                                      const uint8_t *egadave, size_t egadave_size,
                                      struct data_presentation *presentation,
                                      const struct data_constants *constants,
                                      char *error, size_t error_size)
{
    if (exe == NULL || layout == NULL || egadave == NULL || presentation == NULL ||
        constants == NULL || exe_size == 0u) {
        data_set_error(error, error_size, "invalid presentation resource input");
        return 0;
    }
    memset(presentation, 0, sizeof(*presentation));
    load_palettes(presentation, constants);
    if (!data_decode_rle_tileset(exe + layout->far[1].start,
                                 layout->far[1].end - layout->far[1].start, 2u,
                                 &presentation->cga_tileset, error, error_size) ||
        !data_decode_rle_tileset(exe + layout->far[2].start,
                                  layout->far[2].end - layout->far[2].start, 8u,
                                  &presentation->vga_tileset,
                                  error, error_size) ||
        !data_decode_ega(egadave, egadave_size,
                         &presentation->ega_resources,
                         &presentation->ega_resource_count,
                         error, error_size) ||
        !data_decode_picfile(exe + layout->far[4].start,
                             layout->far[4].end - layout->far[4].start,
                             DATA_MODE_CGA, &presentation->picfiles[DATA_MODE_CGA],
                             error, error_size) ||
        !data_decode_picfile(exe + layout->far[5].start,
                             layout->far[5].end - layout->far[5].start,
                             DATA_MODE_EGA, &presentation->picfiles[DATA_MODE_EGA],
                             error, error_size) ||
        !data_decode_picfile(exe + layout->far[6].start,
                             layout->far[6].end - layout->far[6].start,
                             DATA_MODE_VGA, &presentation->picfiles[DATA_MODE_VGA],
                             error, error_size) ||
        !data_decode_sounds(exe + layout->far[3].start,
                            layout->far[3].end - layout->far[3].start,
                            &presentation->sounds, error, error_size)) {
        data_presentation_free(presentation);
        return 0;
    }
    return 1;
}

void data_tileset_free(struct data_tileset *tileset)
{
    size_t i;
    if (tileset == NULL) {
        return;
    }
    free(tileset->rle_output);
    free(tileset->source_bytes);
    free(tileset->encoder_overread);
    if (tileset->resources != NULL) {
        for (i = 0u; i < tileset->resource_count; ++i) {
            data_image_free(&tileset->resources[i]);
        }
    }
    free(tileset->resources);
    memset(tileset, 0, sizeof(*tileset));
}
