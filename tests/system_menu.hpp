#pragma once
#include "window.hpp"

namespace menu_test {
inline void key(client::Window& w, SDL_Scancode code, SDL_Keymod mod = SDL_KMOD_NONE) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = code;
    e.key.mod = mod;
    e.key.down = true;
    w.event(e);
    e.type = SDL_EVENT_KEY_UP;
    e.key.down = false;
    w.event(e);
}

inline void page(client::Window& w, std::string_view id) {
    for (int i = 0; i < 6 && w.system.page() != id; ++i) key(w, SDL_SCANCODE_TAB);
    if (w.system.page() != id) throw std::runtime_error("Missing menu page " + std::string(id));
}

inline void row(client::Window& w, std::string_view id) {
    for (int i = 0; i < 20 && w.system.selected() != id; ++i) key(w, SDL_SCANCODE_DOWN);
    if (w.system.selected() != id) throw std::runtime_error("Missing menu row " + std::string(id));
}

inline void activate(client::Window& w, std::string_view id) {
    row(w, id);
    key(w, SDL_SCANCODE_RETURN);
}

inline void finger(client::Window& w, Uint32 phase, float x, float y, SDL_FingerID id = 73) {
    const auto area = w.ui.output();
    SDL_Event e{};
    e.type = phase;
    e.tfinger.touchID = 1;
    e.tfinger.fingerID = id;
    e.tfinger.x = x / area.w;
    e.tfinger.y = y / area.h;
    w.event(e);
}

inline void tap(client::Window& w, def::Box box, SDL_FingerID id = 73) {
    if (box.w <= 0 || box.h <= 0) throw std::runtime_error("Empty touch target");
    const float x = box.x + box.w * .5f, y = box.y + box.h * .5f;
    finger(w, SDL_EVENT_FINGER_DOWN, x, y, id);
    finger(w, SDL_EVENT_FINGER_UP, x, y, id);
}
} // namespace menu_test
