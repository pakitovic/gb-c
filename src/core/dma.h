/*
 * dma.h - the OAM DMA (dma.c; phase-4.md, M10) and the CGB's VRAM DMA,
 * HDMA1-HDMA5 (docs/research/phase-15.md, M10, D8).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_DMA_H
#define GB_CORE_DMA_H

#include "gb/gb.h"

#include <stdint.h>

/* The CGB's VRAM DMA, SameBoy's hdma_* fields (Core/gb.h): the general
 * transfer and the HBlank transfer's blocks (docs/research/phase-15.md,
 * D17, steps 5 and 10). */
typedef struct gb_hdma {
    uint16_t src;       /* hdma_current_src: the address read next */
    uint16_t dest;      /* hdma_current_dest: bits 12-0 address VRAM */
    uint8_t steps_left; /* blocks of 16 bytes left, as HDMA5 + 1 */
    uint8_t on;         /* a transfer runs after the next fetch */
    uint8_t on_hblank;  /* an HBlank transfer is armed: a block each */
    /* HALT or STOP came outside STAT's mode 0, so a wake in mode 0
     * starts a block (SameBoy allow_hdma_on_wake). */
    uint8_t wake;
    uint8_t busy; /* inside gb_hdma_run (SameBoy hdma_in_progress) */
    /* The dots, counted from the frame's start, from which the PPU's
     * last VRAM reads inside this gb_hdma_run held the VRAM bus: the
     * background fetcher's for 2 dots and an object's two for 4 (ppu.c,
     * vram_read). Like busy, they live inside one call. */
    uint32_t ppu_dot;
    uint32_t obj_dot;
    /* T-cycles of a transfer toward the timer's next M-cycle (bus.c,
     * gb_bus_stall). A transfer's time is whole M-cycles, so it is 0
     * between instructions and no state holds it. */
    uint8_t stall;
} gb_hdma;

#define GB_DMA_IDLE 0xA1u /* dest with none (SameBoy gb.c:1745) */
typedef struct gb_dma {
    uint8_t reg; /* what DMA ($FF46) reads: the last value written */
    /* SameBoy's dma_current_dest (Core/memory.c:1879-1917): $FF for the
     * warm-up after a write, $00-$9F the OAM byte copied next, $A0 once
     * all 160 are copied, $A1 idle. */
    uint8_t dest;
    uint16_t src;       /* the address read next */
    uint8_t phase;      /* T-cycles toward the next step, 0-3 */
    uint8_t restarting; /* the write started it over a running transfer */
    /* A CGB's PPU met the DMA on the VRAM bus at ppu_clash_addr, which its
     * reads keep until the DMA's next copy (SameBoy dma_ppu_vram_conflict
     * and its address; ppu.c, vram_read). */
    uint8_t ppu_clash;
    uint16_t ppu_clash_addr;
    gb_hdma hdma;
} gb_dma;

/* gb_dma_active() inline, for the bus's every M-cycle. */
static inline int gb_dma_running(const gb_dma *d)
{
    return d->dest != GB_DMA_IDLE;
}

/* Idle, DMA reading $FF (SameBoy GB_reset, gb.c:1745, 1783). */
void gb_dma_reset(gb_core_t *gb);
/* Runs the transfer for that many T-cycles of the CPU (bus.h). */
void gb_dma_advance(gb_core_t *gb, unsigned cycles);
uint8_t gb_dma_read(const gb_core_t *gb);
void gb_dma_write(gb_core_t *gb, uint8_t value);
/* 1 while a transfer is active, its warm-up included. */
int gb_dma_active(const gb_core_t *gb);
/* What a CPU access to addr meets on the DMA's bus (dma.c): FREE, it goes
 * to addr; TAKEN, to *to, the address the DMA has just read; WRAM, a CGB's
 * access goes to WRAM at *to; OPEN, a CGB's access goes nowhere. */
typedef enum gb_dma_clash {
    GB_DMA_FREE,
    GB_DMA_TAKEN,
    GB_DMA_WRAM,
    GB_DMA_OPEN
} gb_dma_clash;
gb_dma_clash gb_dma_conflict(const gb_core_t *gb, uint16_t addr, uint16_t *to);
/* A CPU write at *addr through the DMA's bus: 1 if it lands, at *addr,
 * 0 if it reaches no memory (dma.c). */
int gb_dma_cpu_write(gb_core_t *gb, uint16_t *addr, uint8_t value);
/* 1 if a CPU read of $FE00-$FEFF sees $FF because of the DMA. */
int gb_dma_blocks_oam_read(const gb_core_t *gb);
/* The byte a DMG's transfer copies next, with nothing driven (dma.c). */
uint8_t gb_dma_next_byte(const gb_core_t *gb);

/* HDMA5's read (HDMA1-HDMA4 read $FF), and HDMA1-HDMA5's writes, reg =
 * $51-$55 (dma.c). */
uint8_t gb_hdma_read(const gb_core_t *gb);
void gb_hdma_write(gb_core_t *gb, uint8_t reg, uint8_t value);
/* After an opcode fetch: runs a general transfer HDMA5 started, or an
 * HBlank transfer's block, the CPU held until it ends. */
void gb_hdma_run(gb_core_t *gb);
/* What starts a block of an armed HBlank transfer but HDMA5's write
 * (dma.c): the PPU 2 dots into a visible line's mode 0, the LCD turned
 * off, called while STAT still reads the mode it was turned off in, and
 * the CPU's wake; and HALT or STOP entered, which the wake depends on. */
void gb_hdma_hblank(gb_core_t *gb);
void gb_hdma_lcd_off(gb_core_t *gb);
void gb_hdma_halted(gb_core_t *gb);
void gb_hdma_woken(gb_core_t *gb);

#endif /* GB_CORE_DMA_H */
