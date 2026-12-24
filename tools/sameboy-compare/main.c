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
 *                          [--input CLOCK:BUTTON:press|release]...
 *                          [--input-file FILE]
 *                          [--hide-layers background|objects|
 *                                         background,objects]
 *                          [--skip-columns N] [--every-frame]
 *   sameboy-compare battery --boot-rom FILE --rom FILE [--rom-sha256 HEX]
 *                           --frames N --max-instructions N
 *                           [--rtc-width-mask]
 *   sameboy-compare audio --boot-rom FILE (--rom FILE | --synthetic KIND)
 *                         [--rom-sha256 HEX] --frames N
 *                         [--input CLOCK:BUTTON:press|release]...
 *                         [--input-file FILE]
 *   sameboy-compare dump --boot-rom FILE --synthetic KIND [--output FILE]
 *   sameboy-compare make-rom --synthetic KIND --output FILE
 *   sameboy-compare link ...: two consoles and a cable (link_main.c)
 *
 * Every command but make-rom takes
 * [--model dmg-a|dmg-b|mgb|mgl|sgb|sgb-ntsc|sgb-pal|sgb2|cgb-0|cgb-a|cgb-b
 *          |cgb-c|cgb-d|cgb-e|agb-a]: both cores are
 * set up as that model, and --boot-rom names that model's boot ROM. The
 * DMG-B when not given. SameBoy emulates no DMG-0 and no DMG-C, so those
 * names are refused (tools/common/model.h; docs/research/phase-12.md, D4,
 * D12). On a CGB model frames compares the picture as 15-bit colours,
 * the values of the palette memory, with SameBoy's colour correction
 * disabled (colour.h; docs/research/phase-15.md, D10). On an SGB model SameBoy
 * is its _NO_SFC model, the Game Boy side alone (compare, dump). frames then
 * compares the picture the ICD interface hands over, 160x144 shades, a frame
 * being whole at the 144th horizontal reset since the vertical one, the vblank
 * callbacks of both cores are compared beside it (with the LCD on, how many and
 * in which instructions; with it off, how many), and a run with an input script
 * drives the four lines of JOYP as a host with one controller
 * (tools/common/script.h; phase-13.md, D7, "Step 4 as built"). audio
 * refuses the SGB models: it waits for the library's sound side
 * (phase-13.md, D12, D17).
 *
 * sameboy-compare picture --boot-rom FILE (--rom FILE | --synthetic KIND)
 *     --model sgb|sgb-pal|sgb2 --frames N [--input CLOCK:BUTTON:ACTION]...
 *     [--input-file FILE] [--output PREFIX]
 * SameBoy's HLE Super Game Boy against gb-c's core with the library
 * src/sgb/ as its host, both from power-on: the composed 256x224 picture
 * of every frame, in 15-bit colours. SameBoy's default border is
 * replaced by gb-c's, so both show that border around the screen until
 * the game sends one, and gb-c's logo by SameBoy's (sameboy_logo.c), so
 * both draw the same animation in the 209 frames the screen is hidden
 * for (phase-13.md, D12, D37, "Step 6 as built"; sgb-start.md, D5). With
 * --output the last
 * frame run, the differing one if one differs, is written from both as
 * PREFIX-sameboy.ppm and PREFIX-gb-c.ppm, to see where a script has
 * taken a game.
 *
 * KIND is checksum-zero, checksum-nonzero or cgb (rom.h), a PPU ROM's
 * name (ppu_rom.h), a dispatch ROM's (dispatch_rom.h), an OAM DMA
 * ROM's (dma_rom.h), an OAM DMA against the PPU ROM's (dma_ppu_rom.h), a
 * VRAM DMA ROM's (hdma_rom.h), an
 * OAM corruption bug ROM's (oam_bug_rom.h), a joypad ROM's
 * (joypad_rom.h), a STOP ROM's (stop_rom.h), a speed switch ROM's
 * (speed_rom.h), the STAT write ROM's
 * (stat_rom.h), an ICD ROM's (icd_rom.h), an SGB command ROM's
 * (sgb_rom.h) or a licensee ROM's (rom.h).
 * By default the comparison starts at the $0100 handoff: SameBoy runs the
 * official boot ROM up to it, gb-c starts there without one (phases 2-3).
 * With --from 0000 both run the boot ROM from power-on and every entry is
 * compared, CY counted from power-on (docs/research/phase-4.md, M11;
 * phase 4 gate, criterion 2).
 *
 * --input adds one input to the script both cores get, at the same
 * instruction boundaries (tools/common/script.h; docs/research/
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
 * Its --input takes clock inputs only, fed at every instruction boundary
 * as compare feeds them, so a commercial ROM can be played past its title
 * screen (docs/research/phase-7.md, D25). --skip-columns N leaves the N
 * leftmost columns of every frame out of the comparison, for a ROM whose
 * column 0 is a known difference from SameBoy, the first pixel of a line
 * (docs/research/phase-12.md, D19), so the rest of its picture is still
 * compared in every frame; --every-frame, on a CGB model, goes on after
 * a frame that differs, shows the first and counts them and their
 * pixels at the end; SameBoy runs frames without its
 * execution callback, so an LD B,B or LD C,C trigger is refused.
 * --input-file reads such inputs from a file, one per line ('#' starts a
 * comment line), for the scripts too long for a command line.
 * --hide-layers turns the debug layer switches on in both cores from
 * power-on (docs/research/phase-9.md, D16, D21): background hides gb-c's
 * background and window together, against SameBoy's background switch,
 * which takes in the window; objects hides the objects of both.
 *
 * battery compares the battery-backed .sav (docs/research/phase-7.md,
 * D22). Both cores run the boot ROM from power-on for N frames, as frames
 * does, and save their battery: the buffers must have the same size and
 * the same bytes, but for an RTC footer's Unix time, which is checked
 * apart (gb-c's is the time the tool passed in, SameBoy's its host clock,
 * Core/gb.c:879). Being equal, they are then one buffer: it is loaded,
 * with its footer's time set to now, into a fresh SameBoy and a fresh
 * gb-c; each saves it back at once and must give the same bytes, the
 * time aside, so a load that drops the RAM or the clock shows; then they
 * are compared instruction by instruction from power-on for up to
 * --max-instructions entries, so the ROM reads back the same RAM and
 * clock on both. SameBoy advances a loaded clock by the host time since
 * the footer's (gb.c:1066), so the load is retried until it falls within
 * one second of time(). With --rtc-width-mask, both footers' RTC words
 * are first cut to each register's width (battery.h), for the ROMs that
 * write bits a register lacks, which gb-c drops and SameBoy keeps (D21);
 * on a HuC3 both footers' minutes and days are cleared instead (phase-10.md,
 * D18).
 * The first difference is reported on a line that
 * starts "battery differs".
 *
 * audio compares what each core's mixer sees (docs/research/phase-8.md,
 * D21, decision 6): both run the boot ROM from power-on for N frames, as
 * frames does, with the same clock inputs, and record every change of a
 * channel's level, NR50, NR51 and the DAC mask with its clock (audio.h;
 * gb-c through gb_callbacks.audio, D13; SameBoy one sample per APU cycle,
 * sameboy_side.h). After each frame the changes both cores have reached
 * are compared; the first that differs is reported with its clock, both
 * sides' values and the last APU writes SameBoy saw before it, on a line
 * that starts "audio differs". At the end each stream's change count and
 * hash are printed. With --output PREFIX, both are then run again from
 * power-on for the same frames to write the PCM for listening (D21,
 * pcm.h): PREFIX-gb-c.wav from the output module (include/gb/
 * gb_audio.h) and PREFIX-sameboy.wav from SameBoy's own resampler, both
 * at 48 kHz with the high-pass filter on; SameBoy's is aligned by the lag
 * that brings it closest, and the peak and RMS of the difference are
 * written per frame to PREFIX-diff.csv and summed up on the last lines.
 * They are measured, never judged (decision 6).
 *
 * Exit codes: 0 no divergence (or file written), 1 divergence (or a frame
 * that differs), 2 usage or
 * other error, 77 skipped (a ROM or the boot ROM is missing, as gb-romtest
 * reports it).
 */
#include "apu_rom.h"
#include "battery.h"
#include "compare.h"
#include "dispatch_rom.h"
#include "dma_ppu_rom.h"
#include "dma_rom.h"
#include "gbc_side.h"
#include "hdma_rom.h"
#include "icd_rom.h"
#include "joypad_rom.h"
#include "link_main.h"
#include "link_rom.h"
#include "oam_bug_rom.h"
#include "pcm.h"
#include "ppu_rom.h"
#include "rom.h"
#include "sameboy_side.h"
#include "script.h"
#include "sgb_rom.h"
#include "sha256.h"
#include "speed_rom.h"
#include "stat_rom.h"
#include "stop_rom.h"

#include "gb/gb_audio.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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
    int rtc_width_mask;    /* battery: mask the RTC words to D21's widths */
    int every_frame;       /* frames: go on after a frame that differs */
    int host_second;       /* battery: SameBoy's HuC3 host second, or -1 */
    uint8_t hide_layers;   /* frames: gb-c's GB_LAYER_* mask, 0 if none */
    unsigned skip_columns; /* frames: leftmost columns not compared */
    rt_model model;        /* --model; the DMG-B when not given */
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
          "                         --frames N "
          "[--input CLOCK:BUTTON:press|release]... "
          "[--input-file FILE]\n"
          "                         [--hide-layers background|objects|"
          "background,objects]\n"
          "                         [--skip-columns N] [--every-frame]\n"
          "  sameboy-compare battery --boot-rom FILE --rom FILE "
          "[--rom-sha256 HEX]\n"
          "                          --frames N --max-instructions N "
          "[--rtc-width-mask] [--host-second S]\n"
          "  sameboy-compare audio --boot-rom FILE "
          "(--rom FILE | --synthetic KIND) [--rom-sha256 HEX]\n"
          "                        [--output PREFIX] --frames N "
          "[--input CLOCK:BUTTON:press|release]... "
          "[--input-file FILE]\n"
          "  sameboy-compare picture --boot-rom FILE "
          "(--rom FILE | --synthetic KIND) [--rom-sha256 HEX]\n"
          "                          --model sgb|sgb-pal|sgb2 --frames N "
          "[--input CLOCK:BUTTON:press|release]...\n"
          "                          [--input-file FILE] [--output PREFIX]\n"
          "  sameboy-compare dump --boot-rom FILE --synthetic KIND "
          "[--output FILE]\n"
          "  sameboy-compare make-rom --synthetic KIND --output FILE\n"
          "  sameboy-compare link: two consoles, its own usage\n"
          "every command but make-rom: "
          "[--model dmg-a|dmg-b|mgb|mgl|sgb|sgb-ntsc|sgb-pal|sgb2|cgb-0|cgb-a"
          "|cgb-b|cgb-c|cgb-d|cgb-e|agb-a], with that model's boot ROM\n"
          "KIND: checksum-zero, checksum-nonzero, cgb or a PPU ROM "
          "(window-sweep-8, objects-tall, ...)\n",
          stderr);
}

/* Adds the inputs of a script file: one WHEN:BUTTON:ACTION per line, as
 * --input takes it; blank lines and lines starting with '#' are skipped,
 * so a long script can sit beside its test with its plan in comments
 * (docs/research/phase-7.md, D25). Returns 0, or -1 on a bad line. */
static int add_input_file(rt_script *script, const char *path)
{
    FILE *f = fopen(path, "r");
    char line[128];
    unsigned long n = 0;

    if (f == NULL) {
        fprintf(stderr, "sameboy-compare: cannot open %s\n", path);
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        size_t len = strcspn(line, "\r\n");
        char *start = line;

        n++;
        if (line[len] == '\0' && !feof(f)) {
            fprintf(stderr, "sameboy-compare: %s:%lu is too long\n", path, n);
            fclose(f);
            return -1;
        }
        line[len] = '\0';
        while (*start == ' ' || *start == '\t')
            start++;
        if (*start == '\0' || *start == '#')
            continue;
        if (!rt_script_add(script, start)) {
            fprintf(stderr, "sameboy-compare: bad input at %s:%lu\n", path, n);
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    return 0;
}

/* Why the two sides did not start: gb-c's refusal of the model is named,
 * since the tests of a model the core does not run yet pass only on it
 * (tests/roms/models.cmake). */
static void start_error(const options *o)
{
    if (!gbsc_gbc_runs_model(o->model))
        fprintf(stderr,
                "sameboy-compare: the core does not run the model: %s\n",
                rt_model_name(o->model));
    else
        fputs("sameboy-compare: cannot start both sides\n", stderr);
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
    if (strcmp(text, "cgb") == 0) {
        *kind = GBSC_ROM_CGB;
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
    o->host_second = -1;
    o->model = RT_MODEL_DMG_B;
    if (argc < 2)
        return -1;
    o->command = argv[1];
    for (i = 2; i < argc; i += 2) {
        const char *arg = argv[i];
        const char *value = i + 1 < argc ? argv[i + 1] : NULL;

        if (strcmp(arg, "--rtc-width-mask") == 0) {
            o->rtc_width_mask = 1;
            i--; /* a flag: no value follows */
            continue;
        }
        if (strcmp(arg, "--every-frame") == 0) {
            o->every_frame = 1;
            i--;
            continue;
        }
        if (value == NULL)
            return -1;
        if (strcmp(arg, "--boot-rom") == 0) {
            o->boot_rom = value;
        } else if (strcmp(arg, "--model") == 0) {
            o->model = rt_model_parse(value);
            if (!gbsc_sameboy_has_model(o->model)) {
                fprintf(stderr,
                        "sameboy-compare: '%s' is not a model SameBoy "
                        "emulates (dmg-a, dmg-b, mgb, mgl, sgb, sgb-ntsc, "
                        "sgb-pal, sgb2, cgb-0, cgb-a, cgb-b, cgb-c, cgb-d, "
                        "cgb-e, agb-a)\n",
                        value);
                return -1;
            }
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
        } else if (strcmp(arg, "--input-file") == 0) {
            if (add_input_file(&o->script, value) != 0)
                return -1;
        } else if (strcmp(arg, "--hide-layers") == 0) {
            if (strcmp(value, "background") == 0)
                o->hide_layers = GB_LAYER_BG | GB_LAYER_WINDOW;
            else if (strcmp(value, "objects") == 0)
                o->hide_layers = GB_LAYER_OBJ;
            else if (strcmp(value, "background,objects") == 0)
                o->hide_layers = GB_LAYER_BG | GB_LAYER_WINDOW | GB_LAYER_OBJ;
            else
                return -1;
        } else if (strcmp(arg, "--skip-columns") == 0) {
            char *end;
            long n;
            errno = 0;
            n = strtol(value, &end, 10);
            if (errno != 0 || *end != '\0' || *value == '\0' || n < 0
                || n >= 160)
                return -1;
            o->skip_columns = (unsigned)n;
        } else if (strcmp(arg, "--host-second") == 0) {
            char *end;
            long n;
            errno = 0;
            n = strtol(value, &end, 10);
            if (errno != 0 || *end != '\0' || *value == '\0' || n < 0 || n > 59)
                return -1;
            o->host_second = (int)n;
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
        || gbsc_make_hdma_rom(*rom, o->synthetic) == 0
        || gbsc_make_oam_bug_rom(*rom, o->synthetic) == 0
        || gbsc_make_joypad_rom(*rom, o->synthetic) == 0
        || gbsc_make_stop_rom(*rom, o->synthetic) == 0
        || gbsc_make_speed_rom(*rom, o->synthetic) == 0
        || gbsc_make_link_rom(*rom, o->synthetic) == 0
        || gbsc_make_stat_rom(*rom, o->synthetic) == 0
        || gbsc_make_icd_rom(*rom, o->synthetic) == 0
        || gbsc_make_sgb_rom(*rom, o->synthetic) == 0
        || gbsc_make_apu_rom(*rom, o->synthetic) == 0
        || gbsc_make_licensee_rom(*rom, o->synthetic) == 0)
        return 0;
    if (parse_kind(o->synthetic, &kind) != 0) {
        free(*rom);
        *rom = NULL;
        return EXIT_USAGE;
    }
    gbsc_make_rom(*rom, kind);
    return 0;
}

/* A console's .sav. One with another digest is a missing asset, not an
 * error: the game writes the file, so the one beside a local ROM changes
 * with every session played. */
int gbsc_tool_load_sav(const char *file, const char *sha256, uint8_t **data,
                       size_t *size)
{
    char hex[65];
    int rc = read_file(file, data, size);

    if (rc != 0 || sha256 == NULL)
        return rc;
    sha256_hex(*data, *size, hex);
    if (hex_equal(hex, sha256))
        return 0;
    printf("skipped: %s has SHA-256 %s, expected %s\n", file, hex, sha256);
    free(*data);
    *data = NULL;
    return EXIT_SKIPPED;
}

/* For the link command (link_main.h). */
int gbsc_tool_read_file(const char *path, uint8_t **data, size_t *size)
{
    return read_file(path, data, size);
}

int gbsc_tool_load_rom(const char *file, const char *sha256,
                       const char *synthetic, uint8_t **rom, size_t *size)
{
    options o;

    memset(&o, 0, sizeof o);
    o.rom = file;
    o.rom_sha256 = sha256;
    o.synthetic = synthetic;
    return load_rom(&o, rom, size);
}

int gbsc_tool_add_input_file(rt_script *script, const char *path)
{
    return add_input_file(script, path);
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
        sb = gbsc_sameboy_new_model(o->model, boot, boot_size, rom, rom_size);
        gc = o->from_power_on
                 ? gbsc_gbc_new_model(o->model, rom, rom_size, boot, boot_size)
                 : gbsc_gbc_new_model(o->model, rom, rom_size, NULL, 0u);
        if (sb == NULL || gc == NULL) {
            start_error(o);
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

/* On a CGB model the pictures are 15-bit colours (colour.h): the first
 * SHOWN_LINES lines that differ, each with how many of its pixels do and
 * the first of them, SameBoy's colour then gb-c's. */
static void show_colour_diff(const uint16_t *sb, const uint16_t *gc,
                             unsigned skip_columns)
{
    unsigned x, y, shown = 0;

    for (y = 0; y < GBSC_FRAME_HEIGHT && shown < SHOWN_LINES; y++) {
        const uint16_t *a = sb + y * GBSC_FRAME_WIDTH;
        const uint16_t *b = gc + y * GBSC_FRAME_WIDTH;
        unsigned count = 0, first = 0;

        for (x = skip_columns; x < GBSC_FRAME_WIDTH; x++) {
            if (a[x] == b[x] && (a[x] & 0x8000u) == 0u)
                continue;
            if (count++ == 0u)
                first = x;
        }
        if (count == 0u)
            continue;
        printf("%3u: %u pixels differ, the first at column %u: SameBoy "
               "$%04X, gb-c $%04X\n",
               y, count, first, (unsigned)a[first], (unsigned)b[first]);
        shown++;
    }
}

/* One frame of a CGB model, compared as 15-bit colours. Returns 0,
 * EXIT_DIVERGED, or EXIT_USAGE when SameBoy's picture is not one of
 * colours. */
/* A CGB's frame, as colours. With --every-frame a frame that differs
 * does not end the run: the first is shown, and `differ` counts the
 * frames and their pixels, so a test that holds a sweep to a known
 * difference holds every frame of it, not only those before the first
 * (review of PR #283, B2). */
typedef struct differing {
    uint64_t frames;
    uint64_t pixels;
} differing;

static int compare_colours(const options *o, uint64_t frame,
                           const gbsc_sameboy *sb, const gbsc_gbc *gc,
                           uint16_t *sb_px, uint16_t *gc_px, differing *differ)
{
    unsigned long pixels;

    if (gbsc_sameboy_colours(sb, sb_px) != 0) {
        fprintf(stderr,
                "sameboy-compare: SameBoy's frame %" PRIu64 " holds a pixel "
                "that is not a 15-bit colour\n",
                frame);
        return EXIT_USAGE;
    }
    gbsc_gbc_colours(gc, gc_px);
    pixels = gbsc_colours_compare(sb_px, gc_px, o->skip_columns, NULL);
    if (pixels == 0u)
        return 0;
    if (differ->frames++ == 0u) {
        printf("frame %" PRIu64 " differs\n", frame);
        show_colour_diff(sb_px, gc_px, o->skip_columns);
    }
    differ->pixels += pixels;
    return o->every_frame ? 0 : EXIT_DIVERGED;
}

/* On an SGB model the picture's frame is the host's, so the core's own
 * frame boundary, the vblank callback, is compared apart: both cores must
 * have called it as often, and with the screen on in the same
 * instructions (compare.h). The other models' frame is that callback
 * itself, and their counts stay 0. */
static int compare_vblanks(uint64_t frame, const gbsc_vblanks *sb,
                           const gbsc_vblanks *gc)
{
    if (sb->count == gc->count && sb->last == gc->last && sb->sum == gc->sum
        && sb->dark == gc->dark)
        return 0;
    printf("frame %" PRIu64 ": the vblank callbacks differ\n"
           "  SameBoy %" PRIu64 ", the last at clock %" PRIu64 ", and %" PRIu64
           " with the LCD off\n"
           "  gb-c    %" PRIu64 ", the last at clock %" PRIu64 ", and %" PRIu64
           " with the LCD off\n",
           frame, sb->count, sb->last, sb->dark, gc->count, gc->last, gc->dark);
    return EXIT_DIVERGED;
}

static int run_frames(const options *o)
{
    differing differ = {0u, 0u};
    uint8_t *boot = NULL, *rom = NULL;
    size_t boot_size = 0, rom_size = 0;
    gbsc_sameboy *sb = NULL;
    gbsc_gbc *gc = NULL;
    uint8_t *sb_px = NULL, *gc_px = NULL;
    uint16_t *sb_colours = NULL, *gc_colours = NULL;
    int colours = rt_model_is_cgb(o->model);
    uint64_t f;
    size_t i;
    int rc;

    if (o->boot_rom == NULL || o->frames == 0) {
        fputs("sameboy-compare: frames needs --boot-rom and --frames\n",
              stderr);
        return EXIT_USAGE;
    }
    for (i = 0; i < o->script.count; i++) {
        if (o->script.inputs[i].trigger != RT_TRIGGER_CLOCK) {
            fputs("sameboy-compare: frames takes clock inputs only\n", stderr);
            return EXIT_USAGE;
        }
    }
    rc = read_file(o->boot_rom, &boot, &boot_size);
    if (rc == 0)
        rc = load_rom(o, &rom, &rom_size);
    if (rc == 0) {
        sb = gbsc_sameboy_new_model(o->model, boot, boot_size, rom, rom_size);
        gc = gbsc_gbc_new_model(o->model, rom, rom_size, boot, boot_size);
        sb_px = malloc(FRAME_PIXELS);
        gc_px = malloc(FRAME_PIXELS);
        if (colours) {
            sb_colours = malloc(FRAME_PIXELS * sizeof *sb_colours);
            gc_colours = malloc(FRAME_PIXELS * sizeof *gc_colours);
        }
        if (sb == NULL || gc == NULL || sb_px == NULL || gc_px == NULL
            || (colours && (sb_colours == NULL || gc_colours == NULL))) {
            start_error(o);
            rc = EXIT_USAGE;
        } else {
            gbsc_sameboy_set_script(sb, &o->script);
            gbsc_gbc_set_script(gc, &o->script);
            gbsc_sameboy_hide_layers(sb, (o->hide_layers & GB_LAYER_BG) != 0u,
                                     (o->hide_layers & GB_LAYER_OBJ) != 0u);
            gbsc_gbc_hide_layers(gc, o->hide_layers);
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
        if (colours) {
            /* The shades the two frame() calls wrote mean nothing on a
             * CGB: the pictures are read again as colours. */
            rc = compare_colours(o, f, sb, gc, sb_colours, gc_colours, &differ);
            if (rc != 0)
                break;
            continue;
        }
        for (i = 0; i < FRAME_PIXELS; i++) {
            if (i % 160u < o->skip_columns)
                gc_px[i] = sb_px[i];
        }
        if (memcmp(sb_px, gc_px, FRAME_PIXELS) != 0) {
            printf("frame %" PRIu64 " differs\n", f);
            show_frame_diff(sb_px, gc_px);
            rc = EXIT_DIVERGED;
        }
        if (rc == 0)
            rc = compare_vblanks(f, gbsc_sameboy_vblanks(sb),
                                 gbsc_gbc_vblanks(gc));
    }
    if (rc == 0 && differ.frames != 0u) {
        printf("%" PRIu64 " of %" PRIu64 " frames differ, %" PRIu64
               " pixels in all\n",
               differ.frames, o->frames, differ.pixels);
        rc = EXIT_DIVERGED;
    }
    if (rc == 0)
        printf("no difference in %" PRIu64 " frames\n", o->frames);
    gbsc_sameboy_free(sb);
    gbsc_gbc_free(gc);
    free(sb_px);
    free(gc_px);
    free(sb_colours);
    free(gc_colours);
    free(boot);
    free(rom);
    return rc;
}

/* --- picture -------------------------------------------------------------- */

#define PICTURE_WIDTH  256u
#define PICTURE_HEIGHT 224u
#define PICTURE_PIXELS (PICTURE_WIDTH * PICTURE_HEIGHT)
/* Prints the first pixels that differ, each with both colours. */
static void show_picture_diff(const uint16_t *sb, const uint16_t *gc)
{
    unsigned shown = 0;
    size_t i;

    for (i = 0; i < PICTURE_PIXELS && shown < SHOWN_LINES; i++) {
        if (sb[i] == gc[i])
            continue;
        printf("  column %3u, row %3u: SameBoy $%04X, gb-c $%04X\n",
               (unsigned)(i % PICTURE_WIDTH), (unsigned)(i / PICTURE_WIDTH),
               (unsigned)sb[i], (unsigned)gc[i]);
        shown++;
    }
}

/* Writes one 256x224 picture of 15-bit colours (red in the low bits, as
 * the library gives them) as a binary PPM, for a person to look at where
 * an input script has taken a game. */
static int write_ppm(const char *prefix, const char *side, const uint16_t *px)
{
    char path[1024];
    FILE *out;
    size_t i;

    if (snprintf(path, sizeof path, "%s-%s.ppm", prefix, side)
        >= (int)sizeof path)
        return -1;
    out = fopen(path, "wb");
    if (out == NULL)
        return -1;
    fprintf(out, "P6\n%u %u\n31\n", PICTURE_WIDTH, PICTURE_HEIGHT);
    for (i = 0; i < PICTURE_PIXELS; i++) {
        fputc(px[i] & 0x1F, out);
        fputc((px[i] >> 5) & 0x1F, out);
        fputc((px[i] >> 10) & 0x1F, out);
    }
    return fclose(out);
}

/* FNV-1a, 64 bits, over a picture's pixels, each low byte first. */
static uint64_t picture_digest(const uint16_t *px)
{
    uint64_t h = UINT64_C(0xCBF29CE484222325);
    size_t i;

    for (i = 0; i < PICTURE_PIXELS; i++) {
        h = (h ^ (px[i] & 0xFFu)) * UINT64_C(0x100000001B3);
        h = (h ^ (px[i] >> 8)) * UINT64_C(0x100000001B3);
    }
    return h;
}

/* picture: SameBoy's HLE SGB against gb-c's core with the Super Game Boy
 * library, both from power-on, on the composed 256x224 picture of every
 * frame, the start's animation included. */
static int run_picture(const options *o)
{
    uint8_t *boot = NULL, *rom = NULL;
    size_t boot_size = 0, rom_size = 0;
    gbsc_sameboy *sb = NULL;
    gbsc_gbc *gc = NULL;
    uint16_t *sb_px = NULL, *gc_px = NULL;
    uint8_t *border;
    uint64_t f;
    size_t i;
    int rc;

    if (o->boot_rom == NULL || o->frames == 0) {
        fputs("sameboy-compare: picture needs --boot-rom and --frames\n",
              stderr);
        return EXIT_USAGE;
    }
    for (i = 0; i < o->script.count; i++) {
        if (o->script.inputs[i].trigger != RT_TRIGGER_CLOCK) {
            fputs("sameboy-compare: picture takes clock inputs only\n", stderr);
            return EXIT_USAGE;
        }
    }
    rc = read_file(o->boot_rom, &boot, &boot_size);
    if (rc == 0)
        rc = load_rom(o, &rom, &rom_size);
    if (rc == 0) {
        /* SameBoy starts with the border gb-c's library starts with. */
        gc = gbsc_gbc_new_sgb(o->model, rom, rom_size, boot, boot_size);
        border = malloc(GBSC_BORDER_SIZE);
        if (gc != NULL && border != NULL) {
            gbsc_gbc_border(gc, border);
            sb = gbsc_sameboy_new_sgb(o->model, boot, boot_size, rom, rom_size,
                                      border);
        }
        free(border);
        sb_px = malloc(PICTURE_PIXELS * sizeof *sb_px);
        gc_px = malloc(PICTURE_PIXELS * sizeof *gc_px);
        if (sb == NULL || gc == NULL || sb_px == NULL || gc_px == NULL) {
            start_error(o);
            rc = EXIT_USAGE;
        } else {
            gbsc_sameboy_set_script(sb, &o->script);
            gbsc_gbc_set_script(gc, &o->script);
        }
    }
    for (f = 0; rc == 0 && f < o->frames; f++) {
        if (gbsc_sameboy_picture(sb, sb_px) != 0) {
            fprintf(stderr,
                    "sameboy-compare: SameBoy gave no frame %" PRIu64 "\n", f);
            rc = EXIT_USAGE;
            break;
        }
        if (gbsc_gbc_picture(gc, gc_px) != 0) {
            fprintf(stderr, "sameboy-compare: gb-c gave no frame %" PRIu64 "\n",
                    f);
            rc = EXIT_USAGE;
            break;
        }
        if (memcmp(sb_px, gc_px, PICTURE_PIXELS * sizeof *sb_px) != 0) {
            printf("frame %" PRIu64 " differs\n", f);
            show_picture_diff(sb_px, gc_px);
            rc = EXIT_DIVERGED;
        }
    }
    /* The digest names the picture the run ended on, so a test list can
     * hold a script to the place a person saw it reach. */
    if (rc == 0)
        printf("no difference in %" PRIu64 " frames, last frame %016" PRIx64
               "\n",
               o->frames, picture_digest(gc_px));
    /* The last frame run, the one that differs if one does; a difference
     * keeps its exit code when the pictures cannot be written. */
    if ((rc == 0 || rc == EXIT_DIVERGED) && o->output != NULL
        && (write_ppm(o->output, "sameboy", sb_px) != 0
            || write_ppm(o->output, "gb-c", gc_px) != 0)) {
        fprintf(stderr, "sameboy-compare: cannot write %s-*.ppm\n", o->output);
        if (rc == 0)
            rc = EXIT_USAGE;
    }
    gbsc_sameboy_free(sb);
    gbsc_gbc_free(gc);
    free(sb_px);
    free(gc_px);
    free(boot);
    free(rom);
    return rc;
}

/* --- audio ---------------------------------------------------------------- */

static void print_event(const char *side, const gbsc_audio_event *e)
{
    if (e->clock == UINT64_MAX)
        printf("  %-7s no change\n", side);
    else
        printf("  %-7s %s = %u at clock %" PRIu64 "\n", side,
               gbsc_audio_what_name(e->what), (unsigned)e->value, e->clock);
}

#define PCM_RATE    48000u
/* SameBoy's band-limited synthesis is 32 samples behind at 48 kHz (D27,
 * the independent review of PR #114, S4); the search looks a little
 * wider, over the loudest second (pcm.h). */
#define PCM_MAX_LAG 64L
#define PCM_WINDOW  48000u

static void push_pcm(void *user, int16_t left, int16_t right)
{
    gbsc_pcm_push(user, left, right);
}

static int write_wav(const char *prefix, const char *side, const gbsc_pcm *p)
{
    char path[4096];
    FILE *out;
    int rc;

    if (snprintf(path, sizeof path, "%s-%s.wav", prefix, side)
        >= (int)sizeof path)
        return -1;
    out = fopen(path, "wb");
    if (out == NULL) {
        fprintf(stderr, "sameboy-compare: cannot write %s\n", path);
        return -1;
    }
    rc = gbsc_pcm_write_wav(p, PCM_RATE, out);
    if (fclose(out) != 0)
        rc = -1;
    if (rc == 0)
        printf("wrote %s\n", path);
    return rc;
}

/* The listening pass of audio --output (D21): both cores again from
 * power-on, gb-c through the output module, SameBoy at PCM_RATE. */
static int run_pcm(const options *o, const uint8_t *boot, size_t boot_size,
                   const uint8_t *rom, size_t rom_size)
{
    gbsc_sameboy *sb =
        gbsc_sameboy_new_model(o->model, boot, boot_size, rom, rom_size);
    gbsc_gbc *gc = gbsc_gbc_new_model(o->model, rom, rom_size, boot, boot_size);
    uint8_t *px = malloc(FRAME_PIXELS);
    gb_audio_t au;
    gbsc_pcm sb_pcm, gc_pcm;
    char path[4096];
    FILE *csv = NULL;
    uint64_t f;
    int rc = 0;

    gbsc_pcm_init(&sb_pcm);
    gbsc_pcm_init(&gc_pcm);
    if (sb == NULL || gc == NULL || px == NULL
        || gb_audio_init(&au, PCM_RATE, push_pcm, &gc_pcm) != 0) {
        start_error(o);
        rc = EXIT_USAGE;
    } else {
        gbsc_sameboy_set_script(sb, &o->script);
        gbsc_gbc_set_script(gc, &o->script);
        gbsc_sameboy_set_pcm(sb, PCM_RATE, push_pcm, &sb_pcm);
        /* The module is connected after gbsc_gbc_new() has powered the
         * core on, which reported its values at clock 0 (gb.h asks for
         * gb_audio_reset() before gb_reset()). With the boot ROM, which
         * audio always takes, every one of them is 0, as gb_audio_init()
         * starts, but an AGB's mask of DACs, which its mix does not read;
         * from the post-boot state NR50, NR51 and CH1's DAC would
         * be lost (review of PR #114, S1; of PR #115, S1). */
        gb_audio_set_model(&au, (gb_model)rt_model_core(o->model));
        gbsc_gbc_set_pcm(gc, &au);
    }
    for (f = 0; rc == 0 && f < o->frames; f++) {
        if (gbsc_sameboy_frame(sb, px) != 0) {
            fprintf(stderr,
                    "sameboy-compare: SameBoy gave no frame %" PRIu64 "\n", f);
            rc = EXIT_USAGE;
            break;
        }
        gbsc_gbc_frame(gc, px);
        gb_audio_advance(&au, gbsc_gbc_clock(gc));
        gbsc_pcm_end_frame(&gc_pcm);
        gbsc_pcm_end_frame(&sb_pcm);
    }
    if (rc == 0 && (sb_pcm.out_of_memory || gc_pcm.out_of_memory)) {
        fputs("sameboy-compare: out of memory\n", stderr);
        rc = EXIT_USAGE;
    }
    if (rc == 0
        && (write_wav(o->output, "gb-c", &gc_pcm) != 0
            || write_wav(o->output, "sameboy", &sb_pcm) != 0))
        rc = EXIT_USAGE;
    if (rc == 0) {
        long lag = gbsc_pcm_lag(&gc_pcm, &sb_pcm, PCM_MAX_LAG, PCM_WINDOW);
        uint32_t peak, worst = 0;
        double rms, sum = 0.0;
        size_t n, used = 0;

        if (snprintf(path, sizeof path, "%s-diff.csv", o->output)
                < (int)sizeof path
            && (csv = fopen(path, "w")) != NULL) {
            fputs("frame,peak,rms\n", csv);
            for (f = 0; f < gc_pcm.frames; f++) {
                n = gbsc_pcm_frame_diff(&gc_pcm, &sb_pcm, lag, (size_t)f, &peak,
                                        &rms);
                fprintf(csv, "%" PRIu64 ",%" PRIu32 ",%.2f\n", f, peak, rms);
                if (peak > worst)
                    worst = peak;
                sum += rms * rms * (double)n;
                used += n;
            }
            if (fclose(csv) != 0)
                rc = EXIT_USAGE;
            else
                printf("wrote %s\n", path);
        } else {
            fprintf(stderr, "sameboy-compare: cannot write %s-diff.csv\n",
                    o->output);
            rc = EXIT_USAGE;
        }
        printf("PCM at %u Hz: gb-c %zu samples, SameBoy %zu; SameBoy %ld "
               "samples behind\n",
               PCM_RATE, gc_pcm.count / 2u, sb_pcm.count / 2u, lag);
        printf("difference: peak %" PRIu32 ", RMS %.2f\n", worst,
               used == 0u ? 0.0 : sqrt(sum / (double)used));
    }
    gbsc_pcm_free(&sb_pcm);
    gbsc_pcm_free(&gc_pcm);
    gbsc_sameboy_free(sb);
    gbsc_gbc_free(gc);
    free(px);
    return rc;
}

static int run_audio(const options *o)
{
    uint8_t *boot = NULL, *rom = NULL, *px = NULL;
    size_t boot_size = 0, rom_size = 0, i;
    gbsc_sameboy *sb = NULL;
    gbsc_gbc *gc = NULL;
    gbsc_audio_log sb_log, gc_log;
    uint64_t f;
    int rc;

    if (o->boot_rom == NULL || o->frames == 0) {
        fputs("sameboy-compare: audio needs --boot-rom and --frames\n", stderr);
        return EXIT_USAGE;
    }
    for (i = 0; i < o->script.count; i++) {
        if (o->script.inputs[i].trigger != RT_TRIGGER_CLOCK) {
            fputs("sameboy-compare: audio takes clock inputs only\n", stderr);
            return EXIT_USAGE;
        }
    }
    gbsc_audio_log_init(&sb_log);
    gbsc_audio_log_init(&gc_log);
    rc = read_file(o->boot_rom, &boot, &boot_size);
    if (rc == 0)
        rc = load_rom(o, &rom, &rom_size);
    if (rc == 0) {
        sb = gbsc_sameboy_new_model(o->model, boot, boot_size, rom, rom_size);
        gc = gbsc_gbc_new_model(o->model, rom, rom_size, boot, boot_size);
        px = malloc(FRAME_PIXELS);
        if (sb == NULL || gc == NULL || px == NULL) {
            start_error(o);
            rc = EXIT_USAGE;
        } else {
            gbsc_sameboy_set_script(sb, &o->script);
            gbsc_gbc_set_script(gc, &o->script);
            gbsc_sameboy_set_audio(sb, &sb_log);
            gbsc_gbc_set_audio(gc, &gc_log);
        }
    }
    for (f = 0; rc == 0 && f < o->frames; f++) {
        uint64_t end, index;
        gbsc_audio_event a = {0, 0, 0}, b = {0, 0, 0};
        gbsc_audio_status st;

        if (gbsc_sameboy_frame(sb, px) != 0) {
            fprintf(stderr,
                    "sameboy-compare: SameBoy gave no frame %" PRIu64 "\n", f);
            rc = EXIT_USAGE;
            break;
        }
        gbsc_gbc_frame(gc, px);
        end = gbsc_sameboy_clock(sb);
        if (gbsc_gbc_clock(gc) < end)
            end = gbsc_gbc_clock(gc);
        st = gbsc_audio_compare(&sb_log, &gc_log, end, &index, &a, &b);
        if (st == GBSC_AUDIO_FAILED) {
            fputs("sameboy-compare: out of memory\n", stderr);
            rc = EXIT_USAGE;
        } else if (st == GBSC_AUDIO_DIFFERS) {
            printf("audio differs at change %" PRIu64 ", frame %" PRIu64 "\n",
                   index, f);
            print_event("SameBoy", &a);
            print_event("gb-c", &b);
            printf("APU writes before it (SameBoy):\n");
            gbsc_audio_report_writes(&sb_log,
                                     a.clock < b.clock ? a.clock : b.clock,
                                     emit_line, stdout);
            rc = EXIT_DIVERGED;
        }
    }
    if (rc == 0)
        printf("no difference in %" PRIu64 " frames\n", o->frames);
    if (rc == 0 || rc == EXIT_DIVERGED)
        printf("SameBoy: %" PRIu64 " changes, hash %016" PRIX64 "\n"
               "gb-c:    %" PRIu64 " changes, hash %016" PRIX64 "\n",
               sb_log.total, sb_log.hash, gc_log.total, gc_log.hash);
    if ((rc == 0 || rc == EXIT_DIVERGED) && o->output != NULL) {
        int pcm = run_pcm(o, boot, boot_size, rom, rom_size);

        if (pcm != 0)
            rc = pcm;
    }
    gbsc_audio_log_free(&sb_log);
    gbsc_audio_log_free(&gc_log);
    gbsc_sameboy_free(sb);
    gbsc_gbc_free(gc);
    free(px);
    free(boot);
    free(rom);
    return rc;
}

/* --- battery -------------------------------------------------------------- */

/* Times a load is retried when time() moves on during it. */
#define BATTERY_LOAD_TRIES 5

/* Runs both cores for frames frames, discarding the pictures. */
static int run_both_frames(gbsc_sameboy *sb, gbsc_gbc *gc, uint64_t frames)
{
    uint8_t *px = malloc(FRAME_PIXELS);
    uint64_t f;
    int rc = 0;

    if (px == NULL)
        return EXIT_USAGE;
    for (f = 0; f < frames; f++) {
        if (gbsc_sameboy_frame(sb, px) != 0) {
            fprintf(stderr,
                    "sameboy-compare: SameBoy gave no frame %" PRIu64 "\n", f);
            rc = EXIT_USAGE;
            break;
        }
        gbsc_gbc_frame(gc, px);
    }
    free(px);
    return rc;
}

/* Prints the first difference between SameBoy's .sav and gb-c's. Returns
 * 0 if there is none. */
static int report_battery_diff(const uint8_t *sb, size_t sb_size,
                               const uint8_t *gc, size_t gc_size,
                               gbsc_footer footer, uint64_t unix_time)
{
    gbsc_battery_diff d =
        gbsc_battery_compare(sb, sb_size, gc, gc_size, footer);

    if (d.status == GBSC_BATTERY_SIZE) {
        printf("battery differs: SameBoy saves %zu bytes, gb-c %zu\n", sb_size,
               gc_size);
        return EXIT_DIVERGED;
    }
    if (d.status == GBSC_BATTERY_BYTE) {
        printf("battery differs at byte %zu of %zu: SameBoy $%02X, gb-c "
               "$%02X\n",
               d.offset, sb_size, (unsigned)d.left, (unsigned)d.right);
        return EXIT_DIVERGED;
    }
    /* gb-c writes the time passed in, or for HuC3 the time of the last
     * minute counted, up to 59 s before it (phase-10.md, D19). */
    if (footer != GBSC_FOOTER_NONE
        && (gbsc_battery_time(gc, gc_size, footer) > unix_time
            || gbsc_battery_time(gc, gc_size, footer)
                   < unix_time - (footer == GBSC_FOOTER_HUC3 ? 59u : 0u))) {
        printf("battery differs: gb-c's footer time is %" PRIu64
               ", not the %" PRIu64 " passed in\n",
               gbsc_battery_time(gc, gc_size, footer), unix_time);
        return EXIT_DIVERGED;
    }
    return 0;
}

/* Loads buffer into a fresh SameBoy and a fresh gb-c, both at power-on
 * with the boot ROM, its footer's time set to the time() of the load.
 * Returns 0, EXIT_DIVERGED if gb-c refuses it, or EXIT_USAGE. */
static int load_both(const options *o, const uint8_t *boot, size_t boot_size,
                     const uint8_t *rom, size_t rom_size, uint8_t *buffer,
                     size_t size, gbsc_footer footer, gbsc_sameboy **sb_out,
                     gbsc_gbc **gc_out)
{
    int tries;

    for (tries = 0; tries < BATTERY_LOAD_TRIES; tries++) {
        time_t before = time(NULL);
        uint64_t now = (uint64_t)before;
        gbsc_sameboy *sb =
            gbsc_sameboy_new_model(o->model, boot, boot_size, rom, rom_size);
        gbsc_gbc *gc =
            gbsc_gbc_new_model(o->model, rom, rom_size, boot, boot_size);
        int status;

        if (sb == NULL || gc == NULL) {
            gbsc_sameboy_free(sb);
            gbsc_gbc_free(gc);
            return EXIT_USAGE;
        }
        if (footer != GBSC_FOOTER_NONE)
            gbsc_battery_set_time(buffer, size, footer, now);
        gbsc_sameboy_set_from_power_on(sb);
        gbsc_sameboy_load_battery(sb, buffer, size);
        status = gbsc_gbc_load_battery(gc, buffer, size, now);
        if (status != 0) {
            printf("battery differs: gb-c cannot load it (status %d)\n",
                   status);
            gbsc_sameboy_free(sb);
            gbsc_gbc_free(gc);
            return EXIT_DIVERGED;
        }
        if (time(NULL) == before) {
            *sb_out = sb;
            *gc_out = gc;
            return 0;
        }
        gbsc_sameboy_free(sb);
        gbsc_gbc_free(gc);
    }
    fputs("sameboy-compare: time() kept moving during the load\n", stderr);
    return EXIT_USAGE;
}

/* Saves both freshly loaded cores again, before they run: each .sav must
 * be the buffer they loaded, the footer's time aside, so a load that
 * drops the RAM or the clock shows even when the ROM writes before it
 * reads. SameBoy's round trip is exact on every battery ROM of the gate
 * (measured at the independent review of D18's first step). */
static int check_round_trip(gbsc_sameboy *sb, gbsc_gbc *gc,
                            const uint8_t *loaded, size_t size,
                            gbsc_footer footer)
{
    size_t gc_size = gbsc_gbc_battery_size(gc);
    uint8_t *sb_again = malloc(size);
    uint8_t *gc_again = malloc(gc_size > 0u ? gc_size : 1u);
    uint64_t unix_time = footer != GBSC_FOOTER_NONE
                             ? gbsc_battery_time(loaded, size, footer)
                             : 0u;
    gbsc_battery_diff d;
    int rc = 0, status = 0;

    if (sb_again == NULL || gc_again == NULL) {
        rc = EXIT_USAGE;
    } else if (gbsc_sameboy_battery_size(sb) != size
               || gbsc_sameboy_save_battery(sb, sb_again, size) != 0
               || gbsc_battery_compare(loaded, size, sb_again, size, footer)
                          .status
                      != GBSC_BATTERY_SAME) {
        fputs("sameboy-compare: SameBoy does not save back the battery it "
              "loaded\n",
              stderr);
        rc = EXIT_USAGE;
    } else {
        status = gbsc_gbc_save_battery(gc, gc_again, gc_size, unix_time);
        if (status != 0) {
            printf("battery differs: gb-c cannot save the battery it loaded "
                   "(status %d)\n",
                   status);
            rc = EXIT_DIVERGED;
        }
    }
    if (rc == 0) {
        d = gbsc_battery_compare(loaded, size, gc_again, gc_size, footer);
        if (d.status == GBSC_BATTERY_SIZE) {
            printf("battery differs: gb-c saves back %zu bytes of the %zu it "
                   "loaded\n",
                   gc_size, size);
            rc = EXIT_DIVERGED;
        } else if (d.status == GBSC_BATTERY_BYTE) {
            printf("battery differs: gb-c saves back byte %zu as $%02X, "
                   "loaded $%02X\n",
                   d.offset, (unsigned)d.right, (unsigned)d.left);
            rc = EXIT_DIVERGED;
        }
    }
    free(sb_again);
    free(gc_again);
    return rc;
}

static int run_battery(const options *o)
{
    uint8_t *boot = NULL, *rom = NULL, *sb_sav = NULL, *gc_sav = NULL;
    size_t boot_size = 0, rom_size = 0, sb_size = 0, gc_size = 0;
    gbsc_sameboy *sb = NULL;
    gbsc_gbc *gc = NULL;
    gbsc_side left, right;
    gbsc_result res = {0, 0u, 0u};
    uint64_t unix_time = 0;
    gbsc_footer footer = GBSC_FOOTER_NONE;
    int rc;

    if (o->boot_rom == NULL || o->rom == NULL || o->frames == 0
        || o->max_instructions == UINT64_MAX || o->script.count > 0u) {
        fputs("sameboy-compare: battery needs --boot-rom, --rom, --frames "
              "and --max-instructions, and takes no --input\n",
              stderr);
        return EXIT_USAGE;
    }
    gbsc_sameboy_set_host_second(o->host_second);
    rc = read_file(o->boot_rom, &boot, &boot_size);
    if (rc == 0)
        rc = load_rom(o, &rom, &rom_size);
    if (rc == 0 && rom_size < 0x150u) {
        fputs("sameboy-compare: the ROM has no header\n", stderr);
        rc = EXIT_USAGE;
    }
    if (rc == 0) {
        footer = gbsc_cart_footer(rom[0x0147]);
        sb = gbsc_sameboy_new_model(o->model, boot, boot_size, rom, rom_size);
        gc = gbsc_gbc_new_model(o->model, rom, rom_size, boot, boot_size);
        if (sb == NULL) {
            fputs("sameboy-compare: cannot start SameBoy\n", stderr);
            rc = EXIT_USAGE;
        } else if (gbsc_sameboy_battery_size(sb) == 0u) {
            /* Checked first, so a test pending on gb-c's refusal below
             * still proves the cartridge has something to save. */
            fputs("sameboy-compare: SameBoy keeps no battery for this "
                  "cartridge\n",
                  stderr);
            rc = EXIT_USAGE;
        } else if (gc == NULL) {
            /* A mapper the core lacks is refused (gb_load_rom()): until
             * it lands, its battery cannot match. */
            printf("battery differs: gb-c does not start on this ROM (its "
                   "loader refuses it, or memory ran out)\n");
            rc = EXIT_DIVERGED;
        }
    }
    if (rc == 0)
        rc = run_both_frames(sb, gc, o->frames);

    /* Saving. SameBoy's footer time must be its host clock, between the
     * time() before and after the save. */
    if (rc == 0) {
        time_t before, after;

        sb_size = gbsc_sameboy_battery_size(sb);
        gc_size = gbsc_gbc_battery_size(gc);
        sb_sav = malloc(sb_size);
        gc_sav = malloc(gc_size > 0u ? gc_size : 1u);
        if (sb_sav == NULL || gc_sav == NULL)
            rc = EXIT_USAGE;
        if (rc == 0) {
            before = time(NULL);
            if (gbsc_sameboy_save_battery(sb, sb_sav, sb_size) != 0) {
                fputs("sameboy-compare: SameBoy cannot save\n", stderr);
                rc = EXIT_USAGE;
            }
            after = time(NULL);
            unix_time = (uint64_t)before;
            /* HuC3's is the time of its last minute (gb.c:868), which
             * SameBoy's accurate clock never moves (phase-10.md, M6). */
            if (rc == 0 && footer == GBSC_FOOTER_MBC3
                && (gbsc_battery_time(sb_sav, sb_size, footer)
                        < (uint64_t)before
                    || gbsc_battery_time(sb_sav, sb_size, footer)
                           > (uint64_t)after)) {
                fputs("sameboy-compare: SameBoy's footer time is not its "
                      "host clock\n",
                      stderr);
                rc = EXIT_USAGE;
            }
        }
        if (rc == 0) {
            int status = gbsc_gbc_save_battery(gc, gc_sav, gc_size, unix_time);
            if (status != 0) {
                printf("battery differs: gb-c cannot save it (status %d)\n",
                       status);
                rc = EXIT_DIVERGED;
            }
        }
        if (rc == 0 && o->rtc_width_mask && footer == GBSC_FOOTER_HUC3
            && sb_size >= GBSC_HUC3_FOOTER && gc_size >= GBSC_HUC3_FOOTER) {
            gbsc_battery_mask_huc3_clock(sb_sav, sb_size);
            gbsc_battery_mask_huc3_clock(gc_sav, gc_size);
        }
        if (rc == 0 && o->rtc_width_mask && footer == GBSC_FOOTER_MBC3) {
            gbsc_battery_mask_rtc(sb_sav, sb_size);
            if (gc_size >= GBSC_RTC_FOOTER)
                gbsc_battery_mask_rtc(gc_sav, gc_size);
        }
        if (rc == 0)
            rc = report_battery_diff(sb_sav, sb_size, gc_sav, gc_size, footer,
                                     unix_time);
    }
    gbsc_sameboy_free(sb);
    gbsc_gbc_free(gc);
    sb = NULL;
    gc = NULL;

    /* Reloading: the two buffers are equal but for the footer's time,
     * which the load sets, so loading one loads both. */
    if (rc == 0)
        rc = load_both(o, boot, boot_size, rom, rom_size, sb_sav, sb_size,
                       footer, &sb, &gc);
    if (rc == 0)
        rc = check_round_trip(sb, gc, sb_sav, sb_size, footer);
    if (rc == 0) {
        left.name = "SameBoy";
        left.ctx = sb;
        left.next = gbsc_sameboy_next;
        right.name = "gb-c";
        right.ctx = gc;
        right.next = gbsc_gbc_next;
        res =
            gbsc_compare(&left, &right, o->max_instructions, emit_line, stdout);
        if (res.status == GBSC_DIVERGED) {
            printf("battery differs: the reloaded cores diverge\n");
            rc = EXIT_DIVERGED;
        } else if (res.status != GBSC_SAME) {
            fprintf(stderr,
                    "sameboy-compare: a side failed at entry %" PRIu64 "\n",
                    res.index);
            rc = EXIT_USAGE;
        }
    }
    if (rc == 0)
        printf("no battery difference after %" PRIu64 " frames (%zu bytes); "
               "reloaded, no divergence in %" PRIu64 " instructions\n",
               o->frames, sb_size, res.index);
    gbsc_sameboy_free(sb);
    gbsc_gbc_free(gc);
    free(sb_sav);
    free(gc_sav);
    free(boot);
    free(rom);
    return rc;
}

/* --- dump ----------------------------------------------------------------- */

/* The model's name and its boot ROM's, as a dump's header writes them. */
static const char *dump_model(rt_model model)
{
    switch (model) {
    case RT_MODEL_MGB:
        return "MGB";
    case RT_MODEL_SGB:
        return "SGB (NTSC)";
    case RT_MODEL_SGB_PAL:
        return "SGB (PAL)";
    case RT_MODEL_SGB2:
        return "SGB2";
    case RT_MODEL_CGB_0:
        return "CGB-0";
    case RT_MODEL_CGB_A:
        return "CGB-A";
    case RT_MODEL_CGB_B:
        return "CGB-B";
    case RT_MODEL_CGB_C:
        return "CGB-C";
    case RT_MODEL_CGB_D:
        return "CGB-D";
    case RT_MODEL_CGB_E:
        return "CGB-E";
    case RT_MODEL_AGB_A:
        return "AGB-A";
    default:
        return "DMG-B";
    }
}

static const char *dump_boot_rom(rt_model model)
{
    switch (model) {
    case RT_MODEL_MGB:
        return "mgb_boot.bin";
    case RT_MODEL_SGB:
    case RT_MODEL_SGB_PAL:
        return "sgb_boot.bin";
    case RT_MODEL_SGB2:
        return "sgb2_boot.bin";
    case RT_MODEL_CGB_0:
        return "cgb0_boot.bin";
    case RT_MODEL_CGB_A:
    case RT_MODEL_CGB_B:
    case RT_MODEL_CGB_C:
    case RT_MODEL_CGB_D:
        return "cgb_boot.bin";
    case RT_MODEL_CGB_E:
        return "cgbE_boot.bin";
    case RT_MODEL_AGB_A:
        return "cgb_agb_boot.bin";
    default:
        return "dmg_boot.bin";
    }
}

static void write_dump(FILE *out, const gbsc_post_boot *p, uint8_t checksum,
                       rt_model model)
{
    char line[GBSC_LINE_MAX];
    unsigned i, j;

    fputs("# SameBoy's post-boot state at the $0100 handoff "
          "(docs/research/phase-1.md, D5).\n",
          out);
    fprintf(out,
            "# %s, official %s, synthetic ROM with header "
            "checksum $%02X.\n",
            dump_model(model), dump_boot_rom(model), (unsigned)checksum);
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
    if (p->cgb) {
        fputs("# The palette memories, 16 bytes a line: BGPD's, then OBPD's "
              "(docs/research/\n"
              "# phase-15.md, step 4).\n",
              out);
        for (i = 0; i < 128u; i += 16u) {
            const uint8_t *pal =
                i < 64u ? p->bg_palettes + i : p->obj_palettes + (i - 64u);

            fprintf(out, "%s %02X", i < 64u ? "BGPD" : "OBPD", i % 64u);
            for (j = 0; j < 16u; j++)
                fprintf(out, " %02X", (unsigned)pal[j]);
            fputc('\n', out);
        }
        fputs("# The VRAM DMA's addresses and blocks left, which HDMA1-HDMA4 "
              "do not read back\n"
              "# (docs/research/phase-15.md, step 5).\n",
              out);
        fprintf(out, "HDMA SRC %04X DEST %04X STEPS %02X\n",
                (unsigned)p->hdma_src, (unsigned)p->hdma_dest,
                (unsigned)p->hdma_steps);
    }
    if (p->apu[0] != '\0') {
        fputs("# APU: every field of SameBoy's APU state (GB_apu_t, "
              "Core/apu.h), caught up\n"
              "# to the handoff as an APU register read would catch it up "
              "(docs/research/\n"
              "# phase-8.md, D15). Values in hexadecimal.\n",
              out);
        fputs(p->apu, out);
    }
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
        sb = gbsc_sameboy_new_model(o->model, boot, boot_size, rom, rom_size);
        if (sb == NULL)
            rc = EXIT_USAGE;
        else
            gbsc_sameboy_capture_apu(sb);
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
            write_dump(out, gbsc_sameboy_post_boot(sb), rom[0x014D], o->model);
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
        && gbsc_make_hdma_rom(rom, o->synthetic) != 0
        && gbsc_make_oam_bug_rom(rom, o->synthetic) != 0
        && gbsc_make_joypad_rom(rom, o->synthetic) != 0
        && gbsc_make_stop_rom(rom, o->synthetic) != 0
        && gbsc_make_speed_rom(rom, o->synthetic) != 0
        && gbsc_make_stat_rom(rom, o->synthetic) != 0
        && gbsc_make_icd_rom(rom, o->synthetic) != 0
        && gbsc_make_sgb_rom(rom, o->synthetic) != 0
        && gbsc_make_apu_rom(rom, o->synthetic) != 0) {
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

    if (argc >= 2 && strcmp(argv[1], "link") == 0)
        return gbsc_link_main(argc, argv);
    if (parse_options(argc, argv, &o) != 0) {
        usage();
        return EXIT_USAGE;
    }
    if (o.hide_layers != 0u && strcmp(o.command, "frames") != 0) {
        fputs("sameboy-compare: --hide-layers is for frames only\n", stderr);
        return EXIT_USAGE;
    }
    if (strcmp(o.command, "compare") == 0)
        return run_compare(&o);
    if (strcmp(o.command, "frames") == 0)
        return run_frames(&o);
    if (strcmp(o.command, "picture") == 0)
        return run_picture(&o);
    if (strcmp(o.command, "audio") == 0
        && (o.model == RT_MODEL_SGB || o.model == RT_MODEL_SGB_PAL
            || o.model == RT_MODEL_SGB2)) {
        /* Neither side has its Super NES half here, which holds the
         * sound until its start ends (docs/research/phase-13.md, D20). */
        fputs("sameboy-compare: audio does not take the SGB models yet "
              "(docs/research/phase-13.md, D12)\n",
              stderr);
        return EXIT_USAGE;
    }
    if (strcmp(o.command, "battery") == 0)
        return run_battery(&o);
    if (strcmp(o.command, "audio") == 0)
        return run_audio(&o);
    if (strcmp(o.command, "dump") == 0)
        return run_dump(&o);
    if (strcmp(o.command, "make-rom") == 0)
        return run_make_rom(&o);
    usage();
    return EXIT_USAGE;
}
