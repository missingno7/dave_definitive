#pragma once
#include "session.hpp"
#include <SDL3/SDL.h>
#include <definitive/bindings.hpp>
#include <definitive/sdl_gamepads.hpp>
extern "C" {
#include "keyboard.h"
}

// Keep BIOS make/break semantics in the native decoder. A pad button and
// a physical key may both be holding the same cursor key.
class Input {
    static constexpr int pad_buttons = def::sdl::pad_button_count;
    keyboard keys{};
    def::HeldKeys<SDL_Scancode, SDL_SCANCODE_COUNT + def::sdl::Gamepads<>::capacity() * pad_buttons, SDL_SCANCODE_COUNT> held;

public:
    void clear() {
        held = {};
        keyboard_clear(&keys);
    }
    void key(SDL_Scancode code, int source, bool down, bool repeat = false, SDL_Keymod mod = SDL_KMOD_NONE) {
        if (!down)
            held.release(source, [&](auto released) { keyboard_key(&keys, released, false, mod); });
        else if (code > SDL_SCANCODE_UNKNOWN && code < SDL_SCANCODE_COUNT) {
            if (repeat) {
                if (held[source][0] == code)
                    keyboard_key(&keys, code, true, mod);
            } else {
                held.press(source, {code}, [&](auto) { keyboard_key(&keys, code, true, mod); });
            }
        }
    }
    void event(const SDL_KeyboardEvent& e, int source) {
        key(e.scancode, source, e.down, e.repeat, e.mod);
    }
    void pad(SDL_Scancode code, int slot, SDL_GamepadButton button, bool down) {
        key(code, SDL_SCANCODE_COUNT + slot * pad_buttons + button, down);
    }
    void disconnect(int slot) {
        for (int i = 0; i < pad_buttons; ++i)
            pad(SDL_SCANCODE_UNKNOWN, slot, SDL_GamepadButton(i), false);
    }
    frame_input sample(const settings& cfg) const {
        frame_input in{};
        in.dir = DIR_NONE;
        keyboard_sample(&keys, &cfg, &in);
        return in;
    }
    void consume(const frame_output& out) {
        if (out.keyboard_flush)
            clear();
        else if (out.key_taken)
            keys.pending = 0;
    }
};
