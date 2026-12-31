#pragma once
#include <filesystem>

extern "C" {
#include "input.h"
}

namespace client {
settings load_config(const std::filesystem::path& path);
bool save_config(const std::filesystem::path& path, const settings& cfg);
}
