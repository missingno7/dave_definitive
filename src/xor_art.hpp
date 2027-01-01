#pragma once
#include "scene.hpp"
#include <definitive/sdl_scene.hpp>

namespace client {
// A native monster, shot or explosion combines palette indices with
// everything below it. Compose only that actor's footprint. Never mix
// original background indices into a replacement image.
class XorArt {
    struct Cache {
        std::vector<std::uint8_t> indices, mask;
        int w{}, h{};
    };
    std::array<Cache, 2 + MONSTER_COUNT + SHOT_COUNT + EXPLOSION_COUNT> cache_{};

public:
    def::SceneSample prepare(const Session& s, const def::SceneSample& inputs,
                             def::sdl::SceneRenderer& renderer, bool hd, bool smooth) {
        auto output = inputs;
        const auto& palette = s.screen.palettes[s.screen.mode];
        const auto painted = [&](const def::PresentedObject& o) {
            return hd && renderer.has_part_replacement(o);
        };
        // Pre-shifted drawings can differ inside their footprint. Keep
        // the logical ID and choose the native variant only for exact poses.
        const int shift_mask = smooth ? 0 : present_shift_mask(s.screen.mode);
        auto native_shift = [&](const def::PresentedObject& item) {
            return item.id.slot >= 1 && item.id.slot < cache_.size()
                       ? int(std::round(item.position.x)) & shift_mask : 0;
        };
        for (std::size_t i = 0; i < inputs.objects.size(); ++i) {
            const auto& actor = inputs.objects[i];
            const unsigned slot = actor.id.slot;
            if (slot < 1 || slot >= cache_.size() || painted(actor)) continue;
            const int shift = native_shift(actor);
            const auto stencil_id = unsigned(actor.asset >> 32);
            const auto* stencil = stencil_id ? s.art().find((actor.asset & 0xffff0000) | (stencil_id - 1 + shift / 2)) : nullptr;
            // The jetpack's VGA mask has individual color bits set.
            if (stencil_id && !stencil) throw std::runtime_error("Missing native actor mask");
            if (stencil && smooth && s.screen.mode != DATA_MODE_VGA) continue;
            const auto* art = s.art().find(std::uint32_t(actor.asset) + shift / 2);
            if (!art || (stencil && (art->width != stencil->width || art->height != stencil->height)))
                throw std::runtime_error("Invalid native actor");
            const bool packed = shift_mask != 0;
            const int w = packed ? art->width : int(actor.size.width), h = int(actor.size.height);
            const int x = int(std::round(actor.position.x)) - shift, y = int(std::round(actor.position.y));
            if (w > art->width || h > art->height) throw std::runtime_error("Invalid actor bounds");
            if (x + w <= inputs.camera.x || x >= inputs.camera.x + 320 || y >= 166 || y + h <= 16)
                continue;
            std::vector<std::uint8_t> under(w * h);
            bool cutout = false;
            for (std::size_t j = 0; j < i; ++j) {
                const auto& previous = inputs.objects[j];
                const int bias = native_shift(previous);
                const int dx = int(std::round(previous.position.x)) - x - bias;
                const int dy = int(std::round(previous.position.y)) - y;
                if (dx >= w || dy >= h || dy + previous.size.height <= 0) continue;
                const auto* base = s.art().find(std::uint32_t(previous.asset) + bias / 2);
                if (!base) throw std::runtime_error("Missing native actor background");
                if (dx + base->width <= 0) continue;
                if (painted(previous)) {
                    cutout = true;
                    break;
                }
                const auto mask_id = unsigned(previous.asset >> 32);
                const auto* mask = mask_id ? s.art().find((previous.asset & 0xffff0000) | (mask_id - 1 + bias / 2)) : nullptr;
                if (mask_id && !mask)
                    throw std::runtime_error("Missing native XOR background");
                const auto blend = mask ? def::IndexBlend::Mask :
                                   previous.id.slot >= 100 ? def::IndexBlend::Copy : def::IndexBlend::Xor;
                def::stamp({under, w, h}, dx, dy, {base->pixels, base->width, base->height},
                           {.blend = blend, .mask = mask ? def::ByteView(mask->pixels) : def::ByteView{}});
            }
            if (cutout) continue;
            std::vector<std::uint8_t> mask(w * h);
            bool changed = packed && (shift || w != actor.size.width);
            for (int v = 0; v < h; ++v)
                for (int u = 0; u < w; ++u) {
                    const auto src = art->at(u, v);
                    const int at = v * w + u;
                    if (stencil) {
                        const auto bits = stencil->pixels[v * stencil->width + u];
                        const int all = s.screen.mode == DATA_MODE_CGA ? 3 : s.screen.mode == DATA_MODE_EGA ? 15 : 255;
                        mask[at] = bits == all && !src;
                        changed |= bits && !mask[at];
                    } else {
                        mask[at] = !src;
                        changed |= src && under[at];
                    }
                }
            if (!changed) continue;
            def::stamp({under, w, h}, 0, 0, {art->pixels, art->width, art->height},
                       {.blend = stencil ? def::IndexBlend::Mask : def::IndexBlend::Xor,
                        .mask = stencil ? def::ByteView(stencil->pixels) : def::ByteView{}});
            // Keep at most one scratch texture per physical draw slot.
            auto& cache = cache_[slot];
            const auto key = (std::uint64_t{1} << 55) | slot;
            if (cache.w != w || cache.h != h || under != cache.indices || mask != cache.mask) {
                cache = {under, mask, w, h};
                renderer.bind(key, {std::make_shared<def::Image>(w, h, std::move(under),
                                    std::vector<def::Color>(palette.begin(), palette.end()), std::move(mask)),
                                    w, h, 0, 0});
            }
            output.objects[i].asset = key;
            output.objects[i].position.x -= shift;
            output.objects[i].size.width = w;
        }
        return output;
    }
};
} // namespace client
