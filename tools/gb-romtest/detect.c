/*
 * detect.c - verdict detectors and stop conditions (see detect.h).
 */
#include "detect.h"

#include <stdio.h>
#include <string.h>

static const char *const verdict_names[] = {"pass", "fail", "timeout", "hang",
                                            "skipped"};

const char *rt_verdict_name(rt_verdict v)
{
    return verdict_names[v];
}

int rt_verdict_parse(const char *name, rt_verdict *out)
{
    unsigned i;

    for (i = 0; i < sizeof verdict_names / sizeof verdict_names[0]; i++) {
        if (strcmp(name, verdict_names[i]) == 0) {
            *out = (rt_verdict)i;
            return 1;
        }
    }
    return 0;
}

int rt_is_illegal_opcode(uint8_t opcode)
{
    switch (opcode) {
    case 0xD3:
    case 0xDB:
    case 0xDD:
    case 0xE3:
    case 0xE4:
    case 0xEB:
    case 0xEC:
    case 0xED:
    case 0xF4:
    case 0xFC:
    case 0xFD:
        return 1;
    default:
        return 0;
    }
}

/* --- serial --------------------------------------------------------------- */

static int ends_with(const rt_serial *s, const char *word)
{
    size_t n = strlen(word);
    return s->len >= n && memcmp(s->text + s->len - n, word, n) == 0;
}

void rt_serial_init(rt_serial *s)
{
    s->text[0] = '\0';
    s->len = 0;
    s->dropped = 0;
    s->finished = 0;
}

void rt_serial_push(rt_serial *s, uint8_t byte)
{
    if (s->len == RT_SERIAL_CAPACITY) {
        s->dropped++;
        return;
    }
    s->text[s->len++] = (char)byte;
    s->text[s->len] = '\0';
    if (ends_with(s, "Passed") || ends_with(s, "Failed"))
        s->finished = 1;
}

/* strstr() would stop at a NUL byte the ROM may have sent. */
static int contains(const rt_serial *s, const char *word)
{
    size_t n = strlen(word), i;

    for (i = 0; i + n <= s->len; i++) {
        if (memcmp(s->text + i, word, n) == 0)
            return 1;
    }
    return 0;
}

rt_verdict rt_serial_verdict(const rt_serial *s)
{
    if (contains(s, "Failed"))
        return RT_FAIL;
    return contains(s, "Passed") ? RT_PASS : RT_FAIL;
}

/* --- mooneye-registers ---------------------------------------------------- */

rt_verdict rt_mooneye_verdict(const gb_cpu_regs *r)
{
    return r->b == 3u && r->c == 5u && r->d == 8u && r->e == 13u && r->h == 21u
                   && r->l == 34u
               ? RT_PASS
               : RT_FAIL;
}

/* --- memory-byte ---------------------------------------------------------- */

static int signature_present(const rt_memory_spec *spec, rt_read_fn read,
                             const void *memory)
{
    size_t i;

    for (i = 0; i < spec->signature_len; i++) {
        uint16_t addr = (uint16_t)((spec->signature_address + i) & 0xFFFFu);
        if (read(memory, addr) != spec->signature[i])
            return 0;
    }
    return 1;
}

static int is_fail_value(const rt_memory_spec *spec, uint8_t value)
{
    size_t i;

    for (i = 0; i < spec->fail_count; i++) {
        if (spec->fail[i] == value)
            return 1;
    }
    return 0;
}

int rt_memory_finished(const rt_memory_spec *spec, rt_read_fn read,
                       const void *memory)
{
    uint8_t value;

    if (!signature_present(spec, read, memory))
        return 0;
    value = read(memory, spec->address);
    if (value == spec->pass)
        return 1;
    if (spec->fail_count > 0)
        return is_fail_value(spec, value);
    return !(spec->has_running && value == spec->running);
}

rt_verdict rt_memory_verdict(const rt_memory_spec *spec, rt_read_fn read,
                             const void *memory)
{
    if (!signature_present(spec, read, memory))
        return RT_FAIL;
    return read(memory, spec->address) == spec->pass ? RT_PASS : RT_FAIL;
}

/* --- framebuffer ---------------------------------------------------------- */

uint8_t rt_grey(uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t l = (uint32_t)r * 19595u + (uint32_t)g * 38470u
                 + (uint32_t)b * 7471u + 0x8000u;
    return (uint8_t)(l >> 16);
}

static unsigned distance(unsigned a, unsigned b)
{
    return a > b ? a - b : b - a;
}

int rt_reference_to_shades(const uint8_t *rgba, uint32_t width, uint32_t height,
                           const uint32_t palette[4],
                           uint8_t shades[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT],
                           char *err, size_t errlen)
{
    uint8_t grey[4];
    size_t i;
    unsigned s;

    if (width != GB_SCREEN_WIDTH || height != GB_SCREEN_HEIGHT) {
        snprintf(err, errlen, "reference is %lux%lu, expected %ux%u",
                 (unsigned long)width, (unsigned long)height, GB_SCREEN_WIDTH,
                 GB_SCREEN_HEIGHT);
        return 0;
    }
    for (s = 0; s < 4u; s++) {
        grey[s] = rt_grey((uint8_t)(palette[s] >> 16),
                          (uint8_t)(palette[s] >> 8), (uint8_t)palette[s]);
    }

    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++) {
        const uint8_t *px = rgba + 4u * i;
        unsigned g = rt_grey(px[0], px[1], px[2]);
        unsigned best = 0, best_d = distance(g, grey[0]);
        int tie = 0;

        for (s = 1; s < 4u; s++) {
            unsigned d = distance(g, grey[s]);
            if (d < best_d) {
                best = s;
                best_d = d;
                tie = 0;
            } else if (d == best_d) {
                tie = 1;
            }
        }
        if (best_d > RT_GREY_TOLERANCE || tie) {
            snprintf(err, errlen,
                     "reference pixel (%lu,%lu) #%02X%02X%02X (grey %u) %s "
                     "of the declared palette",
                     (unsigned long)(i % GB_SCREEN_WIDTH),
                     (unsigned long)(i / GB_SCREEN_WIDTH), px[0], px[1], px[2],
                     g,
                     tie ? "is equally near two shades"
                         : "is further than 50 grey levels from every shade");
            return 0;
        }
        shades[i] = (uint8_t)best;
    }
    return 1;
}

rt_verdict rt_framebuffer_verdict(const gb_pixel *actual,
                                  const uint8_t *expected,
                                  rt_framebuffer_diff *diff)
{
    unsigned long mismatches = 0;
    size_t i;

    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++) {
        if (actual[i] == expected[i])
            continue;
        if (mismatches++ == 0 && diff != NULL) {
            diff->x = (unsigned)(i % GB_SCREEN_WIDTH);
            diff->y = (unsigned)(i / GB_SCREEN_WIDTH);
            diff->actual = actual[i];
            diff->expected = expected[i];
        }
    }
    if (diff != NULL)
        diff->mismatches = mismatches;
    return mismatches == 0 ? RT_PASS : RT_FAIL;
}

/* --- Last complete frame -------------------------------------------------- */

static void clear_frame(gb_pixel *frame)
{
    size_t i;

    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        frame[i] = RT_UNWRITTEN_PIXEL;
}

void rt_frames_init(rt_frames *f)
{
    clear_frame(f->buffers[0]);
    clear_frame(f->buffers[1]);
    f->drawing = 0;
}

gb_pixel *rt_frames_drawing(rt_frames *f)
{
    return f->buffers[f->drawing];
}

gb_pixel *rt_frames_vblank(rt_frames *f)
{
    f->drawing ^= 1u;
    clear_frame(f->buffers[f->drawing]);
    return f->buffers[f->drawing];
}

const gb_pixel *rt_frames_complete(const rt_frames *f)
{
    return f->buffers[f->drawing ^ 1u];
}

/* --- Opcode events -------------------------------------------------------- */

rt_event rt_opcode_event(uint8_t opcode, int stop_opcode)
{
    if (stop_opcode >= 0 && opcode == (unsigned)stop_opcode)
        return RT_EVENT_STOP;
    return rt_is_illegal_opcode(opcode) ? RT_EVENT_HANG : RT_EVENT_NONE;
}
