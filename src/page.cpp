#include "page.hpp"
#include "present.h"
#include <algorithm>
#include <stdexcept>

namespace {
using Kind = PageArt::Kind;
using Key = std::uint64_t;
Kind kind_of(Key asset) { return Kind(asset >> 56); }

// Each screen cell has a stable slot. The most recent write is on top.
// Repeating the same status XOR at the same position removes that part.
void put(def::SceneSample& layer, unsigned slot, Key asset, int x, int y, int w, int h, bool toggle = false) {
    auto& objects = layer.objects;
    auto it = std::ranges::find_if(objects, [slot](const auto& obj) { return obj.id.slot == slot; });
    if (it != objects.end()) {
        const bool erased = toggle && it->asset == asset;
        objects.erase(it);
        if (erased)
            return;
    }
    objects.push_back({{slot, layer.epoch}, asset, {double(w), double(h)}, {double(x), double(y)}});
}
} // namespace

Key PageArt::key(Kind kind, unsigned mode, unsigned id) {
    return (Key(kind) << 56) | (Key(mode) << 32) | id;
}

void PageArt::reset() {
    window = false;
    ++epoch;
    for (auto* layer : {&hud, &tiles, &overlay}) {
        layer->epoch = epoch;
        layer->objects.clear();
    }
}

void PageArt::status(const present& p, int set, int frame, int id, int x, int y) {
    const auto& im = p.images.at(p.mode).at(id);
    const bool warp = set == SPRITE_WARP_LEFT || set == SPRITE_WARP_RIGHT;
    const bool bar = set == SPRITE_METER_BAR;
    const auto kind = warp ? Kind::Warp : bar ? Kind::Fuel : Kind::Status;
    // The pre-shifted bar variants all encode the same two lit columns.
    const auto slot = 2000u + unsigned(set) * 4096 + unsigned(frame) * 400 + unsigned(x);
    put(warp ? tiles : hud, slot, key(kind, p.mode, id), x, y, bar ? 2 : im.stored_width, im.height, true);
}

void PageArt::digit(const present& p, int id, int x, int y) {
    const auto& im = p.images.at(p.mode).at(id);
    put(hud, 3000 + x, key(Kind::Digit, p.mode, id), x, y, im.stored_width, im.height);
}

void PageArt::borders(unsigned mode) {
    for (int y : {12, 167})
        put(hud, 4000 + y, key(Kind::Border, mode), 0, y, 320, 2);
}

void PageArt::tile(unsigned mode, int col, int row, int id) {
    // The warp signs last only until the next blank_view. Remove both
    // when the first row of the wipe starts, even with transparent HD tiles.
    if (!window && col == 0 && row == 0 && id == 0)
        std::erase_if(tiles.objects, [](const auto& part) { return kind_of(part.asset) == Kind::Warp; });
    if (unsigned(col) < VIEW_COLUMNS && unsigned(row) < LEVEL_ROWS)
        // Help inserts tiles after the text window and its two masked sprites.
        put(window ? overlay : tiles, 5000 + row * VIEW_COLUMNS + col, (Key(mode) << 16) | std::uint8_t(id),
            col * 16, (row + 1) * 16, 16, 16);
}

void PageArt::glyph(unsigned mode, int x, int y, unsigned ch, bool inverse) {
    const int cell = y * 40 + x;
    if (cell >= 0 && cell < 1000)
        put(overlay, 6000 + cell, key(Kind::Glyph, mode, ch + (inverse ? 128 : 0)),
            cell % 40 * 8, cell / 40 * 8, 8, 8);
}

void PageArt::picture(const present& p, unsigned id, int x, int y, bool title) {
    const auto& im = title ? p.images.at(p.mode).at(id) : p.pictures.at(p.mode).at(id);
    put(overlay, 100000 + y * 320 + x, key(title ? Kind::Title : Kind::Picture, p.mode, id),
        x, y, im.stored_width, im.height);
}

void PageArt::masked(const present& p, int id, int mask, int x, int y) {
    const auto& im = p.images.at(p.mode).at(id);
    // The last stored column can be opaque even past the nominal width.
    put(overlay, 200000 + y * 320 + x, key(Kind::Masked, p.mode, (unsigned(mask) << 16) | id),
        x, y, im.stored_width, im.height);
}

def::Sprite PageArt::sprite(const present& p, Key asset) {
    const auto kind = kind_of(asset);
    const auto mode = unsigned(asset >> 32) & 255, id = unsigned(asset);
    auto palette = p.palettes.at(mode);
    if (kind == Kind::Border) {
        def::IndexedBitmap border{320, 2, std::vector<std::uint8_t>(640)};
        for (int i = 0; i < 640; ++i)
            border.pixels[i] = mode == DATA_MODE_VGA ? p.constants->BarPattern[i % 32] :
                               mode == DATA_MODE_CGA ? 3 : 7;
        return def::indexed_sprite(border, 320, 2, palette);
    }
    if (kind == Kind::Glyph)
        return def::indexed_sprite(present_glyph(p, mode, id % 128, id >= 128 ? -1 : 0), 8, 8, palette);
    if (kind == Kind::Masked) {
        const auto& im = p.images.at(mode).at(std::uint16_t(id));
        const auto* art = p.catalog->find((Key(mode) << 16) | std::uint16_t(id));
        const auto* mask = p.catalog->find((Key(mode) << 16) | (id >> 16));
        if (!art || !mask)
            throw std::runtime_error("Missing masked page image");
        return def::indexed_sprite(*art, im.stored_width, im.height, palette, mask);
    }
    const bool picture = kind == Kind::Picture;
    const auto& im = picture ? p.pictures.at(mode).at(id) : p.images.at(mode).at(id);
    const auto* art = p.catalog->find(picture ? 0x100000000ull + (Key(mode) << 24) + id :
                                              (Key(mode) << 16) + id);
    if (!art)
        throw std::runtime_error("Missing page image");
    if (transparent(asset))
        palette[0].a = 0;
    return def::indexed_sprite(*art, kind == Kind::Fuel ? 2 : im.stored_width, im.height, palette);
}

std::string PageArt::stem(Key asset) {
    const auto id = unsigned(asset);
    switch (kind_of(asset)) {
    case Kind::Masked: return "help/" + std::to_string(std::uint16_t(id));
    case Kind::Border: return "hud/border";
    case Kind::Glyph: return std::string(id >= 128 ? "font/inverse/" : "font/normal/") + std::to_string(id % 128);
    case Kind::Picture: return "panel/" + std::to_string(id);
    case Kind::Title: return "title/" + std::to_string(id);
    case Kind::Warp: return "warp/" + std::to_string(id);
    default: return "hud/" + std::to_string(id);
    }
}

bool PageArt::transparent(Key asset) {
    const auto kind = kind_of(asset);
    return kind == Kind::Masked || kind == Kind::Status || kind == Kind::Fuel || kind == Kind::Warp;
}
