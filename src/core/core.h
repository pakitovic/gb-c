/*
 * core.h - the layout of gb_core_t and the interfaces between the core's
 * units. Private to src/core: frontends only see include/gb/gb.h.
 *
 * One struct holds the whole machine (AGENTS.md, rule 5), sized at compile
 * time so that the frontend can allocate it (rule 6). Units take the core
 * they act on; none keeps a pointer to anything outside it but the ROM the
 * frontend lent (gb_load_rom).
 */
#ifndef GB_CORE_CORE_H
#define GB_CORE_CORE_H

#include "gb/gb.h"

#include "cpu.h"

#include <stddef.h>
#include <stdint.h>

/* --- Cartridge (cart.c, mbc*.c; docs/research/phase-7.md, D2, D11) ----- */

/* Mappers this build supports. Stored as a uint8_t, never as an enum.
 * GB_MAPPER_NONE covers ROM only and ROM+RAM: no chip decodes $0000-$7FFF,
 * and RAM, when the header gives some, is wired to $A000-$BFFF. */
#define GB_MAPPER_NONE 0u
#define GB_MAPPER_MBC1 1u
#define GB_MAPPER_MBC2 2u
#define GB_MAPPER_MBC3 3u
#define GB_MAPPER_MBC5 5u

/* Largest cartridge RAM a header can declare: code $04, 128 KiB (Pan Docs,
 * "The Cartridge Header", $0149; phase-7.md, D5), MBC5's 16 banks. */
#define GB_CART_RAM_MAX 0x20000u

/* MBC1 registers (GBCTR, "MBC1 mapper chip"). */
typedef struct gb_mbc1 {
    uint8_t ramg;  /* 1 when $xA was last written to $0000-$1FFF */
    uint8_t bank1; /* 5 bits */
    uint8_t bank2; /* 2 bits */
    uint8_t mode;  /* 1 bit */
} gb_mbc1;

/* MBC2 registers (GBCTR, "MBC2 mapper chip"). */
typedef struct gb_mbc2 {
    uint8_t ramg; /* 1 when $xA was last written with A8 = 0 */
    uint8_t romb; /* 4 bits */
} gb_mbc2;

/* MBC3 registers and its real-time clock (Pan Docs, "MBC3"; phase-7.md,
 * M2, M3). The clock's five registers, S, M, H, DL and DH, are kept live
 * and latched, each holding only its own bits (D21). */
#define GB_RTC_REGS   5u
/* Bytes of the RTC's .sav footer: BGB and VBA-M's (phase-7.md, M9, D1). */
#define GB_RTC_FOOTER 48u
typedef struct gb_mbc3 {
    uint8_t ramg;       /* 1 when $xA was last written to $0000-$1FFF */
    uint8_t romb;       /* 7 bits */
    uint8_t ramb;       /* 3 bits */
    uint8_t rtc_mapped; /* RAMB bit 3: $A000-$BFFF shows a clock register */
    uint8_t live[GB_RTC_REGS];
    uint8_t latched[GB_RTC_REGS];
    uint32_t sub_second; /* clocks into the current second */
} gb_mbc3;

/* MBC5 registers (GBCTR, "MBC5 mapper chip"). */
typedef struct gb_mbc5 {
    uint8_t ramg;  /* 1 when $0A was last written to $0000-$1FFF */
    uint16_t romb; /* 9 bits */
    uint8_t ramb;  /* 4 bits, or 3 with a motor */
    uint8_t motor; /* the motor line, RAMB's bit 3 on $1C-$1E (M10) */
} gb_mbc5;

typedef struct gb_cart {
    const uint8_t *rom; /* lent by the frontend, never copied */
    size_t rom_size;
    /* ROM size rounded up to a power of two, at least 32 KiB, minus one:
     * banked addresses wrap on it as SameBoy's do (rounded_rom_size, gb.c;
     * read_mbc_rom, memory.c). Bytes past rom_size read $FF, the value
     * SameBoy pads its copy with. */
    uint32_t rom_mask;
    uint32_t ram_size; /* $0149, or MBC2's 512 cells; 0 if none */
    uint8_t mapper;    /* GB_MAPPER_* */
    uint8_t battery;   /* $03, $06, $09, $0F, $10, $13, $1B, $1E (M8) */
    uint8_t rumble;    /* 1 for $1C-$1E: MBC5 with a motor (M10) */
    uint8_t rtc;       /* 1 for $0F and $10: MBC3 with its clock (M3) */
    /* One mapper per cartridge: its registers (phase-7.md, D11). */
    union {
        gb_mbc1 mbc1;
        gb_mbc2 mbc2;
        gb_mbc3 mbc3;
        gb_mbc5 mbc5;
    } regs;
    uint8_t ram[GB_CART_RAM_MAX];
} gb_cart;

/* Checks the header and sets the cartridge up for rom. */
gb_status gb_cart_load(gb_cart *cart, const uint8_t *rom, size_t size);
/* Power-on state of the mapper registers. Cartridge RAM and the MBC3's
 * clock are kept: gb_cart_load() alone clears them. */
void gb_cart_reset(gb_cart *cart);
/* $0000-$7FFF and $A000-$BFFF. */
uint8_t gb_cart_read(const gb_cart *cart, uint16_t addr);
/* Whether the cartridge answers a read at addr: 0 where nothing drives
 * the external bus, which then returns its last value (bus.c), and
 * gb_cart_read() $FF. */
int gb_cart_drives(const gb_cart *cart, uint16_t addr);
void gb_cart_write(gb_cart *cart, uint16_t addr, uint8_t value);

/* The cartridge's motor line: 1 while it drives the rumble motor (MBC5's
 * RAMB bit 3 on a type with a motor; phase-7.md, M10, D9), else 0. */
uint8_t gb_cart_motor(const gb_cart *cart);

/* Runs the cartridge's own clock for `clocks` clocks of the system's
 * (phase-7.md, D11, D14): the MBC3's RTC, on its own crystal, so
 * whatever the CPU does, STOP included (M3). */
void gb_cart_advance(gb_cart *cart, uint64_t clocks);

/* The battery's .sav buffer (phase-7.md, M9, D1, D15): its size, saving
 * with the clock `pending` clocks on from the cartridge's last run (it
 * runs lazily, and saving leaves it alone), and loading, after which the
 * clock has been run up to the load. */
size_t gb_cart_battery_size(const gb_cart *cart);
gb_status gb_cart_save_battery(const gb_cart *cart, uint64_t pending,
                               uint8_t *buffer, size_t size,
                               uint64_t unix_time);
gb_status gb_cart_load_battery(gb_cart *cart, const uint8_t *buffer,
                               size_t size, uint64_t unix_time);

/* For the mappers: a byte of the ROM at a physical address, wrapped on
 * rom_mask; $FF past its end. */
uint8_t gb_cart_rom_byte(const gb_cart *cart, uint32_t addr);

/* MBC1 (mbc1.c): $0000-$7FFF, $A000-$BFFF, whether its RAM answers, a
 * register write to $0000-$7FFF and the power-on registers. */
uint8_t gb_mbc1_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc1_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc1_ram_drives(const gb_cart *cart);
void gb_mbc1_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc1_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc1_reset(gb_cart *cart);

/* MBC2 (mbc2.c), the same six. */
uint8_t gb_mbc2_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc2_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc2_ram_drives(const gb_cart *cart);
void gb_mbc2_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc2_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc2_reset(gb_cart *cart);

/* MBC3 (mbc3.c), the same six and its clock's advance. */
uint8_t gb_mbc3_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc3_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc3_ram_drives(const gb_cart *cart);
void gb_mbc3_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc3_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc3_reset(gb_cart *cart);
void gb_mbc3_advance(gb_cart *cart, uint64_t clocks);
/* The RTC's .sav footer (mbc3.c; phase-7.md, M9, D15). */
void gb_mbc3_save_footer(const gb_cart *cart, uint64_t pending,
                         uint8_t footer[GB_RTC_FOOTER], uint64_t unix_time);
void gb_mbc3_load_footer(gb_cart *cart, const uint8_t *footer,
                         uint64_t unix_time);

/* MBC5 (mbc5.c), the same six. */
uint8_t gb_mbc5_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc5_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc5_ram_drives(const gb_cart *cart);
void gb_mbc5_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc5_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc5_reset(gb_cart *cart);

/* --- System counter and timer (timer.c; phase-3.md, M4, D1, D2) --------- */

/* One 16-bit counter of clocks, stepped by 4 once per M-cycle. DIV is its
 * upper byte; the timer, the serial port and the APU watch its bits. Every
 * change goes through gb_timer_set_counter(), which reports falling edges to
 * them, as SameBoy's GB_set_internal_div_counter() does (timing.c:271-295). */
typedef struct gb_timer {
    uint16_t counter;
    uint8_t tima;
    uint8_t tma;
    uint8_t tac;    /* bits 2-0 */
    uint8_t input;  /* the latch: last TAC.enable AND counter[bit] (D2) */
    uint8_t reload; /* overflow state, TIMA_* in timer.c (D2) */
    uint8_t held;   /* clocks STOP's DIV reset is still held (timer.c) */
} gb_timer;

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100
 * (phase-3.md, D6). */
void gb_timer_reset(gb_core_t *gb, int power_on);
void gb_timer_set_counter(gb_core_t *gb, uint16_t value);
/* One M-cycle of the counter and the reload state. */
void gb_timer_m_cycle(gb_core_t *gb);
/* $FF04-$FF07, reg = 4-7. */
uint8_t gb_timer_read(const gb_core_t *gb, uint8_t reg);
void gb_timer_write(gb_core_t *gb, uint8_t reg, uint8_t value);

/* --- Serial port (serial.c; phase-3.md, M6, D3) --------------------------- */

typedef struct gb_serial {
    uint8_t sb;
    uint8_t sc;    /* bits 7 and 0; the rest read 1 */
    uint8_t clock; /* the divide-by-two stage after counter bit 7 */
    uint8_t count; /* bits shifted in the current transfer */
    uint8_t sent;  /* the last 8 bits shifted out */
} gb_serial;

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100. */
void gb_serial_reset(gb_core_t *gb, int power_on);
/* A falling edge of counter bit 7. */
void gb_serial_counter_edge(gb_core_t *gb);
uint8_t gb_serial_read(const gb_core_t *gb, uint8_t reg);
void gb_serial_write(gb_core_t *gb, uint8_t reg, uint8_t value);

/* --- Joypad (joypad.c; phase-6.md, M1, M2, M4, D1, D2) ------------------ */

typedef struct gb_joypad {
    uint8_t buttons; /* GB_BUTTON_* as gb_set_joypad() last set them */
    uint8_t changed; /* the buttons changed since they last reached lines */
    uint8_t select;  /* JOYP bits 5-4 as written, which reads return */
    uint8_t wired;   /* the rows wired: select, or more during a switch */
    uint8_t delay;   /* clocks left of the selection switch (M3), or 0 */
    uint8_t lines;   /* JOYP bits 3-0, the visible lines, low = pressed */
} gb_joypad;

/* $CF: both rows selected, every line high. The buttons are kept. */
void gb_joypad_reset(gb_core_t *gb);
void gb_joypad_set_buttons(gb_core_t *gb, uint8_t pressed);
/* `clocks` clocks advance: a selection switch under way may end, and
 * changed buttons reach the lines. */
void gb_joypad_advance(gb_core_t *gb, unsigned clocks);
uint8_t gb_joypad_read(const gb_core_t *gb);
void gb_joypad_write(gb_core_t *gb, uint8_t value);

/* --- APU (apu.c; phase-8.md) --------------------------------------------- */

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
    uint8_t clock_active;  /* PR #790: the duty clock runs past expiry */
    uint8_t duty_output;   /* PR #790: the duty bit latched at each step */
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
    /* What gb_callbacks.audio last reported, by gb_audio_what (D13). */
    uint8_t reported[GB_AUDIO_WHAT_COUNT];
} gb_apu;

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100
 * (D14, D15). Wave RAM is left to power_on_ram() (gb.c). */
void gb_apu_reset(gb_core_t *gb, int power_on);
/* $FF10-$FF3F, reg = $10-$3F. */
uint8_t gb_apu_read(const gb_core_t *gb, uint8_t reg);
void gb_apu_write(gb_core_t *gb, uint8_t reg, uint8_t value);
/* The DIV-APU event: a falling edge of counter bit 12 (timer.c). */
void gb_apu_div_event(gb_core_t *gb);
/* The secondary event: a rising edge of counter bit 12 (timer.c). */
void gb_apu_div_secondary_event(gb_core_t *gb);
/* The counter stepped: two APU cycles more are owed (timer.c). */
void gb_apu_count(gb_core_t *gb);
/* Runs the APU cycles owed (SameBoy's GB_apu_run(gb, true)). */
void gb_apu_run(gb_core_t *gb);
/* Reports every value of gb_audio_what again from 0 (gb.h, D13). */
void gb_apu_report_all(gb_core_t *gb);

/* --- PPU (ppu.c; phase-4.md, M1-M6, M9, M12, D1) ------------------------ */

typedef struct gb_ppu {
    /* Registers $FF40-$FF4B but DMA (Pan Docs, "LCD Control", "LCD Status
     * Registers", "Scrolling", "Palettes"). */
    uint8_t lcdc;
    uint8_t stat; /* bits 6-3, the interrupt selects */
    uint8_t scy, scx;
    uint8_t ly; /* what LY reads */
    uint8_t lyc;
    uint8_t bgp, obp0, obp1;
    uint8_t wy, wx;

    uint8_t line;       /* 0-153 */
    uint16_t dot;       /* 0-456 into the line */
    uint8_t mode;       /* what STAT bits 1-0 read */
    uint8_t first_line; /* the first line after turning the LCD on (M9) */

    /* The STAT interrupt line (M1, M2), as SameBoy splits it
     * (GB_STAT_update, display.c:523-560): the LY value the comparator
     * sees, which is not LY at every dot and is no value at all for a few
     * dots around each LY change (ly_cmp_valid = 0); STAT bit 2, set and
     * cleared only when the comparator is evaluated; the LYC half of the
     * line, which keeps its level while the comparator sees no value; the
     * mode the interrupt logic sees, which is not STAT's (PPU_IRQ_* in
     * ppu.c); and the line itself. */
    uint8_t ly_cmp;
    uint8_t ly_cmp_valid;
    uint8_t lyc_flag;
    uint8_t lyc_line;
    uint8_t irq_mode;
    uint8_t stat_line;

    /* Mode 2 (M4): the OAM entry read next, 0-40 (the OAM row the
     * corruption bug needs follows from it, gb_ppu_oam_row()), and the
     * objects selected: their OAM index and the Y and X the scan read,
     * sorted as SameBoy's visible_objs (display.c:611-651), the next to
     * fetch last: smallest X, then earliest in OAM. Mode 3 drops each one once
     * fetched or passed. */
    uint8_t scan_index;
    uint8_t object_count;
    uint8_t object_index[10];
    uint8_t object_y[10];
    uint8_t object_x[10];
    /* The PPU's two OAM data latches, the even and the odd byte of the
     * last word it read: the scan's Y and X, then the tile and attributes
     * of the object fetched in mode 3 (SameBoy mode2_y_bus, and
     * mode2_x_bus in a union with object_flags, "They're the same bus",
     * gb.h:606-611). An OAM DMA keeps the scan from reloading them (M10). */
    uint8_t oam_even, oam_odd;

    /* Mode 3's object fetch (M5; SameBoy display.c:1942-2030): obj_step,
     * where it is (PPU_OBJ_* in ppu.c); obj_lo, its low tile byte. The OBJ
     * FIFO is four 8-bit shift registers, leftmost pixel in bit 7: the
     * colour's low and high bits, OBP1 selected, behind the background;
     * obj_fifo_count entries left, transparent past the last pixel. */
    uint8_t obj_step;
    /* obj_run_fetched: an object's high tile byte has been read since
     * the last pixel left, so the objects stacked at the same X are
     * fetched outside SameBoy's during_object_fetch, which that read
     * clears and only the next pixel's dot sets again (display.c:1951,
     * 2000, 2030): clearing LCDC.1 neither aborts them nor lands early. */
    uint8_t obj_run_fetched;
    uint8_t obj_lo;
    uint8_t obj_fifo_lo, obj_fifo_hi, obj_fifo_pal, obj_fifo_behind;
    uint8_t obj_fifo_count;

    /* The window (M5; Pan Docs, "Window"), as SameBoy's DMG paths
     * (display.c:508-521, 916-1107, 1870-1945, 2077-2087): wy_triggered,
     * WY matched the line the comparator sees in this frame; wy_check_in,
     * the dots left to a WY check a WY or LCDC write scheduled, or 0;
     * window_y, the window's line counter (0xFF before its first line);
     * wx_triggered, the fetcher is on the window; window_tile_x, the
     * window map column it fetches next; window_fetching, the window has
     * just restarted the fetcher and no pixel has left since (SameBoy's
     * window_is_being_fetched); insert_pixel, a colour 0 pixel leaves
     * next without shifting the FIFO; no_insertion_glitch, an LCDC write
     * cleared LCDC.5 while the window was being fetched, which turns off
     * the one-pixel push of this line; wx_just_changed, the clock right
     * after a WX write lands. */
    uint8_t wy_triggered;
    uint8_t wy_check_in;
    uint8_t window_y;
    uint8_t wx_triggered;
    uint8_t window_tile_x;
    uint8_t window_fetching;
    uint8_t insert_pixel;
    uint8_t no_insertion_glitch;
    uint8_t wx_just_changed;

    /* Mode 3 (M5): the background fetcher and the BG FIFO, as SameBoy's
     * (advance_fetcher_state_machine, render_pixel_if_possible). drawing
     * is 1 while pixels leave the FIFO, one per dot, and 2 for the dot
     * after the last one. x_pos is SameBoy's position_in_line: it counts
     * from -16 (as uint8_t) through the pixels thrown away, then 0-159
     * for the pixels drawn; lcd_x is the screen column written next. The
     * FIFO is two 8-bit shift registers, the low and high bit planes,
     * leftmost pixel in bit 7, with fifo_count pixels left. The fetcher
     * runs fetch_step 0-6, two dots per VRAM read (address, then data),
     * with fetch_addr the address latched for the read. */
    uint8_t drawing;
    uint8_t x_pos;
    uint8_t lcd_x;
    uint8_t fifo_lo, fifo_hi, fifo_count;
    /* Debug state, not hardware: 1 if the FIFO's current load was fetched
     * on the window. Read only by the layer mask in output_pixel(), never
     * by a timing decision (debug-layers.md, point 3; phase-9.md, D16). A
     * load's eight pixels always come from one fetcher, and the colour 0
     * pixel a DMG pushes where WX would start the window counts as
     * background. */
    uint8_t fifo_window;
    uint8_t fetch_step;
    uint8_t fetch_tile, fetch_lo, fetch_hi;
    uint16_t fetch_addr;
    /* SameBoy's batched mode 3 (mode3_batching_length): the dots of a
     * line drawn whole when it ends, batch_start to batch_end, unless a
     * register write replays them one by one first (ppu.c). Not hardware
     * state: the dots it holds back are exactly the ones the pipeline
     * would run with the registers unchanged. */
    uint8_t batched;
    uint16_t batch_start, batch_end;

    /* Frame boundaries for gb_run_frame(): set at VBlank, or with the LCD
     * off once a frame's clocks have passed since the last one. */
    uint8_t frame_ended;
    uint32_t clocks_since_vblank;
    /* The frame after the LCD is turned on, which the panel does not show
     * (M9). */
    uint8_t frame_hidden;
} gb_ppu;

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100
 * (phase-4.md, D9). */
void gb_ppu_reset(gb_core_t *gb, int power_on);
void gb_ppu_advance(gb_core_t *gb, unsigned clocks);
/* The PPU's locks on the CPU's access to VRAM and OAM at the current dot
 * (M7): a set of GB_LOCK_* bits. */
#define GB_LOCK_OAM_READ   0x01u
#define GB_LOCK_OAM_WRITE  0x02u
#define GB_LOCK_VRAM_READ  0x04u
#define GB_LOCK_VRAM_WRITE 0x08u
unsigned gb_ppu_locks(const gb_core_t *gb);
/* The byte offset in OAM of the 8-byte row the OAM scan is reading at the
 * current dot, $00-$A0, or GB_OAM_ROW_NONE when it reads none (phase 5,
 * docs/research/phase-5.md, M2, D2): what the OAM corruption bug
 * corrupts. */
#define GB_OAM_ROW_NONE 0xFFu
uint8_t gb_ppu_oam_row(const gb_core_t *gb);
/* $FF40-$FF4B, reg = $40-$4B. */
uint8_t gb_ppu_read(const gb_core_t *gb, uint8_t reg);
void gb_ppu_write(gb_core_t *gb, uint8_t reg, uint8_t value);
/* HACK: (docs/HACKS.md, H1) whether clearing LCDC.1 now lands with the
 * earlier of LCDC's two writes (bus.c, land_write). */
int gb_ppu_obj_clear_lands_early(const gb_core_t *gb);
/* HACK: (docs/HACKS.md, H2) the value a DMG STAT write holds for its first
 * clock: $FF, or $FF without the mode 2 select at the HBlank to OAM edge
 * (bus.c, land_write). */
uint8_t gb_ppu_stat_write_conflict(const gb_core_t *gb);

/* --- OAM DMA (dma.c; phase-4.md, M10) ------------------------------------ */

typedef struct gb_dma {
    uint8_t reg; /* what DMA ($FF46) reads: the last value written */
    /* SameBoy's dma_current_dest (Core/memory.c:1879-1917): $FF for the
     * warm-up after a write, $00-$9F the OAM byte copied next, $A0 once
     * all 160 are copied, $A1 idle. */
    uint8_t dest;
    uint16_t src;       /* the address read next */
    uint8_t phase;      /* clocks toward the next step, 0-3 */
    uint8_t restarting; /* the write started it over a running transfer */
} gb_dma;

/* Idle, DMA reading $FF (SameBoy GB_reset, gb.c:1745, 1783). */
void gb_dma_reset(gb_core_t *gb);
/* Runs the transfer for that many clocks. */
void gb_dma_advance(gb_core_t *gb, unsigned clocks);
/* The external data bus (bus.c): whether a read at addr is answered, the
 * bus's value at clock, and a value driven on it at clock. */
int gb_bus_answers(const gb_core_t *gb, uint16_t addr);
uint8_t gb_ext_bus_at(const gb_core_t *gb, uint64_t clock);
void gb_ext_bus_drive(gb_core_t *gb, uint16_t addr, uint8_t value,
                      uint64_t clock);
uint8_t gb_dma_read(const gb_core_t *gb);
void gb_dma_write(gb_core_t *gb, uint8_t value);
/* 1 while a transfer is active, its warm-up included. */
int gb_dma_active(const gb_core_t *gb);
/* 1 if a CPU access to addr would meet the DMA on its bus. */
int gb_dma_conflict(const gb_core_t *gb, uint16_t addr);
/* 1 if a CPU read of $FE00-$FEFF sees $FF because of the DMA. */
int gb_dma_blocks_oam_read(const gb_core_t *gb);

/* --- The machine --------------------------------------------------------- */

struct gb_core {
    /* First member: the bus converts the gb_cpu pointer the CPU passes back
     * into the core (C17 6.7.2.1p15). */
    gb_cpu cpu;

    gb_callbacks callbacks;
    gb_pixel *framebuffer;
    /* Debug layer switches (gb_set_hidden_layers; debug-layers.md;
     * phase-9.md, D16), not emulated state: AND masks applied to the pixel
     * leaving the FIFO (ppu.c, output_pixel). layer_bg_mask is indexed by
     * the FIFO load's window flag: 3 shows the background (0) or the
     * window (1) colour, 0 makes it colour 0. layer_obj_mask is $FF to
     * show the object pixel, $FC to drop its colour, which leaves it
     * transparent. gb_init() shows every layer; gb_reset() keeps them. */
    uint8_t layer_bg_mask[2];
    uint8_t layer_obj_mask;

    uint64_t clocks; /* since gb_reset() */
    /* The clock up to which the cartridge's own clock has run: the bus
     * runs it lazily, before each write to the cartridge (bus.c). */
    uint64_t cart_clock;
    /* Clocks of past M-cycles the bus has not handed the PPU yet (bus.c):
     * those of the M-cycles since the last access. */
    uint32_t ppu_owed;
    /* The same for the OAM DMA, counting only M-cycles in which the CPU
     * was neither halted, stopped nor locked (bus.c). */
    uint32_t dma_owed;
    /* While the bus runs a stretch of owed time (bus.c, run_stretch): the
     * DMA clocks in it, those the PPU has caught the DMA up by in mode 3,
     * and the clocks of it the PPU has run (ppu.c, dma_sync). 0 between
     * stretches. */
    uint32_t dma_due;
    uint32_t dma_paid;
    uint32_t stretch_clock;
    /* The clock the PPU has run to (bus.c, run_stretch), and the clock
     * the DMA's reads see and drive the external bus at (run_owed). */
    uint64_t ppu_clock;
    uint64_t dma_bus_clock;
    uint8_t stop_requested;
    /* The external data bus (bus.c): the last value an access drove on
     * it, and the clock it was driven at. */
    uint8_t ext_bus;
    uint64_t ext_bus_clock;

    /* Seed of the power-on RAM, set by gb_init() (power_on.h; phase-4.md,
     * D6). */
    uint64_t power_on_seed;

    /* The boot ROM (phase-4.md, M11): loaded by gb_load_boot_rom(), mapped
     * over $0000-$00FF from gb_reset() until $FF50 bit 0 is written. */
    uint8_t boot_rom[GB_DMG_BOOT_ROM_SIZE];
    uint8_t boot_rom_loaded;
    uint8_t boot_rom_mapped;

    uint8_t ie;    /* IE, $FFFF: 8 bits of plain storage (GBCTR) */
    uint8_t iflag; /* IF, $FF0F: bits 4-0 */

    gb_cart cart;
    gb_timer timer;
    gb_serial serial;
    gb_joypad joypad;
    gb_ppu ppu;
    gb_dma dma;
    gb_apu apu;

    uint8_t vram[0x2000];
    uint8_t wram[0x2000];
    uint8_t oam[0xA0];
    uint8_t hram[0x7F];
};

/* --- Bus (bus.c; phase-3.md, M1-M3, D4, D5) ----------------------------- */

/* What the CPU reads at addr. No read in phase 3 has a side effect, so the
 * same function serves gb_peek(). */
uint8_t gb_bus_read(const gb_core_t *gb, uint16_t addr);
void gb_bus_write(gb_core_t *gb, uint16_t addr, uint8_t value);
/* Hands the PPU the clocks the bus still owes it (bus.c). gb_step() and
 * gb_run_frame() call it after every instruction. */
void gb_bus_sync(gb_core_t *gb);

#endif /* GB_CORE_CORE_H */
