#pragma once
#include "session.hpp"
#include <SDL3/SDL.h>
#include <definitive/bindings.hpp>
extern "C" {
#include "keyboard.h"
}

// Keep BIOS make/break semantics in the native decoder. A pad button and
// a physical key may both be holding the same cursor key.
class Input {
    keyboard keys{};
    def::HeldKeys<SDL_Scancode, SDL_SCANCODE_COUNT + 4 * SDL_GAMEPAD_BUTTON_COUNT, SDL_SCANCODE_COUNT> held;

public:
    void clear() {
        held = {};
        keyboard_clear(&keys);
    }
    void event(SDL_KeyboardEvent e, int source) {
        if (!e.down) {
            held.release(source, [&](auto code) {
                e.scancode = code;
                keyboard_event(&keys, &e);
            });
        } else if (e.repeat) {
            if (held[source][0] == e.scancode)
                keyboard_event(&keys, &e);
        } else {
            held.press(source, {e.scancode}, [&](auto) { keyboard_event(&keys, &e); });
        }
    }
    void disconnect(int slot) {
        for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i)
            event({}, SDL_SCANCODE_COUNT + slot * SDL_GAMEPAD_BUTTON_COUNT + i);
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
