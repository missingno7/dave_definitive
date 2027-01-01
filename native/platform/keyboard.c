/* HARDWARE.C keyboard_isr: every make empties the BIOS buffer, then the
 * BIOS may insert a word. Breaks only clear key_down. Never reconstruct the
 * table from SDL_GetKeyboardState: flush_keyboard clears even held keys. */
#include <string.h>
#include "keyboard.h"

static const uint8_t xt[SDL_SCANCODE_COUNT] = {
    [SDL_SCANCODE_ESCAPE]=1,
    [SDL_SCANCODE_1]=2, [SDL_SCANCODE_2]=3, [SDL_SCANCODE_3]=4,
    [SDL_SCANCODE_4]=5, [SDL_SCANCODE_5]=6, [SDL_SCANCODE_6]=7,
    [SDL_SCANCODE_7]=8, [SDL_SCANCODE_8]=9, [SDL_SCANCODE_9]=10, [SDL_SCANCODE_0]=11,
    [SDL_SCANCODE_MINUS]=12, [SDL_SCANCODE_EQUALS]=13, [SDL_SCANCODE_BACKSPACE]=14,
    [SDL_SCANCODE_TAB]=15, [SDL_SCANCODE_Q]=16, [SDL_SCANCODE_W]=17,
    [SDL_SCANCODE_E]=18, [SDL_SCANCODE_R]=19, [SDL_SCANCODE_T]=20,
    [SDL_SCANCODE_Y]=21, [SDL_SCANCODE_U]=22, [SDL_SCANCODE_I]=23,
    [SDL_SCANCODE_O]=24, [SDL_SCANCODE_P]=25, [SDL_SCANCODE_LEFTBRACKET]=26,
    [SDL_SCANCODE_RIGHTBRACKET]=27, [SDL_SCANCODE_RETURN]=28, [SDL_SCANCODE_KP_ENTER]=28,
    [SDL_SCANCODE_LCTRL]=29, [SDL_SCANCODE_RCTRL]=29,
    [SDL_SCANCODE_A]=30, [SDL_SCANCODE_S]=31, [SDL_SCANCODE_D]=32,
    [SDL_SCANCODE_F]=33, [SDL_SCANCODE_G]=34, [SDL_SCANCODE_H]=35,
    [SDL_SCANCODE_J]=36, [SDL_SCANCODE_K]=37, [SDL_SCANCODE_L]=38,
    [SDL_SCANCODE_SEMICOLON]=39, [SDL_SCANCODE_APOSTROPHE]=40,
    [SDL_SCANCODE_GRAVE]=41, [SDL_SCANCODE_LSHIFT]=42, [SDL_SCANCODE_BACKSLASH]=43,
    [SDL_SCANCODE_Z]=44, [SDL_SCANCODE_X]=45, [SDL_SCANCODE_C]=46,
    [SDL_SCANCODE_V]=47, [SDL_SCANCODE_B]=48, [SDL_SCANCODE_N]=49, [SDL_SCANCODE_M]=50,
    [SDL_SCANCODE_COMMA]=51, [SDL_SCANCODE_PERIOD]=52, [SDL_SCANCODE_SLASH]=53,
    [SDL_SCANCODE_KP_DIVIDE]=53,
    [SDL_SCANCODE_RSHIFT]=54, [SDL_SCANCODE_KP_MULTIPLY]=55,
    [SDL_SCANCODE_LALT]=56, [SDL_SCANCODE_RALT]=56, [SDL_SCANCODE_SPACE]=57,
    [SDL_SCANCODE_CAPSLOCK]=58,
    [SDL_SCANCODE_F1]=59, [SDL_SCANCODE_F2]=60, [SDL_SCANCODE_F3]=61,
    [SDL_SCANCODE_F4]=62, [SDL_SCANCODE_F5]=63, [SDL_SCANCODE_F6]=64,
    [SDL_SCANCODE_F7]=65, [SDL_SCANCODE_F8]=66, [SDL_SCANCODE_F9]=67, [SDL_SCANCODE_F10]=68,
    [SDL_SCANCODE_NUMLOCKCLEAR]=69, [SDL_SCANCODE_SCROLLLOCK]=70,
    [SDL_SCANCODE_HOME]=71, [SDL_SCANCODE_KP_7]=71,
    [SDL_SCANCODE_UP]=72, [SDL_SCANCODE_KP_8]=72,
    [SDL_SCANCODE_PAGEUP]=73, [SDL_SCANCODE_KP_9]=73, [SDL_SCANCODE_KP_MINUS]=74,
    [SDL_SCANCODE_LEFT]=75, [SDL_SCANCODE_KP_4]=75, [SDL_SCANCODE_KP_5]=76,
    [SDL_SCANCODE_RIGHT]=77, [SDL_SCANCODE_KP_6]=77, [SDL_SCANCODE_KP_PLUS]=78,
    [SDL_SCANCODE_END]=79, [SDL_SCANCODE_KP_1]=79,
    [SDL_SCANCODE_DOWN]=80, [SDL_SCANCODE_KP_2]=80,
    [SDL_SCANCODE_PAGEDOWN]=81, [SDL_SCANCODE_KP_3]=81,
    [SDL_SCANCODE_INSERT]=82, [SDL_SCANCODE_KP_0]=82,
    [SDL_SCANCODE_DELETE]=83, [SDL_SCANCODE_KP_PERIOD]=83
};

static const char plain[128] = {
    [1]=27, [2]='1', [3]='2', [4]='3', [5]='4', [6]='5', [7]='6', [8]='7',
    [9]='8', [10]='9', [11]='0', [12]='-', [13]='=', [14]=8, [15]=9,
    [16]='q', [17]='w', [18]='e', [19]='r', [20]='t', [21]='y', [22]='u',
    [23]='i', [24]='o', [25]='p', [26]='[', [27]=']', [28]=13,
    [30]='a', [31]='s', [32]='d', [33]='f', [34]='g', [35]='h', [36]='j',
    [37]='k', [38]='l', [39]=';', [40]='\'', [41]='`', [43]='\\',
    [44]='z', [45]='x', [46]='c', [47]='v', [48]='b', [49]='n', [50]='m',
    [51]=',', [52]='.', [53]='/', [55]='*', [57]=' ', [74]='-', [78]='+'
};
static const char shifted[128] = {
    [2]='!', [3]='@', [4]='#', [5]='$', [6]='%', [7]='^', [8]='&', [9]='*',
    [10]='(', [11]=')', [12]='_', [13]='+', [26]='{', [27]='}',
    [39]=':', [40]='"', [41]='~', [43]='|', [51]='<', [52]='>', [53]='?'
};

void keyboard_clear(struct keyboard *keyboard) { memset(keyboard, 0, sizeof *keyboard); }

uint8_t keyboard_scan(SDL_Scancode code)
{
    return (unsigned)code < SDL_SCANCODE_COUNT ? xt[code] : 0;
}

SDL_Scancode keyboard_scancode(uint8_t scan)
{
    for (int i = 0; scan && i < SDL_SCANCODE_COUNT; ++i)
        if (xt[i] == scan) return (SDL_Scancode)i;
    return SDL_SCANCODE_UNKNOWN;
}

void keyboard_key(struct keyboard *keyboard, SDL_Scancode code, bool down, SDL_Keymod mod)
{
    unsigned scan = keyboard_scan(code);
    if (!scan) return;
    keyboard->down[scan] = down;
    if (!down) return;
    keyboard->pending = 0;
    if (scan == 29 || scan == 42 || scan == 54 || scan == 56 ||
        scan == 58 || scan == 69 || scan == 70) return;
    unsigned ascii = (unsigned char)plain[scan];
    bool shift = (mod & SDL_KMOD_SHIFT) != 0;
    if (ascii >= 'a' && ascii <= 'z') {
        if (shift != ((mod & SDL_KMOD_CAPS) != 0)) ascii -= 'a' - 'A';
        if (mod & SDL_KMOD_CTRL) ascii = (unsigned char)plain[scan] - 'a' + 1u;
    } else if (shift && shifted[scan]) ascii = (unsigned char)shifted[scan];
    if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_PERIOD &&
        code != SDL_SCANCODE_KP_ENTER && (mod & SDL_KMOD_NUM) && !shift) {
        static const char digits[] = "1234567890.";
        ascii = (unsigned char)digits[code - SDL_SCANCODE_KP_1];
    }
    if (mod & SDL_KMOD_ALT) ascii = 0;
    keyboard->pending = (uint16_t)((scan << 8) | ascii);
}

void keyboard_sample(const struct keyboard *keyboard, const struct settings *settings,
                     struct frame_input *input)
{
    struct input_settings mapping = {.device = DEVICE_KEYBOARD};
    memcpy(mapping.keys, settings->keys, sizeof mapping.keys);
    input_from_keyboard(input, keyboard->down, &mapping);
    input->key = (int16_t)keyboard->pending;
    input->menu_key = (int16_t)(keyboard->pending >> 8);
    input->escape_down = keyboard->down[SCAN_ESC];
    for (int scan = 1; scan < 128; scan++)
        if (keyboard->down[scan]) { input->held_scan = (int16_t)scan; break; }
}
