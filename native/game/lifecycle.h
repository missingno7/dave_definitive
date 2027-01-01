#ifndef DAVE_LIFECYCLE_H
#define DAVE_LIFECYCLE_H
#include "world.h"
/* init_game_once without hardware/file I/O. NULL image installs the default table.
 * An existing image must contain all 45 DSCORES.DAV bytes. */
void game_init(struct game *g, const struct resources *r, const uint8_t *score_image,
               struct frame_output *out);
void game_handle_menu(struct game *g, const struct resources *r, struct frame_input *input,
                      struct frame_output *out);
void game_check_high_score(struct game *g, const struct resources *r, struct frame_input *input,
                           struct frame_output *out);

/* Prompt responses for clients that offer a picture tap or a Back button. */
int game_panel_open(const struct game *g);
int16_t game_back_key(const struct game *g);
int16_t game_picture_key(const struct game *g);
int16_t game_ending_fire_key(const struct game *g);
const char *game_initials(const struct game *g, int *row, int *length);
#endif
