/* Decodes the keyboard table into the game's logical input sample, like the
 * original's read_keyboard_input. */
#ifndef DAVE_INPUT_MAP_H
#define DAVE_INPUT_MAP_H

#include <stdint.h>
#include "input.h"

/* Key bindings (g_key_scans, DS 0x1310): scan codes of the 8 direction keys
 * N, NE, E, SE, S, SW, W, NW, then fire and jump/jetpack. Defaults: the
 * cursor/keypad keys 0x48 0x49 0x4D 0x51 0x50 0x4F 0x4B 0x47, Ctrl 0x1D, Alt 0x38. */
enum { BIND_N = 0, BIND_NE, BIND_E, BIND_SE, BIND_S, BIND_SW, BIND_W, BIND_NW, BIND_FIRE, BIND_JUMP,
       BIND_COUNT };

/* dir/fire/jump from a key-state table (1 = down, indexed by scan code
 * 0..127) through the bound scan codes. Straight keys first
 * (N, E, S, W: a later key overrides an earlier one on the same axis), then
 * the diagonal keys NE, NW, SE, SW, each overriding both axes. */
void input_from_keyboard(struct frame_input *in, const uint8_t key_down[128],
                         const uint8_t keys[BIND_COUNT]);

#endif
