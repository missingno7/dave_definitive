#ifndef DAVE_DATA_INTERNAL_H
#define DAVE_DATA_INTERNAL_H

#include "data.h"

#include <stdarg.h>

struct data_far_segment {
    size_t start;
    size_t end;
};

struct data_layout {
    size_t header_size;
    uint16_t dgroup_paragraph;
    struct data_far_segment far[7];
    size_t levels_offset;
};

void data_set_error(char *error, size_t error_size, const char *format, ...);
uint16_t data_u16(const uint8_t *bytes);
uint32_t data_u32(const uint8_t *bytes);
int data_unpack_internal(const uint8_t *packed, size_t packed_size,
                         uint8_t **unpacked, size_t *unpacked_size,
                         char *error, size_t error_size);
int data_prepare_image(const uint8_t *packed, size_t packed_size,
                         uint8_t **exe, size_t *exe_size,
                         struct data_layout *layout,
                         char *error, size_t error_size);
int data_find_layout(const uint8_t *exe, size_t exe_size,
                     struct data_layout *layout,
                     char *error, size_t error_size);
int data_load_constants(const uint8_t *exe, size_t exe_size,
                        uint16_t dgroup_paragraph,
                        struct data_constants *constants,
                        char *error, size_t error_size);
int data_load_game_from_image(const uint8_t *exe, size_t exe_size,
                              const struct data_layout *layout,
                              struct resources *resources,
                              char *error, size_t error_size);
int data_load_presentation_from_image(const uint8_t *exe, size_t exe_size,
                                      const struct data_layout *layout,
                                      const uint8_t *egadave, size_t egadave_size,
                                      struct data_presentation *presentation,
                                      const struct data_constants *constants,
                                      char *error, size_t error_size);

int data_decode_rle_tileset(const uint8_t *segment, size_t segment_size,
                            unsigned bpp, struct data_tileset *tileset,
                            char *error, size_t error_size);
int data_decode_ega(const uint8_t *blob, size_t blob_size,
                    struct data_image **images, size_t *image_count,
                    char *error, size_t error_size);
int data_decode_picfile(const uint8_t *blob, size_t blob_size, unsigned mode,
                        struct data_picfile *picfile,
                        char *error, size_t error_size);
int data_decode_sounds(const uint8_t *blob, size_t blob_size,
                       struct data_soundbank *sounds,
                       char *error, size_t error_size);

void data_image_free(struct data_image *image);
int data_image_allocate(struct data_image *image, uint16_t width, uint16_t height,
                        uint16_t stored_width, uint16_t stored_height,
                        uint8_t kind);

#endif
