/*
 * gb.c - the public API of include/gb/gb.h on top of the core's units
 * (docs/research/phase-3.md, M9).
 */
#include "core.h"
#include "power_on.h"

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
    /* The models the core runs so far (docs/research/phase-12.md, D17):
     * every model of gb.h; GB_MODEL_DMG_A is the DMG-B's enumerator and
     * GB_MODEL_MGL the MGB's (D7). */
    if (model != GB_MODEL_DMG_B && model != GB_MODEL_DMG_0
        && model != GB_MODEL_DMG_C && model != GB_MODEL_MGB)
        return GB_ERR_UNSUPPORTED;
    memset(gb, 0, sizeof *gb);
    gb->model = (uint8_t)model;
    gb->power_on_seed = GB_POWER_ON_SEED;
    gb_set_hidden_layers(gb, 0u);
    *out = gb;
    return GB_OK;
}

/* --- Power-on RAM (docs/research/phase-4.md, M13, D6) --------------------- */

/* SameBoy's GB_random() (Core/random.c): one step of a 64-bit linear
 * congruential generator, top byte out. Unsigned arithmetic wraps, as the
 * uint64_t of SameBoy's does. */
static uint8_t power_on_random(uint64_t *state)
{
    *state = *state * UINT64_C(0x27BB2EE687B0B0FD) + UINT64_C(0xB504F32D);
    return (uint8_t)(*state >> 56);
}

/* WRAM, HRAM and OAM as SameBoy's reset_ram() fills them for
 * GB_MODEL_DMG_B (Core/gb.c:1454-1580), with the same draws in the same
 * order, from the seed the core holds: WRAM ANDs or ORs two bytes by bit 8
 * of the address, HRAM and OAM AND or OR three by bit 0 and bit 1. The
 * operands of & and | commute, so SameBoy's unspecified evaluation order
 * does not change the result. Wave RAM is drawn next (gb.c:1605-1619;
 * docs/research/phase-8.md, D14): three draws ANDed on odd bytes, ORed on
 * even ones, for bytes 0-14 only, since SameBoy's loop stops one short of
 * $FF3F, which keeps the 0 of its reset; nothing gb-c fills is drawn after
 * it. VRAM stays zero, as SameBoy leaves it.
 *
 * The MGB (GB_MODEL_MGB in the same function; docs/research/phase-12.md,
 * M3, a and b) draws each WRAM byte once, with no second draw, and two
 * draws for each wave RAM byte instead of three; its HRAM and OAM are the
 * DMG-B's. */
static void power_on_ram(gb_core_t *gb)
{
    uint64_t state = gb->power_on_seed;
    unsigned i;

    for (i = 0; i < sizeof gb->wram; i++) {
        uint8_t v = power_on_random(&state);

        if (gb->model == GB_MODEL_MGB) {
            /* one plain draw */
        } else if (i & 0x100u) {
            v = (uint8_t)(v & power_on_random(&state));
        } else {
            v = (uint8_t)(v | power_on_random(&state));
        }
        gb->wram[i] = v;
    }
    for (i = 0; i < sizeof gb->hram; i++) {
        uint8_t v = power_on_random(&state);

        if (i & 1u) {
            v = (uint8_t)(v | power_on_random(&state));
            v = (uint8_t)(v | power_on_random(&state));
        } else {
            v = (uint8_t)(v & power_on_random(&state));
            v = (uint8_t)(v & power_on_random(&state));
        }
        gb->hram[i] = v;
    }
    for (i = 0; i < sizeof gb->oam; i++) {
        uint8_t v = power_on_random(&state);

        if (i & 2u) {
            v = (uint8_t)(v & power_on_random(&state));
            v = (uint8_t)(v & power_on_random(&state));
        } else {
            v = (uint8_t)(v | power_on_random(&state));
            v = (uint8_t)(v | power_on_random(&state));
        }
        gb->oam[i] = v;
    }
    for (i = 0; i < 15u; i++) {
        uint8_t v = power_on_random(&state);

        if (i & 1u) {
            v = (uint8_t)(v & power_on_random(&state));
            if (gb->model != GB_MODEL_MGB)
                v = (uint8_t)(v & power_on_random(&state));
        } else {
            v = (uint8_t)(v | power_on_random(&state));
            if (gb->model != GB_MODEL_MGB)
                v = (uint8_t)(v | power_on_random(&state));
        }
        gb->apu.regs[GB_APU_REGS - 16u + i] = v;
    }
    gb->apu.regs[GB_APU_REGS - 1u] = 0u;
}

/* F after the DMG boot ROM's last arithmetic instruction: its header
 * check starts A at $19, adds each byte of $0134-$014C and then adds the
 * header checksum at $014D, which leaves A = $00 for a valid header and
 * locks up otherwise (Pan Docs, "The Cartridge Header", $014D). That final
 * ADD sets the flags the boot ROM hands over: Z for the zero sum, N clear,
 * H and C from the carries of A + checksum. Before it A is minus the
 * checksum, so C is set whenever the checksum is not $00, and H whenever
 * its low nibble is not 0. Pan Docs, "Power Up Sequence", gives F = $80
 * for checksum $00 and $B0 otherwise, as SameBoy's dumps record
 * (tests/sameboy-compare); a checksum such as $20 gives $90 instead.
 * Nothing later in the boot ROM touches F: it only loads A and writes
 * $FF50. */
static uint8_t boot_rom_flags(const gb_cart *cart)
{
    unsigned a = 0x19u, sum;
    uint16_t addr;
    uint8_t checksum = gb_cart_read(cart, 0x014Du);
    uint8_t f;

    for (addr = 0x0134u; addr <= 0x014Cu; addr++)
        a = (a + gb_cart_read(cart, addr)) & 0xFFu;
    sum = a + checksum;
    f = (sum & 0xFFu) == 0u ? 0x80u : 0x00u;
    if ((a & 0x0Fu) + (checksum & 0x0Fu) > 0x0Fu)
        f = (uint8_t)(f | 0x20u);
    if (sum > 0xFFu)
        f = (uint8_t)(f | 0x10u);
    return f;
}

/* Power cycle without a boot ROM: the state the DMG boot ROM hands over at
 * $0100 (Pan Docs, "Power Up Sequence"; docs/research/phase-3.md, D6). A =
 * $01 is the value it writes to $FF50 to unmap itself; BC = $0013, DE =
 * $00D8, HL = $014D and SP = $FFFE are what its logo and header loops
 * leave. IF bit 0 is the VBlank the PPU requested while the logo
 * scrolled, never serviced because IE stays $00 (IF = $E1). Each unit
 * sets the rest of its post-boot state in its own reset (D6). WRAM, HRAM
 * and OAM hold what power_on_ram() draws from the core's seed, the same
 * bytes on every power cycle (phase-4.md, D6). The boot ROM writes none of
 * them but the stack bytes its CALLs push below $FFFE, which no test reads
 * and which are not reproduced. VRAM is zero: the logo the boot ROM draws
 * is not drawn without it (phase-4.md, D9).
 *
 * The DMG-0's boot ROM checks the logo and the header before it shows
 * anything and hands over other registers: F = $00 whatever the header
 * (its last arithmetic is not the checksum's), BC = $FF13, DE = $00C1 and
 * HL = $8403 (Pan Docs, "Power Up Sequence", DMG0 column). SameBoy has no
 * DMG-0, so the rest of that model's post-boot state, set by each unit,
 * is the one gb-c itself reaches by running dmg0_boot.bin
 * (tests/sameboy-compare/post-boot-dmg0.txt, regenerated by a test and
 * held to gb_reset() by test_post_boot and test_boot_handoff;
 * docs/research/phase-12.md, D20).
 *
 * With a boot ROM it is a power-on instead (phase-4.md, M11): every CPU
 * register 0, as SameBoy's GB_reset() leaves them (gb.c:1716, a memset of
 * its whole state), IF empty, each unit in its power-on state, and the boot
 * ROM mapped over $0000-$00FF until it writes $FF50. WRAM, HRAM and OAM
 * are drawn from the same seed on both paths, as SameBoy's are before its
 * boot ROM runs. */
static void power_on_reset(gb_core_t *gb)
{
    memset(&gb->cpu, 0, sizeof gb->cpu);
    gb->clocks = 0u;
    gb->cart_clock = 0u;
    gb->ppu_owed = 0u;
    gb->dma_owed = 0u;
    gb->dma_due = 0u;
    gb->dma_paid = 0u;
    gb->stretch_clock = 0u;
    gb->stop_requested = 0u;
    gb->ext_bus = 0xFFu;
    gb->ext_bus_clock = 0u;
    gb->ppu_clock = 0u;
    gb->dma_bus_clock = 0u;
    gb->ie = 0u;
    gb->iflag = 0u;
    gb->boot_rom_mapped = 1u;
    gb_timer_reset(gb, 1);
    gb_serial_reset(gb, 1);
    gb_joypad_reset(gb);
    gb_ppu_reset(gb, 1);
    gb_dma_reset(gb);
    gb_apu_reset(gb, 1);
    memset(gb->vram, 0, sizeof gb->vram);
    power_on_ram(gb);
}

/* gb_reset() and gb_load_rom() turn the cartridge's motor line off; a
 * frontend following the rumble callback hears of it, as SameBoy's reset
 * zeroes rumble_strength and its next report is 0 (Core/rumble.c;
 * docs/research/phase-7.md, D16). */
static void report_motor_off(const gb_core_t *gb, uint8_t was_on)
{
    if (was_on && gb->callbacks.rumble != NULL)
        gb->callbacks.rumble(gb->callbacks.user, 0, gb->clocks);
}

static void reset(gb_core_t *gb)
{
    /* The cartridge's clock runs on its own battery and crystal: a reset
     * neither stops nor clears it (SameBoy keeps its rtc section through
     * GB_reset(), gb.c:1713-1716; phase-7.md, D14). It runs up to now,
     * then counts on from clock 0 with the system. */
    gb_cart_advance(&gb->cart, gb->clocks - gb->cart_clock);
    gb_cart_reset(&gb->cart);
    if (gb->boot_rom_loaded) {
        power_on_reset(gb);
        return;
    }
    gb->boot_rom_mapped = 0u;
    memset(&gb->cpu, 0, sizeof gb->cpu);
    /* mgb_boot.bin is dmg_boot.bin with A = $FF at the handoff (Pan Docs,
     * "Power Up Sequence", MGB column; SameBoy BootROMs/dmg_boot.asm,
     * BOOTUP_A_MGB; tests/sameboy-compare/post-boot-mgb-*.txt). */
    gb->cpu.a = gb->model == GB_MODEL_MGB ? 0xFFu : 0x01u;
    gb->cpu.c = 0x13u;
    if (gb->model == GB_MODEL_DMG_0) {
        gb->cpu.b = 0xFFu;
        gb->cpu.e = 0xC1u;
        gb->cpu.h = 0x84u;
        gb->cpu.l = 0x03u;
    } else {
        gb->cpu.f = boot_rom_flags(&gb->cart);
        gb->cpu.e = 0xD8u;
        gb->cpu.h = 0x01u;
        gb->cpu.l = 0x4Du;
    }
    gb->cpu.pc = 0x0100u;
    gb->cpu.sp = 0xFFFEu;
    gb->clocks = 0u;
    gb->cart_clock = 0u;
    gb->ppu_owed = 0u;
    gb->dma_owed = 0u;
    gb->dma_due = 0u;
    gb->dma_paid = 0u;
    gb->stretch_clock = 0u;
    gb->stop_requested = 0u;
    gb->ext_bus = 0xFFu;
    gb->ext_bus_clock = 0u;
    gb->ppu_clock = 0u;
    gb->dma_bus_clock = 0u;
    gb->ie = 0u;
    gb->iflag = 0x01u;
    gb_timer_reset(gb, 0);
    gb_serial_reset(gb, 0);
    gb_joypad_reset(gb);
    gb_ppu_reset(gb, 0);
    gb_dma_reset(gb);
    gb_apu_reset(gb, 0);
    memset(gb->vram, 0, sizeof gb->vram);
    power_on_ram(gb);
}

void gb_reset(gb_core_t *gb)
{
    uint8_t motor = gb_cart_motor(&gb->cart);

    reset(gb);
    report_motor_off(gb, motor);
}

gb_status gb_load_rom(gb_core_t *gb, const uint8_t *rom, size_t size)
{
    uint8_t motor = gb_cart_motor(&gb->cart);
    gb_status status = gb_cart_load(&gb->cart, rom, size);

    if (status == GB_OK) {
        gb->cart_clock = gb->clocks; /* the new clock starts now (D14) */
        report_motor_off(gb, motor);
        gb_apu_report_all(gb); /* gb.h: the audio values start again */
    }
    return status;
}

/* gb-c runs the boot ROM itself from phase 4 on (docs/ROADMAP.md;
 * phase-4.md, M11). It takes effect at the next gb_reset(). */
gb_status gb_load_boot_rom(gb_core_t *gb, const uint8_t *boot_rom, size_t size)
{
    if (boot_rom == NULL) {
        gb->boot_rom_loaded = 0u;
        return GB_OK;
    }
    if (size != GB_DMG_BOOT_ROM_SIZE)
        return GB_ERR_BAD_ROM;
    memcpy(gb->boot_rom, boot_rom, GB_DMG_BOOT_ROM_SIZE);
    gb->boot_rom_loaded = 1u;
    return GB_OK;
}

/* phase-9.md, D16: one AND mask per layer, so output_pixel() masks with no
 * branch. */
void gb_set_hidden_layers(gb_core_t *gb, uint8_t layers)
{
    gb->layer_bg_mask[0] = (layers & GB_LAYER_BG) ? 0x00u : 0x03u;
    gb->layer_bg_mask[1] = (layers & GB_LAYER_WINDOW) ? 0x00u : 0x03u;
    gb->layer_obj_mask = (layers & GB_LAYER_OBJ) ? 0xFCu : 0xFFu;
}

void gb_set_callbacks(gb_core_t *gb, const gb_callbacks *callbacks)
{
    if (callbacks != NULL)
        gb->callbacks = *callbacks;
    else
        memset(&gb->callbacks, 0, sizeof gb->callbacks);
}

/* The .sav buffer (docs/research/phase-7.md, M9, D1, D15). The cartridge's
 * clock runs lazily (bus.c): saving shows it as it is now without running
 * it, and loading runs it up to now before the footer replaces it. */
size_t gb_battery_size(const gb_core_t *gb)
{
    return gb_cart_battery_size(&gb->cart);
}

gb_status gb_save_battery(const gb_core_t *gb, uint8_t *buffer, size_t size,
                          uint64_t unix_time)
{
    return gb_cart_save_battery(&gb->cart, gb->clocks - gb->cart_clock, buffer,
                                size, unix_time);
}

gb_status gb_load_battery(gb_core_t *gb, const uint8_t *buffer, size_t size,
                          uint64_t unix_time)
{
    gb_cart_advance(&gb->cart, gb->clocks - gb->cart_clock);
    gb->cart_clock = gb->clocks;
    return gb_cart_load_battery(&gb->cart, buffer, size, unix_time);
}

/* One instruction, with every clock handed to the PPU, as SameBoy flushes
 * its pending cycles at the end of every step (flush_pending_cycles,
 * sm83_cpu.c:1718). */
static void run_instruction(gb_core_t *gb)
{
    gb_cpu_run(&gb->cpu);
    gb_bus_sync(gb);
}

uint32_t gb_step(gb_core_t *gb)
{
    uint64_t start = gb->clocks;

    run_instruction(gb);
    gb_apu_run(gb); /* the audio callback reaches the step's end (D13) */
    return (uint32_t)(gb->clocks - start);
}

/* Runs to the next frame boundary: the PPU entering VBlank, or, with the
 * LCD off, a frame's clocks after the last boundary (gb.h; ppu.c). The
 * call ends at the first instruction boundary at or past it. */
uint32_t gb_run_frame(gb_core_t *gb)
{
    uint64_t start = gb->clocks;

    gb->stop_requested = 0u;
    gb->ppu.frame_ended = 0u;
    while (!gb->ppu.frame_ended && !gb->stop_requested)
        run_instruction(gb);
    gb_apu_run(gb); /* the audio callback reaches the frame's end (D13) */
    gb->ppu.frame_ended = 0u;
    gb->stop_requested = 0u;
    return (uint32_t)(gb->clocks - start);
}

void gb_request_stop(gb_core_t *gb)
{
    gb->stop_requested = 1u;
}

void gb_set_joypad(gb_core_t *gb, uint8_t pressed)
{
    gb_joypad_set_buttons(gb, pressed);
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

uint8_t gb_mixer_value(const gb_core_t *gb, gb_audio_what what)
{
    return (unsigned)what < GB_AUDIO_WHAT_COUNT ? gb->apu.reported[what] : 0u;
}

int gb_motor_line(const gb_core_t *gb)
{
    return gb_cart_motor(&gb->cart) != 0u;
}

/* ICD: phase 13. */
void gb_icd_set_joyp(gb_core_t *gb, uint8_t value)
{
    (void)gb;
    (void)value;
}
