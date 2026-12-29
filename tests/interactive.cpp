#include "window.hpp"

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error(#expr);                                                                 \
    } while (0)

int main(int argc, char** argv) {
    if (argc != 2 || !SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO))
        return 2;
    client::SDLGuard guard;
    Options opt;
    opt.data = argv[1];
    opt.frames = 300;
    client::Window w(opt);
    auto press = [&](SDL_Scancode key, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = key;
        e.key.down = down;
        w.event(e);
    };
    auto tap = [&](SDL_Scancode key) {
        press(key, true);
        press(key, false);
    };
    w.frame(100000000);
    tap(SDL_SCANCODE_SPACE);
    w.frame(150000000);
    CHECK(w.session->state.mode == MODE_PLAY);
    auto initial = w.session->state.dave.x;
    press(SDL_SCANCODE_RIGHT, true);
    for (int i = 0; i < 4; ++i)
        w.frame(150000000);
    CHECK(w.session->state.dave.x > initial);
    CHECK(w.audio.stats().pushed_frames > 0);
    const auto now = w.session->steps;
    tap(SDL_SCANCODE_F12);
    w.frame(500000000);
    CHECK(w.menu && w.session->steps == now && w.controls.sample(w.session->config).dir == DIR_NONE);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RIGHT);
    CHECK(w.filter == def::Filter::Linear);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    CHECK(w.muted);
    w.frame(50000000);
    tap(SDL_SCANCODE_ESCAPE);
    w.frame(1000000000);
    CHECK(!w.menu && w.session->steps == now && w.controls.sample(w.session->config).key == 0);
    w.frame(100000000);
    CHECK(w.session->steps > now);
    press(SDL_SCANCODE_LEFT, true);
    SDL_KeyboardEvent e{};
    e.down = true;
    e.scancode = SDL_SCANCODE_LEFT;
    w.controls.event(e, SDL_SCANCODE_COUNT);
    w.controls.disconnect(0);
    CHECK(w.controls.sample(w.session->config).dir == DIR_W);
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    w.event(lost);
    CHECK(w.controls.sample(w.session->config).dir == DIR_NONE);
}
