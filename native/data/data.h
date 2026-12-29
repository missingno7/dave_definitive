/* Buffer-only native decoders for the original Dangerous Dave resources. */
#ifndef DAVE_DATA_H
#define DAVE_DATA_H

#include <stddef.h>
#include <stdint.h>

#include "resources.h"

#define DATA_MODE_CGA 0
#define DATA_MODE_EGA 1
#define DATA_MODE_VGA 2
#define DATA_MODE_COUNT 3

#define DATA_LEVEL_COUNT LEVEL_COUNT
#define DATA_SOUND_COUNT 63
#define DATA_PICFILE_PICTURE_COUNT 13
#define DATA_PICFILE_HEADER_BYTES 0x100
#define DATA_FONT_WIDTH 128
#define DATA_FONT_HEIGHT 64

enum data_image_kind {
    DATA_IMAGE_TILE = 0,
    DATA_IMAGE_SPRITE = 1
};

/* Pixel arrays contain one palette index per pixel, row-major. stored_* keeps
 * byte/plane padding that the original blitters read. */
struct data_image {
    uint16_t width;
    uint16_t height;
    uint16_t stored_width;
    uint16_t stored_height;
    uint8_t kind;
    uint8_t *pixels;
    size_t pixel_count;
    uint8_t *unread_tail;
    size_t unread_tail_count;
};

struct data_tileset {
    uint8_t *rle_output;       /* output of the original 0x7ED4 decoder */
    size_t rle_output_size;
    uint8_t *source_bytes;     /* original pre-compression source (codec view) */
    size_t source_size;
    uint8_t *encoder_overread;
    size_t encoder_overread_size;
    size_t rle_input_used;
    struct data_image *resources;
    size_t resource_count;
};

struct data_palette {
    uint8_t rgb[256][3];
    size_t colour_count;
};

struct data_picture {
    struct data_image image;
    char name[8];
};

struct data_picfile {
    uint8_t header[DATA_PICFILE_HEADER_BYTES];
    uint8_t *font_pixels;     /* 16 columns x 8 rows of 8x8 glyphs */
    size_t font_pixel_count;
    struct data_picture *pictures;
    size_t picture_count;
};

struct data_sound {
    uint8_t id;
    uint8_t priority;
    uint8_t rate;
    uint8_t name_field[12];   /* includes editor bytes following the NUL */
    uint16_t *divisors;
    size_t divisor_count;
};

struct data_soundbank {
    uint8_t reserved[8];
    uint32_t bank_size;
    struct data_sound sounds[DATA_SOUND_COUNT];
    size_t sound_count;
    size_t zero_padding;
};

/* Native, named views of the immutable DGROUP tables declared by DAVE.C,
 * CONFIG.C, HARDWARE.C and the semantic inventory. */
struct data_constants {
    int16_t g_jump_dy[47];
    uint8_t g_level_flags[10];
    int16_t g_level_start_x[10];
    int16_t g_level_start_y[10];
    int16_t g_monster_width[8];
    int16_t g_monster_height[8];
    int16_t g_warp_target_level_plus1[10];
    int16_t g_warp_tube_tile[10];
    int16_t g_warp_start_scroll_x[10];
    int16_t g_warp_start_x[10];
    int16_t g_spr_warp_left[3];
    int16_t g_spr_warp_right[3];
    int16_t g_spr_shot_b1[3];
    int16_t g_spr_shot_b0[3];
    int16_t g_spr_jump_left[3];
    int16_t g_spr_jump_right[3];
    int16_t g_mask_jump_left[3];
    int16_t g_mask_jump_right[3];
    int16_t g_tile_digit0[3];
    int16_t g_title_anim_tiles[12];
    int16_t g_status_row_len;
    int16_t g_status_tiles[24];
    int16_t g_pickup_tile_ids[10];
    int16_t g_pickup_points[10];
    int16_t g_tile_climbable[53];
    int16_t g_tile_attr[53];
    int16_t g_spr_dave_front[3];
    int16_t g_mask_dave_front[3];
    int16_t g_spr_meter_label[3];
    int16_t g_spr_meter_bar[3];
    int16_t g_animated_tile_ids[4];
    int16_t g_animated_tile_frames[4];
    int16_t g_sprite_sets[13][3][4];
    int16_t g_level_monster_init[10][10][4];
    int8_t redraw_screen_logo_image[7][10];
    int8_t level_complete_msg_image[3][35];
    uint8_t init_game_once_default_scores_image[5][9];
    uint8_t dave_c_strings[1618];
    int16_t g_panel_rows[4];
    int16_t g_panel_cols[4];
    int8_t g_scan_ascii[128];
    uint8_t config_c_strings[861];
    uint8_t hardware_c_strings[15];
    uint8_t BarPattern[32];
    uint8_t g_vga_palette[768];
};

struct data_presentation {
    struct data_palette palettes[DATA_MODE_COUNT];
    struct data_tileset cga_tileset;
    struct data_tileset vga_tileset;
    struct data_image *ega_resources;
    size_t ega_resource_count;
    struct data_picfile picfiles[DATA_MODE_COUNT];
    struct data_soundbank sounds;
};

struct data_bundle {
    struct resources game;
    struct data_constants constants;
    struct data_presentation presentation;
    uint8_t *unpacked_exe;
    size_t unpacked_exe_size;
};

/* All decoders consume caller-owned byte buffers and perform no file I/O.
 * Outputs that own allocations are released with the matching free function. */
int data_unpack_lzexe(const uint8_t *packed, size_t packed_size,
                      uint8_t **unpacked, size_t *unpacked_size,
                      char *error, size_t error_size);
int data_load_logic(const uint8_t *packed, size_t packed_size,
                    struct resources *game, struct data_soundbank *sounds,
                    char *error, size_t error_size);
void data_soundbank_free(struct data_soundbank *sounds);
int data_load_presentation_resources(const uint8_t *packed, size_t packed_size,
                                     const uint8_t *egadave, size_t egadave_size,
                                     struct data_presentation *presentation,
                                     struct data_constants *constants,
                                     char *error, size_t error_size);
int data_load_all(const uint8_t *packed, size_t packed_size,
                  const uint8_t *egadave, size_t egadave_size,
                  struct data_bundle *bundle,
                  char *error, size_t error_size);

void data_tileset_free(struct data_tileset *tileset);
void data_presentation_free(struct data_presentation *presentation);
void data_bundle_free(struct data_bundle *bundle);

#endif
