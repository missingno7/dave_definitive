#include "internal.h"

#include <stdlib.h>
#include <string.h>

int data_load_presentation_resources(const uint8_t *packed, size_t packed_size,
                                     const uint8_t *egadave, size_t egadave_size,
                                     struct data_presentation *presentation,
                                     struct data_constants *constants,
                                     char *error, size_t error_size)
{
    uint8_t *exe = NULL;
    size_t exe_size = 0u;
    struct data_layout layout;
    int ok;
    if (presentation == NULL || constants == NULL) {
        data_set_error(error, error_size, "presentation output or constants output is null");
        return 0;
    }
    if (!data_prepare_image(packed, packed_size, &exe, &exe_size, &layout,
                       error, error_size)) {
        return 0;
    }
    if (!data_load_constants(exe, exe_size, layout.dgroup_paragraph,
                             constants, error, error_size)) {
        free(exe);
        return 0;
    }
    ok = data_load_presentation_from_image(exe, exe_size, &layout, egadave,
                                           egadave_size, presentation, constants,
                                           error, error_size);
    free(exe);
    return ok;
}

int data_load_all(const uint8_t *packed, size_t packed_size,
                  const uint8_t *egadave, size_t egadave_size,
                  struct data_bundle *bundle,
                  char *error, size_t error_size)
{
    struct data_layout layout;
    if (bundle == NULL) {
        data_set_error(error, error_size, "data bundle destination is null");
        return 0;
    }
    memset(bundle, 0, sizeof(*bundle));
    if (!data_prepare_image(packed, packed_size, &bundle->unpacked_exe,
                       &bundle->unpacked_exe_size, &layout, error, error_size)) {
        return 0;
    }
    if (!data_load_game_from_image(bundle->unpacked_exe, bundle->unpacked_exe_size,
                                   &layout, &bundle->game, error, error_size) ||
        !data_load_constants(bundle->unpacked_exe, bundle->unpacked_exe_size,
                             layout.dgroup_paragraph, &bundle->constants,
                             error, error_size) ||
        !data_load_presentation_from_image(bundle->unpacked_exe,
                                           bundle->unpacked_exe_size, &layout,
                                           egadave, egadave_size,
                                           &bundle->presentation,
                                           &bundle->constants,
                                           error, error_size)) {
        data_bundle_free(bundle);
        return 0;
    }
    return 1;
}

void data_presentation_free(struct data_presentation *presentation)
{
    size_t i;
    if (presentation == NULL) {
        return;
    }
    data_tileset_free(&presentation->cga_tileset);
    data_tileset_free(&presentation->vga_tileset);
    if (presentation->ega_resources != NULL) {
        for (i = 0u; i < presentation->ega_resource_count; ++i) {
            data_image_free(&presentation->ega_resources[i]);
        }
    }
    free(presentation->ega_resources);
    for (i = 0u; i < DATA_MODE_COUNT; ++i) {
        size_t j;
        free(presentation->picfiles[i].font_pixels);
        if (presentation->picfiles[i].pictures != NULL) {
            for (j = 0u; j < presentation->picfiles[i].picture_count; ++j) {
                data_image_free(&presentation->picfiles[i].pictures[j].image);
            }
        }
        free(presentation->picfiles[i].pictures);
    }
    data_soundbank_free(&presentation->sounds);
    memset(presentation, 0, sizeof(*presentation));
}

void data_bundle_free(struct data_bundle *bundle)
{
    if (bundle == NULL) {
        return;
    }
    data_presentation_free(&bundle->presentation);
    free(bundle->unpacked_exe);
    memset(bundle, 0, sizeof(*bundle));
}
