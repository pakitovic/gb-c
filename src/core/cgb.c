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
        return c->mode ? (uint8_t)(0x7Eu | c->key1) : 0xFFu;
    case 0x4Fu: /* VBK */
        return cgb ? (uint8_t)(0xFEu | c->vram_bank) : 0xFFu;
    case 0x56u: /* RP: bits 7-6 and 0 as written, bits 5 and 3-1 read 1
                 * (no light). Bit 4 reads 0 on the CGB-E; the earlier
                 * revisions' 1 comes with their steps (16 to 18). */
        return c->mode ? (uint8_t)((c->rp & 0xC1u) | 0x2Eu) : 0xFFu;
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
