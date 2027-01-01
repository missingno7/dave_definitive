#ifndef DAVE_PLATFORM_KEYBOARD_H
#define DAVE_PLATFORM_KEYBOARD_H
#include <SDL3/SDL.h>
#include "input_map.h"

struct keyboard {
    uint8_t down[128];
    uint16_t pending;
};
void keyboard_clear(struct keyboard *keyboard);
uint8_t keyboard_scan(SDL_Scancode code);
SDL_Scancode keyboard_scancode(uint8_t scan);
void keyboard_key(struct keyboard *keyboard, SDL_Scancode code, bool down, SDL_Keymod mod);
void keyboard_sample(const struct keyboard *keyboard, const struct settings *settings,
                     struct frame_input *input);
#endif
