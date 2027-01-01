#include "session.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error(#expr);                                                                 \
    } while (0)

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    const fs::path data = argv[1];
    auto source = std::make_unique<Assets>(data);
    for (int mode = 1; mode <= 3; ++mode) {
        settings cfg{};
        settings_default(&cfg);
        cfg.video_mode = int16_t(mode);
        cfg.control[1] = 0;
        auto silent_cfg = cfg;
        auto audio = std::make_unique<Session>(data, cfg, data / "DSCORES.DAV", true);
        auto silent = std::make_unique<Session>(data, silent_cfg, data / "DSCORES.DAV", false);
        // Enter the native high-score sequence with the real speaker bank.
        audio->state.mode = silent->state.mode = MODE_SCORES;
        std::vector<def::Color> rgba(PRESENT_PIXELS);
        frame_input input{};
        input.dir = DIR_NONE;
        int rows = 0, idle = 0;
        size_t samples = 0;
        bool heard = false;
        for (int i = 1; i <= 360; ++i) {
            auto block = audio->step(input);
            CHECK(silent->step(input).empty());
            samples += block.size();
            heard |= std::any_of(block.begin(), block.end(), [](auto n) { return n != 0; });
            CHECK(std::abs(double(samples) - i * Session::rate * audio->period()) < 1.00001);
            const auto& a = audio->out;
            const auto& b = silent->out;
            CHECK(a.idle_retraces == b.idle_retraces && a.retraces == b.retraces &&
                  a.key_taken == b.key_taken);
            CHECK(a.n_draws == b.n_draws && a.n_sounds == b.n_sounds);
            CHECK(std::equal(a.sounds, a.sounds + a.n_sounds, b.sounds));
            CHECK(std::memcmp(audio->screen.pixels, silent->screen.pixels, PRESENT_PIXELS) == 0);
            idle += a.idle_retraces;
            for (int j = 0; j < a.n_draws; ++j) {
                CHECK(a.draws[j].op == b.draws[j].op);
                if (a.draws[j].op == DRAW_HISCORE_ROW) {
                    CHECK(a.draws[j].a == rows && b.draws[j].a == rows);
                    std::cout << "mode " << mode << " row " << rows << " at " << i << '\n';
                    ++rows;
                }
            }
        }
        CHECK(heard && rows == 5 && idle > 5 && !audio->state.seq.scores.pc && !silent->state.seq.scores.pc);
        const auto steps = audio->steps;
        audio->state.seq.quit = 1;
        CHECK(audio->step(input).empty());
        CHECK(audio->out.quit_requested && audio->steps == steps);
        audio->colors(rgba);
        const auto& palette = source->data.presentation.palettes[mode - 1];
        auto convert = [mode](int v) { return uint8_t(mode == 3 ? v * 255 / 63 : v); };
        for (size_t i = 0; i < 256; ++i) {
            const auto& rgb = palette.rgb[i];
            CHECK((audio->screen.palettes[mode - 1][i] ==
                   def::Color{convert(rgb[0]), convert(rgb[1]), convert(rgb[2])}));
        }
        for (size_t j = 0; j < rgba.size(); ++j) {
            const auto& rgb = palette.rgb[audio->screen.pixels[j]];
            CHECK((rgba[j] == def::Color{convert(rgb[0]), convert(rgb[1]), convert(rgb[2])}));
        }
    }
}
