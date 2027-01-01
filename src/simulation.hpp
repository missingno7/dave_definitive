#pragma once

#include <cstdint>
#include <memory>

extern "C" {
#define _Static_assert static_assert
#include "game.h"
#include "input_map.h"
#include "sound.h"
#undef _Static_assert
}

// Original game behavior and logical sound timing without graphics, SDL or I/O.
class Simulation {
    const resources* resources_;
    using Player = std::unique_ptr<sound_player, decltype(&sound_destroy)>;
    Player sound_;

public:
    static constexpr std::uint32_t vga_retrace_rate = 70086;
    static constexpr std::uint32_t cga_ega_retrace_rate = 59920;

    game state{};
    settings& config;
    frame_output out{};
    std::uint64_t steps = 0;
    game_step_observer observer = nullptr;
    void* observer_context = nullptr;

    Simulation(const resources& resources, const data_soundbank& sounds, settings& cfg,
               const std::uint8_t* scores = nullptr);
    std::uint32_t retrace_millihertz() const {
        return config.video_mode == 3 ? vga_retrace_rate : cga_ega_retrace_rate;
    }
    double period() const;
    bool touch_can_climb() const { return player_accepts_climb_input(&state, resources_) != 0; }
    void advance(frame_input input);
};
