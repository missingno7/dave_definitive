/* Translation of lowlevel.asm StartSound, PlaySound, StopSound, PauseSound,
 * ResumeSound, WaitSound and Int8ISR. Quirks: unsigned priority comparison
 * (equal restarts), the terminator consumes a tick, WAIT calls the ISR by hand,
 * and ResumeSound / rate <= 1 PlaySound do NOT assign TimerRate. Keep the
 * latter separate from the actual channel-0 reload for repeated pauses.
 * BIOS chaining has no audio side effects, but its byte counters still wrap.
 *
 * Time is measured in 1193182-Hz PIT clocks. Channel 2 mode 3 is a plain,
 * unfiltered square wave (+/-8192); odd divisors spend ceil(n/2) clocks high.
 * Each channel-2 program restarts phase, including repeated equal divisors.
 * No host latency, electrical filtering, or instruction execution time is
 * modelled. Sampling above Nyquist aliases, as expected for this simple synth.
 */
#define _Static_assert static_assert
#include "sound.h"
#undef _Static_assert

#include <cmath>
#include <definitive/pulse.hpp>
#include <new>

#define PIT_HZ 1193182.0

struct driver_state {
    struct sound_source source;
    const struct data_sound *sound; /* NULL represents SoundPtr == 0 */
    size_t next;
    uint64_t audio_frame;
    uint16_t timer_rate;
    uint8_t priority, divide, count;
};

struct sound_player {
    const struct data_soundbank *bank;
    int sample_rate, enabled, speaker, pending_irq;
    struct driver_state driver, saved;
    uint16_t tone_divisor;
    struct sound_source tone_source;
    double now, next_irq, timer_start, tone_start;
    uint32_t irq_period; /* actual PIT ch0 reload; zero register means 65536 */
    sound_sample_override override_sample;
    void *override_context;
};

/* Test-only observation of native scheduling, never linked into the game.
 * Channels: 0 = PIT ch0 reload (0 means 65536), 2 = ch2 divisor, 61 = gate. */
#ifdef DAVE_SOUND_TEST
extern "C" void sound_test_trace(double seconds, int channel, unsigned value);
#define TRACE(sp, channel, value) sound_test_trace((sp)->now / PIT_HZ, channel, value)
#else
#define TRACE(sp, channel, value) ((void)0)
#endif

static void program_timer(struct sound_player *sp, uint16_t divisor)
{
    /* Mode-3 control writes force OUT high. If the preceding cycle was in
     * its low half this is also an IRQ0 rising edge, delivered after the
     * request. Otherwise the first IRQ is one full reload period away. */
    if (sp->irq_period && std::fmod(sp->now - sp->timer_start, sp->irq_period) >=
                          (sp->irq_period + 1u) / 2u)
        sp->pending_irq = 1;
    sp->irq_period = divisor ? divisor : 65536u;
    sp->timer_start = sp->now;
    sp->next_irq = sp->now + sp->irq_period;
    TRACE(sp, 0, divisor);
}

static void speaker(struct sound_player *sp, int on)
{
    sp->speaker = on;
    TRACE(sp, 61, (unsigned)on);
}

static void stop(struct sound_player *sp)
{
    sp->driver.sound = NULL;
    sp->driver.next = 0u;
    sp->driver.priority = 0u;
    sp->driver.timer_rate = 0u;
    speaker(sp, 0);
    program_timer(sp, 0u);
    sp->driver.divide = sp->driver.count = 1u;
}

static void interrupt_tick(struct sound_player *sp)
{
    const struct data_sound *sound = sp->driver.sound;
    uint16_t divisor;
    sp->driver.count = (uint8_t)(sp->driver.count - 1u);
    if (sp->driver.count == 0u)
        sp->driver.count = sp->driver.divide; /* chain BIOS INT 8 here */
    if (!sound) {
        speaker(sp, 0);
        return;
    }
    /* The decoder omits the FFFF terminator. It still takes an ISR tick. */
    if (sp->driver.next == sound->divisor_count) {
        stop(sp);
        return;
    }
    divisor = sound->divisors[sp->driver.next++];
    if (divisor == 0xFFFFu) { /* also tolerate an explicitly supplied sentinel */
        stop(sp);
    } else if (divisor == 0u || !sp->enabled) {
        speaker(sp, 0);
    } else {
        sp->tone_divisor = divisor;
        sp->tone_start = sp->now;
        sp->tone_source = sp->driver.source;
        TRACE(sp, 2, divisor);
        speaker(sp, 1);
    }
}

static void pending_interrupt(struct sound_player *sp)
{
    if (sp->pending_irq) {
        sp->pending_irq = 0;
        interrupt_tick(sp);
    }
}

struct sound_player *sound_create(const struct data_soundbank *bank, int sample_rate)
{
    struct sound_player *sp;
    if (!bank || sample_rate <= 0 || bank->sound_count > DATA_SOUND_COUNT)
        return NULL;
    sp = new (std::nothrow) sound_player{};
    if (!sp)
        return NULL;
    sp->bank = bank;
    sp->sample_rate = sample_rate;
    stop(sp); /* StartSound: stop, install timer, enable */
    sp->enabled = 1;
    return sp;
}

void sound_destroy(struct sound_player *sp)
{
    /* ShutdownSound restores ch0 and disconnects the speaker. All state is
     * private, so freeing it also removes the native timer. */
    delete sp;
}

static void play(struct sound_player *sp, int id, struct sound_source source)
{
    size_t i;
    const struct data_sound *sound = NULL;
    uint16_t divisor = 0u;
    /* Decoded SPK entries carry their original one-based header ids. Header
     * zero is the SPK file header, not a playable sound; reject invalid ids. */
    for (i = 0u; i < sp->bank->sound_count; ++i)
        if (sp->bank->sounds[i].id == id) {
            sound = &sp->bank->sounds[i];
            break;
        }
    if (!sound || sound->priority < sp->driver.priority)
        return;
    sp->driver.sound = sound;
    sp->driver.source = source;
    sp->driver.next = 0u;
    sp->driver.priority = sound->priority;
    sp->driver.audio_frame = 0;
    sp->driver.divide = sp->driver.count = sound->rate;
    if (sound->rate > 1u) {
        divisor = (uint16_t)(65536u / sound->rate);
        sp->driver.timer_rate = divisor;
    }
    program_timer(sp, divisor);
    /* PlaySound leaves the preceding tone connected. An IRQ caused by the
     * mode write is delivered after the request, like a normal timer IRQ. */
}

void sound_apply(struct sound_player *sp, const struct frame_output *out)
{
    size_t i;
    if (!sp || !out)
        return;
    for (i = 0u; i < out->n_sounds && i < OUTPUT_MAX_SOUNDS; ++i) {
        int request = out->sounds[i];
        if (request >= 0) {
            play(sp, request, out->sources[i]);
        } else switch (request) {
        case SOUND_STOP: stop(sp); break;
        case SOUND_PAUSE:
            sp->saved = sp->driver;
            stop(sp);
            break;
        case SOUND_RESUME: {
            uint16_t stale_rate = sp->driver.timer_rate;
            sp->driver = sp->saved;
            sp->driver.timer_rate = stale_rate; /* original does not restore it */
            program_timer(sp, sp->saved.timer_rate);
            break;
        }
        case SOUND_WAIT: interrupt_tick(sp); break;
        default: break;
        }
        pending_interrupt(sp);
    }
}

static void advance_clocks(struct sound_player *sp, double clocks)
{
    double end = sp->now + clocks;
    while (sp->next_irq <= end) {
        sp->now = sp->next_irq;
        sp->timer_start = sp->now; /* OUT has just risen: start of this cycle */
        sp->next_irq += sp->irq_period;
        interrupt_tick(sp);
        pending_interrupt(sp);
    }
    sp->now = end;
}

void sound_advance(struct sound_player *sp, double seconds)
{
    /* Range test instead of isfinite(): rejects NaN/inf and MinGW's macro warns. */
    if (sp && seconds > 0.0 && seconds < 1.0e6)
        advance_clocks(sp, seconds * PIT_HZ);
}

size_t sound_render(struct sound_player *sp, int16_t *pcm, size_t frames)
{
    return sound_render_located(sp, pcm, NULL, frames);
}

size_t sound_render_located(struct sound_player *sp, int16_t *pcm, struct sound_source *sources, size_t frames)
{
    size_t i;
    if (!sp || !pcm)
        return 0u;
    for (i = 0u; i < frames; ++i) {
        int16_t sample = 0;
        const auto& cue = sp->driver;
        const bool replaced = sp->override_sample && cue.sound && sp->enabled &&
                              sp->override_sample(sp->override_context, cue.sound->id, cue.audio_frame, &sample);
        if (!replaced && sp->speaker)
            sample = 8192 * def::Pulse::level(sp->now - sp->tone_start,
                                              sp->tone_divisor, (sp->tone_divisor + 1u) / 2u);
        pcm[i] = sample;
        if (sources) {
            static const struct sound_source none = {0, 0};
            sources[i] = replaced ? cue.source : sp->speaker ? sp->tone_source : none;
        }
        ++sp->driver.audio_frame;
        advance_clocks(sp, PIT_HZ / sp->sample_rate);
    }
    return frames;
}

void sound_skip_frames(struct sound_player *sp, size_t frames)
{
    for (size_t i = 0; i < frames; ++i) {
        ++sp->driver.audio_frame;
        advance_clocks(sp, PIT_HZ / sp->sample_rate);
    }
}

int sound_busy(const struct sound_player *sp)
{
    return sp && sp->driver.sound != NULL;
}

void sound_set_enabled(struct sound_player *sp, int enabled)
{
    if (sp)
        sp->enabled = (uint8_t)enabled != 0u; /* original tests low byte only */
}

void sound_set_sample_override(struct sound_player *sp, sound_sample_override sample, void *context)
{
    if (sp) {
        sp->override_sample = sample;
        sp->override_context = context;
    }
}
