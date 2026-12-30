#pragma once
#include <definitive/sdl_bitmap.hpp>
#include <definitive/settings_file.hpp>
#include <array>
#include <map>

namespace client {
// A pack can supply a still view behind the transparent level cells. Keep
// the same projection during pauses. The scene's camera already includes
// interpolation, so no additional animation clock is needed.
class Backdrops {
    using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
    std::map<std::filesystem::path, Texture> cache_;

    std::filesystem::path current_;
    std::array<int, 10> backdrop_ids_{};
    void select(const std::filesystem::path& dir) {
        if (dir == current_)
            return;
        current_ = dir;
        // A single digit per level selects a shared plate, zero selects default.
        auto ids = def::read_text_file(dir / "levels.txt", 32).text;
        for (std::size_t i = 0; i < backdrop_ids_.size(); ++i)
            backdrop_ids_[i] = i < ids.size() && ids[i] >= '0' && ids[i] <= '9' ? ids[i] - '0' : int(i + 1);
    }

    SDL_Texture* load(SDL_Renderer* renderer, const std::filesystem::path& file) {
        auto [it, fresh] = cache_.try_emplace(file, nullptr, SDL_DestroyTexture);
        if (!fresh)
            return it->second.get();
        std::error_code ec;
        if (std::filesystem::is_regular_file(file, ec)) {
            const auto path = file.u8string();
            auto image = def::sdl::load_png(reinterpret_cast<const char*>(path.c_str()));
            if (image && image->w <= 8192 && image->h <= 8192)
                it->second.reset(SDL_CreateTextureFromSurface(renderer, image.get()));
            if (it->second)
                SDL_SetTextureScaleMode(it->second.get(), SDL_SCALEMODE_LINEAR);
            else
                SDL_Log("Cannot load backdrop %s", reinterpret_cast<const char*>(path.c_str()));
        }
        return it->second.get();
    }

public:
    void invalidate() {
        cache_.clear();
        current_.clear();
    }

    void panel(SDL_Renderer* renderer, const std::filesystem::path& pack, const SDL_FRect& bounds) {
        if (auto* glass = load(renderer, pack / "backgrounds" / "panel.png"))
            if (!SDL_RenderTexture(renderer, glass, nullptr, &bounds))
                throw std::runtime_error(SDL_GetError());
    }

    void draw(SDL_Renderer* renderer, const std::filesystem::path& pack, int level, double position,
              const SDL_FRect& area, const SDL_FRect& field) {
        const auto dir = pack / "backgrounds";
        select(dir);
        const int id = level > 0 && level <= int(backdrop_ids_.size()) ? backdrop_ids_[level - 1] : 0;
        auto* landscape = id ? load(renderer, dir / (std::to_string(id) + ".png")) : nullptr;
        if (!landscape)
            landscape = load(renderer, dir / "default.png");
        if (!landscape)
            return;
        if (!SDL_SetRenderDrawColor(renderer, 10, 17, 35, 255) || !SDL_RenderFillRect(renderer, &area))
            throw std::runtime_error(SDL_GetError());
        // Reserve ten percent of the landscape for the full scroll range.
        const float width = float(landscape->w), height = float(landscape->h);
        SDL_FRect src{float(std::clamp(position, 0., 1.)) * width * .1f, height * .05f, width * .9f, height * .9f};
        if (!SDL_RenderTexture(renderer, landscape, &src, level ? &field : &area))
            throw std::runtime_error(SDL_GetError());
        if (level) {
            if (auto* trim = load(renderer, dir / "trim.png"))
                if (!SDL_RenderTexture(renderer, trim, nullptr, &area))
                    throw std::runtime_error(SDL_GetError());
        }
    }
};
} // namespace client
