#ifndef DAVE_DATA_INTERNAL_H
#define DAVE_DATA_INTERNAL_H

#include "data.h"

/* The program image is DAVE.EXE unpacked and without its header. Only the one
 * known image is accepted, so every table has a fixed place in it. */
#define IMAGE_BYTES 0x2A130u
enum {
    IMAGE_VGA_ROWS = 0x0817A,
    IMAGE_DEMOS = 0x0B310,
    IMAGE_CGA_TILESET = 0x0C420,
    IMAGE_VGA_TILESET = 0x11EF0,
    IMAGE_SOUNDS = 0x1C2E0,
    IMAGE_CGA_PICTURES = 0x1D580,
    IMAGE_EGA_PICTURES = 0x1E840,
    IMAGE_VGA_PICTURES = 0x20CC0,
    IMAGE_DATA = 0x254D0,            /* the data segment */
    IMAGE_LEVELS = IMAGE_DATA + 0x173A
};

void data_set_error(char *error, size_t error_size, const char *message);
uint16_t data_u16(const uint8_t *bytes);
int16_t data_i16(const uint8_t *bytes);
uint32_t data_u32(const uint8_t *bytes);

/* Unpacks an LZEXE 0.91 program into IMAGE_BYTES. */
int data_unpack(const uint8_t *packed, size_t packed_size, uint8_t *image);
/* The image of a packed or unpacked DAVE.EXE, to be freed by the caller. */
uint8_t *data_program_image(const uint8_t *file, size_t file_size, char *error, size_t error_size);

void data_load_rules(const uint8_t *image, struct resources *resources);
void data_load_constants(const uint8_t *image, struct data_constants *constants);

/* These fail only without memory, and the EGA decoder also on a damaged file. */
int data_decode_rle_tileset(const uint8_t *segment, unsigned bpp, struct data_tileset *tileset);
int data_decode_ega(const uint8_t *file, size_t file_size,
                    struct data_image **images, size_t *image_count);
int data_decode_picfile(const uint8_t *file, unsigned mode, struct data_picfile *picfile);
int data_decode_sounds(const uint8_t *bank, struct data_soundbank *sounds);

#endif
