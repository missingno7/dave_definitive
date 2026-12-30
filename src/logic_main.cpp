#include "simulation.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct Assets {
    resources game{};
    data_soundbank sounds{};
    ~Assets() { data_soundbank_free(&sounds); }
};

std::vector<std::uint8_t> read_file(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error(std::string("Cannot read ") + path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::uint16_t bios_word(int scan) {
    if (scan == 29 || scan == 56) return 0;
    return scan == 57 ? 0x3920 : static_cast<std::uint16_t>(scan << 8);
}

struct Inputs {
    std::array<std::uint8_t, 128> down{};
    std::uint16_t pending{};
    int prior{};

    frame_input sample(settings& config, int flags, int taps, std::uint32_t seconds) {
        constexpr int scans[] = {57, 77, 73, 75, 72, 56, 29, 80, 71, 79};
        constexpr int bits[] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512};
        for (int i = 0; i < int(std::size(scans)); ++i) {
            if (!(flags & bits[i]))
                down[scans[i]] = 0;
            if ((flags & bits[i]) && !(prior & bits[i])) {
                down[scans[i]] = 1;
                pending = bios_word(scans[i]);
            }
        }
        for (int i = 0; i < int(std::size(scans)); ++i)
            if (taps & bits[i]) pending = bios_word(scans[i]);
        prior = flags;
        frame_input input{};
        input_settings mapping{};
        mapping.device = DEVICE_KEYBOARD;
        std::copy(std::begin(config.keys), std::end(config.keys), std::begin(mapping.keys));
        input_from_keyboard(&input, down.data(), &mapping);
        input.menu_key = static_cast<std::int16_t>(pending >> 8);
        input.key = static_cast<std::int16_t>(pending);
        input.dos_seconds = seconds;
        return input;
    }

    void consume(const frame_output& out) {
        if (out.keyboard_flush) {
            down.fill(0);
            pending = 0;
        } else if (out.key_taken)
            pending = 0;
    }
};

struct Trace {
    std::ostream& log;
    std::uint64_t retrace;
};

void snapshot(std::ostream& log, const game& state, std::uint64_t retrace) {
    log << "T " << retrace;
    for (int field : {int(state.mode), int(state.score), int(state.lives), int(state.level.index),
                      int(state.dave.x), int(state.dave.y), int(state.level.scroll_x), int(state.dave.state),
                      int(state.game_over), int(state.inv.has_gun), int(state.inv.got_trophy),
                      int(state.inv.has_jetpack), int(state.inv.jetpack_fuel), int(state.level.done),
                      int(state.dave.death_timer), int(state.dave.input_dir), int(state.dave.facing)})
        log << ' ' << field;
    log << '\n';
}

void observe(void* context, const game* state, const frame_output* output, std::uint16_t,
             std::uint16_t sound_begin, std::uint8_t tick_completed) {
    auto& trace = *static_cast<Trace*>(context);
    if (tick_completed)
        snapshot(trace.log, *state, trace.retrace);
    const auto tick = state->seq.tick_heads + (tick_completed ? 0u : 1u);
    for (unsigned i = sound_begin; i < output->n_sounds; ++i)
        if (output->sounds[i] >= 0)
            trace.log << "S " << tick << ' ' << output->sounds[i] << '\n';
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    try {
        const auto exe = read_file(argv[1]);
        std::ofstream log(argv[2]);
        if (!log)
            throw std::runtime_error("Cannot create logic trace");
        char error[512]{};
        Assets assets;
        if (!data_load_logic(exe.data(), exe.size(), &assets.game, &assets.sounds, error, sizeof error))
            throw std::runtime_error(error);
        settings config{};
        settings_default(&config);
        config.control[1] = 0;
        Simulation simulation(assets.game, assets.sounds, config);
        Inputs inputs;
        snapshot(log, simulation.state, 0);
        int sample = 0;
        while (std::cin >> sample) {
            auto input = inputs.sample(simulation.config, sample & 0xffff, sample >> 16, 0);
            Trace trace{log, simulation.steps};
            simulation.observer = observe;
            simulation.observer_context = &trace;
            simulation.advance(input);
            simulation.observer = nullptr;
            simulation.observer_context = nullptr;
            inputs.consume(simulation.out);
            log << "R " << simulation.state.seq.tick_heads + 1 << '\n';
        }
        return log ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
