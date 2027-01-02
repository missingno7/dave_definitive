#include "adapter_art.hpp"
#include "pack.hpp"
#include <algorithm>
#include <cmath>

namespace {
using def::Color;
double brightness(double r, double g, double b) { return .299 * r + .587 * g + .114 * b; }
constexpr std::string_view prefixes[]{"cga/", "ega/", "vga/"};

const def::PackItem* twin_of(const def::PackCatalog& catalog, const def::PackItem& item, unsigned mode) {
    if (!item.name.starts_with(prefixes[mode])) return nullptr;
    return catalog.find(std::string(prefixes[DATA_MODE_VGA]) + item.name.substr(4));
}
template<class Visit>
void each_twin(const def::PackCatalog& catalog, unsigned mode, const Visit& visit) {
    for (const auto& [id, item] : catalog.items())
        if (const auto* vga = twin_of(catalog, item, mode)) visit(item, *vga);
}

struct Area { double x, y, w, h; };

// The part of an original image that is drawn, over all its frames.
Area drawn_part(const def::PackItem& item) {
    int left = item.width, top = item.height, right = 0, bottom = 0;
    for (const auto& frame : item.frames)
        for (int y = 0; y < item.height; ++y)
            for (int x = 0; x < item.width; ++x)
                if (frame->pixel(x, y).a) left = std::min(left, x), top = std::min(top, y), right = std::max(right, x + 1), bottom = std::max(bottom, y + 1);
    return right ? Area{double(left), double(top), double(right - left), double(bottom - top)} : Area{0, 0, double(item.width), double(item.height)};
}

std::shared_ptr<const def::Image> reduce(const def::Image& from, Area part, int width, int height, double gain, Inks& inks) {
    const auto shown = [gain](std::uint32_t value) { return std::uint8_t(std::min(255., double(value) * gain)); };
    const int columns = from.width(), rows = from.height();
    std::vector<Color> source(std::size_t(columns) * rows, Color{0, 0, 0, 0}), pixels;
    def::place_art(columns, rows, {0, 0, columns, rows, columns, rows}, from,
                   [&](std::size_t at, Color color, int) { source[at] = color; });
    pixels.reserve(std::size_t(width) * height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const int left = int(std::floor(part.x + part.w * x / width)), top = int(std::floor(part.y + part.h * y / height));
            const int right = std::max(left + 1, int(std::floor(part.x + part.w * (x + 1) / width)));
            const int bottom = std::max(top + 1, int(std::floor(part.y + part.h * (y + 1) / height)));
            std::uint32_t r = 0, g = 0, b = 0, a = 0, count = 0;
            for (int v = std::max(top, 0); v < std::min(bottom, rows); ++v)
                for (int u = std::max(left, 0); u < std::min(right, columns); ++u) {
                    const auto c = source[std::size_t(v) * columns + u];
                    r += c.r * c.a, g += c.g * c.a, b += c.b * c.a, a += c.a, ++count;
                }
            // Outside of the painting there is nothing.
            const Color mean = a ? Color{shown(r / a), shown(g / a), shown(b / a), std::uint8_t(a / count)} : Color{0, 0, 0, 0};
            pixels.push_back(inks(mean, x, y));
        }
    return std::make_shared<def::Image>(width, height, std::move(pixels));
}
} // namespace

std::uint8_t Inks::nearest(double r, double g, double b) const {
    constexpr double weight = 1.5; // a wrong brightness is seen before a wrong hue
    std::size_t best = 0;
    double least = 1e18;
    for (std::size_t i = 0; i < inks_.size(); ++i) {
        const double dr = r - inks_[i].r, dg = g - inks_[i].g, db = b - inks_[i].b, light = brightness(dr, dg, db);
        const double distance = .299 * dr * dr + .587 * dg * dg + .114 * db * db + weight * light * light;
        if (distance < least) least = distance, best = i;
    }
    return std::uint8_t(best);
}

const Inks::Mixture& Inks::mixture(def::Color color) {
    constexpr double carry = .55; // less than everything leaves the pattern calmer
    const auto key = std::size_t((color.r >> 3) << 10 | (color.g >> 3) << 5 | color.b >> 3);
    auto& mixture = mixtures_[key];
    if (known_[key]) return mixture;
    known_[key] = true;
    // Each place corrects what the ones before it missed. The brightest inks take the highest places.
    double r = 0, g = 0, b = 0;
    for (auto& ink : mixture) {
        ink = nearest(color.r + carry * r, color.g + carry * g, color.b + carry * b);
        r += color.r - inks_[ink].r, g += color.g - inks_[ink].g, b += color.b - inks_[ink].b;
    }
    std::ranges::sort(mixture, {}, [&](auto i) { return brightness(inks_[i].r, inks_[i].g, inks_[i].b); });
    return mixture;
}

def::Color Inks::operator()(def::Color color, int x, int y) {
    const int at = place(x, y);
    if (color.a * places <= 255 * at + 127) return {0, 0, 0, 0};
    return inks_[mixture(color)[at]];
}

def::PackLayer adapter_lights(const def::PackCatalog& catalog, std::span<const def::PackLayer> layers) {
    def::PackLayer twins;
    for (const unsigned mode : {DATA_MODE_CGA, DATA_MODE_EGA})
        each_twin(catalog, mode, [&](const def::PackItem& item, const def::PackItem& vga) {
            if (const auto* lamp = def::pack_light(layers, vga.binding)) twins.lights.emplace(item.binding, *lamp);
            if (const auto* room = def::pack_room_light(layers, vga.binding)) twins.room_lights.emplace(item.binding, *room);
        });
    return twins;
}

bool add_adapter_art(def::PackLayer& twins, const def::PackCatalog& catalog, std::span<const def::PackLayer> layers,
                     unsigned mode, const def::Palette& palette) {
    Inks inks(adapter_inks(palette, mode));
    // Four colours leave no room for a painted background, so it steps back and everything else comes forward.
    const double back = mode == DATA_MODE_CGA ? .35 : .75, front = mode == DATA_MODE_CGA ? 1.5 : 1.15;
    bool any = false;
    std::map<std::uint64_t, std::uint64_t> same;
    each_twin(catalog, mode, [&](const auto& item, const auto& vga) { same.emplace(vga.binding, item.binding); });
    each_twin(catalog, mode, [&](const def::PackItem& item, const def::PackItem& vga) {
        const auto* painted = def::pack_replacement(layers, vga.binding);
        if (!painted || def::pack_replacement(layers, item.binding)) return;
        auto twin = item;
        twin.frames.clear();
        twin.glow.reset();
        twin.period_ms = painted->period_ms;
        twin.place_phase = painted->place_phase;
        const auto picture = [&](const def::Image& image) {
            if (item.kind == def::PackKind::layer) {
                // Nine tenths of a landscape fill the 320 x 150 pixels of the field.
                const bool whole = item.binding == layer_binding(mode, panel_layer) || item.binding == layer_binding(mode, trim_layer);
                const int w = whole ? PRESENT_WIDTH : 356, h = whole ? PRESENT_HEIGHT : 167;
                return reduce(image, {0, 0, double(image.width()), double(image.height())}, w * Inks::fineness, h * Inks::fineness, whole ? 1. : back, inks);
            }
            const double density = double(image.width()) / vga.width;
            Area part{0, 0, double(vga.width), double(vga.height)};
            if (item.width != vga.width || item.height != vga.height) {
                // The same drawing can lie elsewhere in the image of another adapter.
                const auto ours = drawn_part(item), theirs = drawn_part(vga);
                const double sx = theirs.w / ours.w, sy = theirs.h / ours.h;
                part = {theirs.x - ours.x * sx, theirs.y - ours.y * sy, item.width * sx, item.height * sy};
            }
            return reduce(image, {part.x * density, part.y * density, part.w * density, part.h * density},
                          item.width * Inks::fineness, item.height * Inks::fineness, front, inks);
        };
        for (const auto& frame : painted->frames) twin.frames.push_back(picture(*frame));
        for (const auto& variant : painted->tile_variants) {
            auto& own = twin.tile_variants.emplace_back(variant);
            own.image = picture(*variant.image);
            for (auto& neighbor : own.neighbors) {
                std::set<std::uint64_t> group;
                for (const auto id : neighbor.group)
                    if (const auto found = same.find(id); found != same.end()) group.insert(found->second);
                neighbor.group = std::move(group);
            }
        }
        twins.replacements.insert_or_assign(item.binding, std::move(twin));
        any = true;
    });
    return any;
}
