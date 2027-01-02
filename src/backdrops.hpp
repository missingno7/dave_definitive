#pragma once
#include "pack.hpp"
#include <definitive/sdl_picture.hpp>
#include <map>

namespace client {
// A pack can supply a still view behind the transparent level cells. Keep
// the same projection during pauses. The scene's camera already includes
// interpolation, so no additional animation clock is needed.
class Backdrops {
    std::map<std::uint64_t, def::sdl::Picture> named_;

    SDL_Texture* load(SDL_Renderer* renderer, std::span<const def::PackLayer> layers, unsigned mode, unsigned id, bool sharp) {
        const auto key = layer_binding(mode, id);
        if (const auto found = named_.find(key); found != named_.end())
            return found->second.get();
        const auto* item = def::pack_replacement(layers, key);
        if (!item)
            return nullptr;
        const auto& image = *item->frames.front();
        const int w = image.width(), h = image.height();
        std::vector<def::Color> pixels(std::size_t(w) * h);
        // SDL's linear sampling uses the RGB values of transparent texels too.
        def::place_art(w, h, {0, 0, w, h, w, h}, w, h,
                       [&](std::size_t to, int x, int y) { pixels[to] = image.pixel(x, y); });
        auto& picture = named_.try_emplace(key, renderer).first->second;
        picture.upload(w, h, pixels, def::scaler(sharp ? def::Filter::Nearest : def::Filter::Linear), true);
        return picture.get();
    }

public:
    void invalidate() { named_.clear(); }

    void panel(SDL_Renderer* renderer, std::span<const def::PackLayer> layers, unsigned mode, const SDL_FRect& bounds, bool sharp) {
        auto* glass = load(renderer, layers, mode, panel_layer, sharp);
        if (glass && !SDL_RenderTexture(renderer, glass, nullptr, &bounds))
            throw std::runtime_error(SDL_GetError());
    }

    bool draw(SDL_Renderer* renderer, std::span<const def::PackLayer> layers, unsigned mode, int level,
              double position, const SDL_FRect& area, const SDL_FRect& field, bool sharp) {
        auto* landscape = level ? load(renderer, layers, mode, level, sharp) : nullptr;
        if (!landscape)
            landscape = load(renderer, layers, mode, 0, sharp);
        if (!landscape)
            return false;
        auto* trim = level ? load(renderer, layers, mode, trim_layer, sharp) : nullptr;
        // Reserve ten percent of the landscape for the full scroll range.
        const float width = float(landscape->w), height = float(landscape->h);
        const SDL_FRect src{float(std::clamp(position, 0., 1.)) * width * .1f, height * .05f, width * .9f, height * .9f};
        const def::Color ground = sharp ? def::Color{0, 0, 0} : def::Color{10, 17, 35};
        if (!SDL_SetRenderDrawColor(renderer, ground.r, ground.g, ground.b, 255) || !SDL_RenderFillRect(renderer, &area) ||
            !SDL_RenderTexture(renderer, landscape, &src, level ? &field : &area) ||
            (trim && !SDL_RenderTexture(renderer, trim, nullptr, &area)))
            throw std::runtime_error(SDL_GetError());
        return true;
    }
};
} // namespace client
