/*
 * cgb.h - the CGB's system registers: the mode, the banks of VRAM and WRAM,
 * KEY0, KEY1 and the small registers (docs/research/phase-15.md, M1, M3,
 * M4, D5, D7, D8, D24).
 *
 * A CGB is two machines in one, and each mechanism names one of three
 * predicates (M1, D7): the model is a CGB (gb_is_cgb(), the silicon), the
 * CGB is in CGB mode (gb_cgb_mode(), what the game may use), and the boot
 * ROM is still mapped (gb->boot_rom_mapped). The model is asked by family
 * where the mechanism lives, never through one "is colour" flag (D5).
 *
 * The banks are indexes into the core's VRAM and WRAM, which hold every
 * bank on every model (core.h; D8), as SameBoy's are (memory.c:679-689):
 * the bus reads vram[vram_bank * $2000 + offset] and, at $D000-$DFFF,
 * wram[wram_bank * $1000 + offset] (bus.c, gb_vram_index(),
 * gb_wram_index()), so a DMG, whose banks stay 0 and 1, reads the bytes it
 * always read.
 */
#ifndef GB_CORE_CGB_H
#define GB_CORE_CGB_H

#include "gb/gb.h"

#include <stdint.h>

typedef struct gb_cgb {
    /* CGB mode (SameBoy's cgb_mode): set at power-on on a CGB, since the
     * boot ROM runs in it, then by KEY0 while the boot ROM is mapped. */
    uint8_t mode;
    /* KEY0, $FF4C, as written (SameBoy keeps io_registers[GB_IO_KEY0]):
     * its bit 3 keeps OPRI live after the boot ROM (M4). */
    uint8_t key0;
    /* KEY1, $FF4D, bit 0: the speed switch armed; and its bit 7, the
     * speed (SameBoy's cgb_double_speed; M8). */
    uint8_t key1;
    uint8_t double_speed;
    /* A speed switch under way (gb_cpu_speed_switch, gb_cgb_switch_run),
     * in the CPU's T-cycles: those until the speed changes, those the 8
     * MiHz side is still held for, and those the CPU stays halted for
     * (SameBoy's speed_switch_countdown, _freeze and _halt_countdown);
     * switching is 1 while any is left. */
    uint8_t switch_in;
    uint8_t freeze;
    uint8_t switching;
    uint32_t pause;
    /* Bits 2-0 of the tick the LCD was last turned on at: a CPU in
     * double speed whose M-cycles since then are not a whole number of
     * single speed's is realigned as it switches back (SameBoy's
     * double_speed_alignment). */
    uint8_t lcd_phase;
    /* VBK, $FF4F, bit 0: the VRAM bank the CPU sees. */
    uint8_t vram_bank;
    /* SVBK, $FF70, as it reads in CGB mode, and the WRAM bank at
     * $D000-$DFFF it picks, 1 to 7 (0 picks 1). */
    uint8_t svbk;
    uint8_t wram_bank;
    /* OPRI, $FF6C, bit 0 as written, and the object priority the PPU uses:
     * by X coordinate (1) or by OAM index (0), latched only while OPRI is
     * a live switch (M4; SameBoy object_priority, memory.c:1447-1455). */
    uint8_t opri;
    uint8_t priority_by_x;
    /* RP, $FF56, as written. The receiver is phase 20's: no light. */
    uint8_t rp;
    /* $FF72-$FF75, the undocumented registers (M4). */
    uint8_t ff72, ff73, ff74, ff75;
    /* The RAM at $FEA0-$FEFF of the CGB-D and older (gb_cgb_fea0). */
    uint8_t fea0[0x60];
} gb_cgb;

/* The model is one of the five CGBs (M1; SameBoy GB_is_cgb()). */
int gb_is_cgb(const gb_core_t *gb);
/* The model is the CGB-E, the last revision: SameBoy's `model >=
 * GB_MODEL_CGB_E` among the CGBs, and its `model != GB_MODEL_CGB_E` for the
 * earlier ones (docs/research/phase-15.md, "CGB-E alone, or E and later"). */
int gb_is_cgb_e(const gb_core_t *gb);
/* The CGB-C, B (and A) and 0, SameBoy's `model <= GB_MODEL_CGB_C`, which
 * keep much of the DMG's that the CGB-D changed (docs/research/
 * phase-15.md, "CGB-0 to C (<= C) against D and later", D5). */
int gb_is_cgb_early(const gb_core_t *gb);
/* The index in fea0 of the byte at $FE00 + low, low $A0-$FF, or -1 on a
 * model with no RAM past OAM. */
int gb_cgb_fea0(const gb_core_t *gb, uint8_t low);
/* The CGB is in CGB mode: always 0 on any other model (M1). */
int gb_cgb_mode(const gb_core_t *gb);
/* The boot ROM took its CGB path: the header's CGB flag has bit 7 set,
 * which KEY0 keeps. The handoff's registers, time and place follow it,
 * even when the flag's bit 2 or 3 then leaves compatibility mode ($84,
 * $88); only the registers CGB mode gates follow the mode (D9). */
int gb_cgb_boot_path(const gb_core_t *gb);

/* The 8 MiHz ticks (bus.h) of one of the CPU's T-cycles: 2, and 1 in
 * double speed, where the timer, the serial port and the OAM DMA run
 * twice as fast against the PPU (M2, M8; Pan Docs, "FF4D - KEY1/SPD";
 * SameBoy doubles its cycles in single speed, timing.c:518-520). */
#define GB_TICKS_PER_T(gb)   (2u >> (gb)->cgb.double_speed)
/* n ticks in T-cycles: a shift, on the bus's every stretch. */
#define GB_TICKS_TO_T(gb, n) ((n) >> (1u - (gb)->cgb.double_speed))

/* `cycles` T-cycles of the M-cycle under way while a speed switch is
 * under way, in place of the bus's own count (bus.c, owe): time and
 * what the PPU is owed, and the OAM DMA if dma. */
void gb_cgb_switch_run(gb_core_t *gb, unsigned cycles, int dma);

/* Power-on state if power_on, else the boot ROM's handoff at $0100 for a
 * cartridge whose header's CGB flag is cgb_flag ($0143). */
void gb_cgb_reset(gb_core_t *gb, int power_on, uint8_t cgb_flag);

/* $FF4C-$FF7F, reg = $4C-$7F: whether one of this unit's registers is
 * at reg, its read and its write. */
int gb_cgb_owns(uint8_t reg);
uint8_t gb_cgb_read(const gb_core_t *gb, uint8_t reg);
void gb_cgb_write(gb_core_t *gb, uint8_t reg, uint8_t value);

#endif /* GB_CORE_CGB_H */
