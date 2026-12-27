/*
 * gb.h - public API of the gb-c Game Boy emulation core.
 *
 * DRAFT (phase 0): this header is a contract under review. Nothing behind it
 * is implemented yet; phase 0 contains no emulation.
 *
 * Ground rules (AGENTS.md):
 *   - Strict ISO C17 (and C11), no extensions. Safe to include from C++.
 *   - No global state: every function takes the core it acts on.
 *   - No allocation inside the core: the frontend owns all memory and lends
 *     it to the core (core state, ROM, framebuffer).
 *   - No platform knowledge: no files, threads or clocks. The core never
 *     paces itself against wall-clock time; the frontend decides how much
 *     emulated time to run and when.
 *
 * Portability rules for this header:
 *   - Only fixed-width integer types cross the API. No enum is stored in a
 *     struct (an enum's size is implementation-defined, C17 6.7.2.2p4).
 *   - Function pointers are never converted to or from void * (undefined in
 *     ISO C); callbacks receive the frontend's void *user instead.
 *   - The layout of gb_core_t is private. Its size is only known at run time.
 *
 * Units of time: a "clock" is one period of the 4,194,304 Hz master clock
 * (Pan Docs, "Timing"). On DMG it equals one CPU T-cycle; a CPU M-cycle is
 * 4 clocks. Counting in master clocks keeps CGB double speed (an M-cycle of
 * 2 clocks) an integer later on.
 */
#ifndef GB_GB_H
#define GB_GB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --- Version -------------------------------------------------------------
 * The API is unstable until 1.0: any minor bump may break source
 * compatibility. The core is always built from source together with its
 * frontend, so no binary (ABI) compatibility is promised. */
#define GB_API_VERSION_MAJOR 0
#define GB_API_VERSION_MINOR 1

/* --- Constants ------------------------------------------------------------ */

/* Values that may exceed 65535 use UINT32_C: int may be 16 bits wide in ISO
 * C, and 456u * 154u would then wrap silently. */

/* Visible LCD area in pixels (Pan Docs, "Rendering overview"). */
#define GB_SCREEN_WIDTH  160u
#define GB_SCREEN_HEIGHT 144u

/* Master clock frequency in Hz of a Game Boy with its own crystal (Pan
 * Docs, "Timing"). A Super Game Boy takes its clock from its host:
 * gb_clock_rate() gives the rate of each model. */
#define GB_CLOCK_HZ UINT32_C(4194304)

/* One LCD frame: 154 lines of 456 dots (Pan Docs, "Rendering overview"). */
#define GB_CLOCKS_PER_LINE  UINT32_C(456)
#define GB_LINES_PER_FRAME  UINT32_C(154)
#define GB_CLOCKS_PER_FRAME (GB_CLOCKS_PER_LINE * GB_LINES_PER_FRAME)

/* Size of the DMG boot ROM in bytes (Pan Docs, "Power Up Sequence"), the
 * MGB's and the SGB's included. */
#define GB_DMG_BOOT_ROM_SIZE 256u
/* Size of the CGB boot ROM in bytes: mapped at $0000-$00FF and
 * $0200-$08FF, with the cartridge's header between them (Pan Docs, "Power
 * Up Sequence", "Size"; docs/research/phase-15.md, M3, D9). */
#define GB_CGB_BOOT_ROM_SIZE 2304u

/* --- Status codes --------------------------------------------------------- */

typedef enum gb_status {
    GB_OK = 0,
    GB_ERR_INVALID_ARGUMENT, /* NULL pointer, bad size or misaligned memory */
    GB_ERR_UNSUPPORTED,      /* valid request this build does not implement */
    GB_ERR_BAD_ROM,          /* ROM or boot ROM rejected (size, header) */
    GB_ERR_BAD_STATE         /* save state refused (gb_load_state) */
} gb_status;

/* --- Models ----------------------------------------------------------------
 * The model is state the core holds, chosen by the frontend and never
 * guessed from the ROM (docs/research/phase-12.md, M1, D7). More are added
 * with the phase that implements them (CGB in phase 15).
 * Value 0 is never a model, so a zero-initialised variable is detected as
 * invalid, and GB_MODEL_DMG_B keeps the value save states were written
 * with.
 *
 * GB_MODEL_DMG_A is a name for the DMG-B: no test tells the two revisions
 * apart. GB_MODEL_MGL, the Game Boy Light, is a name for the MGB, as
 * SameBoy emulates it (maintainer's decision, 2026-12-11; phase-12.md,
 * D15). The Super Game Boy is three models, since its clock rate is its
 * host's: the SGB on an NTSC Super NES (21,477,272 / 5 Hz), the same on a
 * PAL one (21,281,370 / 5 Hz) and the SGB2, with a 4,194,304 Hz crystal of
 * its own. GB_MODEL_SGB is a name for the NTSC one, as SameBoy's
 * (docs/research/phase-13.md, M2, D4); gb_clock_rate() gives each model's
 * rate. gb_init() answers GB_ERR_UNSUPPORTED for a model the build does
 * not implement. On the SGB models the core is the Game Boy side alone,
 * what SameBoy calls a NO_SFC model (phase-13.md, D7, D18). A save state
 * names its model and only a core of that model loads it.
 *
 * The Game Boy Color is six models, one for each CPU revision, as in
 * SameBoy (docs/research/phase-15.md, "The models", D3): the CGB-E, the
 * reference; the CGB-D; the CGB-C; the CGB-B; the CGB-A; and the CGB-0,
 * with its own boot ROM.
 *
 * The Game Boy Advance running a Game Boy or Game Boy Color cartridge is
 * one more, the AGB-A, a CGB with differences of its own (docs/research/
 * phase-16.md, D2, D3). The AGB-0 is the same model with another boot ROM,
 * and the Game Boy Player has no name here. */
typedef enum gb_model {
    GB_MODEL_DMG_B = 1, /* DMG, CPU revision B */
    GB_MODEL_DMG_A = GB_MODEL_DMG_B,
    GB_MODEL_DMG_0 = 2, /* DMG, CPU revision 0: its own boot ROM */
    GB_MODEL_DMG_C = 3, /* DMG, CPU revision C */
    GB_MODEL_MGB = 4,   /* Game Boy Pocket */
    GB_MODEL_MGL = GB_MODEL_MGB,
    GB_MODEL_SGB_NTSC = 5, /* Super Game Boy on an NTSC Super NES */
    GB_MODEL_SGB = GB_MODEL_SGB_NTSC,
    GB_MODEL_SGB_PAL = 6, /* Super Game Boy on a PAL Super NES */
    GB_MODEL_SGB2 = 7,    /* Super Game Boy 2 */
    GB_MODEL_CGB_E = 8,   /* Game Boy Color, CPU revision E */
    GB_MODEL_CGB_D = 9,   /* Game Boy Color, CPU revision D */
    GB_MODEL_CGB_C = 10,  /* Game Boy Color, CPU revision C */
    GB_MODEL_CGB_B = 11,  /* Game Boy Color, CPU revision B */
    GB_MODEL_CGB_0 = 12,  /* Game Boy Color, CPU revision 0: its own boot ROM */
    GB_MODEL_CGB_A = 13,  /* Game Boy Color, CPU revision A */
    GB_MODEL_AGB_A = 14   /* Game Boy Advance, CPU revision A */
} gb_model;

/* --- Joypad ----------------------------------------------------------------
 * One bit per button, set = pressed. Passed to gb_set_joypad(). */
#define GB_BUTTON_RIGHT  0x01u
#define GB_BUTTON_LEFT   0x02u
#define GB_BUTTON_UP     0x04u
#define GB_BUTTON_DOWN   0x08u
#define GB_BUTTON_A      0x10u
#define GB_BUTTON_B      0x20u
#define GB_BUTTON_SELECT 0x40u
#define GB_BUTTON_START  0x80u

/* --- Pixels ----------------------------------------------------------------
 * One pixel is a uint16_t whose meaning depends on the model, so DMG and CGB
 * share one video path:
 *   - DMG: the 2-bit shade index (0-3) after BGP/OBP0/OBP1, or
 *     GB_PIXEL_LCD_OFF where the LCD drives no pixel.
 *   - CGB (phase 15): the raw 15-bit colour from palette RAM, bit 15 clear
 *     (Pan Docs, "LCD Color Palettes (CGB only)").
 * Turning a pixel into a screen colour (DMG greens, CGB colour correction) is
 * the frontend's job: the core reports what the LCD is told, not how a given
 * screen shows it. */
typedef uint16_t gb_pixel;

/* DMG: no pixel driven. The frames handed over while the LCD is off, the
 * first frame after it is turned on, which the panel does not show, and
 * the frames of STOP mode with the LCD off; SameBoy paints them with its
 * palette's fifth entry, the colour of an LCD that is off, a little
 * lighter than shade 0 on its green palettes (Core/display.c:8-11,
 * 221-247; docs/research/phase-9.md, D29). STOP mode with the LCD on
 * hands over shade 0 instead (phase-6.md, D9). A CGB hands those frames
 * over white, the colour $7FFF, as SameBoy does (display.c:226-228;
 * docs/research/phase-15.md, step 4), so this value never meets a CGB's
 * 15-bit colour $0004. */
#define GB_PIXEL_LCD_OFF ((gb_pixel)4u)

/* --- Audio ----------------------------------------------------------------
 * The values the APU's mixer reads, reported through gb_callbacks.audio:
 * the four channel levels (0-15), NR50 ($FF24), NR51 ($FF25) and the mask of
 * enabled DACs (bit 0 CH1 to bit 3 CH4). Pan Docs, "Audio Details",
 * "Mixer"; docs/research/phase-8.md, D13.
 *
 * An AGB sums the channels as numbers, with no DAC to turn off: its mask
 * is always $0F, and the value of CH1, CH2 and CH4 holds in bits 4-7 the
 * bias its mix adds, the channel's volume while it is active and 0 while
 * it is not (docs/research/phase-16.md, M2). */
typedef enum gb_audio_what {
    GB_AUDIO_CH1,
    GB_AUDIO_CH2,
    GB_AUDIO_CH3,
    GB_AUDIO_CH4,
    GB_AUDIO_NR50,
    GB_AUDIO_NR51,
    GB_AUDIO_DACS
} gb_audio_what;

#define GB_AUDIO_WHAT_COUNT 7

/* --- Callbacks -------------------------------------------------------------
 * Every member may be NULL, which disables that event. Inside a callback the
 * frontend may only call gb_request_stop(), gb_set_framebuffer() and the
 * read-only inspection functions; any other call is undefined. */
typedef struct gb_callbacks {
    void *user; /* passed back unchanged to every callback */

    /* A frame ended: the framebuffer holds a complete frame. The
     * frontend may swap buffers here with gb_set_framebuffer(). Same role as
     * SameBoy's GB_set_vblank_callback, and called when SameBoy calls it:
     * at VBlank, and, with the LCD off, once per frame's clocks with a
     * blank frame. The first frame after the LCD is turned on is blank
     * too, because the LCD does not show it, unless a CGB repeats its last
     * picture (gb_frame_repeated()). On an SGB model the frame is
     * its host's: it ends as the 144th visible line since the vertical
     * reset does, before that line's icd_hreset, wherever LY is, no frame
     * is blanked, and one turned off and on in VBlank skips a frame
     * (docs/research/phase-13.md, D30). */
    void (*vblank)(void *user);

    /* What the APU's mixer sees changed (docs/research/phase-8.md, D13):
     * what names the value (gb_audio_what) and value is its new value.
     * clock is gb_clock_count() at the change, counted to the APU cycle
     * (2 clocks) inside the instruction that caused it, so a frontend can
     * place it in time; calls come in clock order. Within one clock their
     * order is not defined and a value may be reported more than once, the
     * last call holding. Called only when the value changes. A channel's level
     * is the 0-15 its DAC is fed, the value SameBoy passes to update_sample()
     * (Core/apu.c), held while its DAC is off; NR50 and NR51 are the registers'
     * values; the DAC mask has bit n set while channel n + 1's DAC is on. The
     * core keeps no sample buffer and knows no host rate: turning these changes
     * into PCM (high-pass filter, DAC fade, resampling) is the output module's,
     * include/gb/gb_audio.h (D20, D28). Every value starts at 0: gb_reset()
     * and a successful gb_load_rom() start them at 0 again and report,
     * with their first clock, each one their state holds otherwise (the
     * post-boot state without a boot ROM has NR50 $77, NR51 $F3 and CH1's
     * DAC on; D15), so a frontend sets its copies to 0 before it calls
     * them (gb_audio_reset(), include/gb/gb_audio.h). */
    void (*audio)(void *user, uint64_t clock, gb_audio_what what,
                  uint8_t value);

    /* The link port, bit by bit, as SameBoy's two serial callbacks
     * (GB_set_serial_transfer_bit_start_callback and _end_callback;
     * docs/research/phase-14.md, M4, D4). Both are called only for a
     * transfer on the port's internal clock (SC bits 7 and 0 set).
     *
     * serial_bit_start: the port puts bit (0 or 1), SB bit 7, on its data
     * out line. Called at the SC write that starts the transfer and after
     * each shift but the eighth; never for an SB write.
     *
     * serial_bit_end: the internal clock's edge, one every 512 clocks. SB
     * has moved one place left, and the value returned, 0 or not 0, is
     * the bit on the data in line, which enters at SB bit 0. With no
     * callback the bit is 1, the line's level with nothing connected. At
     * the eighth edge SC bit 7 is already clear and IF bit 3 set when it
     * is called.
     *
     * From inside either, gb_serial_out() and gb_serial_clock() may be
     * called on another core, the one at the far end of the cable. */
    void (*serial_bit_start)(void *user, int bit);
    int (*serial_bit_end)(void *user);

    /* Called once the opcode fetch M-cycle of the instruction at pc has
     * ended, before the instruction's remaining cycles run. Same point as
     * SameBoy's GB_set_execution_callback. For test benches and tracers
     * (docs/research/phase-1.md, D2 and D5). */
    void (*instruction)(void *user, uint16_t pc, uint8_t opcode);

    /* The cartridge's rumble motor line changed: on is 1 when the motor is
     * driven, 0 when it stops, and clock is gb_clock_count() at the write
     * that changed it. Only MBC5 cartridges with a motor (header types
     * $1C-$1E) drive the line, with bit 3 of the RAM bank register (Pan
     * Docs, "MBC5"). Called once per change, never for a write that
     * leaves the line as it was. Games pulse the line to set the motor's
     * strength; averaging the pulses is the frontend's (SameBoy's
     * Core/rumble.c does it inside the core). gb_reset() and a successful
     * gb_load_rom() turn the line off: if it was on, they call this with
     * on 0 and the clock count they leave (0 after a reset).
     * docs/research/phase-7.md, D9, D16. */
    void (*rumble)(void *user, int on, uint64_t clock);

    /* --- ICD (Super Game Boy) interface ----------------------------------
     * How an SGB model meets its host, the Super Game Boy library
     * (gb/gb_sgb.h) or the bsnes plugin. Mirrors SameBoy's
     * GB_icd_*_callback_t on its _NO_SFC models (Core/gb.h). Called on
     * the SGB models only (GB_MODEL_SGB_NTSC, _SGB_PAL, _SGB2); on any
     * other model they are never called (docs/research/phase-13.md, D7). */

    /* One pixel of a line; pixel is the 2-bit shade index (0-3). As a
     * visible line's mode 3 ends the core hands over its 160 pixels, left
     * to right; if the LCD is turned off in the middle of mode 3, the
     * pixels that had left. The pixels are read from the framebuffer, so
     * a host that wants them lends one (gb_set_framebuffer()). */
    void (*icd_pixel)(void *user, uint8_t pixel);
    /* Horizontal reset: a visible line ended, after its pixels. 144 per
     * frame; a line the LCD was turned off in has none. */
    void (*icd_hreset)(void *user);
    /* Vertical reset: line 153 ended and the PPU starts a new frame. */
    void (*icd_vreset)(void *user);
    /* The game wrote value to P1 ($FF00), on every write, changed or not.
     * SGB command packets travel over the P14/P15 lines (Pan Docs, "SGB
     * Command Packet"). From inside this one the host may also call
     * gb_icd_set_joyp(), as an SGB answers a write. */
    void (*joyp_write)(void *user, uint8_t value);
} gb_callbacks;

/* --- CPU state, for inspection ------------------------------------------- */
typedef struct gb_cpu_regs {
    uint8_t a, f, b, c, d, e, h, l;
    uint16_t sp, pc;
} gb_cpu_regs;

/* The core's state. Its layout is private; only its size is public. */
typedef struct gb_core gb_core_t;

/* --- Lifecycle -------------------------------------------------------------
 *
 * The frontend allocates gb_core_size() bytes, aligned for any object type
 * (malloc() memory qualifies; a static buffer needs alignas(max_align_t)),
 * and calls gb_init() on them. The core keeps no pointer to anything it was
 * not lent explicitly, has nothing to release, and its memory may be freed
 * at any time after the last call. */

size_t gb_core_size(void);

/* Initialises a core for model in memory and stores it in *out. The machine
 * starts powered off: load a ROM, then gb_reset(). */
gb_status gb_init(void *memory, size_t memory_size, gb_model model,
                  gb_core_t **out);

/* The model's master clock in Hz, the clocks one second of real time
 * holds: GB_CLOCK_HZ for every model with a crystal of its own, the Super
 * NES's master clock divided by 5 for the SGB (SameBoy SGB_NTSC_FREQUENCY,
 * SGB_PAL_FREQUENCY, Core/gb.h; GB_update_clock_rate(), Core/gb.c;
 * docs/research/phase-13.md, M2, D4). A frontend paces and resamples by
 * it, and a cartridge's real-time clock, on its own 32,768 Hz crystal,
 * counts its second with it. 0 for a value that is not a model. */
uint32_t gb_clock_rate(gb_model model);

/* The model gb_init() was given. A library that stands beside the core
 * reads it rather than trust what it is told: the link library refuses a
 * model with no link port (gb/gb_link.h; docs/research/phase-14.md, D8). */
gb_model gb_get_model(const gb_core_t *gb);

/* Power cycle. With a boot ROM loaded execution starts at $0000; without
 * one it starts at $0100 in the model's post-boot state. */
void gb_reset(gb_core_t *gb);

/* Lends the cartridge ROM to the core. It is not copied: it must stay valid
 * and unchanged until another ROM loads with GB_OK or the core is
 * discarded. A ROM that is refused (any other status) leaves the previous
 * cartridge loaded as it was, ROM, RAM and mapper state, so its ROM must
 * stay valid too. */
gb_status gb_load_rom(gb_core_t *gb, const uint8_t *rom, size_t size);

/* Copies the boot ROM into the core (it is small). NULL removes it. Its
 * size is the model's: GB_CGB_BOOT_ROM_SIZE on a CGB model,
 * GB_DMG_BOOT_ROM_SIZE on every other; any other size is GB_ERR_BAD_ROM. */
gb_status gb_load_boot_rom(gb_core_t *gb, const uint8_t *boot_rom, size_t size);

/* Replaces every callback at once. NULL clears them all. */
void gb_set_callbacks(gb_core_t *gb, const gb_callbacks *callbacks);

/* --- Battery-backed save (.sav) --------------------------------------------
 * Cartridge RAM kept by its battery, and for MBC3 the real-time clock, in
 * the .sav layout of BGB, VBA-M and SameBoy: the raw cartridge RAM, then
 * for MBC3 with RTC a 48-byte footer of the live and latched registers and
 * the Unix time of the save (docs/research/phase-7.md, M9, D1, D15). The
 * core reads no clock: the frontend passes the Unix time (seconds since
 * 1970-01-01 UTC) when it saves and loads, and loading advances the RTC
 * by the time elapsed in between (D3), as SameBoy's
 * GB_load_battery_from_buffer() does with its host clock. */

/* Bytes of the .sav buffer for the loaded cartridge; 0 when it keeps
 * nothing (no battery, or a battery with neither RAM nor RTC). */
size_t gb_battery_size(const gb_core_t *gb);

/* Writes the .sav into buffer, of at least gb_battery_size() bytes, with
 * unix_time in the RTC footer. With nothing to keep it writes nothing and
 * returns GB_OK; a NULL or shorter buffer is GB_ERR_INVALID_ARGUMENT. The
 * core is not changed. */
gb_status gb_save_battery(const gb_core_t *gb, uint8_t *buffer, size_t size,
                          uint64_t unix_time);

/* Restores the cartridge RAM, and the RTC advanced from the footer's time
 * to unix_time, from a .sav buffer. Called after gb_load_rom() and
 * gb_reset(). A buffer shorter than the RAM fills what it holds. The RTC
 * takes only a 48-byte footer right after the RAM; with none, or with a
 * footer time after unix_time or before 1997-01-01, nothing elapses and
 * the RTC's day-carry bit is set, as SameBoy hints at a lost clock. A NULL
 * buffer with a non-zero size is GB_ERR_INVALID_ARGUMENT. */
gb_status gb_load_battery(gb_core_t *gb, const uint8_t *buffer, size_t size,
                          uint64_t unix_time);

/* --- Save states -----------------------------------------------------------
 * The whole emulated state of the core in a buffer, field by field with an
 * explicit byte order, so a state holds the same bytes on every target
 * (docs/research/phase-11.md, D7, D8, D17). A state leaves out what is lent
 * or is not emulated: the ROM, the framebuffer, the callbacks, the layer
 * mask and the boot ROM's bytes (M2). It is taken and loaded between two
 * calls of gb_step() or gb_run_frame(), never from inside a callback (D11),
 * and loaded into a core that has the same ROM loaded (D15); the envelope
 * of the persistence library checks the ROM (D18). The MBC3's and HuC3's
 * clocks come back exactly as saved (D5). */

/* Bytes of a state of the loaded cartridge: it depends on its RAM (D10). */
size_t gb_state_size(const gb_core_t *gb);

/* Writes exactly gb_state_size() bytes into buffer. A NULL or shorter
 * buffer is GB_ERR_INVALID_ARGUMENT. The core is not changed. */
gb_status gb_save_state(const gb_core_t *gb, uint8_t *buffer, size_t size);

/* Restores a state written by gb_save_state(). A state of another format
 * version or model, of another length, with a value out of its range, or
 * with the boot ROM mapped while none is loaded is GB_ERR_BAD_STATE (D8,
 * D9, D20, D21); a NULL buffer is GB_ERR_INVALID_ARGUMENT. A refused load
 * leaves the core untouched. */
gb_status gb_load_state(gb_core_t *gb, const uint8_t *buffer, size_t size);

/* --- Execution -------------------------------------------------------------
 * Each function returns the number of clocks it actually ran. */

/* Runs one CPU instruction (one M-cycle while the CPU is halted or
 * stopped). */
uint32_t gb_step(gb_core_t *gb);

/* Runs until the next frame boundary (the vblank event), or for
 * GB_CLOCKS_PER_FRAME clocks while the LCD is off. */
uint32_t gb_run_frame(gb_core_t *gb);

/* Makes the running gb_step/gb_run_frame call return after the current
 * instruction. Meant to be called from a callback. */
void gb_request_stop(gb_core_t *gb);

/* --- Input ---------------------------------------------------------------- */

/* Sets the buttons currently pressed (GB_BUTTON_* bits). No effect on an
 * SGB model, whose lines its host drives (gb_icd_set_joyp()). */
void gb_set_joypad(gb_core_t *gb, uint8_t pressed);

/* --- Video ------------------------------------------------------------------
 * The frontend lends a buffer of GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT pixels,
 * row-major, like SameBoy's GB_set_pixels_output, so it can point the core
 * straight at texture memory with no extra copy. Unlike SameBoy, pixels are
 * raw gb_pixel values, not colours (no rgb_encode step inside the core).
 * The core writes pixels as the PPU produces them, so the buffer holds a
 * complete frame only at the vblank callback. NULL: no picture is written,
 * and an SGB model hands no ICD pixels over, which it reads from this
 * buffer. */
void gb_set_framebuffer(gb_core_t *gb, gb_pixel *pixels);

/* Whether the frame that just ended repeats the one before: a CGB whose
 * LCD was turned off and on right after a VBlank keeps its picture for the
 * frame it does not show, where the other models and a longer pause go
 * blank. The framebuffer is blank then: the frontend goes on showing the
 * last frame it was handed, itself blank if the pause handed one over, and
 * may lend the same buffer again (SameBoy's GB_VBLANK_TYPE_REPEAT). A state
 * does not hold that frame: right after a load the frontend has the one
 * from before it, or none. Asked in the vblank callback, or after
 * gb_run_frame(). */
int gb_frame_repeated(const gb_core_t *gb);

/* Debug layer switches (docs/research/debug-layers.md; phase-9.md, D16).
 * A set bit hides that layer from the picture: a hidden background or
 * window pixel becomes colour 0 through BGP, so an object behind it shows,
 * and a hidden object pixel is ignored, as with LCDC.1 clear. Only the
 * pixel leaving the FIFO is masked: the PPU fetches, times its mode 3 and
 * raises its interrupts as with every layer shown. 0, the state after
 * gb_init(), shows every layer; gb_reset() keeps the mask, as SameBoy
 * keeps its GB_set_background_rendering_disabled() and
 * GB_set_object_rendering_disabled() flags. The mask is not emulated
 * state: a frontend that restores a copy of the core sets it again. */
#define GB_LAYER_BG     0x01u
#define GB_LAYER_WINDOW 0x02u
#define GB_LAYER_OBJ    0x04u

void gb_set_hidden_layers(gb_core_t *gb, uint8_t layers);

/* --- Inspection (test bench, tracers, debuggers) ---------------------------
 * Side-effect free: none of these advances emulated time or changes state. */

void gb_get_cpu_regs(const gb_core_t *gb, gb_cpu_regs *out);

/* Reads the byte the CPU would see at addr, without access side effects.
 * Where nothing answers (disabled or absent cartridge RAM) that is the
 * external data bus's last value, which decays to $FF a few clocks after
 * it was driven, so the result depends on when it is called and a later
 * call may differ with no emulated access in between. */
uint8_t gb_peek(const gb_core_t *gb, uint16_t addr);

/* Clocks elapsed since the last gb_reset(). */
uint64_t gb_clock_count(const gb_core_t *gb);

/* What the APU's mixer sees, as the core last reported it through
 * gb_callbacks.audio (0 for a what out of range), and the cartridge's
 * rumble motor line, 1 while driven. After a gb_load_state() the frontend
 * brings its output module and its rumble to these, as it does after a
 * rewind (docs/research/phase-11.md, D19): the core reports nothing on a
 * load. */
uint8_t gb_mixer_value(const gb_core_t *gb, gb_audio_what what);
int gb_motor_line(const gb_core_t *gb);

/* --- ICD input (Super Game Boy) ------------------------------------------- */

/* Drives the P10-P13 input lines, the low four bits of value, 0 = low, as
 * the SGB's host does (SameBoy: GB_icd_set_joyp), and JOYP reads them at
 * once. The joypad interrupt is requested when some line has been low for
 * four M-cycles in a row, whichever it is: a pulse the core runs fewer
 * M-cycles through requests nothing, nor does a line that falls while
 * another is low, and lines high for only one or two M-cycles do not start
 * the count again (docs/research/phase-6.md, D16). An SGB model has no
 * other lines: gb_set_joypad() has no effect on it, and the lines are all
 * high until the host first drives them. No effect on a model that is not
 * an SGB (docs/research/phase-13.md, D7). */
void gb_icd_set_joyp(gb_core_t *gb, uint8_t value);

/* --- Link port, the far side ------------------------------------------------
 * For whoever stands at the other end of the cable: the link library
 * (gb/gb_link.h) or a peripheral. They mirror SameBoy's
 * GB_serial_get_data_bit() and GB_serial_set_data_bit() (Core/gb.c;
 * docs/research/phase-14.md, M3, D4). gb is the core being clocked from
 * outside. It must be between two instructions, not inside gb_run_frame()
 * or gb_step(); it may be called from another core's serial_bit_start or
 * serial_bit_end. */

/* The bit the port gives to a clock from the other side: SB bit 7 while
 * a transfer on the external clock waits (SC bit 7 set, bit 0 clear); 0
 * with SC bit 7 clear; 1 while the port clocks itself. */
int gb_serial_out(const gb_core_t *gb);

/* One clock pulse from the other side, with bit (0 or not 0) on the data
 * in line. With SC bit 7 set and bit 0 clear SB shifts left, the bit
 * enters at bit 0, and the eighth pulse since the SC write clears SC
 * bit 7 and sets IF bit 3. With SC bit 7 clear, or while the port clocks
 * itself, the pulse is dropped. The CPU's state does not matter: a
 * console in STOP takes the pulse. */
void gb_serial_clock(gb_core_t *gb, int bit);

#ifdef __cplusplus
}
#endif

#endif /* GB_GB_H */
