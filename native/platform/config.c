#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "config.h"

char *platform_path(const char *directory, const char *name)
{
    char *path = NULL;
    if (SDL_asprintf(&path, "%s/%s", directory, name) < 0) return NULL;
    return path;
}

void config_load(const char *path, struct settings *settings)
{
    settings_default(settings);
    /* Native defaults (D6): the DOS hardware-detection default is joystick. */
    settings->control[0] = settings->control[1] = 0;
    memset(settings->available[2], 0, sizeof settings->available[2]);
    settings->available[2][0] = 1; /* only expose implemented devices */
    size_t size = 0;
    char *text = SDL_LoadFile(path, &size);
    if (!text) return;
    int version, video, sound, keys[10];
    if (sscanf(text, "DAVE_CONFIG %d\nvideo %d\nsound %d\nkeys %d %d %d %d %d %d %d %d %d %d",
               &version, &video, &sound, &keys[0], &keys[1], &keys[2], &keys[3], &keys[4],
               &keys[5], &keys[6], &keys[7], &keys[8], &keys[9]) == 13 &&
        version == 1 && video >= 1 && video <= 3 && (sound == 0 || sound == 1)) {
        int valid = 1;
        for (int i = 0; i < 10; i++) if (keys[i] < 1 || keys[i] > 127) valid = 0;
        if (valid) {
            settings->video_mode = (int16_t)video;
            settings->sound_enabled = (int16_t)sound;
            for (int i = 0; i < 10; i++) settings->keys[i] = (uint8_t)keys[i];
        }
    }
    SDL_free(text);
}

int config_save(const char *path, const struct settings *settings)
{
    char text[256];
    const uint8_t *k = settings->keys;
    int size = snprintf(text, sizeof text,
        "DAVE_CONFIG 1\nvideo %d\nsound %d\nkeys %u %u %u %u %u %u %u %u %u %u\n",
        settings->video_mode, settings->sound_enabled,
        k[0], k[1], k[2], k[3], k[4], k[5], k[6], k[7], k[8], k[9]);
    return size > 0 && (size_t)size < sizeof text && SDL_SaveFile(path, text, (size_t)size);
}
