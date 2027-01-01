#pragma once
#include "pack.hpp"

namespace dave_content {
using Key = std::uint64_t;
constexpr Key player_object(unsigned mode) { return layer_binding(mode, 20); }
constexpr Key monster_object(unsigned mode, int level) { return layer_binding(mode, 24 + unsigned(level)); }
constexpr Key tile_clip(unsigned mode, int first) { return layer_binding(mode, 64 + unsigned(first)); }
constexpr Key title_clip(unsigned mode) { return layer_binding(mode, 63); }
constexpr Key page_object = layer_binding(0, 40), hud_object = layer_binding(0, 41);
inline constexpr std::string_view player_states[]{"standing", "walking", "falling", "jumping", "climbing", "flying", "dying"};
constexpr Key world_key(unsigned mode, int id, int mask = -1) {
    return (Key(mask + 1) << 32) | (Key(mode) << 16) | std::uint16_t(id);
}

} // namespace dave_content

class GameScene;
def::SceneSnapshot dave_catalog_scene(const Session&, const GameScene&, const def::PackCatalog&);
