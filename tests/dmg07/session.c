/*
 * dmg07-session: the save state of a session of up to four consoles on one
 * adapter (docs/research/phase-17.md, D8 and its gate).
 *
 *   dmg07-session DIR FRAMES EVERY MODEL|-...
 *
 * Writes the synthetic ROM (adapter_rom.h) into DIR as console-1.gb and on,
 * one for each MODEL, with a wait of its own before the program starts so
 * that they are not in step; "-" leaves a port empty. All are switched on
 * and plugged in together, as gb-headless --adapter does, and the session
 * runs until a frame of each console's own has ended with FRAMES frames'
 * clocks run, as gb-headless ends it. It runs twice: never cut, and cut by
 * a state after every EVERY instructions of the session. Each prints the
 * clocks each console ran and "state-sha256: ", the digest of the
 * session's state at the end, as gb-headless prints them.
 *
 * Exit status: 0; 1 when the two runs differ, a phase of the protocol was
 * never cut or no cut fell with a byte in flight; 2 for an error.
 */
#include "adapter_rom.h"
#include "bench.h"
#include "model.h"
#include "rom.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORTS  GB_DMG07_PORTS
#define PHASES 4u

typedef struct plan {
    gb_model model[PORTS];
    int there[PORTS];
    uint8_t rom[PORTS][GBSC_ROM_SIZE];
    uint64_t budget;
} plan;

typedef struct outcome {
    unsigned long clocks[PORTS];
    char digest[65];
    unsigned long bytes;
    unsigned long cuts, in_flight, in_phase[PHASES];
} outcome;

static void on_vblank(void *user)
{
    *(int *)user = 1;
}

/* Cuts the session and counts where the cut fell. */
static void cut(bench *b, outcome *o)
{
    static const uint8_t pattern[] = {0xA5, 0x00, 0x5A, 0xFF};

    o->in_flight += b->hub.bit != 0u ? 1u : 0u;
    o->in_phase[b->hub.phase]++;
    bench_cut(b, pattern[o->cuts++ % sizeof pattern]);
}

/* Runs the session, cut after every so many instructions, or never. */
static int run(const plan *p, unsigned long every, outcome *o)
{
    int ended[PORTS] = {0}, over[PORTS] = {0};
    gb_callbacks callbacks[PORTS];
    unsigned long turns = 0;
    unsigned port, left = 0;
    uint8_t *state;
    bench b;

    memset(o, 0, sizeof *o);
    memset(callbacks, 0, sizeof callbacks);
    bench_init(&b);
    for (port = 0; port < PORTS; port++) {
        if (!p->there[port])
            continue;
        bench_plug(&b, port, p->model[port], p->rom[port], GBSC_ROM_SIZE, 0u);
        callbacks[port].user = &ended[port];
        callbacks[port].vblank = on_vblank;
        gb_set_callbacks(b.gb[port], &callbacks[port]);
        left++;
    }
    while (left > 0u) {
        port = gb_dmg07_next(&b.hub);
        (void)gb_dmg07_step(&b.hub);
        if (ended[port] && !over[port]
            && gb_clock_count(b.gb[port]) >= p->budget) {
            o->clocks[port] = (unsigned long)gb_clock_count(b.gb[port]);
            over[port] = 1;
            left--;
        }
        ended[port] = 0;
        if (every != 0u && left > 0u && ++turns % every == 0u)
            cut(&b, o);
    }
    o->bytes = (unsigned long)bench_state_size(&b);
    state = malloc(o->bytes);
    if (state == NULL)
        return 0;
    bench_save(&b, state);
    sha256_hex(state, o->bytes, o->digest);
    free(state);
    bench_free(&b);
    return 1;
}

static void print(const plan *p, const outcome *o)
{
    unsigned port;

    for (port = 0; port < PORTS; port++) {
        if (p->there[port])
            printf("console %u\nran %lu clocks (%lu frames)\n", port + 1u,
                   o->clocks[port], o->clocks[port] / GB_CLOCKS_PER_FRAME);
    }
    printf("state-sha256: %s (%lu bytes)\n", o->digest, o->bytes);
}

static int write_rom(const char *dir, unsigned port, const uint8_t *rom)
{
    char path[4096];
    FILE *file;
    int ok;

    if ((size_t)snprintf(path, sizeof path, "%s/console-%u.gb", dir, port + 1u)
        >= sizeof path)
        return 0;
    file = fopen(path, "wb");
    if (file == NULL)
        return 0;
    ok = fwrite(rom, 1, GBSC_ROM_SIZE, file) == GBSC_ROM_SIZE;
    return fclose(file) == 0 && ok;
}

int main(int argc, char **argv)
{
    /* Two rounds and more in a second; the third console asks for the
     * transmission and the first for the ping. */
    static const adapter_rom_settings settings = {0x20, 3, 6, 5, 3, 1};
    static plan p;
    static outcome whole, parts;
    unsigned long frames, every;
    unsigned port, phase;

    if (argc < 5 || argc > 4 + (int)PORTS) {
        fputs("usage: dmg07-session DIR FRAMES EVERY MODEL|-...\n", stderr);
        return 2;
    }
    frames = strtoul(argv[2], NULL, 10);
    every = strtoul(argv[3], NULL, 10);
    p.budget = (uint64_t)frames * GB_CLOCKS_PER_FRAME;
    for (port = 0; port + 4u < (unsigned)argc; port++) {
        const char *name = argv[port + 4u];
        rt_model model = rt_model_parse(name);

        if (strcmp(name, "-") == 0)
            continue;
        if (model == RT_MODEL_NONE || frames == 0u || every == 0u) {
            fprintf(stderr, "dmg07-session: bad argument near %s\n", name);
            return 2;
        }
        p.there[port] = 1;
        p.model[port] = (gb_model)rt_model_core(model);
        adapter_rom_make(p.rom[port], &settings);
        adapter_rom_wait(p.rom[port], (uint16_t)(100u + 1009u * port));
        if (!write_rom(argv[1], port, p.rom[port])) {
            fprintf(stderr, "dmg07-session: cannot write into %s\n", argv[1]);
            return 2;
        }
    }
    if (!run(&p, 0u, &whole) || !run(&p, every, &parts))
        return 2;
    print(&p, &whole);
    printf("cut %lu times, %lu with a byte in flight\n", parts.cuts,
           parts.in_flight);
    if (memcmp(whole.clocks, parts.clocks, sizeof whole.clocks) != 0
        || strcmp(whole.digest, parts.digest) != 0) {
        printf("the session cut by states is another:\n");
        print(&p, &parts);
        return 1;
    }
    for (phase = 0; phase < PHASES; phase++) {
        if (parts.in_phase[phase] == 0u) {
            printf("no cut fell in phase %u\n", phase);
            return 1;
        }
    }
    return parts.in_flight != 0u ? 0 : 1;
}
