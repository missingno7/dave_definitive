#ifndef DAVE_PLATFORM_KEYBOARD_H
#define DAVE_PLATFORM_KEYBOARD_H
#include <SDL3/SDL.h>
#include "input_map.h"

struct keyboard {
    uint8_t down[128];
    uint16_t pending;
};
void keyboard_clear(struct keyboard *keyboard);
void keyboard_event(struct keyboard *keyboard, const SDL_KeyboardEvent *event);
void keyboard_sample(const struct keyboard *keyboard, const struct settings *settings,
                     struct frame_input *input);
#endif
