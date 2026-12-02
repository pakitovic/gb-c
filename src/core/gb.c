/*
 * gb.c - the public API of include/gb/gb.h on top of the core's units
 * (docs/research/phase-3.md, M9).
 */
#include "core.h"

#include <stdalign.h>
#include <string.h>

size_t gb_core_size(void)
{
    return sizeof(struct gb_core);
}

gb_status gb_init(void *memory, size_t memory_size, gb_model model,
                  gb_core_t **out)
{
    gb_core_t *gb = memory;

    /* gb.h asks for memory aligned for any object type; the core checks
     * what it needs itself. Not max_align_t: MSVC's C mode lacks it.
     * uintptr_t is optional in C17 7.20.1.4, but every target of AGENTS.md
     * has it. */
    if (memory == NULL || out == NULL || memory_size < sizeof *gb
        || (uintptr_t)memory % alignof(struct gb_core) != 0u)
        return GB_ERR_INVALID_ARGUMENT;
    if (model != GB_MODEL_DMG_B)
        return GB_ERR_UNSUPPORTED;
    memset(gb, 0, sizeof *gb);
    *out = gb;
    return GB_OK;
}

/* Power cycle without a boot ROM: execution starts at $0100 with SP =
 * $FFFE (Pan Docs, "Power Up Sequence"). Each unit sets the rest of its
 * post-boot state in its own reset (phase-3.md, D6). WRAM, HRAM, VRAM and
 * OAM hold garbage on hardware; gb-c keeps them zero, deterministic like
 * SameBoy's tester (phase-1.md, D5). */
void gb_reset(gb_core_t *gb)
{
    memset(&gb->cpu, 0, sizeof gb->cpu);
    gb->cpu.pc = 0x0100u;
    gb->cpu.sp = 0xFFFEu;
    gb->clocks = 0u;
    gb->frame_clocks = 0u;
    gb->stop_requested = 0u;
    gb->ie = 0u;
    gb->iflag = 0u;
    gb_cart_reset(&gb->cart);
    gb->timer.counter = 0u;
    gb_serial_reset(gb);
    memset(gb->vram, 0, sizeof gb->vram);
    memset(gb->wram, 0, sizeof gb->wram);
    memset(gb->oam, 0, sizeof gb->oam);
    memset(gb->hram, 0, sizeof gb->hram);
}

gb_status gb_load_rom(gb_core_t *gb, const uint8_t *rom, size_t size)
{
    return gb_cart_load(&gb->cart, rom, size);
}

/* gb-c runs the boot ROM itself from phase 4 on (docs/ROADMAP.md). */
gb_status gb_load_boot_rom(gb_core_t *gb, const uint8_t *boot_rom,
                           size_t size)
{
    (void)gb;
    if (boot_rom == NULL)
        return GB_OK;
    if (size != GB_DMG_BOOT_ROM_SIZE)
        return GB_ERR_BAD_ROM;
    return GB_ERR_UNSUPPORTED;
}

void gb_set_callbacks(gb_core_t *gb, const gb_callbacks *callbacks)
{
    if (callbacks != NULL)
        gb->callbacks = *callbacks;
    else
        memset(&gb->callbacks, 0, sizeof gb->callbacks);
}

uint32_t gb_step(gb_core_t *gb)
{
    uint64_t start = gb->clocks;

    gb_cpu_run(&gb->cpu);
    return (uint32_t)(gb->clocks - start);
}

/* With no PPU the LCD is never on, so a frame is GB_CLOCKS_PER_FRAME clocks
 * of a free-running frame clock; the call ends at the first instruction
 * boundary at or past the frame's end, and the overshoot counts towards
 * the next frame, so frames stay on multiples of a frame. */
uint32_t gb_run_frame(gb_core_t *gb)
{
    uint64_t start = gb->clocks;

    gb->stop_requested = 0u;
    while (gb->frame_clocks < GB_CLOCKS_PER_FRAME && !gb->stop_requested)
        gb_cpu_run(&gb->cpu);
    if (gb->frame_clocks >= GB_CLOCKS_PER_FRAME)
        gb->frame_clocks -= GB_CLOCKS_PER_FRAME;
    gb->stop_requested = 0u;
    return (uint32_t)(gb->clocks - start);
}

void gb_request_stop(gb_core_t *gb)
{
    gb->stop_requested = 1u;
}

/* The joypad comes with its own phase (phase-3.md, D5). */
void gb_set_joypad(gb_core_t *gb, uint8_t pressed)
{
    (void)gb;
    (void)pressed;
}

void gb_set_framebuffer(gb_core_t *gb, gb_pixel *pixels)
{
    gb->framebuffer = pixels;
}

void gb_get_cpu_regs(const gb_core_t *gb, gb_cpu_regs *out)
{
    out->a = gb->cpu.a;
    out->f = gb->cpu.f;
    out->b = gb->cpu.b;
    out->c = gb->cpu.c;
    out->d = gb->cpu.d;
    out->e = gb->cpu.e;
    out->h = gb->cpu.h;
    out->l = gb->cpu.l;
    out->sp = gb->cpu.sp;
    out->pc = gb->cpu.pc;
}

uint8_t gb_peek(const gb_core_t *gb, uint16_t addr)
{
    return gb_bus_read(gb, addr);
}

uint64_t gb_clock_count(const gb_core_t *gb)
{
    return gb->clocks;
}

/* ICD: phase 9. */
void gb_icd_set_joyp(gb_core_t *gb, uint8_t value)
{
    (void)gb;
    (void)value;
}
