#pragma once
#include "pack.hpp"

namespace dave_content {
using Key = std::uint64_t;
constexpr Key player_object = layer_binding(0, 20);
constexpr Key monster_object(int level) { return layer_binding(0, 24 + unsigned(level)); }
constexpr Key tile_object(int first) { return layer_binding(0, 64 + unsigned(first)); }
constexpr Key title_object = layer_binding(0, 63), digits = layer_binding(0, 42);
constexpr Key shots_object = layer_binding(0, 43), enemy_shots = layer_binding(0, 44);
constexpr Key page_object = layer_binding(0, 40), hud_object = layer_binding(0, 41);
constexpr Key look(unsigned mode, unsigned pose = 0) { return 1 + mode * 10 + pose; }
inline constexpr std::string_view player_states[]{"standing", "walking", "falling", "jumping", "climbing", "flying", "dying"};
constexpr Key world_key(unsigned mode, int id, int mask = -1) {
    return (Key(mask + 1) << 32) | (Key(mode) << 16) | std::uint16_t(id);
}

} // namespace dave_content
