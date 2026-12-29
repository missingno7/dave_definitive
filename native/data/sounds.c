#include "internal.h"

#include <stdlib.h>
#include <string.h>

#define SOUND_HEADER_SIZE 0x10u
#define SOUND_ENTRY_SIZE 16u
#define SOUND_TERMINATOR 0xFFFFu

void data_soundbank_free(struct data_soundbank *sounds)
{
    size_t i;
    if (sounds == NULL) {
        return;
    }
    for (i = 0u; i < sounds->sound_count; ++i) {
        free(sounds->sounds[i].divisors);
    }
    memset(sounds, 0, sizeof(*sounds));
}

int data_decode_sounds(const uint8_t *blob, size_t blob_size,
                       struct data_soundbank *sounds,
                       char *error, size_t error_size)
{
    uint32_t total;
    uint16_t first;
    size_t count;
    size_t cursor;
    size_t i;
    if (blob == NULL || sounds == NULL || blob_size < SOUND_HEADER_SIZE ||
        memcmp(blob, "SPK\0", 4u) != 0) {
        data_set_error(error, error_size, "not a valid SPK sound bank");
        return 0;
    }
    total = data_u32(blob + 4u);
    first = data_u16(blob + SOUND_HEADER_SIZE);
    if (total < SOUND_HEADER_SIZE || (size_t)total > blob_size ||
        (size_t)first < SOUND_HEADER_SIZE ||
        ((size_t)first - SOUND_HEADER_SIZE) % SOUND_ENTRY_SIZE != 0u) {
        data_set_error(error, error_size, "SPK header lengths are invalid");
        return 0;
    }
    count = ((size_t)first - SOUND_HEADER_SIZE) / SOUND_ENTRY_SIZE;
    if (count != DATA_SOUND_COUNT || (size_t)first > (size_t)total) {
        data_set_error(error, error_size, "SPK directory has %zu entries", count);
        return 0;
    }
    memset(sounds, 0, sizeof(*sounds));
    sounds->bank_size = total;
    sounds->sound_count = count;
    memcpy(sounds->reserved, blob + 8u, sizeof(sounds->reserved));
    cursor = (size_t)first;
    for (i = 0u; i < count; ++i) {
        size_t entry = SOUND_HEADER_SIZE + SOUND_ENTRY_SIZE * i;
        uint16_t offset = data_u16(blob + entry);
        size_t scan;
        size_t divisor_count = 0u;
        struct data_sound *sound = &sounds->sounds[i];
        if ((size_t)offset != cursor) {
            data_set_error(error, error_size, "SPK sound %zu is not contiguous", i + 1u);
            data_soundbank_free(sounds);
            return 0;
        }
        sound->id = (uint8_t)(i + 1u);
        sound->priority = blob[entry + 2u];
        sound->rate = blob[entry + 3u];
        memcpy(sound->name_field, blob + entry + 4u, sizeof(sound->name_field));
        scan = cursor;
        for (;;) {
            uint16_t word;
            if (scan > (size_t)total || (size_t)total - scan < 2u) {
                data_set_error(error, error_size, "SPK sound %zu has no terminator", i + 1u);
                data_soundbank_free(sounds);
                return 0;
            }
            word = data_u16(blob + scan);
            scan += 2u;
            if (word == SOUND_TERMINATOR) {
                break;
            }
            divisor_count += 1u;
        }
        if (divisor_count != 0u) {
            sound->divisors = (uint16_t *)malloc(divisor_count * sizeof(*sound->divisors));
            if (sound->divisors == NULL) {
                data_set_error(error, error_size, "out of memory decoding SPK sound %zu", i + 1u);
                data_soundbank_free(sounds);
                return 0;
            }
            {
                size_t k;
                size_t at = cursor;
                for (k = 0u; k < divisor_count; ++k) {
                    sound->divisors[k] = data_u16(blob + at);
                    at += 2u;
                }
            }
        }
        sound->divisor_count = divisor_count;
        cursor = scan;
    }
    if (cursor != (size_t)total) {
        data_set_error(error, error_size, "SPK data ends at 0x%zX, bank length is 0x%X",
                       cursor, total);
        data_soundbank_free(sounds);
        return 0;
    }
    sounds->zero_padding = blob_size - (size_t)total;
    for (i = (size_t)total; i < blob_size; ++i) {
        if (blob[i] != 0u) {
            data_set_error(error, error_size, "SPK segment padding is not zero");
            data_soundbank_free(sounds);
            return 0;
        }
    }
    return 1;
}
