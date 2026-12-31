#include "config.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <definitive/settings_file.hpp>

namespace client {
namespace {
constexpr std::size_t config_limit = 4096;
}

settings load_config(const std::filesystem::path& path) {
    settings cfg{};
    settings_default(&cfg);
    cfg.control[0] = cfg.control[1] = 0;
    std::ranges::fill(cfg.available[2], 0);
    cfg.available[2][0] = 1;
    std::vector<std::string> warnings;
    const auto file = def::SettingsFile(path, config_limit).read(warnings);
    if (file.status != def::TextReadStatus::Loaded)
        return cfg;
    int version{}, video{}, sound{};
    std::array<int, 10> keys{};
    const int fields = std::sscanf(file.text.c_str(),
        "DAVE_CONFIG %d\nvideo %d\nsound %d\nkeys %d %d %d %d %d %d %d %d %d %d",
        &version, &video, &sound, &keys[0], &keys[1], &keys[2], &keys[3], &keys[4],
        &keys[5], &keys[6], &keys[7], &keys[8], &keys[9]);
    if (fields == 13 && version == 1 && video >= 1 && video <= 3 && (sound == 0 || sound == 1) &&
        std::ranges::all_of(keys, [](int key) { return key >= 1 && key <= 127; })) {
        cfg.video_mode = int16_t(video);
        cfg.sound_enabled = int16_t(sound);
        std::ranges::copy(keys, cfg.keys);
    }
    return cfg;
}

bool save_config(const std::filesystem::path& path, const settings& cfg) {
    char text[256];
    const auto& k = cfg.keys;
    const int size = std::snprintf(text, sizeof text,
        "DAVE_CONFIG 1\nvideo %d\nsound %d\nkeys %u %u %u %u %u %u %u %u %u %u\n",
        cfg.video_mode, cfg.sound_enabled,
        unsigned(k[0]), unsigned(k[1]), unsigned(k[2]), unsigned(k[3]), unsigned(k[4]),
        unsigned(k[5]), unsigned(k[6]), unsigned(k[7]), unsigned(k[8]), unsigned(k[9]));
    if (size <= 0 || std::size_t(size) >= sizeof text)
        return false;
    std::string error;
    return def::SettingsFile(path, config_limit).write({text, std::size_t(size)}, error) ==
           def::SettingsSave::saved;
}
} // namespace client
