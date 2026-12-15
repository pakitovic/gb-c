/*
 * dma.h - the OAM DMA (dma.c; phase-4.md, M10).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_DMA_H
#define GB_CORE_DMA_H

#include "gb/gb.h"

#include <stdint.h>

typedef struct gb_dma {
    uint8_t reg; /* what DMA ($FF46) reads: the last value written */
    /* SameBoy's dma_current_dest (Core/memory.c:1879-1917): $FF for the
     * warm-up after a write, $00-$9F the OAM byte copied next, $A0 once
     * all 160 are copied, $A1 idle. */
    uint8_t dest;
    uint16_t src;       /* the address read next */
    uint8_t phase;      /* T-cycles toward the next step, 0-3 */
    uint8_t restarting; /* the write started it over a running transfer */
} gb_dma;

/* Idle, DMA reading $FF (SameBoy GB_reset, gb.c:1745, 1783). */
void gb_dma_reset(gb_core_t *gb);
/* Runs the transfer for that many T-cycles of the CPU (bus.h). */
void gb_dma_advance(gb_core_t *gb, unsigned cycles);
uint8_t gb_dma_read(const gb_core_t *gb);
void gb_dma_write(gb_core_t *gb, uint8_t value);
/* 1 while a transfer is active, its warm-up included. */
int gb_dma_active(const gb_core_t *gb);
/* 1 if a CPU access to addr would meet the DMA on its bus. */
int gb_dma_conflict(const gb_core_t *gb, uint16_t addr);
/* 1 if a CPU read of $FE00-$FEFF sees $FF because of the DMA. */
int gb_dma_blocks_oam_read(const gb_core_t *gb);

#endif /* GB_CORE_DMA_H */
