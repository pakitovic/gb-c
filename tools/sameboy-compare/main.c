/*
 * sameboy-compare: runs SameBoy and gb-c in one process, instruction by
 * instruction, and stops at the first divergence; also dumps SameBoy's
 * post-boot state (docs/research/phase-1.md, D5 and "D5 refined for gate
 * criteria 4 and 5").
 *
 *   sameboy-compare compare --boot-rom FILE (--rom FILE | --synthetic KIND)
 *                           [--rom-sha256 HEX] [--max-instructions N]
 *                           [--from 0000|0100]
 *                           [--input WHEN:BUTTON:press|release]...
 *   sameboy-compare frames --boot-rom FILE (--rom FILE | --synthetic KIND)
 *                          [--rom-sha256 HEX] --frames N
 *   sameboy-compare dump --boot-rom FILE --synthetic KIND [--output FILE]
 *   sameboy-compare make-rom --synthetic KIND --output FILE
 *
 * KIND is checksum-zero or checksum-nonzero (rom.h), a PPU ROM's
 * name (ppu_rom.h), a dispatch ROM's (dispatch_rom.h), an OAM DMA
 * ROM's (dma_rom.h), an OAM DMA against the PPU ROM's (dma_ppu_rom.h), an
 * OAM corruption bug ROM's (oam_bug_rom.h), a joypad ROM's
 * (joypad_rom.h) or a STOP ROM's (stop_rom.h).
 * By default the comparison starts at the $0100 handoff: SameBoy runs the
 * official boot ROM up to it, gb-c starts there without one (phases 2-3).
 * With --from 0000 both run the boot ROM from power-on and every entry is
 * compared, CY counted from power-on (docs/research/phase-4.md, M11;
 * phase 4 gate, criterion 2).
 *
 * --input adds one input to the script both cores get, at the same
 * instruction boundaries (tools/gb-romtest/script.h; docs/research/
 * phase-6.md, D7 and D12): a button pressed or released at a clock count
 * from each core's $0100 handoff, or right after the next LD B,B or LD C,C
 * it executes. SameBoy's switch bounce is off, as gb-c has none (D3).
 *
 * --rom-sha256 names the ROM file's SHA-256: a file with another one is
 * refused before either core runs, as gb-romtest refuses it, so a local
 * commercial ROM is the one its test names (AGENTS.md, rule 10).
 *
 * frames runs both cores with the boot ROM from power-on and compares the
 * picture at every frame boundary for N frames, stopping at the first
 * frame that differs and printing its first differing lines (SameBoy's
 * row, then gb-c's with the equal pixels blanked). For mechanisms seen in
 * the picture rather than in the registers (docs/research/phase-4.md, M5).
 *
 * Exit codes: 0 no divergence (or file written), 1 divergence (or a frame
 * that differs), 2 usage or
 * other error, 77 skipped (a ROM or the boot ROM is missing, as gb-romtest
 * reports it).
 */
#include "compare.h"
#include "dispatch_rom.h"
#include "dma_ppu_rom.h"
#include "dma_rom.h"
#include "gbc_side.h"
#include "joypad_rom.h"
#include "oam_bug_rom.h"
#include "ppu_rom.h"
#include "rom.h"
#include "sameboy_side.h"
#include "script.h"
#include "sha256.h"
#include "stop_rom.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_DIVERGED 1
#define EXIT_USAGE    2
#define EXIT_SKIPPED  77

/* The largest ROM accepted: 8 MiB, MBC5's maximum (Pan Docs, "MBC5"). */
#define MAX_ROM_SIZE (8u * 1024u * 1024u)

typedef struct options {
    const char *command;
    const char *boot_rom;
    const char *rom;
    const char *rom_sha256;
    const char *synthetic;
    const char *output;
    uint64_t max_instructions;
    uint64_t frames;
    int from_power_on;
    rt_script script;
} options;

static void usage(void)
{
    fputs("usage:\n"
          "  sameboy-compare compare --boot-rom FILE "
          "(--rom FILE | --synthetic KIND) [--rom-sha256 HEX]\n"
          "                          [--max-instructions N]\n"
          "                          [--from 0000|0100] "
          "[--input WHEN:BUTTON:press|release]...\n"
          "  sameboy-compare frames --boot-rom FILE "
          "(--rom FILE | --synthetic KIND) [--rom-sha256 HEX]\n"
          "                         --frames N\n"
          "  sameboy-compare dump --boot-rom FILE --synthetic KIND "
          "[--output FILE]\n"
          "  sameboy-compare make-rom --synthetic KIND --output FILE\n"
          "KIND: checksum-zero, checksum-nonzero or a PPU ROM "
          "(window-sweep-8, objects-tall, ...)\n",
          stderr);
}

/* Reads a whole file. Returns 0, or EXIT_SKIPPED if it does not exist, or
 * EXIT_USAGE on any other error. */
static int read_file(const char *path, uint8_t **data, size_t *size)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    size_t n;

    if (f == NULL) {
        if (errno == ENOENT) {
            printf("skipped: %s is missing\n", path);
            return EXIT_SKIPPED;
        }
        fprintf(stderr, "sameboy-compare: cannot open %s\n", path);
        return EXIT_USAGE;
    }
    buf = malloc(MAX_ROM_SIZE + 1u);
    if (buf == NULL) {
        fclose(f);
        fputs("sameboy-compare: out of memory\n", stderr);
        return EXIT_USAGE;
    }
    n = fread(buf, 1, MAX_ROM_SIZE + 1u, f);
    if (ferror(f) || n == 0 || n > MAX_ROM_SIZE) {
        fclose(f);
        free(buf);
        fprintf(stderr,
                "sameboy-compare: %s is empty, unreadable or "
                "larger than 8 MiB\n",
                path);
        return EXIT_USAGE;
    }
    fclose(f);
    *data = buf;
    *size = n;
    return 0;
}

static int parse_kind(const char *text, gbsc_rom_kind *kind)
{
    if (strcmp(text, "checksum-zero") == 0) {
        *kind = GBSC_ROM_CHECKSUM_ZERO;
        return 0;
    }
    if (strcmp(text, "checksum-nonzero") == 0) {
        *kind = GBSC_ROM_CHECKSUM_NONZERO;
        return 0;
    }
    fprintf(stderr, "sameboy-compare: unknown synthetic ROM '%s'\n", text);
    return -1;
}

static int parse_options(int argc, char **argv, options *o)
{
    int i;

    memset(o, 0, sizeof *o);
    rt_script_init(&o->script);
    o->max_instructions = UINT64_MAX;
    if (argc < 2)
        return -1;
    o->command = argv[1];
    for (i = 2; i < argc; i += 2) {
        const char *arg = argv[i];
        const char *value = i + 1 < argc ? argv[i + 1] : NULL;

        if (value == NULL)
            return -1;
        if (strcmp(arg, "--boot-rom") == 0) {
            o->boot_rom = value;
        } else if (strcmp(arg, "--rom") == 0) {
            o->rom = value;
        } else if (strcmp(arg, "--rom-sha256") == 0) {
            o->rom_sha256 = value;
        } else if (strcmp(arg, "--synthetic") == 0) {
            o->synthetic = value;
        } else if (strcmp(arg, "--output") == 0) {
            o->output = value;
        } else if (strcmp(arg, "--input") == 0) {
            if (!rt_script_add(&o->script, value)) {
                fprintf(stderr, "sameboy-compare: bad --input '%s'\n", value);
                return -1;
            }
        } else if (strcmp(arg, "--from") == 0) {
            if (strcmp(value, "0000") == 0)
                o->from_power_on = 1;
            else if (strcmp(value, "0100") != 0)
                return -1;
        } else if (strcmp(arg, "--max-instructions") == 0
                   || strcmp(arg, "--frames") == 0) {
            char *end;
            unsigned long long n;
            errno = 0;
            n = strtoull(value, &end, 10);
            if (errno != 0 || *end != '\0' || *value == '\0')
                return -1;
            if (arg[2] == 'f')
                o->frames = n;
            else
                o->max_instructions = n;
        } else {
            fprintf(stderr, "sameboy-compare: unknown option '%s'\n", arg);
            return -1;
        }
    }
    return 0;
}

/* Whether two hexadecimal digests are equal, whatever their case. */
static int hex_equal(const char *a, const char *b)
{
    size_t i;

    for (i = 0; a[i] != '\0' && b[i] != '\0'; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
            return 0;
    }
    return a[i] == b[i];
}

/* The ROM file, refused when --rom-sha256 names another hash. */
static int read_rom_file(const options *o, uint8_t **rom, size_t *size)
{
    char hex[65];
    int rc = read_file(o->rom, rom, size);

    if (rc != 0 || o->rom_sha256 == NULL)
        return rc;
    sha256_hex(*rom, *size, hex);
    if (hex_equal(hex, o->rom_sha256))
        return 0;
    fprintf(stderr,
            "sameboy-compare: %s has SHA-256 %s, expected %s: refusing to "
            "use it\n",
            o->rom, hex, o->rom_sha256);
    free(*rom);
    *rom = NULL;
    return EXIT_USAGE;
}

/* The cartridge ROM: a file or a synthetic ROM. */
static int load_rom(const options *o, uint8_t **rom, size_t *size)
{
    gbsc_rom_kind kind;

    if ((o->rom == NULL) == (o->synthetic == NULL)) {
        fputs("sameboy-compare: give exactly one of --rom and "
              "--synthetic\n",
              stderr);
        return EXIT_USAGE;
    }
    if (o->rom != NULL)
        return read_rom_file(o, rom, size);
    if (o->rom_sha256 != NULL) {
        fputs("sameboy-compare: --rom-sha256 needs --rom\n", stderr);
        return EXIT_USAGE;
    }
    *rom = malloc(GBSC_ROM_SIZE);
    if (*rom == NULL)
        return EXIT_USAGE;
    *size = GBSC_ROM_SIZE;
    if (gbsc_make_ppu_rom(*rom, o->synthetic) == 0
        || gbsc_make_dispatch_rom(*rom, o->synthetic) == 0
        || gbsc_make_dma_rom(*rom, o->synthetic) == 0
        || gbsc_make_dma_ppu_rom(*rom, o->synthetic) == 0
        || gbsc_make_oam_bug_rom(*rom, o->synthetic) == 0
        || gbsc_make_joypad_rom(*rom, o->synthetic) == 0
        || gbsc_make_stop_rom(*rom, o->synthetic) == 0)
        return 0;
    if (parse_kind(o->synthetic, &kind) != 0) {
        free(*rom);
        *rom = NULL;
        return EXIT_USAGE;
    }
    gbsc_make_rom(*rom, kind);
    return 0;
}

static void emit_line(void *user, const char *line)
{
    FILE *out = user;
    fprintf(out, "%s\n", line);
}

/* --- compare -------------------------------------------------------------- */

static int run_compare(const options *o)
{
    uint8_t *boot = NULL, *rom = NULL;
    size_t boot_size = 0, rom_size = 0;
    gbsc_sameboy *sb = NULL;
    gbsc_gbc *gc = NULL;
    gbsc_side left, right;
    gbsc_result res;
    int rc;

    if (o->boot_rom == NULL) {
        fputs("sameboy-compare: --boot-rom is required\n", stderr);
        return EXIT_USAGE;
    }
    rc = read_file(o->boot_rom, &boot, &boot_size);
    if (rc == 0)
        rc = load_rom(o, &rom, &rom_size);
    if (rc == 0) {
        sb = gbsc_sameboy_new(boot, boot_size, rom, rom_size);
        gc = o->from_power_on ? gbsc_gbc_new(rom, rom_size, boot, boot_size)
                              : gbsc_gbc_new(rom, rom_size, NULL, 0u);
        if (sb == NULL || gc == NULL) {
            fputs("sameboy-compare: cannot start both sides\n", stderr);
            rc = EXIT_USAGE;
        } else {
            if (o->from_power_on)
                gbsc_sameboy_set_from_power_on(sb);
            gbsc_sameboy_set_script(sb, &o->script);
            gbsc_gbc_set_script(gc, &o->script);
        }
    }
    if (rc == 0) {
        left.name = "SameBoy";
        left.ctx = sb;
        left.next = gbsc_sameboy_next;
        right.name = "gb-c";
        right.ctx = gc;
        right.next = gbsc_gbc_next;
        res =
            gbsc_compare(&left, &right, o->max_instructions, emit_line, stdout);
        if (res.status == GBSC_SAME) {
            printf("no divergence in %" PRIu64 " instructions\n", res.index);
        } else if (res.status == GBSC_DIVERGED) {
            rc = EXIT_DIVERGED;
        } else {
            fprintf(stderr,
                    "sameboy-compare: a side failed at entry %" PRIu64 "\n",
                    res.index);
            rc = EXIT_USAGE;
        }
    }
    gbsc_sameboy_free(sb);
    gbsc_gbc_free(gc);
    free(boot);
    free(rom);
    return rc;
}

/* --- frames --------------------------------------------------------------- */

#define FRAME_PIXELS (160u * 144u)
#define SHOWN_LINES  8u

/* Prints the first SHOWN_LINES lines that differ: SameBoy's shades, then
 * gb-c's with the pixels equal to SameBoy's as spaces. */
static void show_frame_diff(const uint8_t *sb, const uint8_t *gc)
{
    unsigned x, y, shown = 0;

    for (y = 0; y < 144u && shown < SHOWN_LINES; y++) {
        const uint8_t *a = sb + y * 160u, *b = gc + y * 160u;

        if (memcmp(a, b, 160u) == 0)
            continue;
        printf("%3u SameBoy ", y);
        for (x = 0; x < 160u; x++)
            putchar('0' + a[x]);
        printf("\n    gb-c    ");
        for (x = 0; x < 160u; x++)
            putchar(a[x] == b[x] ? ' ' : '0' + b[x]);
        putchar('\n');
        shown++;
    }
}

static int run_frames(const options *o)
{
    uint8_t *boot = NULL, *rom = NULL;
    size_t boot_size = 0, rom_size = 0;
    gbsc_sameboy *sb = NULL;
    gbsc_gbc *gc = NULL;
    uint8_t *sb_px = NULL, *gc_px = NULL;
    uint64_t f;
    int rc;

    if (o->boot_rom == NULL || o->frames == 0) {
        fputs("sameboy-compare: frames needs --boot-rom and --frames\n",
              stderr);
        return EXIT_USAGE;
    }
    if (o->script.count > 0u) {
        fputs("sameboy-compare: frames takes no --input\n", stderr);
        return EXIT_USAGE;
    }
    rc = read_file(o->boot_rom, &boot, &boot_size);
    if (rc == 0)
        rc = load_rom(o, &rom, &rom_size);
    if (rc == 0) {
        sb = gbsc_sameboy_new(boot, boot_size, rom, rom_size);
        gc = gbsc_gbc_new(rom, rom_size, boot, boot_size);
        sb_px = malloc(FRAME_PIXELS);
        gc_px = malloc(FRAME_PIXELS);
        if (sb == NULL || gc == NULL || sb_px == NULL || gc_px == NULL) {
            fputs("sameboy-compare: cannot start both sides\n", stderr);
            rc = EXIT_USAGE;
        }
    }
    for (f = 0; rc == 0 && f < o->frames; f++) {
        if (gbsc_sameboy_frame(sb, sb_px) != 0) {
            fprintf(stderr,
                    "sameboy-compare: SameBoy gave no frame %" PRIu64 "\n", f);
            rc = EXIT_USAGE;
            break;
        }
        gbsc_gbc_frame(gc, gc_px);
        if (memcmp(sb_px, gc_px, FRAME_PIXELS) != 0) {
            printf("frame %" PRIu64 " differs\n", f);
            show_frame_diff(sb_px, gc_px);
            rc = EXIT_DIVERGED;
        }
    }
    if (rc == 0)
        printf("no difference in %" PRIu64 " frames\n", o->frames);
    gbsc_sameboy_free(sb);
    gbsc_gbc_free(gc);
    free(sb_px);
    free(gc_px);
    free(boot);
    free(rom);
    return rc;
}

/* --- dump ----------------------------------------------------------------- */

static void write_dump(FILE *out, const gbsc_post_boot *p, uint8_t checksum)
{
    char line[GBSC_LINE_MAX];
    unsigned i, j;

    fputs("# SameBoy's post-boot state at the $0100 handoff "
          "(docs/research/phase-1.md, D5).\n",
          out);
    fprintf(out,
            "# DMG-B, official dmg_boot.bin, synthetic ROM with header "
            "checksum $%02X.\n",
            (unsigned)checksum);
    fputs("# Sampled at the execution callback of the opcode at $0100, the "
          "point of\n"
          "# every trace entry. CY: T-cycles since power-on, boot ROM "
          "included.\n"
          "# IO, IE and DIV_COUNTER: SameBoy's state when that opcode was "
          "read,\n"
          "# before the fetch's 4 T-cycles are applied (cycle_read leaves "
          "them pending).\n",
          out);
    gbsc_format(&p->cpu, line, NULL);
    fprintf(out, "CPU %s\n", line);
    fprintf(out, "IME %u\n", (unsigned)p->ime);
    fprintf(out, "DIV_COUNTER %04X\n", (unsigned)p->div_counter);
    for (i = 0; i < 0x80u; i += 16u) {
        fprintf(out, "IO %04X", 0xFF00u + i);
        for (j = 0; j < 16u; j++)
            fprintf(out, " %02X", (unsigned)p->io[i + j]);
        fputc('\n', out);
    }
    fprintf(out, "IE %02X\n", (unsigned)p->ie);
}

static int run_dump(const options *o)
{
    uint8_t *boot = NULL, *rom = NULL;
    size_t boot_size = 0, rom_size = 0;
    gbsc_sameboy *sb = NULL;
    gbsc_entry first;
    int rc;

    if (o->boot_rom == NULL || o->synthetic == NULL || o->rom != NULL) {
        fputs("sameboy-compare: dump needs --boot-rom and --synthetic\n",
              stderr);
        return EXIT_USAGE;
    }
    rc = read_file(o->boot_rom, &boot, &boot_size);
    if (rc == 0)
        rc = load_rom(o, &rom, &rom_size);
    if (rc == 0) {
        sb = gbsc_sameboy_new(boot, boot_size, rom, rom_size);
        if (sb == NULL)
            rc = EXIT_USAGE;
    }
    if (rc == 0 && gbsc_sameboy_next(sb, &first) != GBSC_NEXT_ENTRY) {
        fputs("sameboy-compare: SameBoy never reached $0100 (did the boot "
              "ROM lock up?)\n",
              stderr);
        rc = EXIT_USAGE;
    }
    if (rc == 0) {
        FILE *out = stdout;
        if (o->output != NULL)
            out = fopen(o->output, "w");
        if (out == NULL) {
            fprintf(stderr, "sameboy-compare: cannot write %s\n", o->output);
            rc = EXIT_USAGE;
        } else {
            write_dump(out, gbsc_sameboy_post_boot(sb), rom[0x014D]);
            if (out != stdout && fclose(out) != 0)
                rc = EXIT_USAGE;
        }
    }
    gbsc_sameboy_free(sb);
    free(boot);
    free(rom);
    return rc;
}

/* --- make-rom ------------------------------------------------------------- */

static int run_make_rom(const options *o)
{
    static uint8_t rom[GBSC_ROM_SIZE];
    gbsc_rom_kind kind;
    FILE *out;

    if (o->synthetic == NULL || o->output == NULL)
        return EXIT_USAGE;
    if (gbsc_make_ppu_rom(rom, o->synthetic) != 0
        && gbsc_make_dispatch_rom(rom, o->synthetic) != 0
        && gbsc_make_dma_rom(rom, o->synthetic) != 0
        && gbsc_make_dma_ppu_rom(rom, o->synthetic) != 0
        && gbsc_make_oam_bug_rom(rom, o->synthetic) != 0
        && gbsc_make_joypad_rom(rom, o->synthetic) != 0
        && gbsc_make_stop_rom(rom, o->synthetic) != 0) {
        if (parse_kind(o->synthetic, &kind) != 0)
            return EXIT_USAGE;
        gbsc_make_rom(rom, kind);
    }
    out = fopen(o->output, "wb");
    if (out == NULL || fwrite(rom, 1, sizeof rom, out) != sizeof rom) {
        if (out != NULL)
            fclose(out);
        fprintf(stderr, "sameboy-compare: cannot write %s\n", o->output);
        return EXIT_USAGE;
    }
    return fclose(out) == 0 ? 0 : EXIT_USAGE;
}

int main(int argc, char **argv)
{
    options o;

    if (parse_options(argc, argv, &o) != 0) {
        usage();
        return EXIT_USAGE;
    }
    if (strcmp(o.command, "compare") == 0)
        return run_compare(&o);
    if (strcmp(o.command, "frames") == 0)
        return run_frames(&o);
    if (strcmp(o.command, "dump") == 0)
        return run_dump(&o);
    if (strcmp(o.command, "make-rom") == 0)
        return run_make_rom(&o);
    usage();
    return EXIT_USAGE;
}
