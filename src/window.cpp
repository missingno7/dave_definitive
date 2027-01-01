#include "window.hpp"
int play(const Options& opt) {
    def::sdl::separate_pointer_devices();
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    def::sdl::Runtime runtime{SDL_INIT_VIDEO};
    SDL_InitSubSystem(SDL_INIT_AUDIO);
    def::sdl::init_gamepads();
    client::Window w(opt);
    w.run([] {});
    w.session->finish(opt);
    return 0;
}
