/*
 * adapter_rom.h - a synthetic ROM that talks to the Four Player Adapter
 * as a game does (docs/research/phase-17.md, D7.3), for one to four
 * consoles that all run it.
 *
 * It answers the ping; asks for the transmission; sends SIZE bytes a
 * packet; asks for the ping again, and so on for ever. Every byte the
 * adapter gives it goes to a log in work RAM. Its data names the port and
 * counts, so whoever reads a log knows which byte each one must be. It
 * never sends $CC, $FE or $FF as data but for port 4's $CC, one at a time.
 *
 * It takes a whole packet of $FF, 4 * SIZE bytes, as the return to the
 * ping, and not four in a row: with a size of 4, four are the block of
 * the console that asked (phase-17.md, M5, "Pitfalls").
 */
#ifndef DMG07_ADAPTER_ROM_H
#define DMG07_ADAPTER_ROM_H

#include <stdint.h>

typedef struct adapter_rom_settings {
    uint8_t rate;    /* sent in the ping: RATE and SIZE */
    uint8_t size;    /* 1 to 4 */
    uint8_t pings;   /* ping packets, the last of which asks */
    uint8_t packets; /* packets before the one that asks for the ping */
    uint8_t start;   /* the port, 1 to 4, that asks for the transmission */
    uint8_t back;    /* and the one that asks for the ping */
} adapter_rom_settings;

/* Where the program keeps what a test reads: the log's first byte, with
 * HL one past its last, and two of its counts. */
#define ADAPTER_ROM_LOG     0xC000u
#define ADAPTER_ROM_PINGS   0xFF84u /* headers of this ping */
#define ADAPTER_ROM_PACKETS 0xFF85u /* whole packets of the transmission */
#define ADAPTER_ROM_ROUNDS  0xFF89u /* transmissions that have ended */

/* Writes the ROM into rom (GBSC_ROM_SIZE bytes, rom.h). */
void adapter_rom_make(uint8_t *rom, const adapter_rom_settings *s);

/* Makes a ROM written so wait turns, 28 clocks each, before its program
 * starts, so that consoles switched on together are not in step. */
void adapter_rom_wait(uint8_t *rom, uint16_t turns);

/* Makes a ROM written so stop its program for good, with the port left
 * alone, on the console of port, 1 to 4, as the transmission starts; 0
 * for every console. */
void adapter_rom_hang(uint8_t *rom, uint8_t port);

/* The n-th byte of data, from 0, that the console on port, 0 to 3, sends
 * in a transmission. */
uint8_t adapter_rom_data(unsigned port, unsigned n);

#endif /* DMG07_ADAPTER_ROM_H */
