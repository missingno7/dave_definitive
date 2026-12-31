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

    SDL_Texture* load(SDL_Renderer* renderer, std::span<const def::PackLayer> layers, unsigned mode, unsigned id) {
        const auto key = layer_binding(mode, id);
        const auto* item = def::request_pack(layers, key);
        if (!item)
            return nullptr;
        auto [it, fresh] = named_.try_emplace(key, renderer);
        if (fresh) {
            const auto& image = *item->frames.front();
            std::vector<def::Color> pixels(std::size_t(image.width()) * image.height());
            for (int y = 0; y < image.height(); ++y)
                for (int x = 0; x < image.width(); ++x)
                    pixels[y * image.width() + x] = image.pixel(x, y);
            it->second.upload(image.width(), image.height(), pixels, def::scaler(def::Filter::Linear), true);
        }
        return it->second.get();
    }

    static void composite(SDL_Renderer* renderer, SDL_Texture* landscape, SDL_Texture* trim, int level,
                          double position, const SDL_FRect& area, const SDL_FRect& field) {
        if (!SDL_SetRenderDrawColor(renderer, 10, 17, 35, 255) || !SDL_RenderFillRect(renderer, &area))
            throw std::runtime_error(SDL_GetError());
        // Reserve ten percent of the landscape for the full scroll range.
        const float width = float(landscape->w), height = float(landscape->h);
        SDL_FRect src{float(std::clamp(position, 0., 1.)) * width * .1f, height * .05f, width * .9f, height * .9f};
        if (!SDL_RenderTexture(renderer, landscape, &src, level ? &field : &area) ||
            (trim && !SDL_RenderTexture(renderer, trim, nullptr, &area)))
            throw std::runtime_error(SDL_GetError());
    }

public:
    void invalidate() { named_.clear(); }

    void panel(SDL_Renderer* renderer, std::span<const def::PackLayer> layers, unsigned mode, const SDL_FRect& bounds) {
        auto* glass = load(renderer, layers, mode, panel_layer);
        if (glass && !SDL_RenderTexture(renderer, glass, nullptr, &bounds))
            throw std::runtime_error(SDL_GetError());
        if (glass) def::PackUsage::record(layer_binding(mode, panel_layer), def::PackUse::drawn);
    }

    void draw(SDL_Renderer* renderer, std::span<const def::PackLayer> layers, unsigned mode, int level,
              double position, const SDL_FRect& area, const SDL_FRect& field) {
        auto* landscape = level ? load(renderer, layers, mode, level) : nullptr;
        const unsigned selected = landscape ? level : 0;
        if (!landscape)
            landscape = load(renderer, layers, mode, 0);
        if (landscape) {
            auto* trim = level ? load(renderer, layers, mode, trim_layer) : nullptr;
            composite(renderer, landscape, trim, level, position, area, field);
            def::PackUsage::record(layer_binding(mode, selected), def::PackUse::drawn);
            if (trim) def::PackUsage::record(layer_binding(mode, trim_layer), def::PackUse::drawn);
        }
    }
};
} // namespace client
