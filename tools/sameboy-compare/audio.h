/*
 * audio.h - the audio streams tools/sameboy-compare compares
 * (docs/research/phase-8.md, D21, decision 6).
 *
 * Each core's output is the list of changes its mixer sees: a channel's
 * level (0-15), NR50, NR51 or the mask of enabled DACs, each with the
 * clock it changed at (include/gb/gb.h, gb_callbacks.audio; D13). Within
 * one clock only the net value of each counts: the order the changes came
 * in and a change undone at the same clock are not seen, since gb.h fixes
 * neither and SameBoy, sampled once per APU cycle, cannot show them. The
 * two lists, ordered by clock and then by what, must be equal entry by
 * entry; the first entry that differs is reported with the APU writes the
 * program made before it.
 *
 * Pure strict C17 with no SameBoy and no core, unit-tested on synthetic
 * streams (tests/sameboy-compare/test_audio.c), as the trace comparator
 * is (compare.h). The values follow gb.h's gb_audio_what numbering, which
 * this header repeats so it needs no core header.
 */
#ifndef GBSC_AUDIO_H
#define GBSC_AUDIO_H

#include <stddef.h>
#include <stdint.h>

/* gb_audio_what (include/gb/gb.h): CH1-CH4, NR50, NR51, the DAC mask. */
#define GBSC_AUDIO_WHAT_COUNT 7u

typedef struct gbsc_audio_event {
    uint64_t clock; /* T-cycles since power-on */
    uint8_t what;   /* gb_audio_what */
    uint8_t value;
} gbsc_audio_event;

/* An APU register write, for the report: the clock is the instruction's
 * (the side knows no finer time for a write). */
typedef struct gbsc_audio_write {
    uint64_t clock;
    uint16_t address;
    uint8_t value;
} gbsc_audio_write;

/* The writes kept for the report: enough for the frame being compared,
 * whose changes may come after many more writes (the comparison runs a
 * frame at a time); the report shows the last GBSC_AUDIO_SHOWN. */
#define GBSC_AUDIO_WRITES 4096u
#define GBSC_AUDIO_SHOWN  16u

/* One side's stream. Changes are kept until compared and dropped then, so
 * a long run holds only the changes of the frame in progress. */
typedef struct gbsc_audio_log {
    gbsc_audio_event *events;
    size_t count, capacity;
    uint8_t values[GBSC_AUDIO_WHAT_COUNT];    /* current value of each */
    uint64_t open_clock;                      /* clock of the latest change */
    uint8_t open_from[GBSC_AUDIO_WHAT_COUNT]; /* values before open_clock */
    uint64_t total; /* changes compared equal and dropped, ever */
    uint64_t hash;  /* FNV-1a 64 over those changes */
    int out_of_memory;
    gbsc_audio_write writes[GBSC_AUDIO_WRITES]; /* ring of the last ones */
    unsigned write_count;                       /* ever, mod 2^32 */
} gbsc_audio_log;

void gbsc_audio_log_init(gbsc_audio_log *log);
void gbsc_audio_log_free(gbsc_audio_log *log);

/* Records a change. A value equal to the current one is not a change and
 * is dropped (SameBoy re-mixes on some calls that change nothing,
 * Core/apu.c, update_sample_internal(); D13), as is a what out of range.
 * Clocks must not go back. A second change of the same what at the same
 * clock replaces the first, and removes it if the value is back to the
 * one before that clock; changes at one clock are kept ordered by what. */
void gbsc_audio_log_push(gbsc_audio_log *log, uint64_t clock, unsigned what,
                         uint8_t value);

/* Records an APU register write ($FF10-$FF3F) for the report. */
void gbsc_audio_log_write(gbsc_audio_log *log, uint64_t clock, uint16_t address,
                          uint8_t value);

typedef enum gbsc_audio_status {
    GBSC_AUDIO_SAME,    /* every change compared so far is equal */
    GBSC_AUDIO_DIFFERS, /* *index is the first that differs */
    GBSC_AUDIO_FAILED   /* a side ran out of memory */
} gbsc_audio_status;

/* Compares the changes both sides hold up to the clock both have reached
 * (end: the smaller of the two sides' clocks), then drops the equal ones.
 * A change at or after end stays for the next call. On a difference,
 * *index (changes before it, counted from the start of the run) and
 * *a_event, *b_event are set; a side with no change there gets clock
 * UINT64_MAX. */
gbsc_audio_status gbsc_audio_compare(gbsc_audio_log *a, gbsc_audio_log *b,
                                     uint64_t end, uint64_t *index,
                                     gbsc_audio_event *a_event,
                                     gbsc_audio_event *b_event);

/* The name of what: "CH1".."CH4", "NR50", "NR51", "DACS" or "?". */
const char *gbsc_audio_what_name(unsigned what);

/* Calls emit once per recorded write of the last GBSC_AUDIO_SHOWN before
 * clock, oldest first, as "  $FFxx <- $vv at <clock>". */
void gbsc_audio_report_writes(const gbsc_audio_log *log, uint64_t clock,
                              void (*emit)(void *user, const char *line),
                              void *user);

#endif /* GBSC_AUDIO_H */
