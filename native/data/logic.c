#include "internal.h"

#include <stdlib.h>
#include <string.h>

int data_prepare_image(const uint8_t *packed, size_t packed_size,
                         uint8_t **exe, size_t *exe_size,
                         struct data_layout *layout,
                         char *error, size_t error_size)
{
    if (!data_unpack_internal(packed, packed_size, exe, exe_size, error, error_size)) {
        return 0;
    }
    if (!data_find_layout(*exe, *exe_size, layout, error, error_size)) {
        free(*exe);
        *exe = NULL;
        *exe_size = 0u;
        return 0;
    }
    return 1;
}

int data_load_logic(const uint8_t *packed, size_t packed_size,
                    struct resources *game, struct data_soundbank *sounds,
                    char *error, size_t error_size)
{
    uint8_t *exe = NULL;
    size_t size = 0;
    struct data_layout layout;
    int ok = 0;
    if (!game || !sounds) {
        data_set_error(error, error_size, "missing game resources or sound bank");
        return 0;
    }
    memset(sounds, 0, sizeof(*sounds));
    if (!data_prepare_image(packed, packed_size, &exe, &size, &layout, error, error_size))
        return 0;
    if (layout.far[3].end > size || layout.far[3].start > layout.far[3].end) {
        data_set_error(error, error_size, "sound bank segment is outside the executable");
    } else {
        ok = data_load_game_from_image(exe, size, &layout, game, error, error_size) &&
             data_decode_sounds(exe + layout.far[3].start,
                                layout.far[3].end - layout.far[3].start,
                                sounds, error, error_size);
    }
    free(exe);
    return ok;
}
