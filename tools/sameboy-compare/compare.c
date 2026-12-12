/*
 * compare.c - trace entries and first-divergence comparison
 * (docs/research/phase-1.md, D5). See compare.h.
 */
#include "compare.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static const char *const field_names[GBSC_FIELD_COUNT] = {
    "A", "F", "B", "C", "D", "E", "H", "L", "SP", "PC", "PCMEM", "CY"};

const char *gbsc_field_name(uint32_t field)
{
    unsigned i;

    if (field == GBSC_FIELD_MISSING)
        return "missing";
    for (i = 0; i < GBSC_FIELD_COUNT; i++)
        if (field == (1u << i))
            return field_names[i];
    return "?";
}

/* Appends to out at *len, bounded by GBSC_LINE_MAX. */
static void append(char *out, size_t *len, const char *text)
{
    size_t n = strlen(text), room;

    if (*len >= GBSC_LINE_MAX - 1u)
        return; /* full: out[*len] is already the terminator */
    room = GBSC_LINE_MAX - 1u - *len;
    if (n > room)
        n = room;
    memcpy(out + *len, text, n);
    *len += n;
    out[*len] = '\0';
}

size_t gbsc_format(const gbsc_entry *e, char *out, size_t *columns)
{
    /* One printed field per bit, in bit order. Every field but the last is
     * followed by a space, so field i ends at columns[i + 1] - 2. */
    char fields[GBSC_FIELD_COUNT][32];
    size_t len = 0;
    unsigned i;

    snprintf(fields[0], sizeof fields[0], "A:%02X", (unsigned)e->a);
    snprintf(fields[1], sizeof fields[1], "F:%02X", (unsigned)e->f);
    snprintf(fields[2], sizeof fields[2], "B:%02X", (unsigned)e->b);
    snprintf(fields[3], sizeof fields[3], "C:%02X", (unsigned)e->c);
    snprintf(fields[4], sizeof fields[4], "D:%02X", (unsigned)e->d);
    snprintf(fields[5], sizeof fields[5], "E:%02X", (unsigned)e->e);
    snprintf(fields[6], sizeof fields[6], "H:%02X", (unsigned)e->h);
    snprintf(fields[7], sizeof fields[7], "L:%02X", (unsigned)e->l);
    snprintf(fields[8], sizeof fields[8], "SP:%04X", (unsigned)e->sp);
    snprintf(fields[9], sizeof fields[9], "PC:%04X", (unsigned)e->pc);
    snprintf(fields[10], sizeof fields[10], "PCMEM:%02X,%02X,%02X,%02X",
             (unsigned)e->pcmem[0], (unsigned)e->pcmem[1],
             (unsigned)e->pcmem[2], (unsigned)e->pcmem[3]);
    snprintf(fields[11], sizeof fields[11], "CY:%" PRIu64, e->cy);

    out[0] = '\0';
    for (i = 0; i < GBSC_FIELD_COUNT; i++) {
        if (columns != NULL)
            columns[i] = len;
        append(out, &len, fields[i]);
        append(out, &len, " ");
    }
    /* No trailing space: the "column" past the end is where the next field
     * would start. */
    if (columns != NULL)
        columns[GBSC_FIELD_COUNT] = len;
    out[--len] = '\0';
    return len;
}

uint32_t gbsc_diff(const gbsc_entry *x, const gbsc_entry *y)
{
    uint32_t m = 0;

    if (x->a != y->a)
        m |= GBSC_FIELD_A;
    if (x->f != y->f)
        m |= GBSC_FIELD_F;
    if (x->b != y->b)
        m |= GBSC_FIELD_B;
    if (x->c != y->c)
        m |= GBSC_FIELD_C;
    if (x->d != y->d)
        m |= GBSC_FIELD_D;
    if (x->e != y->e)
        m |= GBSC_FIELD_E;
    if (x->h != y->h)
        m |= GBSC_FIELD_H;
    if (x->l != y->l)
        m |= GBSC_FIELD_L;
    if (x->sp != y->sp)
        m |= GBSC_FIELD_SP;
    if (x->pc != y->pc)
        m |= GBSC_FIELD_PC;
    if (memcmp(x->pcmem, y->pcmem, sizeof x->pcmem) != 0)
        m |= GBSC_FIELD_PCMEM;
    if (x->cy != y->cy)
        m |= GBSC_FIELD_CY;
    return m;
}

/* --- Report --------------------------------------------------------------- */

/* The last GBSC_HISTORY entries of one side; entry i is at i % size. */
typedef struct history {
    gbsc_entry ring[GBSC_HISTORY];
} history;

static void emit_entry(gbsc_emit_fn emit, void *user, uint64_t index,
                       const gbsc_entry *e, size_t *columns, size_t *prefix)
{
    char line[GBSC_LINE_MAX], full[GBSC_LINE_MAX + 32];
    int n;

    gbsc_format(e, line, columns);
    n = snprintf(full, sizeof full, "  %" PRIu64 ": ", index);
    if (prefix != NULL)
        *prefix = n > 0 ? (size_t)n : 0u;
    snprintf(full, sizeof full, "  %" PRIu64 ": %s", index, line);
    emit(user, full);
}

static void emit_history(gbsc_emit_fn emit, void *user, const char *name,
                         const history *h, uint64_t index)
{
    char line[160];
    uint64_t first = index > GBSC_HISTORY ? index - GBSC_HISTORY : 0u;
    uint64_t i;

    if (index == 0u) {
        snprintf(line, sizeof line, "%s, no earlier entries", name);
        emit(user, line);
        return;
    }
    snprintf(line, sizeof line, "%s, entries %" PRIu64 "-%" PRIu64 ":", name,
             first, index - 1u);
    emit(user, line);
    for (i = first; i < index; i++)
        emit_entry(emit, user, i, &h->ring[i % GBSC_HISTORY], NULL, NULL);
}

static void emit_current(gbsc_emit_fn emit, void *user, const char *name,
                         uint64_t index, int has, const gbsc_entry *e,
                         size_t *columns, size_t *prefix)
{
    char line[160];

    snprintf(line, sizeof line, "%s, entry %" PRIu64 ":", name, index);
    emit(user, line);
    if (has) {
        emit_entry(emit, user, index, e, columns, prefix);
    } else {
        snprintf(line, sizeof line, "  %" PRIu64 ": (no entry)", index);
        emit(user, line);
    }
}

static void report(gbsc_emit_fn emit, void *user, const gbsc_side *left,
                   const gbsc_side *right, const history *hl, const history *hr,
                   uint64_t index, uint32_t fields, int has_l,
                   const gbsc_entry *el, int has_r, const gbsc_entry *er)
{
    char line[GBSC_LINE_MAX + 64];
    size_t columns[GBSC_FIELD_COUNT + 1], prefix = 0, len;
    unsigned i;
    int n;

    n = snprintf(line, sizeof line, "divergence at entry %" PRIu64 ":", index);
    len = n > 0 ? (size_t)n : 0u;
    for (i = 0; i <= GBSC_FIELD_COUNT; i++) {
        uint32_t bit = 1u << i;
        if ((fields & bit) != 0u && len + 16u < sizeof line) {
            n = snprintf(line + len, sizeof line - len, " %s",
                         gbsc_field_name(bit));
            len += n > 0 ? (size_t)n : 0u;
        }
    }
    emit(user, line);

    emit_history(emit, user, left->name, hl, index);
    emit_history(emit, user, right->name, hr, index);
    emit_current(emit, user, left->name, index, has_l, el, NULL, NULL);
    emit_current(emit, user, right->name, index, has_r, er, columns, &prefix);

    /* Marker under the differing fields of the right entry. */
    if (has_l && has_r) {
        size_t end = prefix + columns[GBSC_FIELD_COUNT];
        if (end >= sizeof line)
            end = sizeof line - 1u;
        memset(line, ' ', end);
        line[end] = '\0';
        for (i = 0; i < GBSC_FIELD_COUNT; i++) {
            size_t c;
            if ((fields & (1u << i)) == 0u)
                continue;
            for (c = prefix + columns[i];
                 c < prefix + columns[i + 1] - 1u && c < end; c++)
                line[c] = '^';
        }
        /* Trailing spaces carry nothing. */
        len = strlen(line);
        while (len > 0u && line[len - 1u] == ' ')
            line[--len] = '\0';
        emit(user, line);
    }
}

/* --- Comparison ----------------------------------------------------------- */

gbsc_result gbsc_compare(const gbsc_side *left, const gbsc_side *right,
                         uint64_t max_entries, gbsc_emit_fn emit, void *user)
{
    history hl, hr;
    gbsc_result res;
    uint64_t index;

    memset(&hl, 0, sizeof hl);
    memset(&hr, 0, sizeof hr);
    res.status = GBSC_SAME;
    res.fields = 0;

    for (index = 0; index < max_entries; index++) {
        gbsc_entry el, er;
        int sl, sr;
        uint32_t fields;

        memset(&el, 0, sizeof el);
        memset(&er, 0, sizeof er);
        sl = left->next(left->ctx, &el);

        if (sl == GBSC_NEXT_ERROR) {
            res.status = GBSC_ERROR;
            break;
        }
        sr = right->next(right->ctx, &er);
        if (sr == GBSC_NEXT_ERROR) {
            res.status = GBSC_ERROR;
            break;
        }
        if (sl == GBSC_NEXT_END && sr == GBSC_NEXT_END)
            break;
        if (sl != sr)
            fields = GBSC_FIELD_MISSING;
        else
            fields = gbsc_diff(&el, &er);
        if (fields != 0u) {
            res.status = GBSC_DIVERGED;
            res.fields = fields;
            report(emit, user, left, right, &hl, &hr, index, fields,
                   sl == GBSC_NEXT_ENTRY, &el, sr == GBSC_NEXT_ENTRY, &er);
            break;
        }
        hl.ring[index % GBSC_HISTORY] = el;
        hr.ring[index % GBSC_HISTORY] = er;
    }
    res.index = index;
    return res;
}

void gbsc_vblanks_add(gbsc_vblanks *v, uint64_t clock, int lcd_on)
{
    if (!lcd_on) {
        v->dark++;
        return;
    }
    v->count++;
    v->last = clock;
    v->sum += clock;
}
