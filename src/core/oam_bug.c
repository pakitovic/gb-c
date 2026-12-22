/*
 * oam_bug.c - the DMG OAM corruption bug (docs/research/phase-5.md, M1-M4,
 * M6, D1, D3), out of bus.c since phase 12 (docs/research/phase-12.md,
 * D22).
 *
 * While the PPU scans OAM in mode 2, an address in $FE00-$FEFF on the bus
 * shorts the row the scan is reading with the row before (Pan Docs, "OAM
 * Corruption Bug"). Two triggers reach it: a CPU access to that range,
 * and an IDU cycle, whose 16-bit value the IDU drives on the address bus
 * (GBCTR; cpu.h). The PPU owns the row (gb_ppu_oam_row(), D2); which
 * instruction caused the access does not matter (docs/ROADMAP.md: "never
 * from a list of opcodes"). Each trigger asks for the row with the PPU
 * caught up to the start of its M-cycle, as SameBoy's cycle_write and
 * cycle_oam_bug apply their pending clocks first (sm83_cpu.c:113-135,
 * 326-333; D3). DMG and MGB only: the CGB does not have the bug (D1;
 * phase-15.md, M1): on a CGB each trigger changes nothing, and a write
 * that goes through is stored as it is (SameBoy GB_trigger_oam_bug() and
 * GB_trigger_oam_bug_read() return on GB_is_cgb(), memory.c:95, :198;
 * write_high_memory() writes it with write_oam(), :1384-1387).
 *
 * The bus (bus.c) decides which trigger an access is, from the PPU's
 * locks and the OAM DMA, and calls in here; this file only changes OAM.
 */
#include "oam_bug.h"

#include "core.h"

/* The write pattern, which the IDU cycle shares (Pan Docs; SameBoy
 * GB_trigger_oam_bug, memory.c:93-108; docboy oam_bug_write): the row's
 * first word becomes ((a ^ c) & (b ^ c)) ^ c, the bitwise majority of
 * itself (a) and the first (b) and third (c) words of the row before, and
 * its other three words are copied from the row before. The words are
 * read byte by byte: each bit only meets the same bit of the other words.
 * Row $00 is not affected (Pan Docs: "objects 0 and 1"), and row $A0,
 * which SameBoy reports after the scan's last entry, is past OAM: there
 * SameBoy writes beyond its OAM array, into CGB palette memory, and no
 * OAM byte changes, so gb-c changes nothing (M2). */
void gb_oam_bug_write(gb_core_t *gb)
{
    uint8_t row = gb_ppu_oam_row(gb);
    uint8_t *cur;
    const uint8_t *prev;
    unsigned i;

    if (gb_is_cgb(gb))
        return;

    if (row < 0x08u || row >= 0xA0u) /* also GB_OAM_ROW_NONE */
        return;
    cur = &gb->oam[row];
    prev = cur - 8;
    for (i = 0; i < 2u; i++)
        cur[i] = (uint8_t)(((cur[i] ^ prev[4u + i]) & (prev[i] ^ prev[4u + i]))
                           ^ prev[4u + i]);
    for (i = 2; i < 8u; i++)
        cur[i] = prev[i];
}

/* The read pattern, SameBoy's DMG-B GB_trigger_oam_bug_read (memory.c:
 * 196-250; phase-5.md, M3, D6, D7): selected by the row's bits 4-3, never
 * by the instruction (no "read with IDU" kind, D6). As in the write
 * pattern, every formula is bitwise, so each word is two independent
 * bytes. With `row` the row's first word, `prev` and `prev2` the rows one
 * and two before (`[n]` their n-th word) and `prev4` the row four before:
 *   - bits 4-3 = 01 or 11 (rows $08, $18, $28 ... $98), the base read
 *     (bitwise_glitch_read): row[0] and prev[0] become
 *     prev[0] | (row[0] & prev[2]);
 *   - 10 (rows $10, $30 ... $90), the secondary read (bitwise_glitch_read_
 *     secondary): prev[0] = (prev[0] & (prev2[0] | row[0] | prev[2]))
 *     | (prev2[0] & row[0] & prev[2]), then prev is copied over prev2;
 *   - 00 (rows $20, $40, $60, $80), the tertiary and quaternary reads,
 *     which SameBoy calls "*extremely* revision and instance specific":
 *     prev[0] takes the DMG-B formula of its row (below), then prev is
 *     copied over prev2 and prev4;
 * and then prev is copied over the row, and row $80 over row $00. The
 * MGB's branches are marked where they differ (docs/research/phase-12.md,
 * M3, c to e), and the SGB2's (docs/research/phase-13.md, M3, i). */
static uint8_t oam_bug_tertiary(uint8_t row, uint8_t a, uint8_t b, uint8_t c,
                                uint8_t d, uint8_t e)
{
    /* a = row[0], b = prev[2], c = prev[0], d = prev2[0], e = prev4[0]. */
    switch (row) {
    case 0x20u: /* bitwise_glitch_tertiary_read_2 */
        return (uint8_t)((c & (a | b | d | e)) | (a & b & d & e));
    case 0x60u: /* bitwise_glitch_tertiary_read_3 */
        return (uint8_t)((c & (a | b | d | e)) | (b & d & e));
    default: /* $80: bitwise_glitch_tertiary_read_1 */
        return (uint8_t)(c | (a & b & d & e));
    }
}

void gb_oam_bug_read(gb_core_t *gb)
{
    uint8_t row = gb_ppu_oam_row(gb);
    uint8_t *oam = gb->oam;
    unsigned kind, i;

    if (gb_is_cgb(gb))
        return;

    /* Row $A0 never comes under the write lock, which lifts while the row
     * is still $98 (display.c:1815-1822); were it reached, SameBoy would
     * copy past its OAM array (memory.c:239-240), so it stays excluded as
     * in gb_oam_bug_write(). */
    if (row < 0x08u || row >= 0xA0u) /* also GB_OAM_ROW_NONE */
        return;
    kind = row & 0x18u;
    for (i = 0; i < 2u; i++) {
        uint8_t cur = oam[row + i];
        uint8_t prev = oam[row - 8u + i];
        uint8_t prev_2 = oam[row - 4u + i]; /* prev[2] */

        if (kind == 0x10u) {
            uint8_t prev2 = oam[row - 16u + i];

            oam[row - 8u + i] = (uint8_t)((prev & (prev2 | cur | prev_2))
                                          | (prev2 & cur & prev_2));
        } else if (kind == 0x00u && gb->model == GB_MODEL_MGB) {
            /* The MGB: bitwise_glitch_tertiary_read_3 on all four rows,
             * "rather simplified" (memory.c:207-210; phase-12.md, M3,
             * c). */
            oam[row - 8u + i] =
                oam_bug_tertiary(0x60u, cur, prev_2, prev, oam[row - 16u + i],
                                 oam[row - 32u + i]);
        } else if (kind == 0x00u && gb->model == GB_MODEL_SGB2) {
            /* The SGB2 (memory.c:211-230; docs/research/phase-13.md, M3,
             * i): bitwise_glitch_tertiary_read_2 on rows $20, $60 and
             * $80, and on row $40 bitwise_glitch_quaternary_read_sgb2,
             * which also meets OAM's first word and prev2[1]. */
            uint8_t prev2 = oam[row - 16u + i];
            uint8_t prev4 = oam[row - 32u + i];

            if (row == 0x40u)
                oam[row - 8u + i] =
                    (uint8_t)((prev & (prev4 | prev2 | prev_2 | (oam[i] & cur)))
                              | (prev_2 & prev2 & prev4
                                 & (cur | oam[i] | ~oam[row - 14u + i])));
            else
                oam[row - 8u + i] =
                    oam_bug_tertiary(0x20u, cur, prev_2, prev, prev2, prev4);
        } else if (kind == 0x00u && row == 0x40u) {
            /* bitwise_glitch_quaternary_read_dmg, which SameBoy's author
             * found non-deterministic on their DMG and takes from "the
             * DMGs that output zeros": with prev[1] and prev2[1]. */
            uint8_t prev_1 = oam[row - 6u + i];
            uint8_t prev2 = oam[row - 16u + i];
            uint8_t prev2_1 = oam[row - 14u + i];
            uint8_t prev4 = oam[row - 32u + i];

            oam[row - 8u + i] =
                (uint8_t)((prev
                           & (prev4 | prev2 | (~prev_1 & prev2_1) | prev_2
                              | cur))
                          | (prev_2 & prev2 & prev4));
        } else if (kind == 0x00u) {
            oam[row - 8u + i] = oam_bug_tertiary(
                row, cur, prev_2, prev, oam[row - 16u + i], oam[row - 32u + i]);
        } else {
            oam[row + i] = oam[row - 8u + i] = (uint8_t)(prev | (cur & prev_2));
        }
    }
    for (i = 0; i < 8u; i++) {
        if (kind == 0x10u || kind == 0x00u)
            oam[row - 16u + i] = oam[row - 8u + i];
        if (kind == 0x00u)
            oam[row - 32u + i] = oam[row - 8u + i];
        oam[row + i] = oam[row - 8u + i];
    }
    /* Row $80 lands on row $00 too, and on the MGB so does row $40
     * (memory.c:242-247; phase-12.md, M3, d). */
    if (row == 0x80u || (gb->model == GB_MODEL_MGB && row == 0x40u))
        for (i = 0; i < 8u; i++)
            oam[i] = oam[row + i];
}

/* The mode 2 edges, SameBoy's DMG address-dependent cases (read_high_
 * memory, memory.c:561-614; write_high_memory, :1390-1417; phase-5.md,
 * M5): outside the write lock the scan still reports row $00 (dots 0-5)
 * or row $A0 (dots 82-83), and a CPU access below $FEA0 then corrupts by
 * its address, against Pan Docs ("the actual read/write address ...
 * ha[s] no effect"). They entered with docboy's held-out oam_bug ROMs,
 * verified on a DMG: 81 fail without them where SameBoy passes, and
 * SameBoy without them fails exactly where gb-c did ("Held-out run").
 * SameBoy calls three of the read's sub-cases "Probably instance
 * specific"; they are fixed formulas of the row, the address and the
 * model, as D7's row $40. Each statement keeps SameBoy's order: OAM is
 * changed in place, byte by byte (every formula is bitwise; SameBoy's
 * words are two bytes). maj() is SameBoy's bitwise_glitch, the bitwise
 * majority. */
static uint8_t maj(uint8_t a, uint8_t b, uint8_t c)
{
    return (uint8_t)(((a ^ c) & (b ^ c)) ^ c);
}

/* A read where only reads are locked (memory.c:561-614). */
void gb_oam_bug_edge_read(gb_core_t *gb, uint16_t addr)
{
    uint8_t *oam = gb->oam;
    uint8_t row = gb_ppu_oam_row(gb);
    unsigned a = addr & 0xFFu, r = a & 0xF8u, t = 0x98u | (a & 6u), i;

    if (gb_is_cgb(gb))
        return;

    if (addr >= 0xFEA0u)
        return;
    if (row == 0x00u) {
        /* bitwise_glitch_read(oam[0], row of addr, word at addr) */
        for (i = 0; i < 2u; i++)
            oam[r + i] = oam[i] =
                (uint8_t)(oam[r + i] | (oam[i] & oam[(a & 0xFEu) + i]));
        for (i = 2; i < 8u; i++)
            oam[i] = oam[r + i];
    } else if (row == 0xA0u) {
        /* The word at $98 | (addr & 6), from a = word $9C, b = itself and
         * c = the first word of addr's row, by addr's bits 2-1. */
        for (i = 0; i < 2u; i++) {
            uint8_t wa = oam[0x9Cu + i], wb = oam[t + i], wc = oam[r + i];

            /* The MGB, and the SGB2, which SameBoy puts in the MGB's
             * family (model.h): bitwise_glitch_read (memory.c:583;
             * phase-12.md, M3, e; phase-13.md, M3, i). */
            if ((a & 6u) == 0u)
                oam[t + i] =
                    gb->model == GB_MODEL_MGB || gb->model == GB_MODEL_SGB2
                        ? (uint8_t)(wb | (wa & wc))
                        : maj(wa, wb, wc);
            else if ((a & 6u) == 2u) /* c: the word at addr */
                oam[t + i] = maj(wa, wb, oam[(a & 0xFEu) + i]);
            else if ((a & 6u) == 6u) /* bitwise_glitch_read */
                oam[t + i] = (uint8_t)(wb | (wa & wc));
        }
        for (i = 0; i < 8u; i++)
            oam[r + i] = oam[0x98u + i];
    }
}

void gb_cgb_oam_store(gb_core_t *gb, uint8_t low, uint8_t value)
{
    int ram = gb_cgb_fea0(gb, low);

    if (low < 0xA0u)
        gb->oam[low] = value;
    else if (ram >= 0)
        gb->cgb.fea0[ram] = value;
}

/* A write that goes through (memory.c:1390-1417): it lands, with addr's
 * row corrupted before it at row $A0 and row 0 after it at row $00; at
 * $FEA0 and up, row $00 takes it at byte addr & 7. */
void gb_oam_bug_edge_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    uint8_t *oam = gb->oam;
    uint8_t row = gb_ppu_oam_row(gb);
    unsigned a = addr & 0xFFu, r = a & 0xF8u, i;

    if (gb_is_cgb(gb)) { /* no bug; write_oam (memory.c:1333-1361) */
        gb_cgb_oam_store(gb, (uint8_t)a, value);
        return;
    }
    if (addr >= 0xFEA0u) {
        if (row == 0x00u)
            oam[a & 7u] = value;
        return;
    }
    if (row == 0xA0u)
        for (i = 0; i < 8u; i++)
            oam[r + i] = (i & 6u) != (a & 6u)
                             ? oam[0x98u + i]
                             : maj(oam[r + i], oam[0x9Cu], oam[0x98u + i]);
    oam[a] = value;
    if (row == 0x00u) {
        oam[0] = maj(oam[0], oam[r], oam[a & 0xFEu]);
        oam[1] = maj(oam[1], oam[r + 1u], oam[(a & 0xFEu) | 1u]);
        for (i = 2; i < 8u; i++)
            oam[i] = oam[r + i];
    }
}
