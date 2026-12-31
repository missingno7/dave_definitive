/* Native lowlevel.asm PC-speaker driver. The bank is borrowed and must outlive
 * the player. Calls are serialised by the platform; there is no SDL or I/O here. */
#ifndef DAVE_SOUND_H
#define DAVE_SOUND_H

#include <stddef.h>
#include <stdint.h>
#include "output.h"
#include "data.h"

#ifdef __cplusplus
extern "C" {
#endif

struct sound_player;

struct sound_player *sound_create(const struct data_soundbank *bank, int sample_rate);
void sound_destroy(struct sound_player *sp);
/* Ordered PlaySound ids and SOUND_STOP/PAUSE/RESUME/WAIT requests. WAIT runs
 * one ISR immediately; the caller then polls sound_busy rather than blocking. */
void sound_apply(struct sound_player *sp, const struct frame_output *out);
size_t sound_render(struct sound_player *sp, int16_t *pcm, size_t frames);
/* One optional source per sample. A new request may leave the old tone
 * connected until the next driver tick. */
size_t sound_render_located(struct sound_player *sp, int16_t *pcm, struct sound_source *sources, size_t frames);
void sound_skip_frames(struct sound_player *sp, size_t frames);
void sound_advance(struct sound_player *sp, double seconds);
int sound_busy(const struct sound_player *sp);
void sound_set_enabled(struct sound_player *sp, int enabled);
/* Presentation-only substitution for the cue accepted by the native driver.
 * The callback returns zero for a cue that should keep the native tone. */
typedef int (*sound_sample_override)(void *context, unsigned id, uint64_t frame, int16_t *sample);
void sound_set_sample_override(struct sound_player *sp, sound_sample_override sample, void *context);

#ifdef __cplusplus
}
#endif

#endif
