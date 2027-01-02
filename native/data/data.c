#include "internal.h"

#include <stdlib.h>
#include <string.h>

static void load_palettes(struct data_presentation *presentation, const struct data_constants *constants)
{
    static const uint8_t cga[4][3] = {
        {0x00, 0x00, 0x00}, {0x55, 0xFF, 0xFF}, {0xFF, 0x55, 0xFF}, {0xFF, 0xFF, 0xFF}
    };
    static const uint8_t ega[16][3] = {
        {0x00, 0x00, 0x00}, {0x00, 0x00, 0xAA}, {0x00, 0xAA, 0x00}, {0x00, 0xAA, 0xAA},
        {0xAA, 0x00, 0x00}, {0xAA, 0x00, 0xAA}, {0xAA, 0x55, 0x00}, {0xAA, 0xAA, 0xAA},
        {0x55, 0x55, 0x55}, {0x55, 0x55, 0xFF}, {0x55, 0xFF, 0x55}, {0x55, 0xFF, 0xFF},
        {0xFF, 0x55, 0x55}, {0xFF, 0x55, 0xFF}, {0xFF, 0xFF, 0x55}, {0xFF, 0xFF, 0xFF}
    };
    memcpy(presentation->palettes[DATA_MODE_CGA].rgb, cga, sizeof cga);
    memcpy(presentation->palettes[DATA_MODE_EGA].rgb, ega, sizeof ega);
    memcpy(presentation->palettes[DATA_MODE_VGA].rgb, constants->g_vga_palette, sizeof constants->g_vga_palette);
}

int data_load_all(const uint8_t *exe, size_t exe_size,
                  const uint8_t *egadave, size_t egadave_size,
                  struct data_bundle *bundle,
                  char *error, size_t error_size)
{
    memset(bundle, 0, sizeof *bundle);
    uint8_t *image = data_program_image(exe, exe_size, error, error_size);
    if (!image)
        return 0;
    struct data_presentation *presentation = &bundle->presentation;
    data_load_rules(image, &bundle->game);
    data_load_constants(image, &bundle->constants);
    load_palettes(presentation, &bundle->constants);
    const int loaded =
        data_decode_rle_tileset(image + IMAGE_CGA_TILESET, 2, &presentation->cga_tileset) &&
        data_decode_rle_tileset(image + IMAGE_VGA_TILESET, 8, &presentation->vga_tileset) &&
        data_decode_picfile(image + IMAGE_CGA_PICTURES, DATA_MODE_CGA, &presentation->picfiles[DATA_MODE_CGA]) &&
        data_decode_picfile(image + IMAGE_EGA_PICTURES, DATA_MODE_EGA, &presentation->picfiles[DATA_MODE_EGA]) &&
        data_decode_picfile(image + IMAGE_VGA_PICTURES, DATA_MODE_VGA, &presentation->picfiles[DATA_MODE_VGA]) &&
        data_decode_sounds(image + IMAGE_SOUNDS, &presentation->sounds);
    free(image);
    const int complete = loaded && data_decode_ega(egadave, egadave_size, &presentation->ega_resources,
                                                   &presentation->ega_resource_count);
    if (!complete) {
        data_set_error(error, error_size, loaded ? "EGADAVE.DAV is damaged." :
                                                   "Could not load the game data into memory.");
        data_bundle_free(bundle);
    }
    return complete;
}

static void free_images(struct data_image *images, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        free(images[i].pixels);
    free(images);
}

void data_tileset_free(struct data_tileset *tileset)
{
    free_images(tileset->resources, tileset->resource_count);
    memset(tileset, 0, sizeof *tileset);
}

void data_presentation_free(struct data_presentation *presentation)
{
    data_tileset_free(&presentation->cga_tileset);
    data_tileset_free(&presentation->vga_tileset);
    free_images(presentation->ega_resources, presentation->ega_resource_count);
    for (int mode = 0; mode < DATA_MODE_COUNT; ++mode) {
        struct data_picfile *picfile = &presentation->picfiles[mode];
        free(picfile->font_pixels);
        for (size_t i = 0; picfile->pictures && i < picfile->picture_count; ++i)
            free(picfile->pictures[i].image.pixels);
        free(picfile->pictures);
    }
    data_soundbank_free(&presentation->sounds);
    memset(presentation, 0, sizeof *presentation);
}

void data_bundle_free(struct data_bundle *bundle)
{
    data_presentation_free(&bundle->presentation);
    memset(bundle, 0, sizeof *bundle);
}
