/*
 * compare.h - trace entries and first-divergence comparison for
 * tools/sameboy-compare (docs/research/phase-1.md, D5).
 *
 * One entry is the state of one side at the end of an opcode fetch M-cycle:
 * the point where SameBoy calls its execution callback and gb-c its
 * instruction callback. Two sides produce entries through gbsc_side and
 * gbsc_compare() stops at the first entry where they differ, reporting the
 * previous GBSC_HISTORY entries of both sides.
 *
 * Strict C17 like the rest of the repository: only the SameBoy side of the
 * tool builds as GNU C.
 */
#ifndef GBSC_COMPARE_H
#define GBSC_COMPARE_H

#include <stddef.h>
#include <stdint.h>

/* Entries shown before a divergence. */
#define GBSC_HISTORY 20u

/* Longest gameboy-doctor line with CY, NUL included:
 * "A:01 F:B0 B:00 C:13 D:00 E:D8 H:01 L:4D SP:FFFE PC:0100 "
 * "PCMEM:00,C3,13,02 CY:" (77 characters) plus at most 20 digits. */
#define GBSC_LINE_MAX 100u

typedef struct gbsc_entry {
    uint8_t a, f, b, c, d, e, h, l;
    uint16_t sp;
    uint16_t pc;      /* address of the fetched opcode */
    uint8_t pcmem[4]; /* bytes at pc..pc+3, as the CPU would read them */
    uint64_t cy;      /* T-cycles completed at the end of the fetch */
} gbsc_entry;

/* The vblank callbacks of an SGB model in a frame comparison, where the
 * picture's frame is the host's (main.c, frames). Those called with LCDC.7
 * set end the SGB's own frame, 144 lines counted from the vertical reset:
 * how many ran, the clock at the end of the instruction the last one ran
 * in, and the sum of those clocks, so that two cores with the same three
 * called it in the same instructions. Those called with LCDC.7 clear only
 * pace a screen that is off, and are counted (docs/research/phase-13.md,
 * "Step 3 as built, third part"). */
typedef struct gbsc_vblanks {
    uint64_t count, last, sum;
    uint64_t dark;
} gbsc_vblanks;

void gbsc_vblanks_add(gbsc_vblanks *v, uint64_t clock, int lcd_on);

/* Fields of an entry, as bits of a mask, in display order. */
enum {
    GBSC_FIELD_A = 1u << 0,
    GBSC_FIELD_F = 1u << 1,
    GBSC_FIELD_B = 1u << 2,
    GBSC_FIELD_C = 1u << 3,
    GBSC_FIELD_D = 1u << 4,
    GBSC_FIELD_E = 1u << 5,
    GBSC_FIELD_H = 1u << 6,
    GBSC_FIELD_L = 1u << 7,
    GBSC_FIELD_SP = 1u << 8,
    GBSC_FIELD_PC = 1u << 9,
    GBSC_FIELD_PCMEM = 1u << 10,
    GBSC_FIELD_CY = 1u << 11,
    GBSC_FIELD_COUNT = 12,
    /* One side produced an entry and the other none. */
    GBSC_FIELD_MISSING = 1u << 12
};

/* Name of one field bit ("A", "SP", "PCMEM", "missing"...). */
const char *gbsc_field_name(uint32_t field);

/* Writes the gameboy-doctor line of e, with CY appended, into out
 * (GBSC_LINE_MAX bytes) and returns its length. When columns is not NULL,
 * columns[i] receives the column where field i (GBSC_FIELD_COUNT of them,
 * in bit order) starts: field i spans columns[i] up to, not including,
 * columns[i + 1] - 1 (the space that follows it). It must hold
 * GBSC_FIELD_COUNT + 1 values; the last is the line's length plus one. */
size_t gbsc_format(const gbsc_entry *e, char *out, size_t *columns);

/* Mask of the fields that differ between x and y. */
uint32_t gbsc_diff(const gbsc_entry *x, const gbsc_entry *y);

/* --- Sides --------------------------------------------------------------- */

enum {
    GBSC_NEXT_ENTRY = 0, /* *out holds the next entry */
    GBSC_NEXT_END = 1,   /* no entry within the side's budget */
    GBSC_NEXT_ERROR = 2  /* the side cannot go on; it printed why */
};

typedef struct gbsc_side {
    const char *name;
    void *ctx;
    int (*next)(void *ctx, gbsc_entry *out);
} gbsc_side;

/* --- Comparison ----------------------------------------------------------- */

enum {
    GBSC_SAME = 0,     /* no divergence in the entries compared */
    GBSC_DIVERGED = 1, /* entries differ at index */
    GBSC_ERROR = 2     /* a side reported an error at index */
};

typedef struct gbsc_result {
    int status;
    /* GBSC_SAME: number of entries compared. Otherwise: index (from 0) of
     * the first divergent entry, or of the entry a side failed on. */
    uint64_t index;
    uint32_t fields; /* GBSC_DIVERGED: mask of the differing fields */
} gbsc_result;

/* Receives the report one line at a time, without the newline. */
typedef void (*gbsc_emit_fn)(void *user, const char *line);

/* Compares at most max_entries entries of left and right and stops at the
 * first divergence. Reaching the end of both sides at the same entry is not
 * a divergence; one side ending before the other is (GBSC_FIELD_MISSING).
 * On a divergence the report goes to emit: the differing fields, the
 * previous GBSC_HISTORY entries of each side (all of them if there are
 * fewer) and the divergent entry of each side, with a marker under the
 * differing fields. */
gbsc_result gbsc_compare(const gbsc_side *left, const gbsc_side *right,
                         uint64_t max_entries, gbsc_emit_fn emit, void *user);

/* A border as the two sides hand it over: 256 tiles of 8x8 pixels in
 * four bit planes, then a map of 32x32 entries and four palettes of 16
 * colours, each entry low byte first (gbc_side.h, gbsc_gbc_border()). */
#define GBSC_BORDER_SIZE 0x2880u

/* What one run of one console of a linked pair made (sameboy_side.h and
 * gbc_side.h, pair_step()): an entry, and the end of a frame. */
enum { GBSC_PAIR_ENTRY = 1, GBSC_PAIR_FRAME = 2 };

#endif /* GBSC_COMPARE_H */
