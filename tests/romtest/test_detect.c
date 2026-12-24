/*
 * Unit tests for the verdict detectors and stop conditions of gb-romtest
 * (tools/gb-romtest/detect.c; docs/research/phase-1.md, D1 and D2). Every
 * detector gets synthetic inputs that must yield pass and inputs that must
 * yield fail (docs/ROADMAP.md, phase 1 gate).
 */
#include "detect.h"
#include "gbt.h"

#include <string.h>

/* --- serial --------------------------------------------------------------- */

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

/* --- mooneye-registers ---------------------------------------------------- */

static void test_mooneye_registers(gbt_ctx *t)
{
    gb_cpu_regs r;
    uint8_t *field[6];
    unsigned i;

    memset(&r, 0, sizeof r);
    r.b = 3;
    r.c = 5;
    r.d = 8;
    r.e = 13;
    r.h = 21;
    r.l = 34;
    GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_PASS);

    /* Each register one off: fail. A and F are not part of the protocol. */
    field[0] = &r.b;
    field[1] = &r.c;
    field[2] = &r.d;
    field[3] = &r.e;
    field[4] = &r.h;
    field[5] = &r.l;
    for (i = 0; i < 6u; i++) {
        (*field[i])++;
        GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_FAIL);
        (*field[i])--;
    }
    r.a = 0x42;
    r.f = 0xF0;
    GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_PASS);

    /* Mooneye's fail pattern, and a core that never set anything. */
    r.b = r.c = r.d = r.e = r.h = r.l = 0x42;
    GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_FAIL);
    memset(&r, 0, sizeof r);
    GBT_CHECK(t, rt_mooneye_verdict(&r) == RT_FAIL);
}

/* --- memory-byte ---------------------------------------------------------- */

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

/* --- framebuffer ---------------------------------------------------------- */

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

static const uint32_t greys[4] = {0xFFFFFFu, 0xAAAAAAu, 0x555555u, 0x000000u};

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
    GBT_CHECK(t, rt_reference_to_shades(rgba, GB_SCREEN_WIDTH, GB_SCREEN_HEIGHT,
                                        greys, shades, err, sizeof err));
    GBT_CHECK(t, shades[0] == 3 && shades[1] == 1);

    /* A screenshot in other colours maps to the nearest shade within 50
     * grey levels: 0xD0 is 43 from 0xFF and 39 from 0xAA. */
    fill_rgba(0xD0, 0xD0, 0xD0);
    GBT_CHECK(t, rt_reference_to_shades(rgba, GB_SCREEN_WIDTH, GB_SCREEN_HEIGHT,
                                        greys, shades, err, sizeof err));
    GBT_CHECK(t, shades[0] == 1);

    /* Further than 50 from every shade: configuration error. */
    {
        static const uint32_t far[4] = {0x000000u, 0x101010u, 0x202020u,
                                        0x303030u};
        fill_rgba(0xFF, 0xFF, 0xFF);
        GBT_CHECK(t, !rt_reference_to_shades(rgba, GB_SCREEN_WIDTH,
                                             GB_SCREEN_HEIGHT, far, shades, err,
                                             sizeof err));
        GBT_CHECK(t, strstr(err, "further than 50") != NULL);
    }

    /* Equally near two shades: ambiguous, configuration error. */
    {
        static const uint32_t tie[4] = {0x000000u, 0x404040u, 0x808080u,
                                        0xC0C0C0u};
        fill_rgba(0x60, 0x60, 0x60);
        GBT_CHECK(t, !rt_reference_to_shades(rgba, GB_SCREEN_WIDTH,
                                             GB_SCREEN_HEIGHT, tie, shades, err,
                                             sizeof err));
        GBT_CHECK(t, strstr(err, "equally near") != NULL);
    }

    /* Only references of the screen's size, or a whole multiple of it. */
    fill_rgba(0xFF, 0xFF, 0xFF);
    GBT_CHECK(t, !rt_reference_to_shades(rgba, GB_SCREEN_WIDTH - 1u,
                                         GB_SCREEN_HEIGHT, greys, shades, err,
                                         sizeof err));
}

/* A screenshot an emulator saved at twice the size, as nitro2k01's READMEs
 * show theirs (tests/roms/nitro2k01.cmake): each screen pixel is a 2x2
 * block of one shade. */
static uint8_t rgba2[(GB_SCREEN_WIDTH * 2u + 1u) * GB_SCREEN_HEIGHT * 2u * 4u];

static void set_rgba2(unsigned x, unsigned y, uint8_t grey)
{
    uint8_t *px = rgba2 + 4u * ((size_t)y * GB_SCREEN_WIDTH * 2u + x);

    px[0] = px[1] = px[2] = grey;
    px[3] = 255;
}

static void test_reference_scaled(gbt_ctx *t)
{
    char err[160];
    unsigned x, y;

    for (y = 0; y < GB_SCREEN_HEIGHT * 2u; y++) {
        for (x = 0; x < GB_SCREEN_WIDTH * 2u; x++)
            set_rgba2(x, y, 0xFF);
    }
    /* Screen pixel (5, 7) is the block at (10, 14). */
    set_rgba2(10, 14, 0x00);
    set_rgba2(11, 14, 0x00);
    set_rgba2(10, 15, 0x00);
    set_rgba2(11, 15, 0x00);
    memset(shades, 9, sizeof shades);
    GBT_CHECK(t, rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH * 2u,
                                        GB_SCREEN_HEIGHT * 2u, greys, shades,
                                        err, sizeof err));
    GBT_CHECK(t, shades[GB_SCREEN_WIDTH * 7u + 5u] == 3);
    GBT_CHECK(t, shades[GB_SCREEN_WIDTH * 7u + 4u] == 0);
    GBT_CHECK(t, shades[GB_SCREEN_WIDTH * 7u + 6u] == 0);
    GBT_CHECK(t, shades[GB_SCREEN_WIDTH * 6u + 5u] == 0);
    GBT_CHECK(t, shades[GB_SCREEN_WIDTH * 8u + 5u] == 0);
    GBT_CHECK(t, shades[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT - 1u] == 0);

    /* A block of two shades is a picture that was filtered or is not at a
     * whole scale: configuration error, never a guess. Each of the block's
     * other three pixels is seen. */
    set_rgba2(11, 14, 0xFF);
    GBT_CHECK(t, !rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH * 2u,
                                         GB_SCREEN_HEIGHT * 2u, greys, shades,
                                         err, sizeof err));
    GBT_CHECK(t, strstr(err, "(5,7)") != NULL);
    GBT_CHECK(t, strstr(err, "more than one shade") != NULL);
    set_rgba2(11, 14, 0x00);
    set_rgba2(10, 15, 0xFF);
    GBT_CHECK(t, !rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH * 2u,
                                         GB_SCREEN_HEIGHT * 2u, greys, shades,
                                         err, sizeof err));
    set_rgba2(10, 15, 0x00);
    set_rgba2(11, 15, 0xFF);
    GBT_CHECK(t, !rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH * 2u,
                                         GB_SCREEN_HEIGHT * 2u, greys, shades,
                                         err, sizeof err));
    set_rgba2(11, 15, 0x00);

    /* Two colours of one shade in a block are one shade: the comparison is
     * by shade (D1). */
    set_rgba2(11, 14, 0x10);
    GBT_CHECK(t, rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH * 2u,
                                        GB_SCREEN_HEIGHT * 2u, greys, shades,
                                        err, sizeof err));
    GBT_CHECK(t, shades[GB_SCREEN_WIDTH * 7u + 5u] == 3);

    /* The two axes must have the same scale, and it must be whole. */
    GBT_CHECK(t, !rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH * 2u,
                                         GB_SCREEN_HEIGHT, greys, shades, err,
                                         sizeof err));
    GBT_CHECK(t, !rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH,
                                         GB_SCREEN_HEIGHT * 2u, greys, shades,
                                         err, sizeof err));
    GBT_CHECK(t, !rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH * 2u - 1u,
                                         GB_SCREEN_HEIGHT * 2u, greys, shades,
                                         err, sizeof err));
    /* One column too many: the scale is still two and the height fits it,
     * so only the width tells. The buffer holds that picture, all white, so
     * that nothing else refuses it. */
    memset(rgba2, 0xFF, sizeof rgba2);
    GBT_CHECK(t, !rt_reference_to_shades(rgba2, GB_SCREEN_WIDTH * 2u + 1u,
                                         GB_SCREEN_HEIGHT * 2u, greys, shades,
                                         err, sizeof err));
    GBT_CHECK(t, !rt_reference_to_shades(rgba2, 0, 0, greys, shades, err,
                                         sizeof err));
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

    /* The LCD-off value is judged as shade 0, the white of every declared
     * palette, as SameBoy's grey palette repeats white in its fifth,
     * LCD-off entry (Core/display.c:8; docs/research/phase-9.md, D29);
     * against any other shade it is a mismatch. */
    framebuffer[0] = GB_PIXEL_LCD_OFF;
    GBT_CHECK(t, rt_framebuffer_verdict(framebuffer, shades, NULL) == RT_PASS);
    framebuffer[1] = GB_PIXEL_LCD_OFF;
    GBT_CHECK(t, rt_framebuffer_verdict(framebuffer, shades, &diff) == RT_FAIL);
    GBT_CHECK(t, diff.x == 1u && diff.actual == GB_PIXEL_LCD_OFF);
    framebuffer[1] = 1u;

    /* A pixel the core never wrote never matches, whatever the shade. */
    framebuffer[0] = RT_UNWRITTEN_PIXEL;
    GBT_CHECK(t, rt_framebuffer_verdict(framebuffer, shades, NULL) == RT_FAIL);
}

/* --- Last complete frame (docs/research/phase-4.md, D3) ------------------- */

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
    GBT_CHECK(t,
              frame_is(rt_frames_complete(&frames), 0, n, RT_UNWRITTEN_PIXEL));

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

/* --- Stop signals and verdict names --------------------------------------- */

static void test_illegal_opcodes(gbt_ctx *t)
{
    static const uint8_t illegal[11] = {0xD3, 0xDB, 0xDD, 0xE3, 0xE4, 0xEB,
                                        0xEC, 0xED, 0xF4, 0xFC, 0xFD};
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
    GBT_CHECK(t,
              rt_opcode_event(RT_OPCODE_LD_B_B, RT_OPCODE_ED) == RT_EVENT_NONE);
    GBT_CHECK(t, rt_opcode_event(0xD3u, RT_OPCODE_ED) == RT_EVENT_HANG);

    /* No stop opcode (serial, memory-result, frame): only hangs. */
    GBT_CHECK(t, rt_opcode_event(RT_OPCODE_LD_B_B, RT_NO_STOP_OPCODE)
                     == RT_EVENT_NONE);
    GBT_CHECK(t, rt_opcode_event(RT_OPCODE_ED, RT_NO_STOP_OPCODE)
                     == RT_EVENT_HANG);
}

/* --frames-after-stop: the run outlives its stop opcode by whole frames,
 * counted at the VBlanks that follow it. */
static void test_after_stop(gbt_ctx *t)
{
    rt_after_stop a;

    /* None asked for: the stop opcode ends the run, as it always did. */
    rt_after_stop_init(&a, 0);
    GBT_CHECK(t, !rt_after_stop_vblank(&a));
    GBT_CHECK(t, rt_after_stop_signal(&a));

    /* Two frames: VBlanks before the opcode do not count, the opcode
     * does not end the run, and the second VBlank after it does. */
    rt_after_stop_init(&a, 2);
    GBT_CHECK(t, !rt_after_stop_vblank(&a));
    GBT_CHECK(t, !rt_after_stop_vblank(&a));
    GBT_CHECK(t, !rt_after_stop_vblank(&a));
    GBT_CHECK(t, !rt_after_stop_signal(&a));
    GBT_CHECK(t, !rt_after_stop_vblank(&a));
    GBT_CHECK(t, rt_after_stop_vblank(&a));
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

/* --- outaudio ---------------------------------------------------------------
 */

/* SameBoy's DMG mix (Core/apu.c, update_sample_internal()): (15 - 2 *
 * level) * (volume + 1) per routed side while the DAC is on. */
static void test_audio_mix(gbt_ctx *t)
{
    uint8_t v[GB_AUDIO_WHAT_COUNT] = {0};
    int32_t l, r;

    rt_audio_mix(v, &l, &r);
    GBT_CHECK(t, l == 0 && r == 0);
    v[GB_AUDIO_DACS] = 0x01u; /* CH1's DAC on, routed nowhere */
    rt_audio_mix(v, &l, &r);
    GBT_CHECK(t, l == 0 && r == 0);
    v[GB_AUDIO_NR51] = 0x11u; /* CH1 left and right */
    v[GB_AUDIO_NR50] = 0x70u; /* left volume 7, right 0 */
    rt_audio_mix(v, &l, &r);
    GBT_CHECK(t, l == 15 * 8 && r == 15 * 1);
    v[GB_AUDIO_CH1] = 15;
    rt_audio_mix(v, &l, &r);
    GBT_CHECK(t, l == -15 * 8 && r == -15 * 1);
    /* CH4 routed left only; its DAC off leaves its level out. */
    v[GB_AUDIO_NR51] = 0x81u;
    v[GB_AUDIO_CH4] = 4;
    rt_audio_mix(v, &l, &r);
    GBT_CHECK(t, l == 0 && r == -15);
    v[GB_AUDIO_DACS] = 0x09u;
    rt_audio_mix(v, &l, &r);
    GBT_CHECK(t, l == 7 * 8 && r == -15);
}

static void silent_then_on(rt_outaudio *a, uint64_t at)
{
    rt_outaudio_change(a, 10, GB_AUDIO_NR50, 0x77u);
    rt_outaudio_change(a, 10, GB_AUDIO_NR51, 0xFFu);
    rt_outaudio_change(a, at, GB_AUDIO_DACS, 0x02u);
}

static void test_outaudio(gbt_ctx *t)
{
    rt_outaudio a;

    /* Nothing reported: silent. */
    rt_outaudio_init(&a, 1000, 71224);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 0) == RT_PASS);
    rt_outaudio_init(&a, 1000, 71224);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 1) == RT_FAIL);

    /* A DAC turned on before the window: constant inside it. */
    rt_outaudio_init(&a, 1000, 71224);
    silent_then_on(&a, 999);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 0) == RT_PASS);
    /* ... and at its first clock, where Gambatte's first sample of the
     * frame already holds it: constant too. */
    rt_outaudio_init(&a, 1000, 71224);
    silent_then_on(&a, 1000);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 0) == RT_PASS);
    /* At the next 2 MiHz sample: a change. */
    rt_outaudio_init(&a, 1000, 71224);
    silent_then_on(&a, 1002);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 1) == RT_PASS);
    rt_outaudio_init(&a, 1000, 71224);
    silent_then_on(&a, 1002);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 0) == RT_FAIL);
    /* The window ends where the budget does: a change at its end, as the
     * run goes on to the next VBlank, is not judged. */
    rt_outaudio_init(&a, 1000, 71224);
    silent_then_on(&a, 71224);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 0) == RT_PASS);
    rt_outaudio_init(&a, 1000, 71224);
    silent_then_on(&a, 71223);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 1) == RT_PASS);

    /* A level that changes and comes back inside the window is sound. */
    rt_outaudio_init(&a, 1000, 71224);
    silent_then_on(&a, 0);
    rt_outaudio_change(&a, 1500, GB_AUDIO_CH2, 9);
    rt_outaudio_change(&a, 1502, GB_AUDIO_CH2, 0);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 1) == RT_PASS);

    /* A level that moves while its DAC is off is not heard. */
    rt_outaudio_init(&a, 1000, 71224);
    rt_outaudio_change(&a, 10, GB_AUDIO_NR51, 0xFFu);
    rt_outaudio_change(&a, 1500, GB_AUDIO_CH3, 9);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 0) == RT_PASS);

    /* Two changes at one clock that cancel out leave it constant: CH1
     * level 0 on the left at volume 1 equals CH2 level 0 there. */
    rt_outaudio_init(&a, 1000, 71224);
    rt_outaudio_change(&a, 10, GB_AUDIO_NR51, 0x30u);
    rt_outaudio_change(&a, 10, GB_AUDIO_DACS, 0x01u);
    rt_outaudio_change(&a, 1500, GB_AUDIO_DACS, 0x02u);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 0) == RT_PASS);
    /* At two clocks they do not. */
    rt_outaudio_init(&a, 1000, 71224);
    rt_outaudio_change(&a, 10, GB_AUDIO_NR51, 0x30u);
    rt_outaudio_change(&a, 10, GB_AUDIO_DACS, 0x01u);
    rt_outaudio_change(&a, 1500, GB_AUDIO_DACS, 0x00u);
    rt_outaudio_change(&a, 1502, GB_AUDIO_DACS, 0x02u);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 1) == RT_PASS);

    /* A value out of range is ignored. */
    rt_outaudio_init(&a, 0, 70224);
    rt_outaudio_change(&a, 5, (gb_audio_what)GB_AUDIO_WHAT_COUNT, 1);
    GBT_CHECK(t, rt_outaudio_verdict(&a, 0) == RT_PASS);
}

/* --- Gambatte's hexadecimal result ------------------------------------------
 */

/* Draws Gambatte's glyph for "0" (a box) and "1" (a bar) with shades 0
 * and 3. */
static void draw_01(gb_pixel *frame)
{
    unsigned x, y;

    for (y = 0; y < 8u; y++) {
        for (x = 0; x < 8u; x++) {
            int box = y >= 1u && x >= 1u
                      && (y == 1u || y == 7u || x == 1u || x == 7u);
            frame[y * GB_SCREEN_WIDTH + x] = box ? 3 : 0;
            frame[y * GB_SCREEN_WIDTH + 8u + x] = (y >= 1u && x == 4u) ? 3 : 0;
        }
    }
}

static void test_hex(gbt_ctx *t)
{
    static gb_pixel frame[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];

    memset(frame, 0, sizeof frame);
    draw_01(frame);
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 0) == RT_PASS);
    GBT_CHECK(t, rt_hex_verdict(frame, "0", 0) == RT_PASS);
    GBT_CHECK(t, rt_hex_verdict(frame, "10", 0) == RT_FAIL);
    GBT_CHECK(t, rt_hex_verdict(frame, "00", 0) == RT_FAIL);
    /* The third tile is blank, which no glyph is. */
    GBT_CHECK(t, rt_hex_verdict(frame, "011", 0) == RT_FAIL);

    /* One pixel off, and a pixel in shade 1 or 2 instead of 0 or 3. */
    frame[1u * GB_SCREEN_WIDTH + 1u] = 0;
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 0) == RT_FAIL);
    draw_01(frame);
    frame[0] = 1;
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 0) == RT_FAIL);
    draw_01(frame);
    frame[1u * GB_SCREEN_WIDTH + 12u] = 2;
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 0) == RT_FAIL);

    /* A frame never drawn. */
    {
        size_t i;
        for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
            frame[i] = RT_UNWRITTEN_PIXEL;
    }
    GBT_CHECK(t, rt_hex_verdict(frame, "0", 0) == RT_FAIL);

    GBT_CHECK(t, rt_hex_digits_valid("F0"));
    GBT_CHECK(t, rt_hex_digits_valid("0123abcd"));
    GBT_CHECK(t, !rt_hex_digits_valid(""));
    GBT_CHECK(t, !rt_hex_digits_valid("G"));
    /* A line of the screen, enable_display/disable_display_regs's, and one
     * digit more. */
    GBT_CHECK(t, rt_hex_digits_valid("66e46666009266666666"));
    GBT_CHECK(t, !rt_hex_digits_valid("66e466660092666666660"));
}

/* On a CGB the digits are colours: $0000 on $7FFF, and nothing near
 * them; the shades' 0 and 3 do not count, nor the colours on a DMG. */
static void test_hex_in_colours(gbt_ctx *t)
{
    static gb_pixel frame[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    size_t i;

    memset(frame, 0, sizeof frame);
    draw_01(frame);
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 1) == RT_FAIL);
    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        frame[i] = frame[i] == 3u ? 0x0000u : 0x7FFFu;
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 1) == RT_PASS);
    GBT_CHECK(t, rt_hex_verdict(frame, "10", 1) == RT_FAIL);
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 0) == RT_FAIL);
    frame[0] = 0x7BFFu; /* a level of blue off white */
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 1) == RT_FAIL);
    frame[0] = 0x7FFFu;
    frame[1u * GB_SCREEN_WIDTH + 1u] = 0x0001u; /* a level of red */
    GBT_CHECK(t, rt_hex_verdict(frame, "01", 1) == RT_FAIL);
}

/* --- framebuffer, in colours (docs/research/phase-15.md, D10) ------------- */

static uint16_t colours[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];

/* A level widened as the references widen it: (X << 3) | (X >> 2). */
static uint8_t widen(unsigned level)
{
    return (uint8_t)(level << 3 | level >> 2);
}

/* A reference whose pixel i holds the 15-bit colour (i * 37) & $7FFF. */
static void fill_colour_reference(void)
{
    size_t i;

    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++) {
        unsigned c = (unsigned)(i * 37u) & 0x7FFFu;

        rgba[4u * i] = widen(c & 0x1Fu);
        rgba[4u * i + 1u] = widen(c >> 5 & 0x1Fu);
        rgba[4u * i + 2u] = widen(c >> 10);
        rgba[4u * i + 3u] = 255;
    }
}

static void test_colour_rule_names(gbt_ctx *t)
{
    GBT_CHECK(t, rt_colour_rule_parse("replicate") == RT_COLOURS_REPLICATE);
    GBT_CHECK(t, strstr(RT_COLOUR_RULE_NAMES, "replicate") != NULL);
    GBT_CHECK(t, rt_colour_rule_parse("") == RT_COLOURS_NONE);
    GBT_CHECK(t, rt_colour_rule_parse(NULL) == RT_COLOURS_NONE);
    GBT_CHECK(t, rt_colour_rule_parse("Replicate") == RT_COLOURS_NONE);
    GBT_CHECK(t, rt_colour_rule_parse("gambatte") == RT_COLOURS_GAMBATTE);
    GBT_CHECK(t, strstr(RT_COLOUR_RULE_NAMES, "gambatte") != NULL);
    GBT_CHECK(t, rt_colour_rule_parse("gambatt") == RT_COLOURS_NONE);
}

/* Each channel comes back as its 5 bits, red in the low ones (gb/gb.h,
 * gb_pixel; Pan Docs, "LCD Color Palettes (CGB only)"). */
static void test_colour_reference_mapping(gbt_ctx *t)
{
    char err[160];
    size_t i;
    unsigned long wrong = 0;

    fill_colour_reference();
    GBT_CHECK(t, rt_reference_to_colours(rgba, GB_SCREEN_WIDTH,
                                         GB_SCREEN_HEIGHT, RT_COLOURS_REPLICATE,
                                         colours, err, sizeof err));
    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        wrong += colours[i] != ((unsigned)(i * 37u) & 0x7FFFu);
    GBT_CHECK(t, wrong == 0u);

    /* The colours c-sp's how-tos give a DMG cartridge on a CGB: the
     * background's #0063C6 is red 0, green 12, blue 24, and an object's
     * #FF8484 red 31, green 16, blue 16. */
    fill_rgba(0x00, 0x63, 0xC6);
    GBT_CHECK(t, rt_reference_to_colours(rgba, GB_SCREEN_WIDTH,
                                         GB_SCREEN_HEIGHT, RT_COLOURS_REPLICATE,
                                         colours, err, sizeof err));
    GBT_CHECK(t, colours[0] == (12u << 5 | 24u << 10));
    fill_rgba(0xFF, 0x84, 0x84);
    GBT_CHECK(t, rt_reference_to_colours(rgba, GB_SCREEN_WIDTH,
                                         GB_SCREEN_HEIGHT, RT_COLOURS_REPLICATE,
                                         colours, err, sizeof err));
    GBT_CHECK(t, colours[100] == (31u | 16u << 5 | 16u << 10));
}

/* Every 15-bit colour comes back from Gambatte's formula, written here as
 * its runner writes it (test/testrunner.cpp:313), and no two share a pixel. A
 * pixel of the other rule, white but for its low bits, and one a level off are
 * not its colours. */
static void test_gambatte_colours(gbt_ctx *t)
{
    static const uint8_t bad[][3] = {
        {0xFF, 0xFF, 0xFF}, {0xF8, 0xF9, 0xF8}, {0x01, 0x00, 0x00}};
    char err[160];
    unsigned long wrong = 0;
    unsigned first, i;

    for (first = 0; first < 0x8000u; first += GB_SCREEN_WIDTH * 100u) {
        for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++) {
            unsigned c = (first + i) & 0x7FFFu;
            unsigned r = c & 0x1Fu, g = c >> 5 & 0x1Fu, b = c >> 10;

            rgba[4u * i] = (uint8_t)((r * 13u + g * 2u + b) >> 1);
            rgba[4u * i + 1u] = (uint8_t)((g * 3u + b) << 1);
            rgba[4u * i + 2u] = (uint8_t)((r * 3u + g * 2u + b * 11u) >> 1);
        }
        GBT_CHECK(t, rt_reference_to_colours(
                         rgba, GB_SCREEN_WIDTH, GB_SCREEN_HEIGHT,
                         RT_COLOURS_GAMBATTE, colours, err, sizeof err));
        for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
            wrong += colours[i] != ((first + i) & 0x7FFFu);
    }
    GBT_CHECK(t, wrong == 0u);
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        fill_rgba(bad[i][0], bad[i][1], bad[i][2]);
        GBT_CHECK(t, !rt_reference_to_colours(
                         rgba, GB_SCREEN_WIDTH, GB_SCREEN_HEIGHT,
                         RT_COLOURS_GAMBATTE, colours, err, sizeof err));
    }
}

/* What the rule cannot have given is a configuration error, never a
 * nearest colour: a DMG reference's grey #555555 or #AAAAAA, one channel
 * a level off in its low bits, no rule, or a picture of another size. */
static void test_colour_reference_errors(gbt_ctx *t)
{
    static const uint8_t bad[][3] = {
        {0x55, 0x55, 0x55}, {0xAA, 0xAA, 0xAA}, {0x01, 0x00, 0x00},
        {0x00, 0x62, 0xC6}, {0xFF, 0xFF, 0xFE},
    };
    char err[160];
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        fill_colour_reference();
        rgba[4u * 9000u] = bad[i][0];
        rgba[4u * 9000u + 1u] = bad[i][1];
        rgba[4u * 9000u + 2u] = bad[i][2];
        err[0] = '\0';
        GBT_CHECK(t, !rt_reference_to_colours(
                         rgba, GB_SCREEN_WIDTH, GB_SCREEN_HEIGHT,
                         RT_COLOURS_REPLICATE, colours, err, sizeof err));
        GBT_CHECK(t, strstr(err, "(40,56)") != NULL); /* 9000 = 56 * 160 + 40 */
    }
    fill_colour_reference();
    GBT_CHECK(t, !rt_reference_to_colours(rgba, GB_SCREEN_WIDTH,
                                          GB_SCREEN_HEIGHT, RT_COLOURS_NONE,
                                          colours, err, sizeof err));
    GBT_CHECK(t, !rt_reference_to_colours(
                     rgba, GB_SCREEN_WIDTH - 1u, GB_SCREEN_HEIGHT,
                     RT_COLOURS_REPLICATE, colours, err, sizeof err));
    GBT_CHECK(t, !rt_reference_to_colours(rgba, 0, 0, RT_COLOURS_REPLICATE,
                                          colours, err, sizeof err));
}

/* A reference at twice the size: each screen pixel is a 2x2 block of one
 * colour, and a block with two is refused. */
static void test_colour_reference_scaled(gbt_ctx *t)
{
    char err[160];
    unsigned x, y;

    for (y = 0; y < GB_SCREEN_HEIGHT * 2u; y++) {
        for (x = 0; x < GB_SCREEN_WIDTH * 2u; x++)
            set_rgba2(x, y, 0xFF);
    }
    /* Screen pixel (5, 7) is the block at (10, 14). */
    set_rgba2(10, 14, widen(8));
    set_rgba2(11, 14, widen(8));
    set_rgba2(10, 15, widen(8));
    set_rgba2(11, 15, widen(8));
    GBT_CHECK(t, rt_reference_to_colours(
                     rgba2, GB_SCREEN_WIDTH * 2u, GB_SCREEN_HEIGHT * 2u,
                     RT_COLOURS_REPLICATE, colours, err, sizeof err));
    GBT_CHECK(t,
              colours[7u * GB_SCREEN_WIDTH + 5u] == (8u | 8u << 5 | 8u << 10));
    GBT_CHECK(t, colours[7u * GB_SCREEN_WIDTH + 4u] == 0x7FFFu);
    set_rgba2(11, 15, widen(9));
    GBT_CHECK(t, !rt_reference_to_colours(
                     rgba2, GB_SCREEN_WIDTH * 2u, GB_SCREEN_HEIGHT * 2u,
                     RT_COLOURS_REPLICATE, colours, err, sizeof err));
    GBT_CHECK(t, strstr(err, "more than one colour") != NULL);
}

/* The phase's first step is done when a CGB picture equal to its
 * reference passes and one a pixel off fails (phase-15.md, D17). */
static void test_colours_compare(gbt_ctx *t)
{
    rt_colours_diff diff;
    char err[160];
    size_t i;

    fill_colour_reference();
    GBT_CHECK(t, rt_reference_to_colours(rgba, GB_SCREEN_WIDTH,
                                         GB_SCREEN_HEIGHT, RT_COLOURS_REPLICATE,
                                         colours, err, sizeof err));
    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        framebuffer[i] = (gb_pixel)((unsigned)(i * 37u) & 0x7FFFu);
    memset(&diff, 0xFF, sizeof diff);
    GBT_CHECK(t, rt_colours_verdict(framebuffer, colours, &diff) == RT_PASS);
    GBT_CHECK(t, diff.mismatches == 0u);

    /* One pixel, one level of one channel: red, green, then blue. */
    for (i = 0; i < 3u; i++) {
        size_t at = GB_SCREEN_WIDTH * 7u + 5u;
        gb_pixel was = framebuffer[at];

        framebuffer[at] ^= (gb_pixel)(1u << (5u * i));
        GBT_CHECK(t,
                  rt_colours_verdict(framebuffer, colours, &diff) == RT_FAIL);
        GBT_CHECK(t, diff.mismatches == 1u && diff.x == 5u && diff.y == 7u);
        GBT_CHECK(t, diff.actual == framebuffer[at] && diff.expected == was);
        GBT_CHECK(t, rt_colours_verdict(framebuffer, colours, NULL) == RT_FAIL);
        framebuffer[at] = was;
    }
    GBT_CHECK(t, rt_colours_verdict(framebuffer, colours, NULL) == RT_PASS);

    /* A pixel the core never wrote matches nothing, and a DMG's
     * GB_PIXEL_LCD_OFF is no white here: 4 is a colour of its own. */
    framebuffer[0] = RT_UNWRITTEN_PIXEL;
    GBT_CHECK(t, rt_colours_verdict(framebuffer, colours, &diff) == RT_FAIL);
    GBT_CHECK(t, diff.x == 0u && diff.y == 0u);
    colours[0] = 0xFFFFu; /* not even a reference that held that value */
    GBT_CHECK(t, rt_colours_verdict(framebuffer, colours, NULL) == RT_FAIL);
    colours[0] = 0x7FFFu;
    framebuffer[0] = GB_PIXEL_LCD_OFF;
    GBT_CHECK(t, rt_colours_verdict(framebuffer, colours, NULL) == RT_FAIL);
    framebuffer[0] = 0x7FFFu;
    GBT_CHECK(t, rt_colours_verdict(framebuffer, colours, NULL) == RT_PASS);
}

static void test_battery_ram(gbt_ctx *t)
{
    static const uint8_t dump[4] = {0x12u, 0x34u, 0x56u, 0x78u};
    uint8_t ram[6] = {0x12u, 0x34u, 0x56u, 0x78u, 0xFFu, 0x00u};
    rt_battery_diff diff;
    size_t i;

    /* What the RAM holds past the dump is not judged. */
    memset(&diff, 0xFF, sizeof diff);
    GBT_CHECK(t, rt_battery_verdict(ram, 6u, dump, 4u, &diff) == RT_PASS);
    GBT_CHECK(t, diff.mismatches == 0u);
    GBT_CHECK(t, rt_battery_verdict(ram, 4u, dump, 4u, NULL) == RT_PASS);

    /* Any one byte, the first and the last among them. */
    for (i = 0; i < 4u; i++) {
        ram[i] ^= 0x01u;
        GBT_CHECK(t, rt_battery_verdict(ram, 6u, dump, 4u, &diff) == RT_FAIL);
        GBT_CHECK(t, diff.mismatches == 1u && diff.offset == i);
        GBT_CHECK(t, diff.actual == ram[i] && diff.expected == dump[i]);
        GBT_CHECK(t, rt_battery_verdict(ram, 6u, dump, 4u, NULL) == RT_FAIL);
        ram[i] ^= 0x01u;
    }
    /* The first of several is the one reported. */
    ram[1] = 0u;
    ram[3] = 0u;
    GBT_CHECK(t, rt_battery_verdict(ram, 6u, dump, 4u, &diff) == RT_FAIL);
    GBT_CHECK(t, diff.mismatches == 2u && diff.offset == 1u);
    ram[1] = dump[1];
    ram[3] = dump[3];

    /* A RAM shorter than the dump, or none, as a cartridge with no
     * battery has; and a dump that checks nothing. */
    GBT_CHECK(t, rt_battery_verdict(ram, 3u, dump, 4u, &diff) == RT_FAIL);
    GBT_CHECK(t, diff.mismatches == 1u && diff.offset == 3u);
    GBT_CHECK(t, diff.actual == -1 && diff.expected == 0x78u);
    GBT_CHECK(t, rt_battery_verdict(NULL, 0u, dump, 4u, &diff) == RT_FAIL);
    GBT_CHECK(t, diff.mismatches == 4u && diff.offset == 0u);
    GBT_CHECK(t, rt_battery_verdict(ram, 6u, dump, 0u, NULL) == RT_FAIL);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"serial", test_serial},
        {"mooneye_registers", test_mooneye_registers},
        {"memory_byte_with_signature", test_memory_byte_with_signature},
        {"memory_byte_with_fail_values", test_memory_byte_with_fail_values},
        {"grey_matches_pillow", test_grey_matches_pillow},
        {"reference_mapping", test_reference_mapping},
        {"reference_scaled", test_reference_scaled},
        {"framebuffer_compare", test_framebuffer_compare},
        {"colour_rule_names", test_colour_rule_names},
        {"colour_reference_mapping", test_colour_reference_mapping},
        {"Gambatte's colours", test_gambatte_colours},
        {"colour_reference_errors", test_colour_reference_errors},
        {"colour_reference_scaled", test_colour_reference_scaled},
        {"colours_compare", test_colours_compare},
        {"last_complete_frame", test_last_complete_frame},
        {"illegal_opcodes", test_illegal_opcodes},
        {"opcode_events", test_opcode_events},
        {"after_stop", test_after_stop},
        {"verdict_names", test_verdict_names},
        {"audio_mix", test_audio_mix},
        {"outaudio", test_outaudio},
        {"hex", test_hex},
        {"Gambatte's digits on a CGB", test_hex_in_colours},
        {"battery_ram", test_battery_ram},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
