#include "input.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void snapshot(std::ostream& log, std::ostream& pixels, const game& state, const present& screen,
              std::uint64_t retrace) {
    log << "T " << retrace;
    for (int field : {int(state.mode), int(state.score), int(state.lives), int(state.level.index),
                      int(state.dave.x), int(state.dave.y), int(state.level.scroll_x), int(state.dave.state),
                      int(state.game_over), int(state.inv.has_gun), int(state.inv.got_trophy),
                      int(state.inv.has_jetpack), int(state.inv.jetpack_fuel), int(state.level.done),
                      int(state.dave.death_timer), int(state.dave.input_dir), int(state.dave.facing)})
        log << ' ' << field;
    log << '\n';
    pixels.write(reinterpret_cast<const char*>(screen.pixels), sizeof screen.pixels);
}

struct Trace {
    Session& session;
    present screen;
    std::ostream& log;
    std::ostream& pixels;
    std::uint64_t base_retrace;
};

void observe(void* context, const game* state, const frame_output* output, std::uint16_t draw_begin,
             std::uint16_t sound_begin, std::uint8_t tick_completed) {
    auto& trace = *static_cast<Trace*>(context);
    for (unsigned i = draw_begin; i < output->n_draws; ++i)
        if (!present_apply(&trace.screen, &output->draws[i], output))
            throw std::runtime_error("Invalid draw command in game-step observer");
    if (tick_completed)
        snapshot(trace.log, trace.pixels, *state, trace.screen, trace.base_retrace);
    const auto tick = state->seq.tick_heads + (tick_completed ? 0u : 1u);
    for (unsigned i = sound_begin; i < output->n_sounds; ++i)
        if (output->sounds[i] >= 0)
            trace.log << "S " << tick << ' ' << output->sounds[i] << '\n';
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 4)
        return 2;
    std::ofstream log(argv[2]), pixels(argv[3], std::ios::binary);
    settings config{};
    settings_default(&config);
    config.control[1] = 0;
    auto session = std::make_unique<Session>(argv[1], config, fs::path(argv[1]) / "DSCORES.DAV", true);
    log << "P";
    for (auto c : session->screen.palettes[DATA_MODE_VGA])
        log << ' ' << int(c.r) << ' ' << int(c.g) << ' ' << int(c.b);
    log << '\n';
    Input keyboard;
    snapshot(log, pixels, session->state, session->screen, 0);
    int flags, previous = 0;
    constexpr SDL_Scancode map[] = {SDL_SCANCODE_SPACE, SDL_SCANCODE_RIGHT, SDL_SCANCODE_PAGEUP,
                                    SDL_SCANCODE_LEFT, SDL_SCANCODE_UP};
    while (std::cin >> flags) {
        for (int i = 0; i < 5; ++i) {
            if ((previous ^ flags) & (1 << i)) {
                SDL_KeyboardEvent event{};
                event.scancode = map[i];
                event.down = (flags & (1 << i)) != 0;
                keyboard.event(event, int(event.scancode));
            }
        }
        previous = flags;
        auto input = keyboard.sample(session->config);
        Trace trace{*session, session->screen, log, pixels, session->steps};
        session->observer = observe;
        session->observer_context = &trace;
        session->step(input);
        session->observer = nullptr;
        session->observer_context = nullptr;
        keyboard.consume(session->out);
        for (int i = 0; session->steps > 1 && i < session->out.n_draws; ++i) {
            const auto& draw = session->out.draws[i];
            if (draw.op == DRAW_TEXT_CURSOR || draw.op == DRAW_TEXT_XOR || draw.op == DRAW_SET_DAVE_SPRITE)
                continue;
            log << "D " << session->steps - 1 << ' ' << int(draw.op) << ' ' << draw.a << ' ' << draw.b << ' '
                << draw.c << '\n';
        }
        if (session->out.retraces != 1)
            throw std::runtime_error("Unexpected level 1 wait");
        if (std::memcmp(trace.screen.pixels, session->screen.pixels, PRESENT_PIXELS) != 0)
            throw std::runtime_error("Observed presentation differs from the session framebuffer");
        log << "R " << session->state.seq.tick_heads + 1 << '\n';
    }
    return log && pixels ? 0 : 1;
}
