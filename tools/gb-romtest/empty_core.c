/*
 * The empty core: the phase 1 stand-in for gb-c behind include/gb/gb.h, as
 * tests/sst/empty_cpu.c is for the CPU. It accepts a ROM, lets emulated
 * time pass and emulates nothing: no instruction runs, no pixel is drawn,
 * no serial byte is sent and every address reads $FF. Two things let the
 * benches' self-tests see their own work: the CPU sits at $0100, the
 * handoff an input script counts from, and $FF00 reads back the buttons
 * last set with gb_set_joypad(), active low, one bit each (not JOYP's
 * matrix: $FF with none pressed). It takes two models, the DMG-B and the
 * CGB-E, so that the self-tests have a console for a picture in shades and
 * one for a picture in colours (docs/research/phase-15.md, D10).
 *
 * gb-romtest is linked with it in phase 1 to show that every detector
 * reports fail or timeout when the core does nothing, instead of passing
 * what it cannot have checked (docs/ROADMAP.md, phase 1 gate). From phase
 * 3 on, gb-romtest links the real core, and this one only builds
 * gb-romtest-empty-core and sameboy-compare-empty-core for those phase 1
 * self-tests (tools/gb-romtest/CMakeLists.txt).
 */
#include "gb/gb.h"

#include <string.h>

struct gb_core {
    gb_callbacks callbacks;
    gb_pixel *framebuffer;
    const uint8_t *rom;
    size_t rom_size;
    uint64_t clocks;
    gb_model model;
    uint8_t pressed;
};

size_t gb_core_size(void)
{
    return sizeof(struct gb_core);
}

gb_status gb_init(void *memory, size_t memory_size, gb_model model,
                  gb_core_t **out)
{
    gb_core_t *gb = memory;

    if (memory == NULL || out == NULL || memory_size < sizeof *gb)
        return GB_ERR_INVALID_ARGUMENT;
    if (model != GB_MODEL_DMG_B && model != GB_MODEL_CGB_E)
        return GB_ERR_UNSUPPORTED;
    memset(gb, 0, sizeof *gb);
    gb->model = model;
    *out = gb;
    return GB_OK;
}

gb_model gb_get_model(const gb_core_t *gb)
{
    return gb->model;
}

void gb_reset(gb_core_t *gb)
{
    gb->clocks = 0;
    gb->pressed = 0;
}

gb_status gb_load_rom(gb_core_t *gb, const uint8_t *rom, size_t size)
{
    if (rom == NULL || size == 0)
        return GB_ERR_INVALID_ARGUMENT;
    gb->rom = rom;
    gb->rom_size = size;
    return GB_OK;
}

gb_status gb_load_boot_rom(gb_core_t *gb, const uint8_t *boot_rom, size_t size)
{
    (void)gb;
    if (boot_rom != NULL && size != GB_DMG_BOOT_ROM_SIZE)
        return GB_ERR_BAD_ROM;
    return GB_OK;
}

void gb_set_callbacks(gb_core_t *gb, const gb_callbacks *callbacks)
{
    if (callbacks != NULL)
        gb->callbacks = *callbacks;
    else
        memset(&gb->callbacks, 0, sizeof gb->callbacks);
}

/* The .sav buffer (gb.h): the empty core emulates no cartridge, so it
 * keeps nothing, as the real core does until D18's sixth step
 * (docs/research/phase-7.md). */
size_t gb_battery_size(const gb_core_t *gb)
{
    (void)gb;
    return 0u;
}

gb_status gb_save_battery(const gb_core_t *gb, uint8_t *buffer, size_t size,
                          uint64_t unix_time)
{
    (void)gb;
    (void)buffer;
    (void)size;
    (void)unix_time;
    return GB_ERR_UNSUPPORTED;
}

gb_status gb_load_battery(gb_core_t *gb, const uint8_t *buffer, size_t size,
                          uint64_t unix_time)
{
    (void)gb;
    (void)buffer;
    (void)size;
    (void)unix_time;
    return GB_ERR_UNSUPPORTED;
}

/* Save states (gb.h): the empty core has nothing to keep and refuses any
 * load, so gb-romtest's round trip reports a failure. */
size_t gb_state_size(const gb_core_t *gb)
{
    (void)gb;
    return 0u;
}

gb_status gb_save_state(const gb_core_t *gb, uint8_t *buffer, size_t size)
{
    (void)gb;
    (void)buffer;
    (void)size;
    return GB_ERR_UNSUPPORTED;
}

gb_status gb_load_state(gb_core_t *gb, const uint8_t *buffer, size_t size)
{
    (void)gb;
    (void)buffer;
    (void)size;
    return GB_ERR_UNSUPPORTED;
}

/* The LCD is off: a frame ends every GB_CLOCKS_PER_FRAME clocks, with the
 * vblank event and a blank frame (gb.h), which the empty core never draws.
 * gb-romtest steps the core and ends its frames there. */
static void end_frame_if_due(gb_core_t *gb)
{
    if (gb->clocks % GB_CLOCKS_PER_FRAME == 0u && gb->callbacks.vblank != NULL)
        gb->callbacks.vblank(gb->callbacks.user);
}

/* One M-cycle with nothing in it. */
uint32_t gb_step(gb_core_t *gb)
{
    gb->clocks += 4u;
    end_frame_if_due(gb);
    return 4u;
}

/* To the end of the frame, as gb.h specifies while the LCD is off. */
uint32_t gb_run_frame(gb_core_t *gb)
{
    uint32_t n =
        (uint32_t)(GB_CLOCKS_PER_FRAME - gb->clocks % GB_CLOCKS_PER_FRAME);

    gb->clocks += n;
    end_frame_if_due(gb);
    return n;
}

void gb_request_stop(gb_core_t *gb)
{
    (void)gb;
}

void gb_set_joypad(gb_core_t *gb, uint8_t pressed)
{
    gb->pressed = pressed;
}

void gb_set_framebuffer(gb_core_t *gb, gb_pixel *pixels)
{
    gb->framebuffer = pixels;
}

void gb_set_hidden_layers(gb_core_t *gb, uint8_t layers)
{
    (void)gb;
    (void)layers;
}

void gb_get_cpu_regs(const gb_core_t *gb, gb_cpu_regs *out)
{
    (void)gb;
    memset(out, 0, sizeof *out);
    out->pc = 0x0100u;
}

uint8_t gb_peek(const gb_core_t *gb, uint16_t addr)
{
    if (addr == 0xFF00u)
        return (uint8_t)~gb->pressed;
    return 0xFFu;
}

uint64_t gb_clock_count(const gb_core_t *gb)
{
    return gb->clocks;
}

uint8_t gb_mixer_value(const gb_core_t *gb, gb_audio_what what)
{
    (void)gb;
    (void)what;
    return 0u;
}

int gb_frame_repeated(const gb_core_t *gb)
{
    (void)gb;
    return 0;
}

int gb_motor_line(const gb_core_t *gb)
{
    (void)gb;
    return 0;
}

void gb_icd_set_joyp(gb_core_t *gb, uint8_t value)
{
    (void)gb;
    (void)value;
}

int gb_serial_out(const gb_core_t *gb)
{
    (void)gb;
    return 0;
}

void gb_serial_clock(gb_core_t *gb, int bit)
{
    (void)gb;
    (void)bit;
}
