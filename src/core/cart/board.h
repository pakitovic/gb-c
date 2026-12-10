/*
 * board.h - which board a ROM image is for (board.c;
 * docs/research/phase-10.md, M7, D9). Private to src/core/cart.
 */
#ifndef GB_CORE_CART_BOARD_H
#define GB_CORE_CART_BOARD_H

#include <stddef.h>
#include <stdint.h>

/* The boards gb-c knows, as a uint8_t. GB_MAPPER_NONE is ROM only and
 * ROM+RAM: no chip decodes $0000-$7FFF; RAM, if any, is at $A000-$BFFF. */
#define GB_MAPPER_NONE  0u
#define GB_MAPPER_MBC1  1u
#define GB_MAPPER_MBC2  2u
#define GB_MAPPER_MBC3  3u
#define GB_MAPPER_MBC5  5u
/* Boards the loader detects before they run (docs/research/phase-10.md,
 * D9, D15): refused until each one's step lands. */
#define GB_MAPPER_MMM01 6u
#define GB_MAPPER_M161  7u
#define GB_MAPPER_HUC1  8u
#define GB_MAPPER_HUC3  9u

/* The board a ROM image is for (docs/research/phase-10.md, M7, D9). */
typedef struct gb_cart_board {
    uint32_t rom_mask; /* as gb_cart's */
    uint32_t ram_size; /* as gb_cart's */
    uint8_t mapper;    /* GB_MAPPER_* */
    uint8_t battery;
    uint8_t rumble;
    uint8_t rtc;   /* the board's own clock: MBC3's, or HuC3's */
    uint8_t mbc1m; /* an MBC1 wired as MBC1M (D10) */
    uint8_t mbc30; /* an MBC3 that is an MBC30 (D10) */
    /* An MMM01 whose menu was dumped first, at $0000, not in the last
     * 32 KiB where the chip maps it (SameBoy rotates such a copy,
     * mbc.c:161-167; D9, D11). */
    uint8_t menu_first;
} gb_cart_board;

/* Reads the board off an image of size bytes, at least $0150, once, at
 * load (AGENTS.md, rule 3's scoped exception): 1 with *board filled, or 0
 * for a type the loader's table lacks. */
int gb_cart_detect(const uint8_t *rom, size_t size, gb_cart_board *board);

#endif /* GB_CORE_CART_BOARD_H */
