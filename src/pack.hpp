#pragma once

#include "session.hpp"
#include <definitive/pack.hpp>

def::PackCatalog dave_pack(const Session& session, bool include_sounds);
std::vector<def::PackPreview> dave_pack_previews(const fs::path& data, const def::PackCatalog& catalog);
constexpr std::uint64_t sound_binding(unsigned id) { return (std::uint64_t{1} << 62) | id; }
constexpr std::uint64_t layer_binding(unsigned mode, unsigned id) { return (std::uint64_t{1} << 61) | (mode << 8) | id; }
constexpr unsigned panel_layer = 11, trim_layer = 12;
