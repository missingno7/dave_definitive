#include "window.hpp"
int play(const Options& opt) {
    def::sdl::Runtime runtime{SDL_INIT_VIDEO};
    SDL_InitSubSystem(SDL_INIT_AUDIO);
    def::sdl::init_gamepads();
    client::Window w(opt);
    def::sdl::run(
        w.display, w.life, w.stats, [&](const SDL_Event& e) { w.event(e); },
        [&](uint64_t delta) { w.frame(delta); }, [&] { return w.done(); });
    w.session->finish(opt);
    return 0;
}
