#ifndef DAVE_PLATFORM_CONFIG_H
#define DAVE_PLATFORM_CONFIG_H
#include "input.h"
/* Paths are UTF-8, as are SDL's filesystem APIs on Windows. */
char *platform_path(const char *directory, const char *name);
void config_load(const char *path, struct settings *settings);
int config_save(const char *path, const struct settings *settings);
#endif
