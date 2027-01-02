#pragma once
#include "adapter_art.hpp"
#include <definitive/light.hpp>
#include <definitive/sdl_picture.hpp>
#include <optional>

namespace client {
// Light made of the same dots: the dark leaves dots out and the glow of a lamp is mixed from the colours of the adapter.
class DottedLight {
public:
    explicit DottedLight(SDL_Renderer* renderer) : renderer_(renderer), picture_(renderer) {}
    void invalidate() { picture_.invalidate(); }
    void draw(const def::LightMap& map, const def::LightMap::View& view, const SDL_FRect& field, const def::Palette& palette,
              unsigned mode) {
        auto& inks = inks_[mode];
        if (!inks) inks.emplace(adapter_inks(palette, mode));
        const int columns = view.width * Inks::fineness, rows = view.height * Inks::fineness;
        dots_.assign(std::size_t(columns) * rows, def::Color{0, 0, 0, 0});
        // The dots belong to the world, like those of the tiles. The columns of the light are the same for all rows.
        const int first = int(std::floor(view.left * Inks::fineness));
        const int cells = map.columns();
        places_.resize(std::size_t(columns));
        for (int x = 0; x < columns; ++x) {
            const double u = ((x + .5) / Inks::fineness - map.offset_x()) / map.cell() - .5;
            const int left = std::clamp(int(u), 0, cells - 2);
            places_[std::size_t(x)] = {left, float(std::clamp(u - left, 0., 1.))};
        }
        row_.resize(std::size_t(cells));
        auto dot = dots_.begin();
        for (int y = 0; y < rows; ++y) {
            const double v = ((y + .5) / Inks::fineness - map.offset_y()) / map.cell() - .5;
            const int top = std::clamp(int(v), 0, map.rows() - 2);
            const float down = float(std::clamp(v - top, 0., 1.));
            const auto* shade = map.shade().data() + std::size_t(top) * cells;
            const auto* haze = map.haze().data() + std::size_t(top) * cells;
            for (int i = 0; i < cells; ++i) {
                const auto mix = [&](int above, int below) { return above + (below - above) * down; };
                const auto &s = shade[i], &t = shade[i + cells], &h = haze[i], &g = haze[i + cells];
                row_[std::size_t(i)] = {mix(s.r + s.g + s.b, t.r + t.g + t.b) / 765.f, mix(h.r, g.r), mix(h.g, g.g), mix(h.b, g.b)};
            }
            for (int x = 0; x < columns; ++x, ++dot) {
                const auto [left, part] = places_[std::size_t(x)];
                const auto &a = row_[std::size_t(left)], &b = row_[std::size_t(left) + 1];
                const auto at = [&](int i) { return a[i] + (b[i] - a[i]) * part; };
                const def::Color glow{std::uint8_t(at(1)), std::uint8_t(at(2)), std::uint8_t(at(3))};
                const auto ink = (*inks)(glow, first + x, y);
                if (ink.r | ink.g | ink.b) *dot = ink;
                else if (!Inks::lit(at(0), first + x, y)) *dot = {0, 0, 0};
            }
        }
        picture_.upload(columns, rows, dots_, def::scaler(def::Filter::Nearest));
        if (!SDL_RenderTexture(renderer_, picture_.get(), nullptr, &field)) throw std::runtime_error(SDL_GetError());
    }

private:
    SDL_Renderer* renderer_;
    def::sdl::Picture picture_;
    std::vector<def::Color> dots_;
    std::vector<std::pair<int, float>> places_;
    std::vector<std::array<float, 4>> row_; // light, then the glow
    std::array<std::optional<Inks>, DATA_MODE_COUNT> inks_;
};
} // namespace client
