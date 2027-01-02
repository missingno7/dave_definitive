#include "internal.h"

#include <definitive/sha256.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint16_t data_u16(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | bytes[1] << 8);
}

int16_t data_i16(const uint8_t *bytes)
{
    const int value = data_u16(bytes);
    return (int16_t)(value <= INT16_MAX ? value : value - 65536);
}

uint32_t data_u32(const uint8_t *bytes)
{
    return data_u16(bytes) | (uint32_t)data_u16(bytes + 2) << 16;
}

void data_set_error(char *error, size_t error_size, const char *message)
{
    if (error && error_size)
        (void)snprintf(error, error_size, "%s", message);
}

uint8_t *data_program_image(const uint8_t *file, size_t file_size, char *error, size_t error_size)
{
    static const uint8_t expected[32] = {
        0x1a, 0x3d, 0xbe, 0x5d, 0x08, 0xb4, 0x24, 0x4e, 0x06, 0x79, 0x18, 0x31, 0x84, 0x72, 0xac, 0xcc,
        0x00, 0x97, 0x66, 0x36, 0x8c, 0x61, 0x0d, 0x3f, 0xca, 0x09, 0xf8, 0x99, 0xca, 0x68, 0xa3, 0xd7
    };
    uint8_t *image = calloc(IMAGE_BYTES, 1);
    if (!image) {
        data_set_error(error, error_size, "Could not load DAVE.EXE into memory.");
        return NULL;
    }
    /* An unpacked program ends with the image. */
    int found = 0;
    if (file_size >= IMAGE_BYTES) {
        memcpy(image, file + (file_size - IMAGE_BYTES), IMAGE_BYTES);
        found = 1;
    } else {
        found = data_unpack(file, file_size, image);
    }
    uint8_t digest[32];
    def_sha256(image, IMAGE_BYTES, digest);
    if (found && memcmp(digest, expected, sizeof digest) == 0)
        return image;
    free(image);
    data_set_error(error, error_size, "DAVE.EXE does not contain a supported Dave program.");
    return NULL;
}

int data_load_logic(const uint8_t *exe, size_t exe_size,
                    struct resources *game, struct data_soundbank *sounds,
                    char *error, size_t error_size)
{
    uint8_t *image = data_program_image(exe, exe_size, error, error_size);
    if (!image)
        return 0;
    data_load_rules(image, game);
    const int ok = data_decode_sounds(image + IMAGE_SOUNDS, sounds);
    if (!ok)
        data_set_error(error, error_size, "Could not load the sounds into memory.");
    free(image);
    return ok;
}
