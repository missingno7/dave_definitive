#include "window.hpp"
int play(const Options& opt) {
    if (!SDL_Init(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    client::SDLGuard guard;
    SDL_InitSubSystem(SDL_INIT_AUDIO);
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    client::Window w(opt);
    def::sdl::run(
        w.display, w.life, w.stats, [&](const SDL_Event& e) { w.event(e); },
        [&](uint64_t delta) { w.frame(delta); }, [&] { return w.done(); });
    w.session->finish(opt);
    return 0;
}
