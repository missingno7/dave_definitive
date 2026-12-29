#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LZEXE_RELOC_OFFSET 0x158u
#define LZEXE_OUTPUT_LIMIT (32u * 1024u * 1024u)

struct byte_cursor {
    const uint8_t *bytes;
    size_t size;
    size_t position;
};

struct bit_reader {
    struct byte_cursor cursor;
    uint16_t bits;
    unsigned remaining;
};

struct relocation {
    uint16_t offset;
    uint16_t segment;
};

static int read_u8(struct byte_cursor *cursor, uint8_t *value)
{
    if (cursor->position >= cursor->size) {
        return 0;
    }
    *value = cursor->bytes[cursor->position];
    cursor->position += 1u;
    return 1;
}

static int read_u16(struct byte_cursor *cursor, uint16_t *value)
{
    if (cursor->position > cursor->size || cursor->size - cursor->position < 2u) {
        return 0;
    }
    *value = data_u16(cursor->bytes + cursor->position);
    cursor->position += 2u;
    return 1;
}

static int next_bit(struct bit_reader *reader, unsigned *bit)
{
    if (reader->remaining == 0u) {
        if (!read_u16(&reader->cursor, &reader->bits)) {
            return 0;
        }
        reader->remaining = 16u;
    }
    *bit = (unsigned)(reader->bits & 1u);
    reader->remaining -= 1u;
    if (reader->remaining == 0u) {
        if (!read_u16(&reader->cursor, &reader->bits)) {
            return 0;
        }
        reader->remaining = 16u;
    } else {
        reader->bits >>= 1;
    }
    return 1;
}

static int append_byte(uint8_t **bytes, size_t *length, size_t *capacity,
                       uint8_t value)
{
    if (*length >= LZEXE_OUTPUT_LIMIT) {
        return 0;
    }
    if (*length == *capacity) {
        size_t next = (*capacity == 0u) ? 8192u : (*capacity * 2u);
        uint8_t *grown;
        if (next > LZEXE_OUTPUT_LIMIT) {
            next = LZEXE_OUTPUT_LIMIT;
        }
        if (next <= *capacity) {
            return 0;
        }
        grown = (uint8_t *)realloc(*bytes, next);
        if (grown == NULL) {
            return 0;
        }
        *bytes = grown;
        *capacity = next;
    }
    (*bytes)[*length] = value;
    *length += 1u;
    return 1;
}

static int append_match(uint8_t **bytes, size_t *length, size_t *capacity,
                        int32_t distance, size_t count)
{
    size_t i;
    for (i = 0u; i < count; ++i) {
        int64_t source = (int64_t)(*length) + (int64_t)distance;
        uint8_t value;
        if (source < 0 || (uint64_t)source >= (uint64_t)(*length)) {
            return 0;
        }
        value = (*bytes)[(size_t)source];
        if (!append_byte(bytes, length, capacity, value)) {
            return 0;
        }
    }
    return 1;
}

static int decompress_payload(const uint8_t *packed, size_t packed_size,
                              size_t start, uint8_t **output,
                              size_t *output_size)
{
    struct bit_reader bits;
    uint8_t *decoded = NULL;
    size_t length = 0u;
    size_t capacity = 0u;
    uint16_t initial;

    if (start > packed_size) {
        return 0;
    }
    bits.cursor.bytes = packed;
    bits.cursor.size = packed_size;
    bits.cursor.position = start;
    bits.bits = 0u;
    bits.remaining = 0u;
    if (!read_u16(&bits.cursor, &initial)) {
        return 0;
    }
    bits.bits = initial;
    bits.remaining = 16u;

    for (;;) {
        unsigned tag;
        if (!next_bit(&bits, &tag)) {
            free(decoded);
            return 0;
        }
        if (tag != 0u) {
            uint8_t literal;
            if (!read_u8(&bits.cursor, &literal) ||
                !append_byte(&decoded, &length, &capacity, literal)) {
                free(decoded);
                return 0;
            }
            continue;
        }
        if (!next_bit(&bits, &tag)) {
            free(decoded);
            return 0;
        }
        if (tag == 0u) {
            unsigned hi;
            unsigned lo;
            uint8_t distance_byte;
            size_t match_length;
            if (!next_bit(&bits, &hi) || !next_bit(&bits, &lo) ||
                !read_u8(&bits.cursor, &distance_byte)) {
                free(decoded);
                return 0;
            }
            match_length = (size_t)((hi << 1) | lo) + 2u;
            if (!append_match(&decoded, &length, &capacity,
                              (int32_t)distance_byte - 256, match_length)) {
                free(decoded);
                return 0;
            }
        } else {
            uint8_t b1;
            uint8_t b2;
            uint32_t encoded_distance;
            int32_t distance;
            size_t match_length;
            if (!read_u8(&bits.cursor, &b1) || !read_u8(&bits.cursor, &b2)) {
                free(decoded);
                return 0;
            }
            encoded_distance = (uint32_t)b1 |
                ((uint32_t)(b2 & 0xF8u) << 5) | 0xE000u;
            distance = (encoded_distance >= 0x8000u)
                ? (int32_t)encoded_distance - 0x10000 : (int32_t)encoded_distance;
            match_length = (size_t)(b2 & 7u) + 2u;
            if (match_length == 2u) {
                uint8_t extra;
                if (!read_u8(&bits.cursor, &extra)) {
                    free(decoded);
                    return 0;
                }
                if (extra == 0u) {
                    break;
                }
                if (extra == 1u) {
                    continue;
                }
                match_length = (size_t)extra + 1u;
            }
            if (!append_match(&decoded, &length, &capacity, distance, match_length)) {
                free(decoded);
                return 0;
            }
        }
    }

    *output = decoded;
    *output_size = length;
    return 1;
}

static int append_relocation(struct relocation **relocations, size_t *count,
                              size_t *capacity, uint16_t offset, uint16_t segment)
{
    if (*count == *capacity) {
        size_t next = (*capacity == 0u) ? 32u : (*capacity * 2u);
        struct relocation *grown = (struct relocation *)realloc(
            *relocations, next * sizeof(**relocations));
        if (grown == NULL) {
            return 0;
        }
        *relocations = grown;
        *capacity = next;
    }
    (*relocations)[*count].offset = offset;
    (*relocations)[*count].segment = segment;
    *count += 1u;
    return 1;
}

static int decode_relocations(const uint8_t *packed, size_t packed_size,
                              size_t table_offset, struct relocation **relocations,
                              size_t *relocation_count)
{
    struct byte_cursor cursor = {packed, packed_size, table_offset};
    struct relocation *items = NULL;
    size_t count = 0u;
    size_t capacity = 0u;
    uint16_t rel_off = 0u;
    uint16_t rel_seg = 0u;

    for (;;) {
        uint8_t byte_delta;
        uint32_t delta;
        if (!read_u8(&cursor, &byte_delta)) {
            free(items);
            return 0;
        }
        delta = byte_delta;
        if (delta == 0u) {
            uint16_t word_delta;
            if (!read_u16(&cursor, &word_delta)) {
                free(items);
                return 0;
            }
            delta = word_delta;
            if (delta == 0u) {
                rel_seg = (uint16_t)(rel_seg + 0x0FFFu);
                continue;
            }
            if (delta == 1u) {
                break;
            }
        }
        rel_off = (uint16_t)(rel_off + (uint16_t)delta);
        rel_seg = (uint16_t)(rel_seg + (rel_off >> 4));
        rel_off &= 0x000Fu;
        if (!append_relocation(&items, &count, &capacity, rel_off, rel_seg)) {
            free(items);
            return 0;
        }
    }
    *relocations = items;
    *relocation_count = count;
    return 1;
}

uint16_t data_u16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

uint32_t data_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

void data_set_error(char *error, size_t error_size, const char *format, ...)
{
    va_list args;
    if (error == NULL || error_size == 0u) {
        return;
    }
    va_start(args, format);
    (void)vsnprintf(error, error_size, format, args);
    va_end(args);
}

int data_unpack_internal(const uint8_t *packed, size_t packed_size,
                         uint8_t **unpacked, size_t *unpacked_size,
                         char *error, size_t error_size)
{
    uint16_t header[16];
    uint16_t info[8];
    struct relocation *relocations = NULL;
    size_t relocation_count = 0u;
    uint8_t *decoded = NULL;
    size_t decoded_size = 0u;
    uint8_t *result = NULL;
    size_t result_size;
    size_t i;
    size_t stub_base;
    size_t compressed_start;
    size_t table_offset;
    size_t reloc_bytes;
    size_t header_unpadded;
    size_t padding;
    size_t header_size;
    size_t total_size;
    uint16_t new_header[14];
    uint16_t new_minalloc;
    uint16_t new_maxalloc;

    if (packed == NULL || unpacked == NULL || unpacked_size == NULL || packed_size < 32u) {
        data_set_error(error, error_size, "packed executable is shorter than an MZ header");
        return 0;
    }
    if (!((packed[0] == 'M' && packed[1] == 'Z') ||
          (packed[0] == 'Z' && packed[1] == 'M')) ||
        memcmp(packed + 0x1Cu, "LZ91", 4u) != 0) {
        data_set_error(error, error_size, "not an LZEXE 0.91 executable");
        return 0;
    }
    for (i = 0u; i < 16u; ++i) {
        header[i] = data_u16(packed + 2u * i);
    }
    if (header[0x0Du] != 0u || header[0x0Cu] != 0x1Cu) {
        data_set_error(error, error_size, "unsupported LZEXE MZ header");
        return 0;
    }
    stub_base = ((size_t)header[0x04] + (size_t)header[0x0B]) * 16u;
    if (stub_base > packed_size || packed_size - stub_base < 16u) {
        data_set_error(error, error_size, "LZEXE info block is outside the input buffer");
        return 0;
    }
    for (i = 0u; i < 8u; ++i) {
        info[i] = data_u16(packed + stub_base + 2u * i);
    }
    compressed_start = stub_base;
    if ((size_t)info[4] * 16u > compressed_start) {
        data_set_error(error, error_size, "LZEXE compressed stream starts before the file");
        return 0;
    }
    compressed_start -= (size_t)info[4] * 16u;
    if (stub_base > SIZE_MAX - LZEXE_RELOC_OFFSET) {
        data_set_error(error, error_size, "LZEXE relocation offset overflow");
        return 0;
    }
    table_offset = stub_base + LZEXE_RELOC_OFFSET;
    if (!decode_relocations(packed, packed_size, table_offset,
                            &relocations, &relocation_count)) {
        data_set_error(error, error_size, "invalid LZEXE relocation stream");
        return 0;
    }
    if (!decompress_payload(packed, packed_size, compressed_start,
                            &decoded, &decoded_size)) {
        free(relocations);
        data_set_error(error, error_size, "invalid LZEXE compressed payload");
        return 0;
    }
    if (relocation_count > 0xFFFFu || relocation_count > (SIZE_MAX - 28u) / 4u) {
        free(relocations);
        free(decoded);
        data_set_error(error, error_size, "LZEXE relocation table is too large");
        return 0;
    }
    reloc_bytes = relocation_count * 4u;
    header_unpadded = 28u + reloc_bytes;
    padding = (512u - (header_unpadded & 511u)) & 511u;
    header_size = header_unpadded + padding;
    if (decoded_size > SIZE_MAX - header_size) {
        free(relocations);
        free(decoded);
        data_set_error(error, error_size, "unpacked executable size overflow");
        return 0;
    }
    total_size = header_size + decoded_size;
    result_size = total_size;
    result = (uint8_t *)calloc(result_size, 1u);
    if (result == NULL) {
        free(relocations);
        free(decoded);
        data_set_error(error, error_size, "out of memory rebuilding MZ image");
        return 0;
    }
    memcpy(new_header, header, sizeof(new_header));
    new_header[1] = (uint16_t)(total_size & 511u);
    new_header[2] = (uint16_t)((total_size + 511u) >> 9);
    new_header[3] = (uint16_t)relocation_count;
    new_header[4] = (uint16_t)(header_size / 16u);
    new_minalloc = header[5];
    new_maxalloc = header[6];
    if (new_maxalloc != 0u) {
        uint32_t adjustment = (uint32_t)info[5] +
            (((uint32_t)info[6] + 15u) >> 4) + 9u;
        uint16_t difference;
        new_minalloc = (uint16_t)((uint32_t)new_minalloc - adjustment);
        difference = (uint16_t)(header[5] - new_minalloc);
        if (new_maxalloc != 0xFFFFu) {
            new_maxalloc = (uint16_t)(new_maxalloc - difference);
        }
    }
    new_header[5] = new_minalloc;
    new_header[6] = new_maxalloc;
    new_header[7] = info[3];
    new_header[8] = info[2];
    new_header[10] = info[0];
    new_header[11] = info[1];
    new_header[12] = 0x1Cu;
    new_header[13] = 0u;
    for (i = 0u; i < 14u; ++i) {
        result[2u * i] = (uint8_t)(new_header[i] & 0xFFu);
        result[2u * i + 1u] = (uint8_t)(new_header[i] >> 8);
    }
    for (i = 0u; i < relocation_count; ++i) {
        size_t at = 28u + 4u * i;
        result[at] = (uint8_t)(relocations[i].offset & 0xFFu);
        result[at + 1u] = (uint8_t)(relocations[i].offset >> 8);
        result[at + 2u] = (uint8_t)(relocations[i].segment & 0xFFu);
        result[at + 3u] = (uint8_t)(relocations[i].segment >> 8);
    }
    memcpy(result + header_size, decoded, decoded_size);
    free(relocations);
    free(decoded);
    *unpacked = result;
    *unpacked_size = result_size;
    return 1;
}

int data_unpack_lzexe(const uint8_t *packed, size_t packed_size,
                      uint8_t **unpacked, size_t *unpacked_size,
                      char *error, size_t error_size)
{
    return data_unpack_internal(packed, packed_size, unpacked, unpacked_size,
                                error, error_size);
}
