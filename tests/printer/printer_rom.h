/*
 * printer_rom.h - a synthetic ROM that prints on the Game Boy Printer as
 * a game does (docs/research/phase-18.md, D7.3, "Step 2 as built").
 *
 * The program does what a list of steps says: it sends packets, waits, and
 * polls the printer. The packets lie whole in the ROM, checksum included,
 * and the answers go to a log in work RAM.
 */
#ifndef PRINTER_ROM_H
#define PRINTER_ROM_H

#include <stddef.h>
#include <stdint.h>

/* The log's first byte. A packet writes its two answers, $81 and the
 * status, and a run of polls only those that differ from the two before. */
#define PRINTER_ROM_LOG  0xC000u
#define PRINTER_ROM_END  0xFF80u /* one past its last byte, low byte first */
#define PRINTER_ROM_DONE 0xFF82u /* 1 once the last step has ended */

/* A ROM being written: where its next step and its next packet go. */
typedef struct printer_rom {
    uint8_t *rom;
    unsigned step, packet;
} printer_rom;

/* Starts a ROM in rom (GBSC_ROM_SIZE bytes, rom.h), with no steps yet. With
 * double_speed it is a CGB's, and switches speed before its first step. */
void printer_rom_begin(printer_rom *p, uint8_t *rom, int double_speed);

/* Sends a packet of length bytes of data, which it copies. */
void printer_rom_send(printer_rom *p, uint8_t command, uint8_t compression,
                      const uint8_t *data, size_t length);

/* Waits for the start of so many VBlanks, 1 to 255. */
void printer_rom_wait(printer_rom *p, uint8_t frames);

/* Polls, once a frame, until the status under mask is value. */
void printer_rom_poll(printer_rom *p, uint8_t mask, uint8_t value);

/* Ends the list: the ROM is ready. Stops the program if it did not fit. */
void printer_rom_finish(printer_rom *p);

/* Compresses length bytes into out, which has room for size, and returns
 * how many they take: runs of 2 to 129 equal bytes, and copies of 1 to 128
 * (Pan Docs, "Game Boy Printer", "Compression"). */
size_t printer_rom_compress(uint8_t *out, size_t size, const uint8_t *data,
                            size_t length);

#endif /* PRINTER_ROM_H */
