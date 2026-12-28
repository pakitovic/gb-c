/*
 * state.c - the Game Boy Printer library's save state
 * (include/gb/gb_printer.h; docs/research/phase-18.md, D8, "Step 4 as
 * built"): a version, the values of FIELDS in their order, each low byte
 * first, and the image.
 */
#include "printer.h"

#include <stddef.h>
#include <string.h>

#define STATE_VERSION 1u

#define STATUS_BITS (BAD_SUM | BUSY | FULL | UNPROCESSED | PACKET_ERROR)
#define MAX_BANDS   (GB_PRINTER_IMAGE_BYTES / GB_PRINTER_BAND_BYTES)
#define MAX_MARGIN  15u
#define ANY         UINT32_MAX /* or bounded with others, below */

/* Every value but the host's, and the most each may be. */
#define FIELDS(X)                                                              \
    X(tick, TICK)                                                              \
    X(silence, BYTE_WAIT)                                                      \
    X(due, ANY)                                                                \
    X(quiet_ticks, IDLE_TICKS)                                                 \
    X(in, ANY)                                                                 \
    X(out, ANY)                                                                \
    X(bit, 7u)                                                                 \
    X(lost, 1u)                                                                \
    X(at, ANY)                                                                 \
    X(command, ANY)                                                            \
    X(compression, ANY)                                                        \
    X(length, ANY)                                                             \
    X(sum, ANY)                                                                \
    X(args[0], ANY)                                                            \
    X(args[1], ANY)                                                            \
    X(args[2], ANY)                                                            \
    X(args[3], ANY)                                                            \
    X(answer, STATUS_BITS)                                                     \
    X(is_data, 1u)                                                             \
    X(holds_busy, 1u)                                                          \
    X(ignored, 1u)                                                             \
    X(unread, 1u)                                                              \
    X(status, STATUS_BITS)                                                     \
    X(hide_full, 1u)                                                           \
    X(ended, 1u)                                                               \
    X(after_print, 1u)                                                         \
    X(blocked, 1u)                                                             \
    X(lost_busy, 1u)                                                           \
    X(init_waits, 1u)                                                          \
    X(stored, GB_PRINTER_IMAGE_BYTES)                                          \
    X(undo, GB_PRINTER_IMAGE_BYTES)                                            \
    X(valid, ANY)                                                              \
    X(run, 129u)                                                               \
    X(repeats, 1u)                                                             \
    X(job, PAUSING)                                                            \
    X(printing, 1u)                                                            \
    X(stopping, 1u)                                                            \
    X(copies, ANY)                                                             \
    X(palette, ANY)                                                            \
    X(exposure, 0x7Fu)                                                         \
    X(before, MAX_MARGIN)                                                      \
    X(bands, MAX_BANDS)                                                        \
    X(after, MAX_MARGIN)                                                       \
    X(turns, MAX_MARGIN * 255u)                                                \
    X(done, ANY)

typedef struct field {
    size_t at, size;
    uint32_t most;
} field;

#define SIZE_OF(name)   sizeof(((gb_printer_t *)0)->name)
#define ROW(name, most) {offsetof(gb_printer_t, name), SIZE_OF(name), most},
#define ADD(name, most) SIZE_OF(name) +

static const field fields[] = {FIELDS(ROW)};
#define FIELD_COUNT (sizeof fields / sizeof fields[0])

_Static_assert(FIELDS(ADD) GB_PRINTER_IMAGE_BYTES + 1u == GB_PRINTER_STATE_SIZE,
               "the values fill the state");

static uint32_t get(const gb_printer_t *p, const field *f)
{
    const uint8_t *at = (const uint8_t *)p + f->at;
    uint16_t half;
    uint32_t word;

    if (f->size == 1u)
        return *at;
    if (f->size == 2u) {
        memcpy(&half, at, sizeof half);
        return half;
    }
    memcpy(&word, at, sizeof word);
    return word;
}

static void put(gb_printer_t *p, const field *f, uint32_t value)
{
    uint8_t *at = (uint8_t *)p + f->at;
    uint16_t half = (uint16_t)value;

    if (f->size == 1u)
        *at = (uint8_t)value;
    else if (f->size == 2u)
        memcpy(at, &half, sizeof half);
    else
        memcpy(at, &value, sizeof value);
}

int gb_printer_save_state(const gb_printer_t *p, uint8_t *buffer, size_t size)
{
    size_t i, byte;

    if (p == NULL || buffer == NULL || size < GB_PRINTER_STATE_SIZE)
        return 0;
    *buffer++ = STATE_VERSION;
    for (i = 0; i < FIELD_COUNT; i++) {
        uint32_t value = get(p, &fields[i]);

        for (byte = 0; byte < fields[i].size; byte++)
            *buffer++ = (uint8_t)(value >> (8u * byte));
    }
    memcpy(buffer, p->image, sizeof p->image);
    return 1;
}

/* Whether the values of the packet and of the image go together. A packet
 * in progress always has its silence counting, or it would never end. */
static int packet_holds(const gb_printer_t *p)
{
    uint32_t last = PAYLOAD + (uint32_t)p->length + 3u;
    int data = p->at >= PAYLOAD && p->command == DATA;

    if (p->tick == 0u || p->at > last || (p->at != SYNC_1 && p->silence == 0u)
        || (p->lost && p->at != SYNC_2 && p->at != COMMAND)
        || (p->unread && !p->ignored) || (p->holds_busy && !data)
        || p->valid > p->stored
        || (p->stored == GB_PRINTER_IMAGE_BYTES && p->valid != p->stored))
        return 0;
    return !p->is_data
           || (p->holds_busy && p->compression <= 1u && p->length != 0u
               && p->length < TOO_LONG && p->undo <= p->stored
               && (p->valid <= p->undo || p->stored == GB_PRINTER_IMAGE_BYTES));
}

/* And those of the job. */
static int job_holds(const gb_printer_t *p)
{
    int busy = (p->status & BUSY) != 0u;
    int all = p->bands && p->turns == p->before + p->bands + p->after;

    if (p->done > p->turns || (!busy && (p->lost_busy || p->init_waits))
        || (p->printing && !p->stopping && !all))
        return 0;
    switch (p->job) {
    case NO_JOB:
        return !busy && !p->printing && !p->stopping && p->due == 0u;
    case PREPARING:
        return p->printing && p->done == 0u && p->turns != 0u && p->due != 0u
               && p->due <= PREPARE;
    case TURNING:
        return busy && p->done < p->turns && p->due != 0u
               && (p->printing || p->bands == 0u);
    case SETTLING: /* with none left, it waits for a data packet */
        return busy && p->done == p->turns && p->due <= SETTLE
               && (p->due != 0u
                   || (p->holds_busy && !p->stopping && !p->printing));
    default: /* the pause ends with a tick */
        return busy && p->bands != 0u && !p->printing && !p->stopping
               && p->due - p->tick < PAUSE_TICKS * TICK
               && (p->due - p->tick) % TICK == 0u;
    }
}

int gb_printer_load_state(gb_printer_t *p, const uint8_t *buffer, size_t size)
{
    gb_printer_t next;
    size_t i, byte;

    if (p == NULL || buffer == NULL || size != GB_PRINTER_STATE_SIZE
        || buffer[0] != STATE_VERSION)
        return 0;
    next = *p; /* what is the host's stays */
    buffer++;
    for (i = 0; i < FIELD_COUNT; i++) {
        uint32_t value = 0;

        for (byte = 0; byte < fields[i].size; byte++)
            value |= (uint32_t)*buffer++ << (8u * byte);
        if (value > fields[i].most)
            return 0;
        put(&next, &fields[i], value);
    }
    if (!packet_holds(&next) || !job_holds(&next))
        return 0;
    memcpy(next.image, buffer, sizeof next.image);
    *p = next;
    return 1;
}
