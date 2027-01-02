#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <definitive/media.hpp>
#include <definitive/scene.hpp>
#include <definitive/sdl_picture.hpp>
#include <definitive/scaler.hpp>
#include <span>
#include <vector>

namespace client {
// Coloured light over a field of square tiles. It is computed on a coarse grid that stays fixed to the map, and the
// renderer's linear filter smooths it, so art of any density gets the same light. Walls let light in for a few pixels
// and cast soft shadows. Only the picture knows about it.
class Light {
public:
    explicit Light(SDL_Renderer* renderer) : shade_picture_(renderer), haze_picture_(renderer) {}
    void invalidate() {
        shade_picture_.invalidate();
        haze_picture_.invalidate();
    }

    struct Lamp {
        double x, y, reach;  // in pixels of the map
        def::Color color;    // alpha is the strength
    };
    static constexpr int tile = 16, cell = 4, per_tile = tile / cell, margin = 64 / cell;

    // `left` is the pixel of the map at the left edge of the field and `solid(column, row)` tells where walls are.
    template<class Solid>
    void draw(SDL_Renderer* renderer, const SDL_FRect& field, double left, int width, int height, def::Color room,
              std::span<const Lamp> lamps, const Solid& solid) {
        const int first = int(std::floor(left / cell)) - 1;
        columns_ = width / cell + 3;
        rows_ = (height + cell - 1) / cell + 1;
        measure_walls(first, solid);
        light_.assign(std::size_t(columns_) * rows_, {});
        for (const auto& lamp : lamps) shine(lamp, first);
        smooth();

        shade_.resize(light_.size());
        haze_.resize(light_.size());
        const std::array<float, 3> dim{room.r / 255.f, room.g / 255.f, room.b / 255.f};
        for (int y = 0; y < rows_; ++y)
            for (int x = 0; x < columns_; ++x) {
                const auto at = std::size_t(y) * columns_ + x;
                // The room's own light fills the open space and fades in the walls.
                const float open = .3f + .7f * std::exp(-.3f * depth_[wall(x, y)]);
                std::array<std::uint8_t, 3> shade, haze;
                for (int c = 0; c < 3; ++c) {
                    const float added = 1.f - std::exp(-light_[at][c]);
                    const float base = dim[c] * open;
                    shade[c] = std::uint8_t(std::lround(255.f * (base + (1.f - base) * added)));
                    haze[c] = std::uint8_t(std::lround(255.f * haze_strength * added));
                }
                shade_[at] = {shade[0], shade[1], shade[2]};
                haze_[at] = {haze[0], haze[1], haze[2]};
            }
        const float sx = field.w / float(width), sy = field.h / float(height);
        const SDL_FRect place{field.x + float(first * cell - left) * sx, field.y, float(columns_ * cell) * sx, float(rows_ * cell) * sy};
        lay(renderer, shade_picture_, shade_, place, SDL_BLENDMODE_MOD);
        lay(renderer, haze_picture_, haze_, place, SDL_BLENDMODE_ADD);
    }

private:
    static constexpr float haze_strength = .24f;
    int columns_{}, rows_{};
    std::vector<float> depth_;  // how far into a wall, in cells; 0 in the open. With a margin on both sides.
    std::vector<std::array<float, 3>> light_, spare_;
    std::vector<def::Color> shade_, haze_;
    def::sdl::Picture shade_picture_, haze_picture_;

    std::size_t wall(int x, int y) const { return std::size_t(y) * (columns_ + 2 * margin) + x + margin; }

    template<class Solid>
    void measure_walls(int first, const Solid& solid) {
        const int wide = columns_ + 2 * margin;
        constexpr float far = 1e3f, diagonal = 1.4f;
        depth_.resize(std::size_t(wide) * rows_);
        for (int y = 0; y < rows_; ++y)
            for (int x = 0; x < wide; ++x) {
                const int column = int(std::floor(double(first + x - margin) / per_tile));
                depth_[std::size_t(y) * wide + x] = solid(column, y / per_tile) ? far : 0.f;
            }
        // Two passes give the distance to the nearest open cell.
        const auto relax = [&](int x, int y, int dx, int dy, float step) {
            if (x + dx < 0 || x + dx >= wide || y + dy < 0 || y + dy >= rows_) return;
            auto& here = depth_[std::size_t(y) * wide + x];
            here = std::min(here, depth_[std::size_t(y + dy) * wide + x + dx] + step);
        };
        for (int y = 0; y < rows_; ++y)
            for (int x = 0; x < wide; ++x) {
                relax(x, y, -1, 0, 1), relax(x, y, 0, -1, 1);
                relax(x, y, -1, -1, diagonal), relax(x, y, 1, -1, diagonal);
            }
        for (int y = rows_; y-- > 0;)
            for (int x = wide; x-- > 0;) {
                relax(x, y, 1, 0, 1), relax(x, y, 0, 1, 1);
                relax(x, y, 1, 1, diagonal), relax(x, y, -1, 1, diagonal);
            }
    }

    void shine(const Lamp& lamp, int first) {
        const float lx = float(lamp.x / cell - first), ly = float(lamp.y / cell), reach = float(lamp.reach / cell);
        const float strength = 2.4f * lamp.color.a / 255.f;
        const std::array<float, 3> color{lamp.color.r / 255.f * strength, lamp.color.g / 255.f * strength,
                                         lamp.color.b / 255.f * strength};
        for (int y = std::max(0, int(ly - reach)); y <= std::min(rows_ - 1, int(ly + reach)); ++y)
            for (int x = std::max(0, int(lx - reach)); x <= std::min(columns_ - 1, int(lx + reach)); ++x) {
                const float dx = x + .5f - lx, dy = y + .5f - ly, distance = std::sqrt(dx * dx + dy * dy);
                if (distance >= reach) continue;
                const int steps = int(distance) + 1;
                float passed = 0;  // cells of wall on the way
                for (int i = 1; i <= steps; ++i) {
                    const float part = (i - .5f) / steps;
                    const int wx = int(std::floor(lx + dx * part)), wy = int(std::floor(ly + dy * part));
                    if (wy >= 0 && wy < rows_ && wx >= -margin && wx < columns_ + margin && depth_[wall(wx, wy)] > 0)
                        passed += distance / steps;
                }
                const float near = 1.f - distance * distance / (reach * reach), shown = near * near * std::exp(-.3f * passed);
                auto& here = light_[std::size_t(y) * columns_ + x];
                for (int c = 0; c < 3; ++c) here[c] += color[c] * shown;
            }
    }

    // One small blur hides the steps of the grid at the edges of shadows.
    void smooth() {
        spare_ = light_;
        for (int y = 0; y < rows_; ++y)
            for (int x = 0; x < columns_; ++x) {
                std::array<float, 3> sum{};
                float weight = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (x + dx < 0 || x + dx >= columns_ || y + dy < 0 || y + dy >= rows_) continue;
                        const float w = (dx ? 1.f : 2.f) * (dy ? 1.f : 2.f);
                        const auto& from = spare_[std::size_t(y + dy) * columns_ + x + dx];
                        for (int c = 0; c < 3; ++c) sum[c] += w * from[c];
                        weight += w;
                    }
                for (int c = 0; c < 3; ++c) light_[std::size_t(y) * columns_ + x][c] = sum[c] / weight;
            }
    }

    void lay(SDL_Renderer* renderer, def::sdl::Picture& picture, std::span<const def::Color> colors, const SDL_FRect& place,
             SDL_BlendMode blend) {
        picture.upload(columns_, rows_, colors, def::scaler(def::Filter::Linear));
        if (!SDL_SetTextureBlendMode(picture.get(), blend) || !SDL_RenderTexture(renderer, picture.get(), nullptr, &place))
            throw std::runtime_error(SDL_GetError());
    }
};
} // namespace client
