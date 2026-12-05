/*
 * Unit tests for the comparator of tools/sameboy-compare
 * (tools/sameboy-compare/compare.c; docs/research/phase-1.md, "D5 refined
 * for gate criteria 4 and 5"). Synthetic traces, no SameBoy: identical
 * traces yield no divergence, and a single field altered at entry N is
 * reported at entry N, naming the field and showing the previous 20 entries
 * of both sides, or all of them when there are fewer (docs/ROADMAP.md,
 * phase 1 gate, fourth criterion).
 */
#include "compare.h"
#include "gbt.h"

#include <stdio.h>
#include <string.h>

#define TRACE_LEN 200u

/* --- A side that replays an array ----------------------------------------- */

typedef struct trace {
    gbsc_entry entries[TRACE_LEN];
    size_t count;
    size_t pos;
    int fail_at; /* entry index that reports GBSC_NEXT_ERROR, or -1 */
} trace;

static int trace_next(void *ctx, gbsc_entry *out)
{
    trace *tr = ctx;

    if (tr->fail_at >= 0 && tr->pos == (size_t)tr->fail_at)
        return GBSC_NEXT_ERROR;
    if (tr->pos >= tr->count)
        return GBSC_NEXT_END;
    *out = tr->entries[tr->pos++];
    return GBSC_NEXT_ENTRY;
}

/* Every entry differs from the previous one in every field, as the
 * synthetic ROMs' INC B; JR loop makes B and CY change at every entry. */
static void make_trace(trace *tr, size_t count)
{
    size_t i;

    memset(tr, 0, sizeof *tr);
    tr->count = count;
    tr->fail_at = -1;
    for (i = 0; i < count; i++) {
        gbsc_entry *e = &tr->entries[i];
        e->a = (uint8_t)(i + 1u);
        e->f = (uint8_t)((i << 4) & 0xF0u);
        e->b = (uint8_t)(i * 3u);
        e->c = (uint8_t)(i * 5u);
        e->d = (uint8_t)(i * 7u);
        e->e = (uint8_t)(i * 11u);
        e->h = (uint8_t)(i * 13u);
        e->l = (uint8_t)(i * 17u);
        e->sp = (uint16_t)(0xFFFEu - i);
        e->pc = (uint16_t)(0x0100u + i);
        e->pcmem[0] = (uint8_t)i;
        e->pcmem[1] = (uint8_t)(i + 1u);
        e->pcmem[2] = (uint8_t)(i + 2u);
        e->pcmem[3] = (uint8_t)(i + 3u);
        e->cy = 4u + 8u * (uint64_t)i;
    }
}

static gbsc_side side_of(trace *tr, const char *name)
{
    gbsc_side s;
    s.name = name;
    s.ctx = tr;
    s.next = trace_next;
    return s;
}

/* --- Report capture ------------------------------------------------------- */

#define REPORT_LINES 128u

typedef struct report {
    char lines[REPORT_LINES][160];
    size_t count;
    int overflow;
} report;

static void collect(void *user, const char *line)
{
    report *r = user;

    if (r->count >= REPORT_LINES || strlen(line) >= sizeof r->lines[0]) {
        r->overflow = 1;
        return;
    }
    strcpy(r->lines[r->count++], line);
}

static size_t count_prefix(const report *r, const char *prefix)
{
    size_t i, n = 0;
    for (i = 0; i < r->count; i++)
        if (strncmp(r->lines[i], prefix, strlen(prefix)) == 0)
            n++;
    return n;
}

static int find_line(const report *r, const char *line)
{
    size_t i;
    for (i = 0; i < r->count; i++)
        if (strcmp(r->lines[i], line) == 0)
            return (int)i;
    return -1;
}

static void entry_prefix(char *out, size_t size, size_t index)
{
    snprintf(out, size, "  %lu: ", (unsigned long)index);
}

/* --- Format --------------------------------------------------------------- */

/* gameboy-doctor's line plus CY (docs/research/phase-1.md, D5). */
static void test_format(gbt_ctx *t)
{
    gbsc_entry e;
    char line[GBSC_LINE_MAX];
    size_t columns[GBSC_FIELD_COUNT + 1];
    size_t len;

    memset(&e, 0, sizeof e);
    e.a = 0x01u;
    e.f = 0xB0u;
    e.c = 0x13u;
    e.e = 0xD8u;
    e.h = 0x01u;
    e.l = 0x4Du;
    e.sp = 0xFFFEu;
    e.pc = 0x0100u;
    e.pcmem[1] = 0xC3u;
    e.pcmem[2] = 0x13u;
    e.pcmem[3] = 0x02u;
    e.cy = 0u;
    len = gbsc_format(&e, line, columns);
    GBT_CHECK(t, strcmp(line, "A:01 F:B0 B:00 C:13 D:00 E:D8 H:01 L:4D "
                              "SP:FFFE PC:0100 PCMEM:00,C3,13,02 CY:0")
                     == 0);
    GBT_CHECK(t, len == strlen(line));
    GBT_CHECK(t, columns[0] == 0u);                      /* A */
    GBT_CHECK(t, columns[2] == 10u);                     /* B */
    GBT_CHECK(t, columns[8] == 40u);                     /* SP */
    GBT_CHECK(t, columns[10] == 56u);                    /* PCMEM */
    GBT_CHECK(t, columns[11] == 74u);                    /* CY */
    GBT_CHECK(t, columns[GBSC_FIELD_COUNT] == len + 1u); /* past the end */

    /* The widest CY still fits. */
    e.cy = UINT64_MAX;
    len = gbsc_format(&e, line, NULL);
    GBT_CHECK(t, len < GBSC_LINE_MAX);
    GBT_CHECK(t, strstr(line, "CY:18446744073709551615") != NULL);
}

static void test_field_names(gbt_ctx *t)
{
    GBT_CHECK(t, strcmp(gbsc_field_name(GBSC_FIELD_A), "A") == 0);
    GBT_CHECK(t, strcmp(gbsc_field_name(GBSC_FIELD_SP), "SP") == 0);
    GBT_CHECK(t, strcmp(gbsc_field_name(GBSC_FIELD_PCMEM), "PCMEM") == 0);
    GBT_CHECK(t, strcmp(gbsc_field_name(GBSC_FIELD_CY), "CY") == 0);
    GBT_CHECK(t, strcmp(gbsc_field_name(GBSC_FIELD_MISSING), "missing") == 0);
}

/* --- Comparison ----------------------------------------------------------- */

static trace left_tr, right_tr;
static report rep;

static void test_identical(gbt_ctx *t)
{
    gbsc_side l, r;
    gbsc_result res;

    make_trace(&left_tr, TRACE_LEN);
    make_trace(&right_tr, TRACE_LEN);
    l = side_of(&left_tr, "left");
    r = side_of(&right_tr, "right");
    memset(&rep, 0, sizeof rep);

    /* Both sides end together: everything compared, nothing reported. */
    res = gbsc_compare(&l, &r, UINT64_MAX, collect, &rep);
    GBT_CHECK(t, res.status == GBSC_SAME);
    GBT_CHECK(t, res.index == TRACE_LEN);
    GBT_CHECK(t, rep.count == 0u);

    /* The limit stops it early, still without a divergence. */
    make_trace(&left_tr, TRACE_LEN);
    make_trace(&right_tr, TRACE_LEN);
    res = gbsc_compare(&l, &r, 50u, collect, &rep);
    GBT_CHECK(t, res.status == GBSC_SAME);
    GBT_CHECK(t, res.index == 50u);
    GBT_CHECK(t, rep.count == 0u);
}

/* Alters field `field` of the right side at entry n. */
static void alter(trace *tr, size_t n, uint32_t field)
{
    gbsc_entry *e = &tr->entries[n];

    switch (field) {
    case GBSC_FIELD_A:
        e->a ^= 0x01u;
        break;
    case GBSC_FIELD_F:
        e->f ^= 0x10u;
        break;
    case GBSC_FIELD_B:
        e->b ^= 0x01u;
        break;
    case GBSC_FIELD_C:
        e->c ^= 0x01u;
        break;
    case GBSC_FIELD_D:
        e->d ^= 0x01u;
        break;
    case GBSC_FIELD_E:
        e->e ^= 0x01u;
        break;
    case GBSC_FIELD_H:
        e->h ^= 0x01u;
        break;
    case GBSC_FIELD_L:
        e->l ^= 0x01u;
        break;
    case GBSC_FIELD_SP:
        e->sp ^= 0x0100u;
        break;
    case GBSC_FIELD_PC:
        e->pc ^= 0x0001u;
        break;
    case GBSC_FIELD_PCMEM:
        e->pcmem[3] ^= 0x80u;
        break;
    case GBSC_FIELD_CY:
        e->cy += 4u;
        break;
    default:
        break;
    }
}

/* Checks the report of a divergence at entry n in `field`: header, the
 * min(n, 20) previous entries of each side and no earlier one, both
 * divergent entries, and the marker under the field. */
static void check_report(gbt_ctx *t, size_t n, uint32_t field)
{
    char expect[160], prefix[32];
    size_t first = n > GBSC_HISTORY ? n - GBSC_HISTORY : 0u;
    size_t i, columns[GBSC_FIELD_COUNT + 1];
    int marker;

    snprintf(expect, sizeof expect, "divergence at entry %lu: %s",
             (unsigned long)n, gbsc_field_name(field));
    GBT_CHECK(t, rep.count > 0u && strcmp(rep.lines[0], expect) == 0);
    GBT_CHECK(t, !rep.overflow);

    for (i = first; i < n; i++) {
        entry_prefix(prefix, sizeof prefix, i);
        GBT_CHECK(t, count_prefix(&rep, prefix) == 2u);
    }
    if (first > 0u) {
        entry_prefix(prefix, sizeof prefix, first - 1u);
        GBT_CHECK(t, count_prefix(&rep, prefix) == 0u);
    }
    if (n == 0u)
        GBT_CHECK(t, count_prefix(&rep, "left, no earlier entries") == 1u);

    /* The divergent entry, one line per side, then the marker. */
    {
        char line[GBSC_LINE_MAX], full[160];
        int at_left, at_right;

        gbsc_format(&left_tr.entries[n], line, NULL);
        snprintf(full, sizeof full, "  %lu: %s", (unsigned long)n, line);
        at_left = find_line(&rep, full);
        gbsc_format(&right_tr.entries[n], line, columns);
        snprintf(full, sizeof full, "  %lu: %s", (unsigned long)n, line);
        at_right = find_line(&rep, full);
        GBT_CHECK(t, at_left >= 0);
        GBT_CHECK(t, at_right > at_left);
        marker = at_right + 1;
        if (GBT_CHECK(t, at_right >= 0 && (size_t)marker < rep.count)) {
            const char *m = rep.lines[marker];
            size_t offset, f = 0;
            entry_prefix(prefix, sizeof prefix, n);
            offset = strlen(prefix);
            while ((1u << f) != field)
                f++;
            /* Carets exactly under the field, nothing else. */
            for (i = 0; m[i] != '\0'; i++) {
                int inside = i >= offset + columns[f]
                             && i < offset + columns[f + 1] - 1u;
                GBT_CHECK(t, (m[i] == '^') == inside);
            }
            GBT_CHECK(t, i >= offset + columns[f + 1] - 1u);
        }
    }
}

static void test_each_field_at_n(gbt_ctx *t)
{
    static const size_t points[] = {0u, 1u, 5u, 19u, 20u, 21u, 100u, 199u};
    size_t p;
    uint32_t field;

    for (field = 1u; field < (1u << GBSC_FIELD_COUNT); field <<= 1) {
        for (p = 0; p < GBT_COUNT(points); p++) {
            size_t n = points[p];
            gbsc_side l, r;
            gbsc_result res;

            make_trace(&left_tr, TRACE_LEN);
            make_trace(&right_tr, TRACE_LEN);
            alter(&right_tr, n, field);
            /* A later divergence must not be the one reported. */
            if (n + 1u < TRACE_LEN)
                alter(&right_tr, n + 1u, GBSC_FIELD_A);
            l = side_of(&left_tr, "left");
            r = side_of(&right_tr, "right");
            memset(&rep, 0, sizeof rep);

            res = gbsc_compare(&l, &r, UINT64_MAX, collect, &rep);
            GBT_CHECK(t, res.status == GBSC_DIVERGED);
            GBT_CHECK(t, res.index == n);
            GBT_CHECK(t, res.fields == field);
            check_report(t, n, field);
        }
    }
}

static void test_several_fields(gbt_ctx *t)
{
    gbsc_side l, r;
    gbsc_result res;

    make_trace(&left_tr, TRACE_LEN);
    make_trace(&right_tr, TRACE_LEN);
    alter(&right_tr, 30u, GBSC_FIELD_B);
    alter(&right_tr, 30u, GBSC_FIELD_CY);
    l = side_of(&left_tr, "left");
    r = side_of(&right_tr, "right");
    memset(&rep, 0, sizeof rep);
    res = gbsc_compare(&l, &r, UINT64_MAX, collect, &rep);
    GBT_CHECK(t, res.status == GBSC_DIVERGED);
    GBT_CHECK(t, res.index == 30u);
    GBT_CHECK(t, res.fields == (GBSC_FIELD_B | GBSC_FIELD_CY));
    GBT_CHECK(t,
              rep.count > 0u
                  && strcmp(rep.lines[0], "divergence at entry 30: B CY") == 0);
}

/* A side with no entry within its budget (gb-c's empty core never fetches)
 * diverges at that entry; it is not a hang. */
static void test_missing_entry(gbt_ctx *t)
{
    gbsc_side l, r;
    gbsc_result res;

    make_trace(&left_tr, TRACE_LEN);
    make_trace(&right_tr, 0u);
    l = side_of(&left_tr, "left");
    r = side_of(&right_tr, "right");
    memset(&rep, 0, sizeof rep);
    res = gbsc_compare(&l, &r, UINT64_MAX, collect, &rep);
    GBT_CHECK(t, res.status == GBSC_DIVERGED);
    GBT_CHECK(t, res.index == 0u);
    GBT_CHECK(t, res.fields == GBSC_FIELD_MISSING);
    GBT_CHECK(t, find_line(&rep, "  0: (no entry)") >= 0);

    /* The left side ends first, after 42 entries. */
    make_trace(&left_tr, 42u);
    make_trace(&right_tr, TRACE_LEN);
    memset(&rep, 0, sizeof rep);
    res = gbsc_compare(&l, &r, UINT64_MAX, collect, &rep);
    GBT_CHECK(t, res.status == GBSC_DIVERGED);
    GBT_CHECK(t, res.index == 42u);
    GBT_CHECK(t, res.fields == GBSC_FIELD_MISSING);
    GBT_CHECK(t, rep.count > 0u
                     && strcmp(rep.lines[0], "divergence at entry 42: missing")
                            == 0);
    GBT_CHECK(t, find_line(&rep, "  42: (no entry)") >= 0);
}

static void test_side_error(gbt_ctx *t)
{
    gbsc_side l, r;
    gbsc_result res;

    make_trace(&left_tr, TRACE_LEN);
    make_trace(&right_tr, TRACE_LEN);
    right_tr.fail_at = 7;
    l = side_of(&left_tr, "left");
    r = side_of(&right_tr, "right");
    memset(&rep, 0, sizeof rep);
    res = gbsc_compare(&l, &r, UINT64_MAX, collect, &rep);
    GBT_CHECK(t, res.status == GBSC_ERROR);
    GBT_CHECK(t, res.index == 7u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"format", test_format},
        {"field_names", test_field_names},
        {"identical", test_identical},
        {"each_field_at_n", test_each_field_at_n},
        {"several_fields", test_several_fields},
        {"missing_entry", test_missing_entry},
        {"side_error", test_side_error},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
