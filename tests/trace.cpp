#include "input.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void snapshot(std::ostream& log, std::ostream& pixels, const game& g, const present& screen, uint64_t waits) {
    log << "T " << waits;
    for (int field :
         {int(g.mode), int(g.score), int(g.lives), int(g.level.index), int(g.dave.x), int(g.dave.y),
          int(g.level.scroll_x), int(g.dave.state), int(g.game_over), int(g.inv.has_gun),
          int(g.inv.got_trophy), int(g.inv.has_jetpack), int(g.inv.jetpack_fuel), int(g.level.done),
          int(g.dave.death_timer), int(g.dave.input_dir), int(g.dave.facing)})
        log << ' ' << field;
    log << '\n';
    pixels.write(reinterpret_cast<const char*>(screen.pixels), sizeof screen.pixels);
}

// A retrace batch can straddle two DOS ticks. Run the first continuation on a
// copy to locate the boundary, then apply just that prefix of the actual batch.
void boundaries(Session& s, const resources& r, game& before, present& screen, frame_input input,
                std::ostream& log, std::ostream& pixels) {
    world_io io{};
    io.ctx = &input;
    io.player = [](void* p, uint32_t) { return *static_cast<frame_input*>(p); };
    io.key_peek = [](void* p, uint32_t) { return static_cast<frame_input*>(p)->key; };
    io.key_take = [](void* p, uint32_t) { static_cast<frame_input*>(p)->key = 0; };
    io.clock = [](void*, uint32_t) { return uint32_t{}; };
    io.settings = &s.config;
    io.flush_keys = [](void* p) { *static_cast<frame_input*>(p) = {}; };
    before.seq.stepping = 1;
    before.seq.yielded = 0;
    frame_output prefix{};
    unsigned draw = 0, sound = 0, tick = before.seq.tick_heads + 1;
    auto sounds = [&](unsigned end) {
        while (sound < end) {
            auto id = s.out.sounds[sound++];
            if (id >= 0)
                log << "S " << tick << ' ' << id << '\n';
        }
    };
    for (int head = 0; head < s.out.tick_heads; ++head) {
        game_program_tick(&before, &r, &io, &prefix);
        if (before.seq.yielded || prefix.n_draws > s.out.n_draws || prefix.n_sounds > s.out.n_sounds)
            throw std::runtime_error("Invalid tick boundary");
        for (; draw < prefix.n_draws; ++draw)
            if (!present_apply(&screen, &s.out.draws[draw], &s.out))
                throw std::runtime_error("Invalid draw prefix");
        snapshot(log, pixels, before, screen, s.steps - 1);
        sounds(prefix.n_sounds);
        ++tick;
    }
    sounds(s.out.n_sounds);
    for (; draw < s.out.n_draws; ++draw)
        if (!present_apply(&screen, &s.out.draws[draw], &s.out))
            throw std::runtime_error("Invalid draw suffix");
    if (std::memcmp(screen.pixels, s.screen.pixels, PRESENT_PIXELS) != 0)
        throw std::runtime_error("Split presentation differs from the live session");
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 4)
        return 2;
    std::ofstream log(argv[2]), pixels(argv[3], std::ios::binary);
    settings cfg{};
    settings_default(&cfg);
    cfg.control[1] = 0;
    auto s = std::make_unique<Session>(argv[1], cfg, fs::path(argv[1]) / "DSCORES.DAV", true);
    auto assets = std::make_unique<Assets>(argv[1]);
    Input keyboard;
    snapshot(log, pixels, s->state, s->screen, 0);
    int flags, previous = 0;
    constexpr SDL_Scancode map[] = {SDL_SCANCODE_SPACE, SDL_SCANCODE_RIGHT, SDL_SCANCODE_PAGEUP,
                                    SDL_SCANCODE_LEFT, SDL_SCANCODE_UP};
    while (std::cin >> flags) {
        for (int i = 0; i < 5; ++i) {
            if ((previous ^ flags) & (1 << i)) {
                SDL_KeyboardEvent e{};
                e.scancode = map[i];
                e.down = (flags & (1 << i)) != 0;
                keyboard.event(e, int(e.scancode));
            }
        }
        previous = flags;
        auto input = keyboard.sample(s->config);
        auto before = s->state;
        auto screen = s->screen;

        s->step(input);
        keyboard.consume(s->out);
        // Original draw probes arm after the first title redraw.
        for (int i = 0; s->steps > 1 && i < s->out.n_draws; ++i) {
            const auto& d = s->out.draws[i];
            if (d.op == DRAW_TEXT_CURSOR || d.op == DRAW_TEXT_XOR || d.op == DRAW_SET_DAVE_SPRITE)
                continue;
            log << "D " << s->steps - 1 << ' ' << int(d.op) << ' ' << d.a << ' ' << d.b << ' ' << d.c << '\n';
        }
        if (s->out.retraces != 1)
            throw std::runtime_error("Unexpected level 1 wait");
        boundaries(*s, assets->data.game, before, screen, input, log, pixels);
        log << "R " << s->state.seq.tick_heads + 1 << '\n';
    }
    return log && pixels ? 0 : 1;
}
