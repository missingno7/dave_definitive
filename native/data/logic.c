#include "internal.h"

#include <definitive/sha256.h>
#include <stdlib.h>
#include <string.h>

int data_prepare_image(const uint8_t *input, size_t input_size,
                         uint8_t **exe, size_t *exe_size,
                         struct data_layout *layout,
                         char *error, size_t error_size)
{
    static const uint8_t expected[] = {
        0x1a, 0x3d, 0xbe, 0x5d, 0x08, 0xb4, 0x24, 0x4e, 0x06, 0x79, 0x18, 0x31, 0x84, 0x72, 0xac, 0xcc,
        0x00, 0x97, 0x66, 0x36, 0x8c, 0x61, 0x0d, 0x3f, 0xca, 0x09, 0xf8, 0x99, 0xca, 0x68, 0xa3, 0xd7
    };
    const uint8_t *image = input;
    size_t size = input_size;
    uint8_t digest[32];
    *exe = NULL;
    *exe_size = 0u;
    if (!input || input_size < 32u)
        goto unsupported;
    if (memcmp(input + 0x1cu, "LZ91", 4u) == 0) {
        if (!data_unpack_internal(input, input_size, exe, &size, NULL, 0))
            goto unsupported;
        image = *exe;
    }
    if (size < 28u)
        goto unsupported;
    const size_t header_size = 16u * data_u16(image + 8u);
    const size_t reloc_table = data_u16(image + 24u);
    const size_t reloc_bytes = 4u * data_u16(image + 6u);
    const unsigned pages = data_u16(image + 4u);
    const unsigned tail = data_u16(image + 2u);
    if (header_size > size || reloc_table < 28u || reloc_table > header_size ||
        reloc_bytes > header_size - reloc_table || pages == 0 || tail >= 512u ||
        (pages - 1u) * 512u + (tail ? tail : 512u) != size ||
        data_u16(image + 26u) != 0u)
        goto unsupported;
    def_sha256(image + header_size, size - header_size, digest);
    if (memcmp(digest, expected, sizeof digest) != 0 ||
        !data_find_layout(image, size, layout, NULL, 0))
        goto unsupported;
    if (!*exe) {
        *exe = malloc(size);
        if (!*exe) {
            data_set_error(error, error_size, "Could not load DAVE.EXE into memory.");
            return 0;
        }
        memcpy(*exe, image, size);
    }
    *exe_size = size;
    return 1;

unsupported:
    free(*exe);
    *exe = NULL;
    data_set_error(error, error_size, "DAVE.EXE does not contain a supported Dave program.");
    return 0;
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
