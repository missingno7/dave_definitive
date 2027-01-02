#include "simulation.hpp"
#include <definitive/player_files.hpp>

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
    if (scan == 28) return 0x1c0d;
    return scan == 57 ? 0x3920 : static_cast<std::uint16_t>(scan << 8);
}

struct Inputs {
    std::array<std::uint8_t, 128> down{};
    std::uint16_t pending{};
    int prior{};

    frame_input sample(settings& config, int flags, int taps, std::uint32_t seconds) {
        constexpr int scans[] = {57, 77, 73, 75, 72, 56, 29, 80, 71, 79, 28};
        constexpr int bits[] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024};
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
        input_from_keyboard(&input, down.data(), config.keys);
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
        const std::filesystem::path destination = argv[2];
        def::cleanup_player_writes(destination.has_parent_path() ? destination.parent_path() : ".");
        def::StagedFile stage(destination);
        auto& log = stage.stream();
        char error[512]{};
        Assets assets;
        if (!data_load_logic(exe.data(), exe.size(), &assets.game, &assets.sounds, error, sizeof error))
            throw std::runtime_error(error);
        settings config{};
        settings_default(&config);
        Simulation simulation(assets.game, assets.sounds, config);
        Inputs inputs;
        snapshot(log, simulation.state, 0);
        int sample = 0;
        std::uint64_t retrace = 0;
        while (std::cin >> sample) {
            for (int idle = 0;; ++idle) {
                auto input = inputs.sample(simulation.config, sample & 0xffff, idle ? 0 : sample >> 16, 0);
                Trace trace{log, retrace};
                simulation.observer = observe;
                simulation.observer_context = &trace;
                simulation.advance(input);
                simulation.observer = nullptr;
                simulation.observer_context = nullptr;
                inputs.consume(simulation.out);
                if (simulation.out.scores_dirty) {
                    log << "H";
                    for (const auto& entry : simulation.state.score_file) {
                        const auto* bytes = reinterpret_cast<const unsigned char*>(&entry);
                        for (std::size_t i = 0; i < sizeof entry; ++i) log << ' ' << int(bytes[i]);
                    }
                    log << '\n';
                }
                if (simulation.out.retraces == 1) break;
                if (simulation.out.idle_retraces != 1 || idle >= 600)
                    throw std::runtime_error("Expected a bounded sound wait before the next retrace");
            }
            ++retrace;
            log << "R " << simulation.state.seq.tick_heads + 1 << '\n';
        }
        switch (stage.publish(def::FilePublish::create_new).status) {
        case def::TextWriteStatus::Written: return 0;
        case def::TextWriteStatus::Exists: throw std::runtime_error("The logic trace exists already");
        case def::TextWriteStatus::SyncFailed: throw std::runtime_error("The logic trace is written but not flushed");
        default: throw std::runtime_error("Cannot create logic trace");
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
