#pragma once

#include <cstdint>
#include <memory>
#include <variant>

extern "C" {
#define _Static_assert static_assert
#include "game.h"
#include "input_map.h"
#include "sound.h"
#undef _Static_assert
}

// Original game behavior and logical sound timing without graphics, SDL or I/O.
using NativeSettings = std::variant<settings, settings*>;

class Simulation {
    const resources* resources_;
    using Player = std::unique_ptr<sound_player, decltype(&sound_destroy)>;
    Player sound_;
    NativeSettings settings_;

public:
    game state{};
    settings& config;
    frame_output out{};
    std::uint64_t steps = 0;
    game_step_observer observer = nullptr;
    void* observer_context = nullptr;

    Simulation(const resources& resources, const data_soundbank& sounds, NativeSettings cfg,
               const std::uint8_t* scores = nullptr);
    std::uint32_t retrace_millihertz() const { return config.video_mode == 3 ? 70086 : 59920; }
    double period() const;
    bool touch_can_climb() const;
    void advance(frame_input input);
};
