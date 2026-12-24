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
    /* Every model the core runs has a rate, and nothing else has
     * (docs/research/phase-12.md, D17; phase-13.md, D4; phase-15.md,
     * D17: the CGB-E from step 3); GB_MODEL_DMG_A is the DMG-B's
     * enumerator, GB_MODEL_MGL the MGB's and GB_MODEL_SGB the NTSC
     * SGB's. */
    if (gb_clock_rate(model) == 0u)
        return GB_ERR_UNSUPPORTED;
    memset(gb, 0, sizeof *gb);
    gb->model = (uint8_t)model;
    gb->power_on_seed = GB_POWER_ON_SEED;
    gb_set_hidden_layers(gb, 0u);
    *out = gb;
    return GB_OK;
}

/* The SGB's clock is its Super NES's master clock divided by 5, NTSC or
 * PAL; every other model has a 4,194,304 Hz crystal, the SGB2 included
 * (SameBoy SGB_NTSC_FREQUENCY, SGB_PAL_FREQUENCY, Core/gb.h:67-70;
 * GB_update_clock_rate(), Core/gb.c; docs/research/phase-13.md, M2). */
uint32_t gb_clock_rate(gb_model model)
{
    switch (model) {
    case GB_MODEL_DMG_B:
    case GB_MODEL_DMG_0:
    case GB_MODEL_DMG_C:
    case GB_MODEL_MGB:
    case GB_MODEL_SGB2:
    case GB_MODEL_CGB_E:
    case GB_MODEL_CGB_D:
    case GB_MODEL_CGB_C:
    case GB_MODEL_CGB_B:
    case GB_MODEL_CGB_A:
    case GB_MODEL_CGB_0:
    case GB_MODEL_AGB_A:
        return GB_CLOCK_HZ;
    case GB_MODEL_SGB_NTSC:
        return UINT32_C(21477272) / 5u;
    case GB_MODEL_SGB_PAL:
        return UINT32_C(21281370) / 5u;
    default:
        return 0u;
    }
}

gb_model gb_get_model(const gb_core_t *gb)
{
    return (gb_model)gb->model;
}

/* One second of the cartridge's own clock in the model's clocks
 * (cart.h, gb_cart_advance()). */
static uint32_t cart_second(const gb_core_t *gb)
{
    return gb_clock_rate((gb_model)gb->model);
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
 * DMG-B's.
 *
 * The SGB's is the DMG-B's, every case of it marked "Unverified" by
 * SameBoy. The SGB2's WRAM is $55 XOR the AND of three draws; the rest of
 * it is the DMG-B's (GB_MODEL_SGB*, GB_MODEL_SGB2* in the same function;
 * docs/research/phase-13.md, M2, D5, D19, D22).
 *
 * The CGB-E's (GB_MODEL_CGB_E in the same function; docs/research/
 * phase-15.md, M3) draws its eight banks of WRAM, 32 KiB, then HRAM, one
 * plain draw a byte. OAM and wave RAM are not drawn: its boot ROM clears
 * OAM and writes wave RAM, so they power on as SameBoy's reset leaves
 * them, 0 (wave RAM: gb_apu_reset()). SameBoy then draws the 96 bytes of
 * $FEA0-$FEFF, which the CGB-E does not keep (cgb.c), and the palette
 * memories, a BGPD byte then an OBPD byte (gb.c:1624-1632; phase-15.md,
 * step 4).
 *
 * The CGB-D's (GB_MODEL_CGB_D in the same function; phase-15.md, step 16)
 * draws each WRAM byte twice and ANDs them where address bit 11 is set,
 * ORs them where it is clear; the rest is the CGB-E's, but that it keeps
 * the 96 bytes of $FEA0-$FEFF (cgb.c, gb_cgb_fea0).
 *
 * The early family's (GB_MODEL_CGB_C in the same function; phase-15.md,
 * step 17) leaves 0 where address bits 3 and 11 differ, with no draw, and
 * ORs five draws elsewhere; the rest is the CGB-D's. Wave RAM stays 0 on
 * the CGB-0, whose boot ROM does not write it.
 *
 * The AGB's (GB_MODEL_AGB_A in the same function, "Unverified"; docs/
 * research/phase-16.md, M1) is the CGB-E's. */
static void power_on_ram(gb_core_t *gb)
{
    uint64_t state = gb->power_on_seed;
    unsigned i;

    if (gb_is_cgb(gb)) {
        for (i = 0; i < sizeof gb->wram; i++) {
            uint8_t v;
            unsigned k;

            if (gb_is_cgb_early(gb)
                && ((i & 0x808u) == 0x800u || (i & 0x808u) == 0x008u)) {
                gb->wram[i] = 0u;
                continue;
            }
            v = power_on_random(&state);
            if (gb_is_cgb_early(gb)) {
                for (k = 1u; k < 5u; k++)
                    v = (uint8_t)(v | power_on_random(&state));
            } else if (gb->model == GB_MODEL_CGB_D) {
                v = (uint8_t)(i & 0x800u ? v & power_on_random(&state)
                                         : v | power_on_random(&state));
            }
            gb->wram[i] = v;
        }
        for (i = 0; i < sizeof gb->hram; i++)
            gb->hram[i] = power_on_random(&state);
        memset(gb->oam, 0, sizeof gb->oam);
        for (i = 0; i < sizeof gb->cgb.fea0; i++)
            gb->cgb.fea0[i] = power_on_random(&state);
        for (i = 0; i < sizeof gb->ppu.bg_palettes; i++) {
            gb->ppu.bg_palettes[i] = power_on_random(&state);
            gb->ppu.obj_palettes[i] = power_on_random(&state);
        }
        return;
    }
    for (i = 0; i < 0x2000u; i++) {
        uint8_t v = power_on_random(&state);

        if (gb->model == GB_MODEL_MGB) {
            /* one plain draw */
        } else if (gb->model == GB_MODEL_SGB2) {
            v = (uint8_t)(v & power_on_random(&state));
            v = (uint8_t)(0x55u ^ (v & power_on_random(&state)));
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

static int is_sgb(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_SGB_NTSC || gb->model == GB_MODEL_SGB_PAL
           || gb->model == GB_MODEL_SGB2;
}

/* What the SGB's and the SGB2's boot ROM leaves in WRAM, and how late it
 * hands over for it, in clocks (docs/research/phase-13.md, M4, D5).
 *
 * Before the handoff it sends the header's $0104-$014F to the Super NES
 * as six packets of 16 bytes, which it first builds at $C000-$C05F (its
 * $0025-$004B): the command byte, $F1, $F3 ... $FB; the sum of the
 * packet's header bytes; then 14 of them, the last packet holding the
 * six left and eight bytes of $00. It leaves them there.
 *
 * Its loop sends a 1 bit four clocks faster than a 0 bit (its $0095: BIT
 * 0,D; LD A,$10; JR NZ over LD A,$20), and after each packet it waits for
 * line 144 four times, reading LY every 32 clocks (its $00C2). The wait
 * takes back every whole 32 clocks the bits gained and keeps the rest, so
 * the handoff comes at one of eight times, 4 clocks apart, by the count
 * of 1 bits in the 96 bytes modulo 8: at the earliest, 1,955,900 clocks
 * after power-on, when that count is 4 modulo 8, and 4 clocks later for
 * each bit less. SameBoy runs the official boot ROM and hands over at
 * those times (tests/sameboy-compare/post-boot-sgb-*.txt: the two
 * synthetic headers are 8 and 24 clocks late), and test_boot_handoff
 * holds this to gb-c's own run of it for a header at each of the eight.
 *
 * As boot_rom_flags(), this is the boot ROM's arithmetic on the header
 * it reads, done once at the reset in its place. */
static unsigned sgb_boot_packets(gb_core_t *gb)
{
    unsigned ones = 0u, packet, i;
    uint16_t addr = 0x0104u;

    for (packet = 0; packet < 6u; packet++) {
        uint8_t *p = &gb->wram[16u * packet];
        unsigned count = packet == 5u ? 6u : 14u;
        unsigned v;

        memset(p, 0, 16u);
        p[0] = (uint8_t)(0xF1u + 2u * packet);
        for (i = 0; i < count; i++) {
            p[2u + i] = gb_cart_read(&gb->cart, addr++);
            p[1] = (uint8_t)(p[1] + p[2u + i]);
        }
        for (i = 0; i < 16u; i++)
            for (v = p[i]; v != 0u; v >>= 1)
                ones += v & 1u;
    }
    return 4u * ((4u - ones) & 7u);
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
    gb->ticks = 0u;
    gb->cart_tick = 0u;
    gb->ppu_owed = 0u;
    gb->dma_owed = 0u;
    gb->dma_due = 0u;
    gb->dma_paid = 0u;
    gb->stretch_clock = 0u;
    gb->stop_requested = 0u;
    gb->ext_bus = 0xFFu;
    gb->ext_bus_tick = 0u;
    gb->ppu_tick = 0u;
    gb->dma_bus_tick = 0u;
    gb->ie = 0u;
    gb->iflag = 0u;
    gb->boot_rom_mapped = 1u;
    gb_cgb_reset(gb, 1, 0x00u);
    gb_timer_reset(gb, 1);
    gb_serial_reset(gb, 1);
    gb_joypad_reset(gb, 1);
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
        gb->callbacks.rumble(gb->callbacks.user, 0, gb_clock_count(gb));
}

/* The CGB-E's boot ROM hands over A = $11, the CGB's mark, F = $80 and
 * SP = $FFFE whatever the cartridge; DE = $FF56 and HL = $000D on its CGB
 * path (the header's flag bit 7, $84 and $88 included), DE = $0008 and
 * HL = $007C on its DMG path, where B is the sum of the sixteen title
 * bytes, $0134-$0143, when the licensee is Nintendo's (old code $01, or
 * $33 with the new code "01") and 0 otherwise: the checksum its palette
 * lookup starts from. HL is $991A when that sum is $43 or $58, the boot
 * ROM's own branch on B (Pan Docs, "Power Up Sequence", CGB columns and
 * footnote "cgbdmg_hl"; measured on SameBoy's GB_MODEL_CGB_E with
 * cgbE_boot.bin, at commit ea667ad7, on headers of each kind;
 * tests/sameboy-compare/post-boot-cgbe-*.txt; review of PR #263). The
 * lookup itself, a table by title, is the boot ROM's alone
 * (docs/research/phase-15.md, D19). */
static void post_boot_cgb_cpu(gb_core_t *gb)
{
    const gb_cart *cart = &gb->cart;
    uint8_t old = gb_cart_read(cart, 0x014Bu);
    unsigned i, sum = 0u;

    gb->cpu.a = 0x11u;
    gb->cpu.f = 0x80u;
    gb->cpu.c = 0x00u;
    if (gb_cgb_boot_path(gb)) {
        gb->cpu.d = 0xFFu;
        gb->cpu.e = 0x56u;
        gb->cpu.l = 0x0Du;
        return;
    }
    gb->cpu.e = 0x08u;
    gb->cpu.l = 0x7Cu;
    if (old == 0x01u
        || (old == 0x33u && gb_cart_read(cart, 0x0144u) == '0'
            && gb_cart_read(cart, 0x0145u) == '1')) {
        for (i = 0x0134u; i <= 0x0143u; i++)
            sum += gb_cart_read(cart, (uint16_t)i);
        gb->cpu.b = (uint8_t)sum;
    }
    if (gb->cpu.b == 0x43u || gb->cpu.b == 0x58u) {
        gb->cpu.h = 0x99u;
        gb->cpu.l = 0x1Au;
    }
}

/* cgb_agb_boot.bin, and cgb_agb0_boot.bin with it, is the CGB's boot ROM
 * with an INC B near its end, on both paths, which a game reads to know it
 * runs on an AGB (Pan Docs, "Power Up Sequence", AGB columns and footnotes
 * "agbdmg_f", "cgbdmg_b"; "Detecting GBA"; docs/research/phase-16.md, M1).
 * It sets Z and H, clears N and leaves C, 0 there. */
static void post_boot_agb_cpu(gb_core_t *gb)
{
    gb->cpu.b++;
    gb->cpu.f = (uint8_t)((gb->cpu.b == 0u ? 0x80u : 0x00u)
                          | ((gb->cpu.b & 0x0Fu) == 0u ? 0x20u : 0x00u));
}

/* Clocks the CGB-E's boot ROM takes over its licensee check after the
 * earliest of its paths, all before it turns the LCD on, so that only
 * the system counter and the APU's alignment see them, never the PPU
 * (measured on SameBoy's GB_MODEL_CGB_E, cgbE_boot.bin, commit ea667ad7;
 * docs/research/phase-15.md, step 5). From $0478 it reads the old
 * licensee code, $014B, and compares it with $33; with $33 it compares
 * the new code's first byte, $0144, with '0', then its second, $0145,
 * with '1'; otherwise the old code with $01 ($0478-$048F). A failed
 * comparison leaves at once for $04CE: in M-cycles, 16 for $33 and a
 * first byte that is not '0', 17 for an old code that is not $33, and 25
 * for $33, '0' and a second byte that is not '1'. A licensee that passes
 * is Nintendo's, and the boot ROM then looks the title up in its table,
 * which the core does not follow (D19): it hands over as for a code that
 * is not $33. */
static unsigned cgb_licensee_clocks(const gb_cart *cart)
{
    if (gb_cart_read(cart, 0x014Bu) != 0x33u)
        return 4u;
    if (gb_cart_read(cart, 0x0144u) != '0')
        return 0u;
    return gb_cart_read(cart, 0x0145u) != '1' ? 36u : 4u;
}

static void reset(gb_core_t *gb)
{
    /* The cartridge's clock runs on its own battery and crystal: a reset
     * neither stops nor clears it (SameBoy keeps its rtc section through
     * GB_reset(), gb.c:1713-1716; phase-7.md, D14). It runs up to now,
     * then counts on from clock 0 with the system. */
    gb_bus_run_cart(gb);
    gb_cart_reset(&gb->cart);
    if (gb->boot_rom_loaded) {
        power_on_reset(gb);
        return;
    }
    gb->boot_rom_mapped = 0u;
    memset(&gb->cpu, 0, sizeof gb->cpu);
    /* mgb_boot.bin is dmg_boot.bin with A = $FF at the handoff (Pan Docs,
     * "Power Up Sequence", MGB column; SameBoy BootROMs/dmg_boot.asm,
     * BOOTUP_A_MGB; tests/sameboy-compare/post-boot-mgb-*.txt), and
     * sgb2_boot.bin is sgb_boot.bin with the same change, its only one. */
    gb->cpu.a =
        gb->model == GB_MODEL_MGB || gb->model == GB_MODEL_SGB2 ? 0xFFu : 0x01u;
    gb->cpu.c = 0x13u;
    gb_cgb_reset(gb, 0, gb_cart_read(&gb->cart, 0x0143u));
    if (gb_is_cgb(gb)) {
        post_boot_cgb_cpu(gb);
        if (gb->model == GB_MODEL_AGB_A)
            post_boot_agb_cpu(gb);
    } else if (gb->model == GB_MODEL_DMG_0) {
        gb->cpu.b = 0xFFu;
        gb->cpu.e = 0xC1u;
        gb->cpu.h = 0x84u;
        gb->cpu.l = 0x03u;
    } else if (is_sgb(gb)) {
        /* The SGB's boot ROM checks nothing, so F is $00 whatever the
         * header; C is NR14's address and HL the end of the packets it
         * built at $C000 (Pan Docs, "Power Up Sequence", SGB and SGB2
         * columns; tests/sameboy-compare/post-boot-sgb-*.txt). */
        gb->cpu.c = 0x14u;
        gb->cpu.h = 0xC0u;
        gb->cpu.l = 0x60u;
    } else {
        gb->cpu.f = boot_rom_flags(&gb->cart);
        gb->cpu.e = 0xD8u;
        gb->cpu.h = 0x01u;
        gb->cpu.l = 0x4Du;
    }
    gb->cpu.pc = 0x0100u;
    gb->cpu.sp = 0xFFFEu;
    gb->ticks = 0u;
    gb->cart_tick = 0u;
    gb->ppu_owed = 0u;
    gb->dma_owed = 0u;
    gb->dma_due = 0u;
    gb->dma_paid = 0u;
    gb->stretch_clock = 0u;
    gb->stop_requested = 0u;
    gb->ext_bus = 0xFFu;
    gb->ext_bus_tick = 0u;
    gb->ppu_tick = 0u;
    gb->dma_bus_tick = 0u;
    gb->ie = 0u;
    gb->iflag = 0x01u;
    gb_timer_reset(gb, 0);
    gb_serial_reset(gb, 0);
    gb_joypad_reset(gb, 0);
    gb_ppu_reset(gb, 0);
    gb_dma_reset(gb);
    gb_apu_reset(gb, 0);
    memset(gb->vram, 0, sizeof gb->vram);
    power_on_ram(gb);
    if (gb_is_cgb(gb)) {
        /* The counter and CH4's alignment, in APU cycles, stand where
         * a licensee other than $33 leaves them (timer.c), 4 clocks
         * after the earliest; neither crosses an edge within the 4 back
         * or the 32 on ($267C and $1EA0 move between $2678 and $269C,
         * $1E9C and $1EC0). */
        unsigned late = cgb_licensee_clocks(&gb->cart);

        /* cgb0_boot.bin hands over 524 clocks later, all of them before
         * it turns the LCD on and plays the chime, so the PPU and CH1
         * stand where cgb_boot.bin leaves them (tests/sameboy-compare/
         * post-boot-cgb0-*.txt; Mooneye's boot_div-cgb0). The event the
         * counter crosses on the CGB path is the APU's (apu.c). */
        if (gb->model == GB_MODEL_CGB_0)
            late += 524u;
        /* The AGB's INC B is an M-cycle with the LCD on and CH1 playing the
         * chime, so the PPU's dot and CH1's countdown, in APU cycles, run
         * on with the counter ($1EA4 and $2680, TCAGBD 5.1; tests/
         * sameboy-compare/post-boot-agb-*.txt). None crosses an edge. */
        if (gb->model == GB_MODEL_AGB_A) {
            late += 4u;
            gb->ppu.dot = (uint16_t)(gb->ppu.dot + 4u);
            gb->apu.square[0].countdown -= 2u;
        }
        gb->timer.counter = (uint16_t)(gb->timer.counter + late - 4u);
        gb->apu.noise.alignment =
            (uint8_t)(gb->apu.noise.alignment + late / 2u - 2u);
        /* where the boot ROM's general transfers left the VRAM DMA's
         * addresses, its blocks all run (SameBoy's hdma_current_src,
         * hdma_current_dest; tests/sameboy-compare/post-boot-cgbe-*.txt) */
        gb->dma.hdma.src = 0xD430u;
        gb->dma.hdma.dest = 0x99D0u;
        gb_ppu_boot_palettes(gb);
    }
    if (is_sgb(gb)) {
        /* Each unit stands where the earliest handoff leaves it; the
         * header's bits make it 0 to 28 clocks later: the counter, the
         * PPU's dot and CH4's alignment, in APU cycles, run on by them.
         * None crosses an edge within them: the counter goes from $D844
         * to $D860 at most and the PPU stays in line 153. */
        unsigned late = sgb_boot_packets(gb);

        gb->timer.counter = (uint16_t)(gb->timer.counter + late);
        gb->ppu.dot = (uint16_t)(gb->ppu.dot + late);
        gb->apu.noise.alignment =
            (uint8_t)(gb->apu.noise.alignment + late / 2u);
    }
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
        gb->cart_tick = gb->ticks; /* the new clock starts now (D14) */
        report_motor_off(gb, motor);
        gb_apu_report_all(gb); /* gb.h: the audio values start again */
    }
    return status;
}

/* gb-c runs the boot ROM itself from phase 4 on (docs/ROADMAP.md;
 * phase-4.md, M11). It takes effect at the next gb_reset(). A CGB's is
 * 2,304 bytes (docs/research/phase-15.md, M3, D9). */
gb_status gb_load_boot_rom(gb_core_t *gb, const uint8_t *boot_rom, size_t size)
{
    if (boot_rom == NULL) {
        gb->boot_rom_loaded = 0u;
        return GB_OK;
    }
    if (size != (gb_is_cgb(gb) ? GB_CGB_BOOT_ROM_SIZE : GB_DMG_BOOT_ROM_SIZE))
        return GB_ERR_BAD_ROM;
    memcpy(gb->boot_rom, boot_rom, size);
    gb->boot_rom_loaded = 1u;
    return GB_OK;
}

/* phase-9.md, D16: one AND mask per layer, so output_pixel() masks with no
 * branch. */
void gb_set_hidden_layers(gb_core_t *gb, uint8_t layers)
{
    gb->layer_bg_mask[0] = (layers & GB_LAYER_BG) ? 0x00u : 0xFFu;
    gb->layer_bg_mask[1] = (layers & GB_LAYER_WINDOW) ? 0x00u : 0xFFu;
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
    return gb_cart_save_battery(
        &gb->cart, (gb->ticks - gb->cart_tick) / GB_TICKS_PER_CLOCK,
        cart_second(gb), buffer, size, unix_time);
}

gb_status gb_load_battery(gb_core_t *gb, const uint8_t *buffer, size_t size,
                          uint64_t unix_time)
{
    gb_bus_run_cart(gb);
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

/* A step runs a clock at least: the M-cycle a CGB's speed switch holds
 * the clock through gives the core's time none (cgb.c), so the halted
 * M-cycle after it runs in the same step. */
uint32_t gb_step(gb_core_t *gb)
{
    uint64_t start = gb_clock_count(gb);

    do
        run_instruction(gb);
    while (gb_clock_count(gb) == start);
    gb_apu_run(gb); /* the audio callback reaches the step's end (D13) */
    return (uint32_t)(gb_clock_count(gb) - start);
}

/* Runs to the next frame boundary: the PPU entering VBlank, or, with the
 * LCD off, a frame's clocks after the last boundary (gb.h; ppu.c). The
 * call ends at the first instruction boundary at or past it. */
uint32_t gb_run_frame(gb_core_t *gb)
{
    uint64_t start = gb_clock_count(gb);

    gb->stop_requested = 0u;
    gb->ppu.frame_ended = 0u;
    while (!gb->ppu.frame_ended && !gb->stop_requested)
        run_instruction(gb);
    gb_apu_run(gb); /* the audio callback reaches the frame's end (D13) */
    gb->ppu.frame_ended = 0u;
    gb->stop_requested = 0u;
    return (uint32_t)(gb_clock_count(gb) - start);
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
    return gb->ticks / GB_TICKS_PER_CLOCK;
}

uint8_t gb_mixer_value(const gb_core_t *gb, gb_audio_what what)
{
    return (unsigned)what < GB_AUDIO_WHAT_COUNT ? gb->apu.reported[what] : 0u;
}

int gb_frame_repeated(const gb_core_t *gb)
{
    return gb->ppu.frame_repeated;
}

int gb_motor_line(const gb_core_t *gb)
{
    return gb_cart_motor(&gb->cart) != 0u;
}

void gb_icd_set_joyp(gb_core_t *gb, uint8_t value)
{
    gb_joypad_host_lines(gb, value);
}

int gb_serial_out(const gb_core_t *gb)
{
    return gb_serial_data_out(gb);
}

void gb_serial_clock(gb_core_t *gb, int bit)
{
    gb_serial_pulse(gb, bit != 0);
}
