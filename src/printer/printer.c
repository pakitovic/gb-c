/*
 * printer.c - the Game Boy Printer library. See include/gb/gb_printer.h;
 * docs/research/phase-18.md, M1-M6, D3-D6, "Step 1 as built".
 *
 * The sources are recordings of real printers and the listing of the
 * printer's firmware (Raphael-Boichot, Game-Boy-Printer-disassembly,
 * b8fb26c), whose addresses the comments give. SameBoy's printer is not
 * followed (Q1).
 */
#include "gb/gb_printer.h"

#include <stddef.h>
#include <string.h>

/* The status byte (M4). */
#define BAD_SUM      0x01u
#define BUSY         0x02u
#define FULL         0x04u /* the image has ended, not the memory */
#define UNPROCESSED  0x08u
#define PACKET_ERROR 0x10u

enum { INIT = 0x01, PRINT = 0x02, DATA = 0x04, BREAK = 0x08, POLL = 0x0F };

/* The bytes of a packet, by their place: two of sync, the command, the
 * compression, the length and then the payload, two of checksum and the two
 * of the answer. */
enum { SYNC_1, SYNC_2, COMMAND, COMPRESSION, LENGTH_LOW, LENGTH_HIGH, PAYLOAD };

#define TOO_LONG 0x400u /* of a payload */

/* What the job's next step ends. */
enum { NO_JOB, PREPARING, TURNING, SETTLING, PAUSING };

/* The printer's times, in clocks (M2, M6). */
#define BYTE_WAIT   21475u  /* 5.12 ms: timer TC4, 20 x 256 us */
#define TICK        42950u  /* 10.24 ms: timer TC2 */
#define IDLE_TICKS  13u     /* 123 to 133 ms */
#define PAUSE_TICKS 12u     /* between two copies: 8644 */
#define PREPARE     104858u /* 25 ms from a Print to busy */
#define SETTLE      58720u  /* 14 ms more than its turns in a job */

static void set(gb_printer_t *p, unsigned bits)
{
    p->status = (uint8_t)(p->status | bits);
}

static void clear(gb_printer_t *p, unsigned bits)
{
    p->status = (uint8_t)(p->status & ~bits);
}

/* --- The image (M5) ------------------------------------------------------- */

/* Where a byte of a band is in the printer's memory, which holds each
 * column of two tiles together (A564, the table at A57E). */
static unsigned column_place(unsigned byte)
{
    return byte / 16u % 20u * 32u + byte / 320u * 16u + byte % 16u;
}

/* What an Init, the idle reset and the first data after a print forget. The
 * bytes stay (857B, 82EB, B54B). */
static void forget_image(gb_printer_t *p)
{
    clear(p, FULL);
    p->stored = p->valid = 0u;
    p->ended = p->after_print = p->run = 0u;
}

static void do_init(gb_printer_t *p)
{
    forget_image(p);
    clear(p, UNPROCESSED | PACKET_ERROR);
    p->blocked = p->copies = 0u;
}

/* One byte into memory. At the end of a band a run is cut, and what is
 * stored can no longer be undone; at the end of the ninth the memory is
 * full, and the rest is lost with no error (A3AD-A406). */
static void store(gb_printer_t *p, uint8_t byte)
{
    if (p->stored % GB_PRINTER_BAND_BYTES == 0u)
        p->undo = p->stored;
    p->image[p->stored++] = byte;
    if (p->stored % GB_PRINTER_BAND_BYTES == 0u)
        p->run = 0u;
    if (p->stored == GB_PRINTER_IMAGE_BYTES)
        p->valid = p->stored;
}

/* A byte of a data packet: itself, or a step of the compression (A4C0). */
static void take_data(gb_printer_t *p, uint8_t byte)
{
    if (p->stored == GB_PRINTER_IMAGE_BYTES)
        return;
    if (p->compression && p->run == 0u) {
        p->repeats = byte >> 7;
        p->run = (uint8_t)(p->repeats ? byte - 0x7Eu : byte + 1u);
        return;
    }
    do {
        p->run = (uint8_t)(p->run - p->compression);
        store(p, byte);
    } while (p->compression && p->repeats && p->run != 0u);
}

/* The end of a data packet that was good: a compressed one fills its last
 * band with zeros (A327-A3AA). At the end of a band there is nothing to
 * fill, and a run left open goes on in the next packet (A345, A39B). */
static void keep_data(gb_printer_t *p)
{
    while (p->compression && p->stored % GB_PRINTER_BAND_BYTES != 0u)
        store(p, 0u);
    if (p->stored == GB_PRINTER_IMAGE_BYTES)
        return;
    p->valid = p->stored;
    set(p, UNPROCESSED);
}

/* And of one that was not, or was cut (A382). */
static void undo_data(gb_printer_t *p)
{
    if (p->is_data && p->stored != GB_PRINTER_IMAGE_BYTES) {
        p->stored = p->undo;
        p->run = 0u;
    }
    p->is_data = 0u;
}

/* --- The job (M6) --------------------------------------------------------- */

/* The paper of the turn that ends: a band or, with NULL, a feed. */
static void put_paper(gb_printer_t *p, const uint8_t *band)
{
    uint8_t dots[GB_PRINTER_ROWS * GB_PRINTER_WIDTH];
    unsigned i;

    if (p->paper == NULL)
        return;
    for (i = 0; band != NULL && i < sizeof dots; i++) {
        unsigned x = i % GB_PRINTER_WIDTH, y = i / GB_PRINTER_WIDTH;
        const uint8_t *row = band + (y / 8u * 20u + x / 8u) * 16u + y % 8u * 2u;
        unsigned low = row[0] >> (7u - x % 8u) & 1u;
        unsigned high = row[1] >> (7u - x % 8u) & 1u;

        dots[i] = (uint8_t)(p->palette >> (2u * (high << 1 | low)) & 3);
    }
    p->paper(p->user, band != NULL ? dots : NULL,
             band != NULL ? p->exposure : 0u);
}

/* The next turn of the motor, or the end of its last. */
static void next_turn(gb_printer_t *p)
{
    p->job = p->done < p->turns ? TURNING : SETTLING;
    p->due = p->job == TURNING ? p->turn : SETTLE;
}

static void end_turn(gb_printer_t *p)
{
    unsigned band = (unsigned)p->done - p->before;

    put_paper(p, p->done >= p->before && band < p->bands
                     ? p->image + band * GB_PRINTER_BAND_BYTES
                     : NULL);
    p->done++;
    if (p->stopping)
        p->turns = p->done;
    next_turn(p);
}

/* The job is over, unless a data packet is coming in: busy lasts until that
 * one ends too (8634, 864A). */
static void end_job(gb_printer_t *p)
{
    if (p->holds_busy && !p->stopping)
        return;
    clear(p, p->stopping ? BUSY | UNPROCESSED : BUSY);
    p->job = NO_JOB;
    p->stopping = p->lost_busy = 0u;
    if (p->init_waits)
        do_init(p);
    p->init_waits = 0u;
}

static void prepare(gb_printer_t *p)
{
    p->printing = 1u;
    p->done = 0u;
    p->turns = (uint16_t)(p->before + p->bands + p->after);
    p->job = PREPARING;
    p->due = PREPARE;
}

/* The motor stands still: another copy, without the feeds before the image,
 * which 8D5E clears, or the end. */
static void end_copy(gb_printer_t *p)
{
    int again = p->printing && !p->stopping && !p->init_waits && p->copies > 1u;

    p->printing = 0u;
    if (again) {
        p->copies--;
        p->before = 0u;
        p->job = PAUSING;
        p->due = p->tick + (PAUSE_TICKS - 1u) * TICK;
    } else {
        end_job(p);
    }
}

static void next_step(gb_printer_t *p)
{
    switch (p->job) {
    case PREPARING:
        set(p, BUSY);
        next_turn(p);
        break;
    case TURNING:
        end_turn(p);
        break;
    case SETTLING:
        end_copy(p);
        break;
    default:
        prepare(p);
        break;
    }
}

/* Print (85AB). With no sheets or no image it feeds the low margin, once for
 * each sheet, which needs no preparation and leaves UNPROCESSED alone. */
static void do_print(gb_printer_t *p)
{
    if (p->job != NO_JOB)
        return;
    p->after_print = 1u;
    p->copies = p->args[0];
    p->before = p->args[1] >> 4;
    p->after = p->args[1] & 0x0Fu;
    p->palette = p->args[2] != 0u ? p->args[2] : 0xE4u;
    p->exposure = p->args[3] <= 0x7Fu ? p->args[3] : 0x40u;
    p->bands = (uint8_t)((p->valid + GB_PRINTER_BAND_BYTES - 1u)
                         / GB_PRINTER_BAND_BYTES);
    if (p->copies != 0u && p->bands != 0u) {
        clear(p, UNPROCESSED);
        prepare(p);
    } else if (p->after != 0u) {
        p->turns = (uint16_t)(p->after * (p->copies != 0u ? p->copies : 1u));
        p->bands = 0u;
        p->done = 0u;
        set(p, BUSY);
        next_turn(p);
    }
}

/* Break (85FD): the motor ends its turn and stops. In a print it also shuts
 * the door to data. Between two copies nothing runs, and it does nothing. */
static void do_break(gb_printer_t *p)
{
    if (p->job == NO_JOB || p->job == PAUSING)
        return;
    p->stopping = 1u;
    if (p->printing)
        p->blocked = 1u;
    if (p->job == PREPARING)
        p->bands = 0u; /* it turns once, and prints nothing */
}

/* --- The receiver (M1-M4) ------------------------------------------------- */

/* The packet is over, whichever way: a job that waited for it ends too. */
static void end_packet(gb_printer_t *p)
{
    int waited = p->holds_busy && p->job == SETTLING && p->due == 0u;

    p->at = SYNC_1;
    p->silence = 0u;
    p->is_data = p->holds_busy = p->lost = 0u;
    if (waited)
        end_job(p);
}

/* 5.12 ms without a byte (B99E): the port starts afresh, with the byte it
 * was going to send. */
static void drop_packet(gb_printer_t *p)
{
    undo_data(p);
    p->bit = 0u;
    if (p->at == PAYLOAD + 3u + p->length)
        p->out = 0u; /* the byte received over the $81 (inferred) */
    end_packet(p);
}

/* Out of step (B3BF). */
static void lose_step(gb_printer_t *p)
{
    if (!p->lost && !p->printing)
        do_init(p);
    if (p->status & BUSY)
        p->lost_busy = 1u;
    p->lost = 1u;
    p->out = 0xFFu;
}

/* A packet that is answered and does nothing. While busy its bytes are not
 * even summed (B8BE, B916). */
static void ignore(gb_printer_t *p)
{
    p->ignored = 1u;
    p->unread = (p->status & BUSY) != 0u;
}

/* The header of a data packet (B505-B586). */
static void check_data(gb_printer_t *p)
{
    if (p->status & BUSY) {
        p->holds_busy = 1u;
        ignore(p);
    } else if (p->length >= TOO_LONG) {
        if (!p->compression) /* a compressed one gives no error */
            set(p, PACKET_ERROR);
    } else if (p->length == 0u) {
        if (p->compression || (p->status & FULL)) {
            set(p, PACKET_ERROR);
            return;
        }
        set(p, FULL);
        p->hide_full = p->ended = 1u;
    } else if (p->blocked) {
        set(p, PACKET_ERROR);
    } else if (p->after_print && (p->status & UNPROCESSED)) {
        /* The packet is left there, so its payload is junk (B548). */
        p->after_print = 0u;
        p->out = 0xFFu;
        p->at = SYNC_1;
    } else {
        if (p->after_print)
            forget_image(p);
        if ((p->status & FULL) || p->compression > 1u) {
            set(p, PACKET_ERROR);
            return;
        }
        p->is_data = p->holds_busy = 1u;
        p->undo = p->stored;
    }
}

/* The header has come (B4D4, B744): most of what is refused is refused
 * here. A status poll clears UNPROCESSED before it is answered, and keeps
 * the error of the packet before. */
static void check_command(gb_printer_t *p)
{
    int refused = 0, wrong = p->length >= TOO_LONG;

    p->ignored = p->unread = 0u;
    if (p->command != POLL)
        clear(p, PACKET_ERROR);
    switch (p->command) {
    case INIT:
        refused = (p->status & BUSY) != 0u;
        set(p, refused ? UNPROCESSED : 0u);
        break;
    case PRINT:
        refused = p->printing;
        wrong = wrong || !p->ended || p->length < sizeof p->args;
        break;
    case DATA:
        check_data(p);
        return;
    case BREAK:
        break;
    case POLL:
        p->hide_full = 0u;
        clear(p, p->printing ? 0u : UNPROCESSED);
        break;
    default:
        refused = 1;
        break;
    }
    if (refused)
        ignore(p);
    else if (wrong)
        set(p, PACKET_ERROR);
}

static void take_payload(gb_printer_t *p, uint32_t at, uint8_t byte)
{
    if (at < sizeof p->args)
        p->args[at] = byte;
    if (!p->is_data)
        return;
    take_data(p, byte);
    if ((p->status & BUSY) && at + 1u != p->length) {
        /* The job of a Print just before has started (B588). */
        undo_data(p);
        ignore(p);
    }
}

/* The status goes into the answer here, a byte before the sums are compared
 * (B62F): the packet after a bad one is the first to show BAD_SUM. */
static void build_answer(gb_printer_t *p)
{
    unsigned hidden = p->hide_full ? FULL : 0u;

    if (p->is_data)
        hidden |= BUSY;
    p->answer = (uint8_t)(p->status & ~hidden);
}

static void compare_sum(gb_printer_t *p)
{
    clear(p, BAD_SUM);
    if (p->sum == 0u)
        return;
    set(p, BAD_SUM);
    if (p->command != PRINT && p->command != BREAK)
        clear(p, FULL);
}

/* The answer has been read: only now is the command carried out (B6C9). */
static void carry_out(gb_printer_t *p)
{
    int good = (p->status & (BAD_SUM | PACKET_ERROR)) == 0u;

    if (p->is_data && good)
        keep_data(p);
    else if (p->is_data)
        undo_data(p);
    else if (p->ignored || !good)
        return;
    else if (p->command == INIT && (p->status & BUSY))
        p->init_waits = 1u; /* busy rose while it came in (B6F4) */
    else if (p->command == INIT)
        do_init(p);
    else if (p->command == PRINT)
        do_print(p);
    else if (p->command == BREAK)
        do_break(p);
}

/* The first six bytes: the last of them says what the packet is. */
static void take_header(gb_printer_t *p, uint32_t at, uint8_t byte)
{
    if (at == SYNC_1) {
        p->sum = 0u;
        if (byte != 0x88u || p->lost_busy)
            lose_step(p);
    } else if (at == SYNC_2) {
        if (byte != 0x33u)
            lose_step(p);
    } else if (at == COMMAND) {
        p->command = byte;
    } else if (at == COMPRESSION) {
        p->compression = byte;
    } else if (at == LENGTH_LOW) {
        p->length = byte;
    } else {
        p->length = (uint16_t)(p->length | (unsigned)byte << 8);
        check_command(p);
    }
}

/* A whole byte from the console (B373). */
static void take_byte(gb_printer_t *p, uint8_t byte)
{
    uint32_t at = p->at, end = PAYLOAD + (uint32_t)p->length;

    p->quiet_ticks = 0u;
    /* The two bytes of the answer are one for the timer (B697). */
    if (at != end + 2u)
        p->silence = BYTE_WAIT;
    if (p->lost) {
        lose_step(p);
        return;
    }
    p->out = 0u;
    p->at++;
    if (at >= COMMAND && at < end)
        p->sum = (uint16_t)(p->sum + byte);
    if (at < PAYLOAD) {
        take_header(p, at, byte);
    } else if (at < end) {
        take_payload(p, at - PAYLOAD, byte);
    } else if (at == end) {
        p->sum = (uint16_t)(p->sum - byte);
        build_answer(p);
    } else if (at == end + 1u) {
        p->sum = (uint16_t)(p->sum - ((unsigned)byte << 8));
        if (!p->unread)
            compare_sum(p);
        p->out = 0x81u;
    } else if (at == end + 2u) {
        p->out = p->answer;
    } else {
        carry_out(p);
        end_packet(p);
    }
}

/* --- Time (D3) ------------------------------------------------------------ */

/* A tick of the main loop. The thirteenth in a row without a byte is an
 * Init, unless a job runs, for which they do not count (82DC). */
static void take_tick(gb_printer_t *p)
{
    p->tick = TICK;
    if ((p->status & BUSY) || p->quiet_ticks == IDLE_TICKS)
        return;
    p->quiet_ticks++;
    if (p->quiet_ticks == IDLE_TICKS)
        do_init(p);
}

void gb_printer_advance(gb_printer_t *p, uint64_t clock)
{
    uint64_t left = clock > p->clock ? clock - p->clock : 0u;

    p->clock = clock;
    while (left != 0u) {
        uint32_t step = p->tick;

        if (p->silence != 0u && p->silence < step)
            step = p->silence;
        if (p->due != 0u && p->due < step)
            step = p->due;
        if (left < step)
            step = (uint32_t)left;
        left -= step;
        p->tick -= step;
        if (p->silence != 0u && (p->silence -= step) == 0u)
            drop_packet(p);
        if (p->due != 0u && (p->due -= step) == 0u)
            next_step(p);
        if (p->tick == 0u)
            take_tick(p);
    }
}

void gb_printer_set_clock(gb_printer_t *p, uint64_t clock)
{
    p->clock = clock;
}

void gb_printer_set_turn(gb_printer_t *p, uint32_t clocks)
{
    p->turn = clocks != 0u ? clocks : 1u;
}

void gb_printer_bit_start(gb_printer_t *p, uint64_t clock, int bit)
{
    gb_printer_advance(p, clock);
    p->in = (uint8_t)(p->in << 1 | (bit != 0));
}

int gb_printer_bit_end(gb_printer_t *p, uint64_t clock)
{
    int bit;

    gb_printer_advance(p, clock);
    bit = p->out >> (7u - p->bit) & 1;
    if (++p->bit == 8u) {
        p->bit = 0u;
        take_byte(p, p->in);
    }
    return bit;
}

int gb_printer_busy(const gb_printer_t *p)
{
    return p->job != NO_JOB;
}

void gb_printer_init(gb_printer_t *p, gb_printer_paper paper, void *user)
{
    unsigned i;

    memset(p, 0, sizeof *p);
    p->paper = paper;
    p->user = user;
    p->turn = GB_PRINTER_TURN;
    p->tick = TICK;
    /* The self-test counts up through the memory (DD85). */
    for (i = 0; i < GB_PRINTER_IMAGE_BYTES; i++)
        p->image[i] = (uint8_t)(i / GB_PRINTER_BAND_BYTES * 0x80u
                                + column_place(i % GB_PRINTER_BAND_BYTES));
}
