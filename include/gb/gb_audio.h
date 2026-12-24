/*
 * gb_audio.h - the output module: turns what the APU's mixer sees into host
 * PCM (docs/research/phase-8.md, D20, D27, D28).
 *
 * The core reports every change of a channel's level, NR50, NR51 and the
 * DAC mask with its clock (gb_callbacks.audio, include/gb/gb.h, D13). This
 * library turns that stream into signed 16-bit stereo samples at a rate the
 * caller chooses:
 *
 *   - the DMG mix (Pan Docs, "Audio Details", "Mixer"): each DAC maps a
 *     level of 0-15 to +15..-15, routed to each side by NR51 and scaled by
 *     that side's NR50 volume + 1, as SameBoy's update_sample_internal()
 *     (Core/apu.c) does;
 *   - each DAC's fade when it is turned on or off, as SameBoy's render()
 *     models it (DAC_ATTACK_SPEED, DAC_DECAY_SPEED, smooth()), but for a
 *     DAC that reconnects the mixer, which starts at full charge
 *     (GB_apu_write(), reconnect_dac);
 *   - resampling by area: each output sample is the exact mean of the mix
 *     over its share of clocks, so it has no latency and D27's DAC delay is
 *     zero;
 *   - the high-pass filter of Pan Docs ("Audio Details", "Mixer": a
 *     capacitor with a charge factor of 0.999958 per clock), held while
 *     every DAC is off, when the DMG disconnects the mixer (SameBoy, PR #790).
 *
 * An AGB mixes digitally instead (gb_audio_set_model(); docs/research/
 * phase-16.md, M2; Pan Docs, "Game Boy Advance audio"; SameBoy
 * update_sample_internal(), Core/apu.c:196-237):
 *
 *   - it has no DACs, so nothing fades and the mixer never disconnects;
 *   - a channel that is silent, or that NR51 connects to no side, still
 *     adds its silence, a constant;
 *   - CH3 is inverted, and its silence is 7 and not 0;
 *   - CH1, CH2 and CH4 add their volume as a bias while they are active.
 *
 * It follows the core's rules (AGENTS.md): C17, integer arithmetic, no
 * malloc, no clock, no global state. The caller allocates gb_audio_t, whose
 * members are private. Output does not depend on how the calls are split:
 * the same changes give the same samples whatever gb_audio_advance() calls
 * come between them.
 */
#ifndef GB_AUDIO_H
#define GB_AUDIO_H

#include <stdint.h>

#include "gb/gb.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The DMG's clock (Pan Docs, "Clock"): gb_callbacks.audio counts in it.
 * A model on another clock, as the Super Game Boy, counts in its own:
 * gb_audio_set_clock_rate(). */
#define GB_AUDIO_CLOCK_RATE     4194304u
/* The fastest clock gb_audio_set_clock_rate() accepts. */
#define GB_AUDIO_MAX_CLOCK_RATE (4u * GB_AUDIO_CLOCK_RATE)

/* The sample rates gb_audio_init() accepts. */
#define GB_AUDIO_MIN_RATE 1000u
#define GB_AUDIO_MAX_RATE (GB_AUDIO_CLOCK_RATE / 2u)

/* Receives each output sample, in order. */
typedef void (*gb_audio_sample_fn)(void *user, int16_t left, int16_t right);

/* Private: of known size so that the caller allocates it. */
typedef struct gb_audio {
    gb_audio_sample_fn sample;
    void *user;
    uint32_t rate;        /* output samples per second */
    uint32_t clocks;      /* the core's clocks per second */
    uint32_t charge;      /* high-pass charge factor per sample, 2.30 */
    int highpass;         /* nonzero: filter on */
    uint64_t clock;       /* the clock reached */
    uint32_t pos;         /* rate-units into the current sample */
    int64_t area[4][2];   /* each channel's mix x units, left and right */
    uint64_t dac[4];      /* each DAC's charge, 0 to rate x clock rate */
    int64_t capacitor[2]; /* the filter's capacitor, 16.16 */
    uint8_t level[4];
    uint8_t nr50;
    uint8_t nr51;
    uint8_t dacs;
    uint8_t bias[4]; /* AGB: each channel's bias, 0-15 */
    uint8_t digital; /* nonzero: the AGB's mix */
    uint8_t muted;   /* channels the listener muted, bit 0 CH1 to bit 3 CH4 */
} gb_audio_t;

/* Sets up a at rate samples per second, sending each sample to
 * sample(user, ...), with the high-pass filter on, then resets it at clock
 * 0. Returns 0, or -1 when rate is outside GB_AUDIO_MIN_RATE to
 * GB_AUDIO_MAX_RATE or sample is NULL. */
int gb_audio_init(gb_audio_t *a, uint32_t rate, gb_audio_sample_fn sample,
                  void *user);

/* The clocks the core counts in a second, gb_clock_rate() of its model
 * (include/gb/gb.h; docs/research/phase-13.md, D23): GB_AUDIO_CLOCK_RATE
 * after gb_audio_init(). The filter's charge per sample follows it, as
 * SameBoy's (GB_set_sample_rate(), Core/apu.c:2302). Call it where a
 * model starts: a rate that differs from the current one drops the sample
 * under way and the DACs' charge, which are counted in the old rate.
 * Returns 0, or -1, changing nothing, for fewer than two clocks a sample
 * or more than GB_AUDIO_MAX_CLOCK_RATE. */
int gb_audio_set_clock_rate(gb_audio_t *a, uint32_t clocks_per_second);

/* The model whose mix the module makes from the last clock it reached: the
 * AGB's digital one for GB_MODEL_AGB_A, the one with DACs for every other,
 * as after gb_audio_init(). Call it where a model starts, beside
 * gb_audio_set_clock_rate(); gb_audio_reset() keeps it. */
void gb_audio_set_model(gb_audio_t *a, gb_model model);

/* Back to the state before any change: every value 0 (as gb_reset() and
 * gb_load_rom() start them, include/gb/gb.h), DACs discharged, the
 * capacitor empty, the next sample starting at clock.
 *
 * Call it BEFORE gb_reset() and gb_load_rom(), with clock 0: those report
 * the values their state starts with at once, at clock 0, and the core
 * reports only changes afterwards, so a reset made after them would lose
 * NR50, NR51 and the DACs the post-boot state holds (D15) for good. */
void gb_audio_reset(gb_audio_t *a, uint64_t clock);

/* Turns the high-pass filter on (nonzero) or off. Off, the output keeps
 * the mix's DC offset, as SameBoy's GB_HIGHPASS_OFF. */
void gb_audio_set_highpass(gb_audio_t *a, int on);

/* Mutes the channels whose bits are set in channels (bit 0 CH1 to bit 3
 * CH4; the high bits are ignored) and unmutes the others, from the last
 * clock the module reached. A muted channel adds nothing to either side of the
 * mix, as SameBoy's update_sample() zeroes its stereo sample (Core/apu.c,
 * apu_output.channel_muted); its DAC still counts for the mixer's
 * disconnect and reconnect, and the fades, the filter and the other
 * channels run as before. A listener's switch, not emulated state: the
 * core never sees it, and gb_audio_reset() keeps it. gb_audio_init()
 * starts with none muted (docs/research/phase-9.md, D17, D28).
 *
 * The mask covers everything after the last clock reached, so advance the
 * module to gb_clock_count() first; otherwise it also covers the stretch
 * the core has run since the last change. */
void gb_audio_set_muted(gb_audio_t *a, uint8_t channels);

/* Takes one change reported by gb_callbacks.audio. A clock before the
 * last one reached counts as that one. A DAC mask leaving 0 reconnects the
 * DMG mixer: the DACs it turns on start at full charge (SameBoy, PR #790). */
void gb_audio_change(gb_audio_t *a, uint64_t clock, gb_audio_what what,
                     uint8_t value);

/* Emits every sample that ends at or before clock. Call it after each run
 * of the core with gb_clock_count(). */
void gb_audio_advance(gb_audio_t *a, uint64_t clock);

#ifdef __cplusplus
}
#endif

#endif /* GB_AUDIO_H */
