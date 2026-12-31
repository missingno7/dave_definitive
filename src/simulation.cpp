#include "simulation.hpp"

#include <stdexcept>
extern "C" {
#include "level_probe.h"
}

Simulation::Simulation(const resources& resources, const data_soundbank& sounds, settings cfg,
                       const std::uint8_t* scores)
    : resources_(&resources), sound_(sound_create(&sounds, 48000), sound_destroy), config(cfg) {
    if (!sound_)
        throw std::runtime_error("Cannot initialize the game's logical sound clock");
    game_init(&state, resources_, scores, &out);
    sound_set_enabled(sound_.get(), config.sound_enabled);
    sound_apply(sound_.get(), &out);
}

double Simulation::period() const { return 1.0 / (retrace_millihertz() / 1000.0); }

bool Simulation::touch_can_climb() const {
    if (state.mode != MODE_PLAY) return false;
    if (state.dave.state & DAVE_WALK)
        return tile_climbable(static_cast<std::int8_t>(tile_at(&state, resources_, 6, -2))) == 1;
    return (state.dave.state & DAVE_CLIMB) != 0;
}

void Simulation::advance(frame_input input) {
    const double seconds = period();
    input.settings = &config;
    input.sound_busy = static_cast<std::uint8_t>(sound_busy(sound_.get()) != 0);
    game_step_observed(&state, resources_, &input, &out, observer, observer_context);

    // DOS increments an uninitialized DI (CS:08B9). Apply the observed
    // adapter phase at the first title wait, including after score entry.
    auto& title = state.seq.attract;
    if (state.mode == MODE_TITLE && title.pc == 2 && title.i == 0 && title.k == 0)
        title.j = config.video_mode == 2 ? 0 : 2;

    const auto elapsed = std::uint64_t(out.retraces) + out.idle_retraces;
    steps += elapsed;
    sound_set_enabled(sound_.get(), config.sound_enabled);
    sound_apply(sound_.get(), &out);
    if (elapsed)
        sound_advance(sound_.get(), seconds);
}
