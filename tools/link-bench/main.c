/*
 * gb-link-bench: how fast one core runs, and what running several in
 * step costs (docs/research/phase-14.md, "Measurements", D7, D10).
 *
 *   gb-link-bench ROM FRAMES [BOOT_ROM|-] [WARM_FRAMES] [dmg-b|cgb-e]
 *
 * Runs FRAMES frames of emulated time of ROM on DMG-B cores, or CGB-E
 * cores for phase 15's figure (docs/research/phase-15.md, D15, D26), after
 * WARM_FRAMES frames that are not timed (to get past a title screen),
 * and prints how many times faster than a console each core ran:
 *
 *   - one core, a frame a call (gb_run_frame) and an instruction a call
 *     (gb_step), which is what stepping costs by itself;
 *   - two and four cores, a frame each in turn: cores that never meet;
 *   - two and four cores under the link's rule, where the core that is
 *     behind runs one instruction (D7; SameBoy libretro/libretro.c:
 *     1484-1492). Two are joined by the link library, its cable and its
 *     session (gb/gb_link.h), as the player's are; four follow the same
 *     rule by hand, for phase 17's adapter.
 *
 * The cores run the same ROM, which does not use the cable unless both
 * happen to: the figure is the cost of keeping them in step, which is
 * nearly all of a link's.
 * Time is the process's CPU time (clock()), so other programs do not
 * count, and the bench runs on one thread.
 *
 * Not a test: the gate's figure is read on the maintainer's machine
 * (ROADMAP, phase 14). Exit status: 0, or 2 on a usage or file error.
 */
#include "gb/gb.h"
#include "gb/gb_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_CORES 4
#define MAX_FILE  (8u * 1024u * 1024u)

static gb_core_t *cores[MAX_CORES];
static void *memory[MAX_CORES];
static gb_pixel pixels[MAX_CORES][GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
static gb_link_t cable;
static int ends[2] = {0, 1};
static gb_model model = GB_MODEL_DMG_B;

static void on_bit_start(void *user, int bit)
{
    gb_link_bit_start(&cable, (unsigned)*(const int *)user, bit);
}

static int on_bit_end(void *user)
{
    return gb_link_bit_end(&cable, (unsigned)*(const int *)user);
}

/* Two cores under the library's session, for target clocks of the
 * first. Returns the clocks it ran. */
static uint64_t run_linked(uint64_t target)
{
    uint64_t done[2] = {0u, 0u};
    gb_callbacks cb;
    int i;

    if (gb_link_init(&cable, cores[0], cores[1]) != GB_OK)
        exit(2);
    for (i = 0; i < 2; i++) {
        memset(&cb, 0, sizeof cb);
        cb.user = &ends[i];
        cb.serial_bit_start = on_bit_start;
        cb.serial_bit_end = on_bit_end;
        gb_set_callbacks(cores[i], &cb);
    }
    while (done[0] < target) {
        unsigned next = gb_link_next(&cable);

        done[next] += gb_link_step(&cable);
    }
    return done[0];
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    uint8_t *data = malloc(MAX_FILE);

    if (f == NULL || data == NULL) {
        fprintf(stderr, "gb-link-bench: cannot read %s\n", path);
        exit(2);
    }
    *size = fread(data, 1, MAX_FILE, f);
    fclose(f);
    if (*size == 0u) {
        fprintf(stderr, "gb-link-bench: %s is empty\n", path);
        exit(2);
    }
    return data;
}

/* n cores at power-on, or at the $0100 handoff with no boot ROM, each run
 * for the warm-up frames. */
static void start(int n, const uint8_t *rom, size_t rom_size,
                  const uint8_t *boot, size_t boot_size, long warm)
{
    long f;
    int i;

    for (i = 0; i < n; i++) {
        if (memory[i] == NULL)
            memory[i] = malloc(gb_core_size());
        if (memory[i] == NULL
            || gb_init(memory[i], gb_core_size(), model, &cores[i]) != GB_OK
            || (boot != NULL
                && gb_load_boot_rom(cores[i], boot, boot_size) != GB_OK)
            || gb_load_rom(cores[i], rom, rom_size) != GB_OK) {
            fputs("gb-link-bench: the core refuses the ROM or the boot ROM\n",
                  stderr);
            exit(2);
        }
        gb_set_framebuffer(cores[i], pixels[i]);
        gb_reset(cores[i]);
        for (f = 0; f < warm; f++)
            gb_run_frame(cores[i]);
    }
}

static void report(const char *what, int n, uint64_t clocks, clock_t ticks)
{
    double emulated = (double)clocks / (double)GB_CLOCK_HZ;
    double host = (double)ticks / (double)CLOCKS_PER_SEC;

    printf("%-36s %d core%s %7.1fx real time each (%.2f s for %.0f s)\n", what,
           n, n == 1 ? ": " : "s:", host > 0.0 ? emulated / host : 0.0, host,
           emulated);
}

int main(int argc, char **argv)
{
    size_t rom_size, boot_size = 0;
    uint8_t *rom, *boot = NULL;
    uint64_t target, done[MAX_CORES];
    long frames, warm = 0;
    clock_t t;
    int n, i;

    if (argc > 5 && strcmp(argv[5], "cgb-e") == 0)
        model = GB_MODEL_CGB_E;
    if (argc < 3 || argc > 6 || (frames = strtol(argv[2], NULL, 10)) <= 0
        || (argc > 5 && model == GB_MODEL_DMG_B
            && strcmp(argv[5], "dmg-b") != 0)) {
        fputs("usage: gb-link-bench ROM FRAMES [BOOT_ROM|-] [WARM_FRAMES] "
              "[dmg-b|cgb-e]\n",
              stderr);
        return 2;
    }
    rom = read_file(argv[1], &rom_size);
    if (argc > 3 && strcmp(argv[3], "-") != 0)
        boot = read_file(argv[3], &boot_size);
    if (argc > 4)
        warm = strtol(argv[4], NULL, 10);
    target = (uint64_t)frames * GB_CLOCKS_PER_FRAME;

    start(1, rom, rom_size, boot, boot_size, warm);
    t = clock();
    for (done[0] = 0; done[0] < target;)
        done[0] += gb_run_frame(cores[0]);
    report("a frame a call", 1, done[0], clock() - t);

    start(1, rom, rom_size, boot, boot_size, warm);
    t = clock();
    for (done[0] = 0; done[0] < target;)
        done[0] += gb_step(cores[0]);
    report("an instruction a call", 1, done[0], clock() - t);

    for (n = 2; n <= MAX_CORES; n += 2) {
        memset(done, 0, sizeof done);
        start(n, rom, rom_size, boot, boot_size, warm);
        t = clock();
        while (done[0] < target)
            for (i = 0; i < n; i++)
                done[i] += gb_run_frame(cores[i]);
        report("a frame each in turn (never meet)", n, done[0], clock() - t);

        /* The link's rule: the core that is behind runs one instruction,
         * the first of them when several are level. */
        memset(done, 0, sizeof done);
        start(n, rom, rom_size, boot, boot_size, warm);
        t = clock();
        if (n == 2)
            done[0] = run_linked(target);
        while (done[0] < target) {
            int behind = 0;

            for (i = 1; i < n; i++)
                if (done[i] < done[behind])
                    behind = i;
            done[behind] += gb_step(cores[behind]);
        }
        report("the one behind runs an instruction", n, done[0], clock() - t);
    }
    for (i = 0; i < MAX_CORES; i++)
        free(memory[i]);
    free(rom);
    free(boot);
    return 0;
}
