#include "internal.h"

#include <stdlib.h>
#include <string.h>

void data_soundbank_free(struct data_soundbank *sounds)
{
    for (size_t i = 0; i < sounds->sound_count; ++i)
        free(sounds->sounds[i].divisors);
    memset(sounds, 0, sizeof *sounds);
}

int data_decode_sounds(const uint8_t *bank, struct data_soundbank *sounds)
{
    enum { HEADER = 16, ENTRY = 16, END_OF_SOUND = 0xFFFF };
    memset(sounds, 0, sizeof *sounds);
    for (size_t i = 0; i < DATA_SOUND_COUNT; ++i) {
        const uint8_t *entry = bank + HEADER + ENTRY * i;
        const uint8_t *notes = bank + data_u16(entry);
        struct data_sound *sound = &sounds->sounds[sounds->sound_count++];
        sound->id = (uint8_t)(i + 1);
        sound->priority = entry[2];
        sound->rate = entry[3];
        memcpy(sound->name_field, entry + 4, sizeof sound->name_field);
        while (data_u16(notes + 2 * sound->divisor_count) != END_OF_SOUND)
            ++sound->divisor_count;
        if (!sound->divisor_count)
            continue;
        sound->divisors = malloc(sound->divisor_count * sizeof *sound->divisors);
        if (!sound->divisors) {
            data_soundbank_free(sounds);
            return 0;
        }
        for (size_t k = 0; k < sound->divisor_count; ++k)
            sound->divisors[k] = data_u16(notes + 2 * k);
    }
    return 1;
}
