/*
 * apu.h - the APU, a DMG's and a CGB's (apu.c; phase-8.md; phase-15.md,
 * M11).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_APU_H
#define GB_CORE_APU_H

#include "gb/gb.h"

#include <stdint.h>

/* $FF10-$FF3F: 48 addresses, wave RAM the last 16. */
#define GB_APU_REGS 0x30u

/* The volume envelope of CH1, CH2 and CH4 (M6): SameBoy's
 * current_volume, volume_countdown and GB_envelope_clock_t. */
typedef struct gb_apu_envelope {
    uint8_t volume;    /* current_volume */
    uint8_t countdown; /* volume_countdown */
    uint8_t clock;     /* envelope_clock.clock: a step is armed */
    uint8_t locked;    /* envelope_clock.locked */
    uint8_t lock_next; /* envelope_clock.should_lock */
} gb_apu_envelope;

/* A pulse channel, CH1 or CH2, as SameBoy's GB_apu_t holds it (M3, M6):
 * square_channels[], square_clock_active[], square_duty_output[]. */
typedef struct gb_apu_square {
    uint16_t period;    /* sample_length: NRx3 and NRx4 bits 2-0 */
    uint16_t countdown; /* sample_countdown, APU cycles to a duty step */
    uint8_t index;      /* current_sample_index, the duty position 0-7 */
    gb_apu_envelope env;
    uint8_t just_reloaded; /* the last run ended on a duty step */
    uint8_t suppressed;    /* sample_surpressed: no step since a trigger */
    uint8_t did_tick;      /* did_tick: a duty step since a trigger */
    uint8_t clock_active;  /* PR #790: the duty clock runs past expiry */
    uint8_t duty_output;   /* PR #790: the duty bit latched at each step */
    uint8_t delay;         /* delay: what is left of a trigger's wait before
                              its first period, a CGB's (apu.c) */
} gb_apu_square;

/* CH3, the wave channel, as SameBoy's GB_apu_t holds it (M7):
 * wave_channel. Its DAC, NR30 bit 7, is read from the register. */
typedef struct gb_apu_wave {
    uint16_t period;     /* sample_length: NR33 and NR34 bits 2-0 */
    uint16_t countdown;  /* sample_countdown, APU cycles to a read */
    uint8_t index;       /* current_sample_index, the sample 0-31 */
    uint8_t buffer;      /* current_sample_byte, the byte last read */
    uint8_t shift;       /* shift, from NR32: 4, 0, 1 or 2 */
    uint8_t just_read;   /* wave_form_just_read: the last run ended on a
                            read */
    uint8_t pulsed;      /* pulsed: triggered since NR30 last turned off */
    uint8_t bugged_read; /* bugged_read_countdown, APU cycles to a late
                            read of the wave bus */
    uint8_t bus;         /* the low nibble of the last APU write's address:
                            SameBoy's address_bus at a late read */
} gb_apu_wave;

/* CH4, the noise channel, as SameBoy's GB_apu_t holds it (M8):
 * noise_channel and the noise_* flags of GB_apu_t. */
typedef struct gb_apu_noise {
    gb_apu_envelope env;
    uint16_t lfsr;          /* lfsr, 15 bits */
    uint16_t counter;       /* counter, the 14-bit clock counter */
    uint8_t countdown;      /* counter_countdown, APU cycles to a step */
    uint8_t alignment;      /* alignment, APU cycles counted mod 256 */
    uint8_t narrow;         /* narrow: NR43 bit 3, the 7-bit LFSR */
    uint8_t sample;         /* current_lfsr_sample: LFSR bit 0 */
    uint8_t did_step;       /* did_step_counter */
    uint8_t just_reloaded;  /* countdown_reloaded: the last run ended on
                               a counter step */
    uint8_t delayed_start;  /* dmg_delayed_start, APU cycles to a DMG
                               trigger that was held back */
    uint8_t counting;       /* noise_counter_active */
    uint8_t background;     /* noise_background_counter_active */
    uint8_t started_no_dac; /* noise_started_with_dac_disabled */
    uint8_t feedback;       /* noise_feedback_latch, DMG "JOTO" */
    uint8_t bit7_before;    /* lfsr_bit_7_before_step, a CGB's */
    uint8_t stepped_narrow; /* lfsr_stepped_in_narrow, a CGB's */
} gb_apu_noise;

typedef struct gb_apu {
    /* $FF10-$FF3F as last written, wave RAM included: SameBoy's
     * io_registers[] (Core/apu.c). Reads OR in the bits that read 1. */
    uint8_t regs[GB_APU_REGS];
    uint8_t enabled;   /* NR52 bit 7: the APU is powered (M2) */
    uint8_t active[4]; /* NR52 bits 3-0: each channel is enabled */
    /* The frame sequencer's step count, SameBoy's div_divider: odd steps
     * clock length (M1, M5). */
    uint8_t div_divider;
    uint8_t skip_div_event; /* GB_apu_init()'s skipped first event */
    /* Each channel's length counter, counting down to 0 (SameBoy's
     * pulse_length, up to 256 for CH3), and NRx4 bit 6 as last written. */
    uint16_t length[4];
    uint8_t length_enabled[4];
    /* APU cycles (2 MiHz) owed since the last gb_apu_run(), SameBoy's
     * apu_cycles: the counter step adds 2 (timing.c:316), none while
     * stopped. clock is the T-cycle they start at, so a change k cycles
     * into a run is reported at clock + 2k (D12, D13). */
    uint16_t cycles;
    uint64_t clock;
    uint8_t lf_div; /* SameBoy's 1 MiHz phase, 1 from GB_apu_init() */
    /* pending_envelope_tick: the counter's steps until the envelopes'
     * step a double-speed DIV-APU event put off, 0 for none (apu.c). */
    uint8_t env_pending;
    gb_apu_square square[2];
    gb_apu_wave wave;
    gb_apu_noise noise;
    /* CH1's sweep (M4), by SameBoy's GB_apu_t names: the 128 Hz pace
     * count (square_sweep_countdown), the delayed calculation's countdown
     * in 1 MiHz steps and the timer before it (calculate_countdown and its
     * reload_timer), the shadow period and the addend, the trigger's hold
     * in APU cycles (channel_1_restart_hold), the addend of the last
     * calculation (channel1_completed_addend), and two flags: shift 0 at
     * the last tick (unshifted_sweep) and a check due as soon as the timer
     * ends (square_sweep_instant_calculation_done). */
    uint8_t sweep_countdown;
    uint8_t sweep_calc;
    uint8_t sweep_reload;
    uint8_t sweep_unshifted;
    uint8_t sweep_instant;
    uint8_t restart_hold;
    uint16_t sweep_addend;
    uint16_t sweep_shadow;
    uint16_t completed_addend;
    /* The level each channel's DAC was last fed, held while the DAC is
     * off (SameBoy's samples[], update_sample_internal()). */
    uint8_t samples[4];
    /* PCM12's and PCM34's bits a CGB-C or older reads as 0 for a channel
     * that steps from 0 on the read's own cycle (SameBoy's pcm_mask[]),
     * set again by every run: no state, as no step ends between the run
     * and the read. */
    uint8_t pcm_mask[2];
    /* What gb_callbacks.audio last reported, by gb_audio_what (D13). */
    uint8_t reported[GB_AUDIO_WHAT_COUNT];
} gb_apu;

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100
 * (D14, D15). Wave RAM is left to power_on_ram() (gb.c). */
void gb_apu_reset(gb_core_t *gb, int power_on);
/* $FF10-$FF3F, reg = $10-$3F. */
uint8_t gb_apu_read(const gb_core_t *gb, uint8_t reg);
void gb_apu_write(gb_core_t *gb, uint8_t reg, uint8_t value);
/* The CPU's bus takes addr, at the start of an M-cycle (bus.c). */
void gb_apu_address(gb_core_t *gb, uint16_t addr);
/* PCM12 and PCM34, reg = $76 or $77: the CGB's digital outputs. */
uint8_t gb_apu_pcm(const gb_core_t *gb, uint8_t reg);
/* The DIV-APU event: a falling edge of counter bit 12 (timer.c). */
void gb_apu_div_event(gb_core_t *gb);
/* The secondary event: a rising edge of counter bit 12 (timer.c). */
void gb_apu_div_secondary_event(gb_core_t *gb);
/* The counter is about to step, or with reset its steps start over: an
 * envelope step put off in double speed (timer.c). */
void gb_apu_env_pending(gb_core_t *gb, int reset);
/* The counter stepped: two APU cycles more are owed (timer.c). */
void gb_apu_count(gb_core_t *gb);
/* Runs the APU cycles owed (SameBoy's GB_apu_run(gb, true)). */
void gb_apu_run(gb_core_t *gb);
/* Reports every value of gb_audio_what again from 0 (gb.h, D13). */
void gb_apu_report_all(gb_core_t *gb);

#endif /* GB_CORE_APU_H */
