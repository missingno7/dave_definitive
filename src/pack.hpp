#pragma once

#include "session.hpp"
#include <definitive/pack.hpp>

def::PackCatalog dave_pack(const Session& session, bool include_sounds);
void dave_pack_views(def::PackCatalog&, const fs::path& data);
constexpr std::uint64_t sound_binding(unsigned id) { return (std::uint64_t{1} << 62) | id; }
constexpr std::uint64_t layer_binding(unsigned mode, unsigned id) { return (std::uint64_t{1} << 61) | (mode << 8) | id; }
constexpr unsigned panel_layer = 11, trim_layer = 12;
extern const std::string_view lamps_manifest; // packs/light/pack.json
