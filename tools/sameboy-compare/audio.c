/*
 * audio.c - the audio streams tools/sameboy-compare compares. See
 * audio.h.
 */
#include "audio.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FNV_OFFSET 0xCBF29CE484222325u
#define FNV_PRIME  0x00000100000001B3u

void gbsc_audio_log_init(gbsc_audio_log *log)
{
    memset(log, 0, sizeof *log);
    log->hash = FNV_OFFSET;
}

void gbsc_audio_log_free(gbsc_audio_log *log)
{
    free(log->events);
    log->events = NULL;
    log->count = 0;
    log->capacity = 0;
}

static uint64_t fnv_byte(uint64_t hash, uint8_t byte)
{
    return (hash ^ byte) * FNV_PRIME;
}

static int reserve(gbsc_audio_log *log)
{
    if (log->count == log->capacity) {
        size_t cap = log->capacity == 0 ? 4096u : log->capacity * 2u;
        gbsc_audio_event *grown = realloc(log->events, cap * sizeof *grown);
        if (grown == NULL) {
            log->out_of_memory = 1;
            return 0;
        }
        log->events = grown;
        log->capacity = cap;
    }
    return 1;
}

void gbsc_audio_log_push(gbsc_audio_log *log, uint64_t clock, unsigned what,
                         uint8_t value)
{
    size_t i;

    if (what >= GBSC_AUDIO_WHAT_COUNT)
        return;
    if (clock != log->open_clock) {
        log->open_clock = clock;
        memcpy(log->open_from, log->values, sizeof log->open_from);
    }
    if (log->values[what] == value)
        return;
    log->values[what] = value;
    /* The changes of the open clock sit at the tail, ordered by what: the
     * net value of each what at this clock replaces an earlier one, and a
     * value back to where the clock started is no change at all. */
    i = log->count;
    while (i > 0 && log->events[i - 1].clock == clock
           && log->events[i - 1].what > what)
        i--;
    if (i > 0 && log->events[i - 1].clock == clock
        && log->events[i - 1].what == what) {
        if (value == log->open_from[what]) {
            memmove(&log->events[i - 1], &log->events[i],
                    (log->count - i) * sizeof *log->events);
            log->count--;
        } else {
            log->events[i - 1].value = value;
        }
        return;
    }
    if (!reserve(log))
        return;
    memmove(&log->events[i + 1], &log->events[i],
            (log->count - i) * sizeof *log->events);
    log->events[i].clock = clock;
    log->events[i].what = (uint8_t)what;
    log->events[i].value = value;
    log->count++;
}

void gbsc_audio_log_write(gbsc_audio_log *log, uint64_t clock, uint16_t address,
                          uint8_t value)
{
    gbsc_audio_write *w = &log->writes[log->write_count % GBSC_AUDIO_WRITES];

    w->clock = clock;
    w->address = address;
    w->value = value;
    log->write_count++;
}

static void drop(gbsc_audio_log *log, size_t n)
{
    /* An empty log has no buffer yet: memmove() must not see NULL even
     * for zero bytes (C17 7.24.1p2). */
    size_t i;
    unsigned k;

    if (n == 0)
        return;
    for (i = 0; i < n; i++) {
        const gbsc_audio_event *e = &log->events[i];
        /* Byte by byte, so the hash does not depend on byte order. */
        for (k = 0; k < 8u; k++)
            log->hash = fnv_byte(log->hash, (uint8_t)(e->clock >> (8u * k)));
        log->hash = fnv_byte(log->hash, e->what);
        log->hash = fnv_byte(log->hash, e->value);
    }
    log->total += n;
    memmove(log->events, log->events + n,
            (log->count - n) * sizeof *log->events);
    log->count -= n;
}

/* Changes of log before end. */
static size_t before(const gbsc_audio_log *log, uint64_t end)
{
    size_t n = 0;

    while (n < log->count && log->events[n].clock < end)
        n++;
    return n;
}

gbsc_audio_status gbsc_audio_compare(gbsc_audio_log *a, gbsc_audio_log *b,
                                     uint64_t end, uint64_t *index,
                                     gbsc_audio_event *a_event,
                                     gbsc_audio_event *b_event)
{
    static const gbsc_audio_event none = {UINT64_MAX, 0, 0};
    size_t na, nb, i, n;

    if (a->out_of_memory || b->out_of_memory)
        return GBSC_AUDIO_FAILED;
    na = before(a, end);
    nb = before(b, end);
    n = na < nb ? na : nb;
    for (i = 0; i < n; i++) {
        const gbsc_audio_event *x = &a->events[i], *y = &b->events[i];
        if (x->clock != y->clock || x->what != y->what || x->value != y->value)
            break;
    }
    if (i < n || na != nb) {
        *index = a->total + i;
        *a_event = i < na ? a->events[i] : none;
        *b_event = i < nb ? b->events[i] : none;
        return GBSC_AUDIO_DIFFERS;
    }
    drop(a, n);
    drop(b, n);
    return GBSC_AUDIO_SAME;
}

const char *gbsc_audio_what_name(unsigned what)
{
    static const char *const names[GBSC_AUDIO_WHAT_COUNT] = {
        "CH1", "CH2", "CH3", "CH4", "NR50", "NR51", "DACS"};

    return what < GBSC_AUDIO_WHAT_COUNT ? names[what] : "?";
}

void gbsc_audio_report_writes(const gbsc_audio_log *log, uint64_t clock,
                              void (*emit)(void *user, const char *line),
                              void *user)
{
    unsigned kept = log->write_count < GBSC_AUDIO_WRITES ? log->write_count
                                                         : GBSC_AUDIO_WRITES;
    unsigned before = 0, i;

    for (i = 0; i < kept; i++)
        if (log->writes[(log->write_count - kept + i) % GBSC_AUDIO_WRITES].clock
            < clock)
            before++;
    for (i = 0; i < kept; i++) {
        const gbsc_audio_write *w =
            &log->writes[(log->write_count - kept + i) % GBSC_AUDIO_WRITES];
        char line[64];
        if (w->clock >= clock)
            continue;
        if (before-- > GBSC_AUDIO_SHOWN)
            continue;
        snprintf(line, sizeof line, "  $%04X <- $%02X at %" PRIu64,
                 (unsigned)w->address, (unsigned)w->value, w->clock);
        emit(user, line);
    }
}
