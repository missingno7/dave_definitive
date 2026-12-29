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

    // The DOS title counter was never initialized. The boot measurements fix its
    // presentation-only phase on the first title visit in each adapter mode.
    if (!steps && state.mode == MODE_TITLE && state.seq.attract.pc)
        state.seq.attract.j = config.video_mode == 2 ? 0 : 2;

    const auto elapsed = std::uint64_t(out.retraces) + out.idle_retraces;
    steps += elapsed;
    sound_set_enabled(sound_.get(), config.sound_enabled);
    sound_apply(sound_.get(), &out);
    if (elapsed)
        sound_advance(sound_.get(), seconds);
}
