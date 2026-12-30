#include "window.hpp"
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
    present screen;
    std::ostream& log;
    std::ostream& pixels;
    std::uint64_t base_retrace;
};
void observe(void* context, const game* state, const frame_output* output, std::uint16_t draw_begin,
             std::uint16_t sound_begin, std::uint8_t tick_completed) {
    auto& trace = *static_cast<Trace*>(context);
    for (unsigned i = draw_begin; i < output->n_draws; ++i)
        if (!present_apply(&trace.screen, &output->draws[i], output)) {
            const auto& cmd = output->draws[i];
            std::cerr << "Invalid draw at retrace " << trace.base_retrace << " level " << state->level.index + 1
                      << " op " << int(cmd.op) << " args " << cmd.a << "," << cmd.b << "," << cmd.c << "," << cmd.d << '\n';
            throw std::runtime_error("Invalid draw command in game-step observer");
        }
    if (tick_completed)
        snapshot(trace.log, trace.pixels, *state, trace.screen, trace.base_retrace);
    const auto tick = state->seq.tick_heads + (tick_completed ? 0u : 1u);
    for (unsigned i = sound_begin; i < output->n_sounds; ++i)
        if (output->sounds[i] >= 0)
            trace.log << "S " << tick << ' ' << output->sounds[i] << '\n';
}

void check_scene(client::Window& window) {
    auto& s = *window.session;
    window.scene.publish(s);
    window.render_level({0, 0, 320, 200});
    SDL_Rect rect{0, 0, 320, 200};
    def::sdl::SurfacePtr frame(SDL_RenderReadPixels(window.display.renderer(), &rect), SDL_DestroySurface);
    if (!frame || !SDL_ConvertPixels(320, 200, frame->format, frame->pixels, frame->pitch,
                                     SDL_PIXELFORMAT_RGBA32, window.rgba.data(), 320 * 4))
        throw std::runtime_error(SDL_GetError());
    const auto& p = s.screen;
    for (int i = 0; i < PRESENT_PIXELS; ++i) {
        if (window.rgba[i] != p.palettes[p.mode][p.pixels[i]]) {
            std::cerr << "Scene mismatch at retrace " << s.steps << " (" << i % 320 << ',' << i / 320
                      << "), level " << s.state.level.index + 1 << ", player " << s.state.dave.x << ","
                      << s.state.dave.y << ", expected index " << int(p.pixels[i]) << '\n';
            throw std::runtime_error("Scene differs from classic presentation");
        }
    }
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 4) return 2;
    std::ofstream log(argv[2]), pixels(argv[3], std::ios::binary);
    Options opt;
    opt.data = argv[1];
    opt.frames = UINT32_MAX;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) throw std::runtime_error(SDL_GetError());
    client::SDLGuard guard;
    client::Window window(opt);
    auto& session = window.session;
    log << "P";
    for (auto c : session->screen.palettes[DATA_MODE_VGA])
        log << ' ' << int(c.r) << ' ' << int(c.g) << ' ' << int(c.b);
    log << '\n';
    Input keyboard;
    snapshot(log, pixels, session->state, session->screen, 0);
    int sample, previous = 0;
    constexpr SDL_Scancode map[] = {SDL_SCANCODE_SPACE, SDL_SCANCODE_RIGHT, SDL_SCANCODE_PAGEUP,
        SDL_SCANCODE_LEFT, SDL_SCANCODE_UP, SDL_SCANCODE_LALT, SDL_SCANCODE_LCTRL,
        SDL_SCANCODE_DOWN, SDL_SCANCODE_HOME, SDL_SCANCODE_END};
    std::uint64_t retrace = 0;
    while (std::cin >> sample) {
        const int flags = sample & 0xffff, taps = sample >> 16;
        for (int i = 0; i < int(std::size(map)); ++i) if ((previous ^ flags) & (1 << i)) {
            SDL_KeyboardEvent event{};
            event.scancode = map[i];
            event.down = (flags & (1 << i)) != 0;
            keyboard.event(event, int(event.scancode));
        }
        previous = flags;
        for (int i = 0; i < int(std::size(map)); ++i) if (taps & (1 << i)) {
            SDL_KeyboardEvent event{};
            event.scancode = map[i];
            event.down = true;
            keyboard.event(event, int(event.scancode));
            event.down = false;
            keyboard.event(event, int(event.scancode));
        }
        auto input = keyboard.sample(session->config);
        Trace trace{session->screen, log, pixels, retrace};
        session->observer = observe;
        session->observer_context = &trace;
        session->step(input);
        session->observer = nullptr;
        session->observer_context = nullptr;
        keyboard.consume(session->out);
        check_scene(window);
        for (int i = 0; session->steps > 1 && i < session->out.n_draws; ++i) {
            const auto& draw = session->out.draws[i];
            if (draw.op == DRAW_TEXT_CURSOR || draw.op == DRAW_TEXT_XOR || draw.op == DRAW_SET_DAVE_SPRITE)
                continue;
            log << "D " << session->steps - 1 << ' ' << int(draw.op) << ' ' << draw.a << ' ' << draw.b << ' '
                << draw.c << '\n';
        }
        if (session->out.retraces != 1)
            throw std::runtime_error("Expected exactly one retrace of progress per input sample");
        if (std::memcmp(trace.screen.pixels, session->screen.pixels, PRESENT_PIXELS) != 0)
            throw std::runtime_error("Observed presentation differs from the session framebuffer");
        log << "R " << session->state.seq.tick_heads + 1 << '\n';
        ++retrace;
    }
    std::cout << "Matched " << retrace << " scene readbacks against classic output\n";
    return log && pixels ? 0 : 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
