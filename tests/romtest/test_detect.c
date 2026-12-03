/*
 * Unit tests for the verdict detectors and stop conditions of gb-romtest
 * (tools/gb-romtest/detect.c; docs/research/phase-1.md, D1 and D2). Every
 * detector gets synthetic inputs that must yield pass and inputs that must
 * yield fail (docs/ROADMAP.md, phase 1 gate).
 */
#include "detect.h"
#include "gbt.h"

#include <string.h>

/* --- serial ------------------------------------------------------------------ */

static void push_text(rt_serial *s, const char *text)
{
    while (*text != '\0')
        rt_serial_push(s, (uint8_t)*text++);
}

/* Blargg's shell: "Passed" from tests_passed, "Failed" or "Failed #n" from
 * exit (common/testing.s, common/runtime.s). */
static void test_serial(gbt_ctx *t)
{
    static rt_serial s;
    unsigned long i;

    rt_serial_init(&s);
    push_text(&s, "01-special\n\n\n");
    GBT_CHECK(t, !s.finished);
    GBT_CHECK(t, rt_serial_verdict(&s) == RT_FAIL);
    push_text(&s, "Passed");
    GBT_CHECK(t, s.finished);
    GBT_CHECK(t, rt_serial_verdict(&s) == RT_PASS);

    rt_serial_init(&s);
    push_text(&s, "cpu_instrs\n\n01:ok  02:ok  03:ok\n\nPassed all tests\n");
    GBT_CHECK(t, s.finished);
    GBT_CHECK(t, rt_serial_verdict(&s) == RT_PASS);

    rt_serial_init(&s);
    push_text(&s, "02-interrupts\n\n\nEI\nFailed #2\n");
    GBT_CHECK(t, s.finished);
    GBT_CHECK(t, rt_serial_verdict(&s) == RT_FAIL);

    /* "Failed" wins over an earlier "Passed" in the same text. */
    rt_serial_init(&s);
    push_text(&s, "Passed\nFailed\n");
    GBT_CHECK(t, rt_serial_verdict(&s) == RT_FAIL);

    /* No output at all, and output without a result word. */
    rt_serial_init(&s);
    GBT_CHECK(t, !s.finished);
    GBT_CHECK(t, rt_serial_verdict(&s) == RT_FAIL);
    push_text(&s, "Pass");
    GBT_CHECK(t, !s.finished);
    GBT_CHECK(t, rt_serial_verdict(&s) == RT_FAIL);

    /* A NUL byte in the stream does not hide what follows it. */
    rt_serial_init(&s);
    rt_serial_push(&s, 0x00u);
    push_text(&s, "Passed");
    GBT_CHECK(t, s.finished);
    GBT_CHECK(t, rt_serial_verdict(&s) == RT_PASS);

    /* Beyond the capacity bytes are counted, not stored. */
    rt_serial_init(&s);
    for (i = 0; i < RT_SERIAL_CAPACITY + 10u; i++)
        rt_serial_push(&s, (uint8_t)'.');
    GBT_CHECK(t, s.len == RT_SERIAL_CAPACITY);
    GBT_CHECK(t, s.dropped == 10u);
    GBT_CHECK(t, s.text[RT_SERIAL_CAPACITY] == '\0');
}

/* --- mooneye-registers ---------------------------------------------------------- */

static void test_mooneye_registers(gbt_ctx *t)
{
    gb_cpu_regs r;
    uint8_t *field[6];
    unsigned i;

    memset(&r, 0, sizeof r);
    r.b = 3; r.c = 5; r.d = 8; r.e = 13; r.h = 21; r.l = 34;
    GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_PASS);

    /* Each register one off: fail. A and F are not part of the protocol. */
    field[0] = &r.b; field[1] = &r.c; field[2] = &r.d;
    field[3] = &r.e; field[4] = &r.h; field[5] = &r.l;
    for (i = 0; i < 6u; i++) {
        (*field[i])++;
        GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_FAIL);
        (*field[i])--;
    }
    r.a = 0x42; r.f = 0xF0;
    GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_PASS);

    /* Mooneye's fail pattern, and a core that never set anything. */
    r.b = r.c = r.d = r.e = r.h = r.l = 0x42;
    GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_FAIL);
    memset(&r, 0, sizeof r);
    GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_FAIL);
}

/* --- memory-byte ------------------------------------------------------------------ */

static uint8_t memory[0x10000];

static uint8_t read_flat(const void *m, uint16_t addr)
{
    return ((const uint8_t *)m)[addr];
}

/* Blargg's protocol: $A001-$A003 = $DE $B0 $61, $A000 = $80 while
 * running, then the result code, $00 meaning pass (mem_timing-2 and
 * oam_bug readme.txt, "Output to memory"). */
static void blargg_spec(rt_memory_spec *spec)
{
    memset(spec, 0, sizeof *spec);
    spec->address = 0xA000u;
    spec->pass = 0x00u;
    spec->has_running = 1;
    spec->running = 0x80u;
    spec->signature_address = 0xA001u;
    spec->signature_len = 3;
    spec->signature[0] = 0xDE;
    spec->signature[1] = 0xB0;
    spec->signature[2] = 0x61;
}

static void test_memory_byte_with_signature(gbt_ctx *t)
{
    rt_memory_spec spec;

    blargg_spec(&spec);

    /* Uninitialised RAM that happens to hold the pass value: the missing
     * signature keeps it from being trusted. */
    memset(memory, 0, sizeof memory);
    GBT_CHECK(t, !rt_memory_finished(&spec, read_flat, memory));
    GBT_CHECK(t, rt_memory_verdict(&spec, read_flat, memory) == RT_FAIL);

    /* Two of the three signature bytes are not enough. */
    memory[0xA001] = 0xDE;
    memory[0xA002] = 0xB0;
    GBT_CHECK(t, !rt_memory_finished(&spec, read_flat, memory));
    GBT_CHECK(t, rt_memory_verdict(&spec, read_flat, memory) == RT_FAIL);
    memory[0xA003] = 0x61;

    memory[0xA000] = 0x80; /* running */
    GBT_CHECK(t, !rt_memory_finished(&spec, read_flat, memory));
    GBT_CHECK(t, rt_memory_verdict(&spec, read_flat, memory) == RT_FAIL);

    memory[0xA000] = 0x00; /* passed */
    GBT_CHECK(t, rt_memory_finished(&spec, read_flat, memory));
    GBT_CHECK(t, rt_memory_verdict(&spec, read_flat, memory) == RT_PASS);

    memory[0xA000] = 0x01; /* failed: any other value finishes and fails */
    GBT_CHECK(t, rt_memory_finished(&spec, read_flat, memory));
    GBT_CHECK(t, rt_memory_verdict(&spec, read_flat, memory) == RT_FAIL);
}

/* Declared fail values: only pass and those values finish the test. Shape
 * of the docboy suite's result byte (1 pass, 2 fail; to be confirmed
 * upstream, docs/research/phase-1.md, open questions). */
static void test_memory_byte_with_fail_values(gbt_ctx *t)
{
    rt_memory_spec spec;

    memset(&spec, 0, sizeof spec);
    spec.address = 0xFFF0u;
    spec.pass = 1;
    spec.fail_count = 1;
    spec.fail[0] = 2;

    memset(memory, 0, sizeof memory);
    GBT_CHECK(t, !rt_memory_finished(&spec, read_flat, memory));
    memory[0xFFF0] = 3;
    GBT_CHECK(t, !rt_memory_finished(&spec, read_flat, memory));
    GBT_CHECK(t, rt_memory_verdict(&spec, read_flat, memory) == RT_FAIL);
    memory[0xFFF0] = 2;
    GBT_CHECK(t, rt_memory_finished(&spec, read_flat, memory));
    GBT_CHECK(t, rt_memory_verdict(&spec, read_flat, memory) == RT_FAIL);
    memory[0xFFF0] = 1;
    GBT_CHECK(t, rt_memory_finished(&spec, read_flat, memory));
    GBT_CHECK(t, rt_memory_verdict(&spec, read_flat, memory) == RT_PASS);
}

/* --- framebuffer --------------------------------------------------------------- */

/* Pillow's convert("L"); expected values computed with Pillow itself. */
static void test_grey_matches_pillow(gbt_ctx *t)
{
    GBT_CHECK(t, rt_grey(0x00, 0x00, 0x00) == 0);
    GBT_CHECK(t, rt_grey(0xFF, 0xFF, 0xFF) == 255);
    GBT_CHECK(t, rt_grey(0xE0, 0xF8, 0xD0) == 236);
    GBT_CHECK(t, rt_grey(0x88, 0xC0, 0x70) == 166);
    GBT_CHECK(t, rt_grey(0x34, 0x68, 0x56) == 86);
    GBT_CHECK(t, rt_grey(0x08, 0x18, 0x20) == 20);
    GBT_CHECK(t, rt_grey(0xFF, 0x00, 0x00) == 76);
}

static uint8_t rgba[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT * 4u];
static uint8_t shades[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
static gb_pixel framebuffer[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];

static const uint32_t greys[4] = { 0xFFFFFFu, 0xAAAAAAu, 0x555555u,
                                   0x000000u };

static void fill_rgba(uint8_t r, uint8_t g, uint8_t b)
{
    size_t i;

    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++) {
        rgba[4u * i] = r;
        rgba[4u * i + 1u] = g;
        rgba[4u * i + 2u] = b;
        rgba[4u * i + 3u] = 255;
    }
}

static void test_reference_mapping(gbt_ctx *t)
{
    char err[160];

    /* Each declared colour maps to its shade. */
    fill_rgba(0xAA, 0xAA, 0xAA);
    rgba[0] = rgba[1] = rgba[2] = 0x00;
    GBT_CHECK(t, rt_reference_to_shades(rgba, GB_SCREEN_WIDTH,
                                        GB_SCREEN_HEIGHT, greys, shades, err,
                                        sizeof err));
    GBT_CHECK(t, shades[0] == 3 && shades[1] == 1);

    /* A screenshot in other colours maps to the nearest shade within 50
     * grey levels: 0xD0 is 43 from 0xFF and 39 from 0xAA. */
    fill_rgba(0xD0, 0xD0, 0xD0);
    GBT_CHECK(t, rt_reference_to_shades(rgba, GB_SCREEN_WIDTH,
                                        GB_SCREEN_HEIGHT, greys, shades, err,
                                        sizeof err));
    GBT_CHECK(t, shades[0] == 1);

    /* Further than 50 from every shade: configuration error. */
    {
        static const uint32_t far[4] = { 0x000000u, 0x101010u, 0x202020u,
                                         0x303030u };
        fill_rgba(0xFF, 0xFF, 0xFF);
        GBT_CHECK(t, !rt_reference_to_shades(rgba, GB_SCREEN_WIDTH,
                                             GB_SCREEN_HEIGHT, far, shades,
                                             err, sizeof err));
        GBT_CHECK(t, strstr(err, "further than 50") != NULL);
    }

    /* Equally near two shades: ambiguous, configuration error. */
    {
        static const uint32_t tie[4] = { 0x000000u, 0x404040u, 0x808080u,
                                         0xC0C0C0u };
        fill_rgba(0x60, 0x60, 0x60);
        GBT_CHECK(t, !rt_reference_to_shades(rgba, GB_SCREEN_WIDTH,
                                             GB_SCREEN_HEIGHT, tie, shades,
                                             err, sizeof err));
        GBT_CHECK(t, strstr(err, "equally near") != NULL);
    }

    /* Only 160x144 references. */
    fill_rgba(0xFF, 0xFF, 0xFF);
    GBT_CHECK(t, !rt_reference_to_shades(rgba, GB_SCREEN_WIDTH - 1u,
                                         GB_SCREEN_HEIGHT, greys, shades,
                                         err, sizeof err));
}

static void test_framebuffer_compare(gbt_ctx *t)
{
    rt_framebuffer_diff diff;
    size_t i, n = (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT;

    for (i = 0; i < n; i++) {
        shades[i] = (uint8_t)(i % 4u);
        framebuffer[i] = (gb_pixel)(i % 4u);
    }
    GBT_CHECK(t, rt_framebuffer_verdict(framebuffer, shades, &diff) == RT_PASS);
    GBT_CHECK(t, diff.mismatches == 0);

    /* One pixel off. */
    framebuffer[GB_SCREEN_WIDTH * 7u + 5u] ^= 1u;
    GBT_CHECK(t, rt_framebuffer_verdict(framebuffer, shades, &diff) == RT_FAIL);
    GBT_CHECK(t, diff.mismatches == 1);
    GBT_CHECK(t, diff.x == 5u && diff.y == 7u);
    framebuffer[GB_SCREEN_WIDTH * 7u + 5u] ^= 1u;

    /* A pixel the core never wrote never matches, whatever the shade. */
    framebuffer[0] = RT_UNWRITTEN_PIXEL;
    GBT_CHECK(t, rt_framebuffer_verdict(framebuffer, shades, NULL) == RT_FAIL);
}

/* --- Last complete frame (docs/research/phase-4.md, D3) ------------------------ */

static int frame_is(const gb_pixel *frame, size_t from, size_t to,
                    gb_pixel value)
{
    size_t i;

    for (i = from; i < to; i++)
        if (frame[i] != value)
            return 0;
    return 1;
}

static void test_last_complete_frame(gbt_ctx *t)
{
    static rt_frames frames;
    size_t i, n = (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT;
    gb_pixel *drawing;

    /* Before the first VBlank there is no complete frame: what is judged
     * holds no pixel the core wrote, so it can never pass. */
    rt_frames_init(&frames);
    drawing = rt_frames_drawing(&frames);
    for (i = 0; i < n; i++)
        drawing[i] = 1u;
    GBT_CHECK(t, rt_frames_complete(&frames) != drawing);
    GBT_CHECK(t, frame_is(rt_frames_complete(&frames), 0, n,
                          RT_UNWRITTEN_PIXEL));

    /* VBlank: that frame is complete, and the core gets the other buffer. */
    drawing = rt_frames_vblank(&frames);
    GBT_CHECK(t, drawing == rt_frames_drawing(&frames));
    GBT_CHECK(t, rt_frames_complete(&frames) != drawing);
    GBT_CHECK(t, frame_is(rt_frames_complete(&frames), 0, n, 1u));

    /* LD B,B in the middle of the next frame: the half-drawn frame is not
     * judged, the last complete one is. */
    for (i = 0; i < n / 2u; i++)
        drawing[i] = 2u;
    GBT_CHECK(t, frame_is(rt_frames_complete(&frames), 0, n, 1u));

    /* The buffer lent for a new frame holds no pixel from an older one: a
     * frame the core leaves half drawn shows as unwritten pixels. */
    drawing = rt_frames_vblank(&frames);
    GBT_CHECK(t, frame_is(drawing, 0, n, RT_UNWRITTEN_PIXEL));
    GBT_CHECK(t, frame_is(rt_frames_complete(&frames), 0, n / 2u, 2u));
    GBT_CHECK(t, frame_is(rt_frames_complete(&frames), n / 2u, n,
                          RT_UNWRITTEN_PIXEL));
}

/* --- Stop signals and verdict names -------------------------------------------- */

static void test_illegal_opcodes(gbt_ctx *t)
{
    static const uint8_t illegal[11] = { 0xD3, 0xDB, 0xDD, 0xE3, 0xE4, 0xEB,
                                         0xEC, 0xED, 0xF4, 0xFC, 0xFD };
    unsigned op, count = 0, i;

    for (op = 0; op < 256u; op++)
        count += (unsigned)rt_is_illegal_opcode((uint8_t)op);
    GBT_CHECK(t, count == 11u);
    for (i = 0; i < 11u; i++)
        GBT_CHECK(t, rt_is_illegal_opcode(illegal[i]));
    GBT_CHECK(t, !rt_is_illegal_opcode(RT_OPCODE_LD_B_B));
}

/* What each fetched opcode means for the run, for each stop signal. */
static void test_opcode_events(gbt_ctx *t)
{
    /* Mooneye, AGE, SameSuite, Mealybug: LD B,B stops; $ED is illegal. */
    GBT_CHECK(t, rt_opcode_event(RT_OPCODE_LD_B_B, RT_OPCODE_LD_B_B)
                 == RT_EVENT_STOP);
    GBT_CHECK(t, rt_opcode_event(0xEDu, RT_OPCODE_LD_B_B) == RT_EVENT_HANG);
    GBT_CHECK(t, rt_opcode_event(0x00u, RT_OPCODE_LD_B_B) == RT_EVENT_NONE);

    /* wilbertpol's Mooneye fork: $ED is the 2016 exit, not a hang, and
     * LD B,B is just a no-op. */
    GBT_CHECK(t, rt_opcode_event(RT_OPCODE_ED, RT_OPCODE_ED) == RT_EVENT_STOP);
    GBT_CHECK(t, rt_opcode_event(RT_OPCODE_LD_B_B, RT_OPCODE_ED)
                 == RT_EVENT_NONE);
    GBT_CHECK(t, rt_opcode_event(0xD3u, RT_OPCODE_ED) == RT_EVENT_HANG);

    /* No stop opcode (serial, memory-result, frame): only hangs. */
    GBT_CHECK(t, rt_opcode_event(RT_OPCODE_LD_B_B, RT_NO_STOP_OPCODE)
                 == RT_EVENT_NONE);
    GBT_CHECK(t, rt_opcode_event(RT_OPCODE_ED, RT_NO_STOP_OPCODE)
                 == RT_EVENT_HANG);
}

static void test_verdict_names(gbt_ctx *t)
{
    rt_verdict v;
    unsigned i;

    for (i = RT_PASS; i <= RT_SKIPPED; i++) {
        GBT_CHECK(t, rt_verdict_parse(rt_verdict_name((rt_verdict)i), &v));
        GBT_CHECK(t, v == (rt_verdict)i);
    }
    GBT_CHECK(t, !rt_verdict_parse("passed", &v));
}

int main(void)
{
    static const gbt_case cases[] = {
        { "serial", test_serial },
        { "mooneye_registers", test_mooneye_registers },
        { "memory_byte_with_signature", test_memory_byte_with_signature },
        { "memory_byte_with_fail_values", test_memory_byte_with_fail_values },
        { "grey_matches_pillow", test_grey_matches_pillow },
        { "reference_mapping", test_reference_mapping },
        { "framebuffer_compare", test_framebuffer_compare },
        { "last_complete_frame", test_last_complete_frame },
        { "illegal_opcodes", test_illegal_opcodes },
        { "opcode_events", test_opcode_events },
        { "verdict_names", test_verdict_names },
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
