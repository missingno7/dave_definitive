#pragma once
#include "simulation.hpp"
#include "page.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <definitive/catalog.hpp>
#include <definitive/palette.hpp>
#include <definitive/scene.hpp>
#include <vector>
#define PRESENT_WIDTH 320
#define PRESENT_HEIGHT 200
#define PRESENT_PIXELS (PRESENT_WIDTH * PRESENT_HEIGHT)
#define PRESENT_SAVE_PIXELS 4096
struct present_image_meta {
    uint16_t width = 0, height = 0, stored_width = 0, stored_height = 0;
    uint8_t kind = 0;
    const uint8_t* pixels = nullptr;
    size_t pixel_count = 0;
};
struct present_saved {
    int x, y, width, height, valid;
    uint8_t mask[PRESENT_SAVE_PIXELS];
    uint8_t pixels[PRESENT_SAVE_PIXELS];
};
struct present {
    const def::IndexedCatalog* catalog = nullptr;
    const data_constants* constants = nullptr;
    std::array<def::Palette, DATA_MODE_COUNT> palettes{};
    std::array<std::vector<present_image_meta>, DATA_MODE_COUNT> images, pictures;
    unsigned mode = 0;
    uint8_t pixels[PRESENT_PIXELS]{};
    int16_t text_x = 0, text_y = 0, text_left = 0, xor_mask = 0;
    int16_t win_x1 = 0, win_y1 = 0, win_x2 = 0, win_y2 = 0;
    int dave_sprite = 0, dave_mask = 0;
    present_saved saved{};
    // VGA background saves can address a different visible row while
    // Dave himself is vertically clipped. Only changed bits affect tiles.
    std::array<uint16_t, 256> vga_save_rows{};
    struct TileChange { unsigned draw; int pixel; uint8_t delta; };
    std::vector<TileChange> tile_changes;
    unsigned draw_index = 0;
    PageArt page;
    bool player_visible = false;
    int player_x = 0, player_y = 0, player_image = 0, player_mask = 0;
};
def::IndexedCatalog import_art(const data_presentation& data);
int present_init(present*, const data_presentation*, const data_constants*, unsigned,
                 const def::IndexedCatalog*);
constexpr int present_shift_mask(unsigned mode) {
    return mode == DATA_MODE_CGA ? 2 : mode == DATA_MODE_EGA ? 6 : 0;
}
int present_sprite_id(const present*, int, int);
int present_apply(present*, const draw_cmd*, const frame_output*);
int present_frame(present*, const frame_output*, unsigned*);
def::IndexedBitmap present_glyph(const present&, unsigned mode, unsigned ch, int xor_mask);
int present_char(present*, int, int, unsigned);
int present_string(present*, const char*);
int present_window(present*, int, int, int, int);
int present_clear_window(present*);
int present_picture(present*, int, int, unsigned);
int present_masked(present*, int, int, int, int);
def::LogicalSize present_size(const present* p, int id);
