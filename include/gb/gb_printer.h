/*
 * gb_printer.h - the Game Boy Printer library: the printer at the far end
 * of the link cable, outside the core (docs/research/phase-18.md, D1-D6).
 *
 * A host calls gb_printer_bit_start() and gb_printer_bit_end() from the
 * core's callbacks serial_bit_start and serial_bit_end (gb/gb.h), and
 * gb_printer_advance() once in a while, a frame for example, so that the
 * paper comes out while the port is silent.
 *
 * Left out by decision (D5, Q6): the late answers of a printer that heats
 * its head, the damage a data packet sent too soon after a compressed one
 * does, the faults (status $20, $40 and $80), the 1.75 s in which a printer
 * just switched on answers $FF, and the heat of the head in the picture.
 *
 * The core's rules hold here (AGENTS.md): no malloc, no clock, no global
 * state. The caller allocates gb_printer_t, whose members are private.
 */
#ifndef GB_PRINTER_H
#define GB_PRINTER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GB_PRINTER_WIDTH       160u /* dots in a row of paper */
#define GB_PRINTER_ROWS        16u  /* rows in a band, and in a feed */
#define GB_PRINTER_BAND_BYTES  640u
#define GB_PRINTER_IMAGE_BYTES 5760u /* nine bands, all it can hold */

/* Clocks of GB_CLOCK_HZ in one turn of the motor, which moves a band or a
 * feed: 1.129 s, that of the printer whose firmware was read (M6). */
#define GB_PRINTER_TURN UINT32_C(4735369)

/* The paper, as it leaves the printer: GB_PRINTER_ROWS rows of
 * GB_PRINTER_WIDTH dots, from 0, white, to 3, black, already through the
 * palette, or NULL for a feed, which is as many blank rows. exposure is the
 * print's, $00 (lighter) to $7F (darker), for a host that shows it; 0 with
 * NULL. dots is valid during the call only. */
typedef void (*gb_printer_paper)(void *user, const uint8_t *dots,
                                 unsigned exposure);

typedef struct gb_printer {
    gb_printer_paper paper;
    void *user;
    uint64_t clock; /* the console's, when last seen */
    uint32_t turn;  /* clocks */

    /* Clocks left to each of these; 0: it is not running. */
    uint32_t tick;       /* the next tick of the main loop: always runs */
    uint32_t silence;    /* the end of the wait for a byte */
    uint32_t due;        /* the job's next step */
    uint8_t quiet_ticks; /* since the last byte */

    /* The serial port and the packet in progress. */
    uint8_t in, out, bit;
    uint8_t lost; /* out of step: $FF until the silence */
    uint32_t at;  /* the place of the next byte in the packet */
    uint8_t command, compression;
    uint16_t length, sum;
    uint8_t args[4];
    uint8_t answer;
    uint8_t is_data;    /* it is adding to the image */
    uint8_t holds_busy; /* a data packet: busy lasts until it ends */
    uint8_t ignored;    /* answered, and nothing else */
    uint8_t unread;     /* and its checksum is not compared either */

    uint8_t status;
    uint8_t hide_full;   /* until a status poll */
    uint8_t ended;       /* the empty data packet came: Print may */
    uint8_t after_print; /* the next data packet starts an image */
    uint8_t blocked;     /* a Break stopped a print: no data */
    uint8_t lost_busy;   /* out of step since a job: until it ends */
    uint8_t init_waits;  /* an Init for when the job ends */

    /* The image: where the next byte goes, where a packet that fails goes
     * back to, the bytes a print takes, and a run being expanded. */
    uint8_t image[GB_PRINTER_IMAGE_BYTES];
    uint16_t stored, undo, valid;
    uint8_t run, repeats;

    /* The job. Its turns are feeds, bands and feeds again. */
    uint8_t job;
    uint8_t printing; /* a print, not a feed */
    uint8_t stopping; /* a Break came */
    uint8_t copies, palette, exposure;
    uint8_t before, bands, after;
    uint16_t turns, done;
} gb_printer_t;

/* A printer switched on and ready, with nothing in its memory but the
 * pattern its self-test leaves. paper may be NULL. */
void gb_printer_init(gb_printer_t *printer, gb_printer_paper paper, void *user);

/* The clocks of a turn, GB_PRINTER_TURN after gb_printer_init(). It counts
 * from the next turn on. 0 is taken as 1. */
void gb_printer_set_turn(gb_printer_t *printer, uint32_t clocks);

/* Lets the time pass until clock, which is gb_clock_count() of the console,
 * and hands over the paper that came out. */
void gb_printer_advance(gb_printer_t *printer, uint64_t clock);

/* The console's clock is clock from here on: after gb_reset(), 0. No time
 * passes for the printer, which stays switched on. */
void gb_printer_set_clock(gb_printer_t *printer, uint64_t clock);

/* The two moments of a bit, for the core's callbacks serial_bit_start and
 * serial_bit_end: the bit the console sends, and the bit it receives, which
 * the second returns. */
void gb_printer_bit_start(gb_printer_t *printer, uint64_t clock, int bit);
int gb_printer_bit_end(gb_printer_t *printer, uint64_t clock);

/* Nonzero while a job runs, or is about to: paper is still to come. */
int gb_printer_busy(const gb_printer_t *printer);

/* The save state (src/printer/state.c; D8): GB_PRINTER_STATE_SIZE bytes, the
 * same on every target, for a host to keep beside its console's. It holds no
 * paper that came out, nor what is the host's: its callback, the turn and
 * the console's clock. So the host calls gb_printer_advance() before a save,
 * and a load goes on from the clock the printer had. Each returns nonzero on
 * success. A save needs at least those bytes; a load takes exactly those,
 * and refuses, with *printer untouched, another version or values the
 * printer never holds. */
#define GB_PRINTER_STATE_SIZE 5825u
int gb_printer_save_state(const gb_printer_t *printer, uint8_t *buffer,
                          size_t size);
int gb_printer_load_state(gb_printer_t *printer, const uint8_t *buffer,
                          size_t size);

#ifdef __cplusplus
}
#endif

#endif /* GB_PRINTER_H */
