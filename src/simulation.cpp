#include "simulation.hpp"

#include <stdexcept>

Simulation::Simulation(const resources& resources, const data_soundbank& sounds, settings cfg,
                       const std::uint8_t* scores)
    : resources_(&resources), sound_(sound_create(&sounds, 48000), sound_destroy), config(cfg) {
    if (!sound_)
        throw std::runtime_error("Cannot initialize the game's logical sound clock");
    game_init(&state, resources_, scores, &out);
    sound_set_enabled(sound_.get(), config.sound_enabled);
    sound_apply(sound_.get(), &out);
}

double Simulation::period() const { return 1.0 / (config.video_mode == 3 ? 70.086 : 59.92); }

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
