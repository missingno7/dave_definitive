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
#endif
