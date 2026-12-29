#pragma once
#include <array>
#include <definitive/indexed.hpp>
#include <filesystem>
#include <memory>
#include <span>

extern "C" {
// The native headers use C11 spelling for the score record size check.
#define _Static_assert static_assert
#include "game.h"
#include "input_map.h"
#include "present.h"
#include "sound.h"
#undef _Static_assert
}

namespace fs = std::filesystem;
struct Options {
    fs::path data, dump;
    uint64_t frames = UINT64_MAX;
    int video = 0;
    bool headless = false;
};

struct Assets {
    data_bundle data{};
    explicit Assets(const fs::path&);
    ~Assets() { data_bundle_free(&data); }
    Assets(const Assets&) = delete;
    Assets& operator=(const Assets&) = delete;
};

class Session {
    Assets assets;
    using Player = std::unique_ptr<sound_player, decltype(&sound_destroy)>;
    Player logical, speaker;
    std::array<int16_t, 802> pcm{};
    double fraction = 0;
    void consume();

public:
    static constexpr int rate = 48000;
    game state{};
    present screen{};
    frame_output out{};
    settings config{};
    uint64_t steps = 0;
    Session(const fs::path& data, settings cfg, const fs::path& scores, bool render_pcm);
    double period() const { return 1.0 / (screen.mode == DATA_MODE_VGA ? 70.086 : 59.92); }
    std::span<const int16_t> step(frame_input input);
    void colors(std::span<def::Color> destination) const;
    void finish(const Options&) const;
};
int play(const Options&);
