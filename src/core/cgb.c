/*
 * cgb.c - the CGB's system registers (docs/research/phase-15.md, M1, M3,
 * M4, D5, D7, D8, D24). Every read and write below is SameBoy's
 * read_high_memory() and write_high_memory() (Core/memory.c:625-745 and
 * :1440-1456, :1629-1702, :1765-1775, at commit ea667ad7), which Pan Docs
 * agrees with ("CGB Registers", "Undocumented registers").
 */
#include "core.h"

int gb_is_cgb(const gb_core_t *gb)
{
    return gb->model >= GB_MODEL_CGB_E && gb->model <= GB_MODEL_CGB_0;
}

int gb_is_cgb_e(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_CGB_E;
}

int gb_is_cgb_early(const gb_core_t *gb)
{
    return gb->model >= GB_MODEL_CGB_C && gb->model <= GB_MODEL_CGB_0;
}

/* $FEA0-$FEFF on the CGB-D and older: 96 bytes of RAM, where on the D an
 * address from $FEC0 on reaches the byte of its low nibble at $FEFx and
 * on the C and older address bits 3 and 4 are ignored (GB_read_oam,
 * write_oam, memory.c:513-524, :1337-1348; Pan Docs, "FEA0-FEFF range":
 * "masked with a revision-specific value"). The CGB-E keeps none (bus.c,
 * read_oam). low is $A0-$FF. */
int gb_cgb_fea0(const gb_core_t *gb, uint8_t low)
{
    if (gb->model == GB_MODEL_CGB_D)
        return (int)(low >= 0xC0u ? low | 0xF0u : low) - 0xA0;
    if (gb_is_cgb_early(gb))
        return (int)(low & ~0x18u) - 0xA0;
    return -1;
}

int gb_cgb_mode(const gb_core_t *gb)
{
    return gb->cgb.mode;
}

int gb_cgb_boot_path(const gb_core_t *gb)
{
    return gb_is_cgb(gb) && (gb->cgb.key0 & 0x80u) != 0u;
}

/* A power-on runs the boot ROM in CGB mode, WRAM bank 1 at $D000 and the
 * objects ordered by OAM index on a CGB, by X on any other model (SameBoy
 * GB_reset(), gb.c:1724-1739). Every register is 0, SVBK included: it
 * reads $00 until the boot ROM writes it (memory.c:679-684).
 *
 * The handoff is the boot ROM's last writes (M1; Pan Docs, "Power-Up
 * Sequence", "Behavior"): KEY0 gets the header's CGB flag if its bit 7 is
 * set, $04 otherwise, and that picks the mode (cgb_mode = !(KEY0 & $0C),
 * memory.c:1633-1638); OPRI gets 0 on the boot ROM's CGB path (flag bit
 * 7, $84 and $88 included, which then leave CGB mode) and 1 on its DMG
 * path, while it is still a live switch; SVBK reads $F8, bank 1. Read off
 * SameBoy's GB_MODEL_CGB_E after cgbE_boot.bin at the $0100 fetch, with a
 * CGB cartridge and with a DMG one (tests/sameboy-compare/
 * post-boot-cgbe-*.txt); the rest of the registers are 0. */
void gb_cgb_reset(gb_core_t *gb, int power_on, uint8_t cgb_flag)
{
    gb_cgb *c = &gb->cgb;
    int cgb = gb_is_cgb(gb);

    c->mode = (uint8_t)cgb;
    c->key0 = 0u;
    c->key1 = 0u;
    c->double_speed = 0u;
    c->switch_in = 0u;
    c->freeze = 0u;
    c->switching = 0u;
    c->pause = 0u;
    c->lcd_phase = 0u;
    c->vram_bank = 0u;
    c->svbk = 0u;
    c->wram_bank = 1u;
    c->opri = 0u;
    c->priority_by_x = (uint8_t)!cgb;
    c->rp = 0u;
    c->ff72 = 0u;
    c->ff73 = 0u;
    c->ff74 = 0u;
    c->ff75 = 0u;
    if (power_on || !cgb)
        return;
    c->key0 = (cgb_flag & 0x80u) ? cgb_flag : 0x04u;
    c->mode = (uint8_t)!(c->key0 & 0x0Cu);
    c->svbk = 0xF8u;
    c->opri = (uint8_t)!(c->key0 & 0x80u);
    c->priority_by_x = c->opri;
}

int gb_cgb_owns(uint8_t reg)
{
    switch (reg) {
    case 0x4Cu: /* KEY0 */
    case 0x4Du: /* KEY1 */
    case 0x4Fu: /* VBK */
    case 0x56u: /* RP */
    case 0x6Cu: /* OPRI */
    case 0x70u: /* SVBK */
    case 0x72u:
    case 0x73u:
    case 0x74u:
    case 0x75u:
        return 1;
    default:
        return 0;
    }
}

/* A register a model does not have reads $FF (M4). */
uint8_t gb_cgb_read(const gb_core_t *gb, uint8_t reg)
{
    const gb_cgb *c = &gb->cgb;
    int cgb = gb_is_cgb(gb);

    switch (reg) {
    case 0x4Du: /* KEY1: bit 0 armed, bits 6-1 read 1, bit 7 the speed */
        return c->mode ? (uint8_t)(0x7Eu | c->key1 | (c->double_speed << 7))
                       : 0xFFu;
    case 0x4Fu: /* VBK */
        return cgb ? (uint8_t)(0xFEu | c->vram_bank) : 0xFFu;
    case 0x56u: /* RP: bits 7-6 and 0 as written, bits 5 and 3-1 read 1
                 * (no light). Bit 4 reads 0 on the CGB-E, 1 on every
                 * earlier revision (memory.c:725-727). */
        return c->mode ? (uint8_t)((c->rp & 0xC1u) | 0x2Eu
                                   | (gb_is_cgb_e(gb) ? 0x00u : 0x10u))
                       : 0xFFu;
    case 0x6Cu: /* OPRI */
        return cgb ? (uint8_t)(0xFEu | c->opri) : 0xFFu;
    case 0x70u: /* SVBK */
        return c->mode ? c->svbk : 0xFFu;
    case 0x72u:
        return cgb ? c->ff72 : 0xFFu;
    case 0x73u:
        return cgb ? c->ff73 : 0xFFu;
    case 0x74u:
        return c->mode ? c->ff74 : 0xFFu;
    case 0x75u: /* bits 6-4 */
        return cgb ? (uint8_t)(c->ff75 | 0x8Fu) : 0xFFu;
    default: /* KEY0 is never read back */
        return 0xFFu;
    }
}

void gb_cgb_write(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    gb_cgb *c = &gb->cgb;

    if (!gb_is_cgb(gb))
        return; /* nothing listens on any other model */
    switch (reg) {
    case 0x4Cu: /* KEY0: locked once the boot ROM is unmapped */
        if (gb->boot_rom_mapped) {
            c->mode = (uint8_t)!(value & 0x0Cu);
            c->key0 = value;
        }
        break;
    case 0x4Du:
        if (c->mode)
            c->key1 = (uint8_t)(value & 0x01u);
        break;
    case 0x4Fu:
        if (c->mode)
            c->vram_bank = (uint8_t)(value & 0x01u);
        break;
    case 0x56u:
        c->rp = value;
        break;
    case 0x6Cu: /* a live switch while the boot ROM is mapped, or with
                 * KEY0 bit 3; a plain latch in CGB mode afterwards */
        if (gb->boot_rom_mapped || (c->key0 & 0x08u)) {
            c->opri = (uint8_t)(value & 0x01u);
            c->priority_by_x = c->opri;
        } else if (c->mode) {
            c->opri = (uint8_t)(value & 0x01u);
        }
        break;
    case 0x70u: /* SVBK: 0 picks bank 1 */
        if (c->mode || gb->boot_rom_mapped) {
            c->wram_bank = (uint8_t)(value & 0x07u);
            if (c->wram_bank == 0u)
                c->wram_bank = 1u;
            c->svbk = (uint8_t)(value | 0xF8u);
        }
        break;
    case 0x72u:
        c->ff72 = value;
        break;
    case 0x73u:
        c->ff73 = value;
        break;
    case 0x74u:
        c->ff74 = value;
        break;
    case 0x75u:
        c->ff75 = (uint8_t)(value & 0x70u);
        break;
    default:
        break;
    }
}

/* STOP with KEY1's bit 0 set and no selected button held switches the
 * speed instead of stopping (cpu.h; M8; Pan Docs, "FF4D - KEY1/SPD";
 * SameBoy stop(), sm83_cpu.c:408-438, "Speed switch timing needs far
 * more tests"). KEY1 is cleared. To double speed, the speed changes 6
 * T-cycles later ("to compensate for the lack of pipeline emulation",
 * gb.h); to single speed, at once. The 8 MiHz side is held meanwhile:
 * for 5 T-cycles if the CPU pauses, else for 1 on the way to double
 * speed, and on the way back for 2 if the LCD is on and was turned on
 * a number of ticks ago that is not a multiple of 8 ("PPU odd mode,
 * which is currently not supported. Reverting to even-mode"). With no
 * request pending the CPU then pauses, halted, for $20008 T-cycles.
 * Pan Docs gives 2050 M-cycles, with DIV not counting; the dossier
 * records the measurement ("Step 12 as built"). */
#define SWITCH_DELAY 6u
#define SWITCH_PAUSE 0x20008u

int gb_cpu_speed_switch(gb_cpu *cpu, int pause)
{
    gb_core_t *gb = (gb_core_t *)(void *)cpu;
    gb_cgb *c = &gb->cgb;

    if (!c->key1)
        return 0;
    gb_bus_sync(gb);
    c->key1 = 0u;
    c->freeze = 0u;
    if (!c->double_speed) {
        c->switch_in = SWITCH_DELAY;
        c->freeze = 1u;
    } else {
        c->double_speed = 0u;
        if ((gb->ppu.lcdc & 0x80u) && ((gb->ppu_tick - c->lcd_phase) & 7u))
            c->freeze = 2u;
    }
    c->pause = 0u;
    if (pause) {
        c->pause = SWITCH_PAUSE;
        c->freeze = 5u;
    }
    c->switching = (uint8_t)(c->freeze || c->switch_in || c->pause);
    return 1;
}

/* SameBoy's GB_advance_cycles() (timing.c:472-516), a T-cycle at a
 * time: a held T-cycle passes for the CPU, the timer, the OAM DMA and
 * the pause, and gives no tick to the PPU or the core's count of time;
 * the speed changes between two T-cycles, with nothing owed across it;
 * and the pause ends the HALT it is, unless a request already has. */
void gb_cgb_switch_run(gb_core_t *gb, unsigned cycles, int dma)
{
    gb_cgb *c = &gb->cgb;

    for (; cycles > 0u; cycles--) {
        if (c->freeze > 0u) {
            c->freeze--;
            if (dma) { /* the CPU's clock runs on: timing.c:492 */
                gb_bus_sync(gb);
                gb_dma_advance(gb, 1u);
            }
        } else {
            gb->ticks += GB_TICKS_PER_T(gb);
            gb->ppu_owed += GB_TICKS_PER_T(gb);
            gb->dma_owed += dma ? 1u : 0u;
        }
        if (c->switch_in == 1u) {
            gb_bus_sync(gb);
            c->double_speed ^= 1u;
        }
        c->switch_in -= c->switch_in > 0u ? 1u : 0u;
        if (!gb->cpu.halted) {
            c->pause = 0u;
        } else if (c->pause > 0u) {
            c->pause--;
            gb->cpu.halted = (uint8_t)(c->pause != 0u);
        }
    }
    c->switching = (uint8_t)(c->freeze || c->switch_in || c->pause);
}
