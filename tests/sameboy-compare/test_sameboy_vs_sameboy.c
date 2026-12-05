/*
 * Integration test of tools/sameboy-compare (docs/ROADMAP.md, phase 1 gate,
 * fourth criterion; docs/research/phase-1.md, "D5 refined for gate criteria
 * 4 and 5"): two SameBoy instances run the same synthetic ROM through the
 * side interface, and the second has a register altered through
 * GB_get_registers at instruction N. The comparison must stop exactly at N,
 * naming that register. Without the alteration it finds nothing.
 *
 * Also checks the state both instances reach at the $0100 handoff against
 * Pan Docs ("Power Up Sequence", DMG column): the registers the boot ROM
 * leaves, with H and C clear only for a header checksum of $00.
 *
 * GNU C because it includes SameBoy's headers to alter its registers
 * (AGENTS.md, rule 9). Usage: test_sameboy_vs_sameboy <dmg_boot.bin>;
 * exits 77 (skipped) when the boot ROM is missing.
 */
#include "compare.h"
#include "gbt.h"
#include "rom.h"
#include "sameboy_side.h"

#include <Core/gb.h>

#include <stdio.h>
#include <string.h>

static uint8_t boot_rom[256];
static size_t boot_size;
static uint8_t rom[GBSC_ROM_SIZE];

/* --- Fault injection through SameBoy's own API ---------------------------- */

typedef struct alteration {
    uint64_t at;
    char reg; /* 'A', 'B' or 'S' (SP) */
    unsigned fired;
} alteration;

static void alter(void *user, uint64_t index, void *gameboy)
{
    alteration *a = user;
    GB_registers_t *r;

    if (index != a->at)
        return;
    r = GB_get_registers((GB_gameboy_t *)gameboy);
    switch (a->reg) {
    case 'A':
        r->a ^= 0x01;
        break;
    case 'B':
        r->b ^= 0x80;
        break;
    default:
        r->sp -= 2;
        break;
    }
    a->fired++;
}

static void print_line(void *user, const char *line)
{
    (void)user;
    printf("    %s\n", line);
}

/* Compares two fresh instances, the second altered as given (or not). */
static gbsc_result run(alteration *a, uint64_t max_entries)
{
    gbsc_sameboy *x = gbsc_sameboy_new(boot_rom, boot_size, rom, sizeof rom);
    gbsc_sameboy *y = gbsc_sameboy_new(boot_rom, boot_size, rom, sizeof rom);
    gbsc_side left = {"SameBoy", NULL, gbsc_sameboy_next};
    gbsc_side right = {"SameBoy (altered)", NULL, gbsc_sameboy_next};
    gbsc_result res;

    left.ctx = x;
    right.ctx = y;
    if (a != NULL)
        gbsc_sameboy_set_hook(y, alter, a);
    res = gbsc_compare(&left, &right, max_entries, print_line, NULL);
    gbsc_sameboy_free(x);
    gbsc_sameboy_free(y);
    return res;
}

static void test_identical(gbt_ctx *t)
{
    gbsc_result res = run(NULL, 5000u);

    GBT_CHECK(t, res.status == GBSC_SAME);
    GBT_CHECK(t, res.index == 5000u);
}

static void test_altered_at_n(gbt_ctx *t)
{
    static const struct {
        uint64_t at;
        char reg;
        uint32_t field;
    } cases[] = {
        {0u, 'B', GBSC_FIELD_B},    /* the handoff itself */
        {7u, 'A', GBSC_FIELD_A},    /* fewer than 20 entries before it */
        {1000u, 'B', GBSC_FIELD_B}, /* a full window */
        {2345u, 'S', GBSC_FIELD_SP},
    };
    size_t i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        alteration a = {cases[i].at, cases[i].reg, 0u};
        gbsc_result res = run(&a, 5000u);

        GBT_CHECK(t, a.fired == 1u);
        GBT_CHECK(t, res.status == GBSC_DIVERGED);
        GBT_CHECK(t, res.index == cases[i].at);
        GBT_CHECK(t, res.fields == cases[i].field);
    }
}

/* Pan Docs, "Power Up Sequence", DMG: A=$01, F=Z with H and C set unless
 * the header checksum is $00, BC=$0013, DE=$00D8, HL=$014D, SP=$FFFE. */
static void check_post_boot(gbt_ctx *t, gbsc_rom_kind kind, uint8_t f)
{
    gbsc_sameboy *s;
    gbsc_entry e;
    const gbsc_post_boot *p;

    gbsc_make_rom(rom, kind);
    s = gbsc_sameboy_new(boot_rom, boot_size, rom, sizeof rom);
    GBT_CHECK(t, gbsc_sameboy_post_boot(s) == NULL);
    if (!GBT_CHECK(t, gbsc_sameboy_next(s, &e) == GBSC_NEXT_ENTRY)) {
        gbsc_sameboy_free(s);
        return;
    }
    p = gbsc_sameboy_post_boot(s);
    GBT_CHECK(t, p != NULL);
    GBT_CHECK(t, e.pc == 0x0100u && e.cy == 4u);
    GBT_CHECK(t, e.a == 0x01u && e.f == f);
    GBT_CHECK(t, e.b == 0x00u && e.c == 0x13u);
    GBT_CHECK(t, e.d == 0x00u && e.e == 0xD8u);
    GBT_CHECK(t, e.h == 0x01u && e.l == 0x4Du);
    GBT_CHECK(t, e.sp == 0xFFFEu);
    /* The dump's CPU line is the same entry with CY from power-on. */
    if (p != NULL) {
        gbsc_entry rebased = p->cpu;
        rebased.cy = 4u;
        GBT_CHECK(t, gbsc_diff(&rebased, &e) == 0u);
        GBT_CHECK(t, p->cpu.cy > 4u);
    }
    gbsc_sameboy_free(s);
}

static void test_post_boot(gbt_ctx *t)
{
    check_post_boot(t, GBSC_ROM_CHECKSUM_ZERO, 0x80u);
    check_post_boot(t, GBSC_ROM_CHECKSUM_NONZERO, 0xB0u);
    gbsc_make_rom(rom, GBSC_ROM_CHECKSUM_ZERO);
}

int main(int argc, char **argv)
{
    static const gbt_case cases[] = {
        {"post_boot", test_post_boot},
        {"identical", test_identical},
        {"altered_at_n", test_altered_at_n},
    };
    FILE *f;

    if (argc != 2) {
        fputs("usage: test_sameboy_vs_sameboy <dmg_boot.bin>\n", stderr);
        return 2;
    }
    f = fopen(argv[1], "rb");
    if (f == NULL) {
        printf("skipped: %s is missing\n", argv[1]);
        return 77;
    }
    boot_size = fread(boot_rom, 1, sizeof boot_rom, f);
    fclose(f);
    if (boot_size != sizeof boot_rom) {
        fprintf(stderr, "%s is not a 256-byte DMG boot ROM\n", argv[1]);
        return 2;
    }
    gbsc_make_rom(rom, GBSC_ROM_CHECKSUM_ZERO);
    return gbt_run(cases, GBT_COUNT(cases));
}
