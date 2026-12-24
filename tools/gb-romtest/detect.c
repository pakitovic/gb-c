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

/* The shade nearest to a pixel's grey: 0 to 3, 4 when none is within the
 * tolerance and 5 when two are equally near. */
static unsigned nearest_shade(const uint8_t *px, const uint8_t grey[4])
{
    unsigned g = rt_grey(px[0], px[1], px[2]);
    unsigned best = 0, best_d = distance(g, grey[0]);
    unsigned s;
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
    if (tie)
        return 5u;
    return best_d > RT_GREY_TOLERANCE ? 4u : best;
}

int rt_reference_to_shades(const uint8_t *rgba, uint32_t width, uint32_t height,
                           const uint32_t palette[4],
                           uint8_t shades[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT],
                           char *err, size_t errlen)
{
    uint8_t grey[4];
    uint32_t scale = width / GB_SCREEN_WIDTH;
    uint32_t x, y, bx, by;
    unsigned s;

    if (scale == 0 || width != scale * GB_SCREEN_WIDTH
        || height != scale * GB_SCREEN_HEIGHT) {
        snprintf(err, errlen,
                 "reference is %lux%lu, expected %ux%u or a whole multiple "
                 "of it",
                 (unsigned long)width, (unsigned long)height, GB_SCREEN_WIDTH,
                 GB_SCREEN_HEIGHT);
        return 0;
    }
    for (s = 0; s < 4u; s++) {
        grey[s] = rt_grey((uint8_t)(palette[s] >> 16),
                          (uint8_t)(palette[s] >> 8), (uint8_t)palette[s]);
    }

    for (y = 0; y < GB_SCREEN_HEIGHT; y++) {
        for (x = 0; x < GB_SCREEN_WIDTH; x++) {
            const uint8_t *px =
                rgba + 4u * ((size_t)y * scale * width + (size_t)x * scale);
            unsigned shade = nearest_shade(px, grey);

            if (shade > 3u) {
                snprintf(err, errlen,
                         "reference pixel (%lu,%lu) #%02X%02X%02X (grey %u) "
                         "%s of the declared palette",
                         (unsigned long)x, (unsigned long)y, px[0], px[1],
                         px[2], (unsigned)rt_grey(px[0], px[1], px[2]),
                         shade == 5u
                             ? "is equally near two shades"
                             : "is further than 50 grey levels from every "
                               "shade");
                return 0;
            }
            for (by = 0; by < scale; by++) {
                for (bx = 0; bx < scale; bx++) {
                    if (nearest_shade(px + 4u * ((size_t)by * width + bx), grey)
                        != shade) {
                        snprintf(err, errlen,
                                 "reference pixel (%lu,%lu) holds more than "
                                 "one shade in its %lux%lu block",
                                 (unsigned long)x, (unsigned long)y,
                                 (unsigned long)scale, (unsigned long)scale);
                        return 0;
                    }
                }
            }
            shades[(size_t)y * GB_SCREEN_WIDTH + x] = (uint8_t)shade;
        }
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
        gb_pixel shade = actual[i] == GB_PIXEL_LCD_OFF ? 0u : actual[i];

        if (shade == expected[i])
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

/* --- framebuffer, in colours ---------------------------------------------- */

rt_colour_rule rt_colour_rule_parse(const char *name)
{
    if (name != NULL && strcmp(name, "replicate") == 0)
        return RT_COLOURS_REPLICATE;
    if (name != NULL && strcmp(name, "gambatte") == 0)
        return RT_COLOURS_GAMBATTE;
    return RT_COLOURS_NONE;
}

/* The 15-bit colour Gambatte's formula takes to an RGBA pixel, or 0 if
 * there is none. Green gives blue for each level of green. */
static int gambatte_colour(const uint8_t *px, uint16_t *colour)
{
    unsigned r, g;

    for (g = 0; g < 32u && 3u * g <= px[1] / 2u; g++) {
        unsigned b = px[1] / 2u - 3u * g;

        if (b >= 32u || px[1] % 2u != 0u)
            continue;
        for (r = 0; r < 32u; r++) {
            if ((13u * r + 2u * g + b) / 2u == px[0]
                && (3u * r + 2u * g + 11u * b) / 2u == px[2]) {
                *colour = (uint16_t)(r | g << 5 | b << 10);
                return 1;
            }
        }
    }
    return 0;
}

/* The 15-bit colour of one RGBA pixel, or 0 if it is not one the rule
 * gives. */
static int pixel_colour(const uint8_t *px, rt_colour_rule rule,
                        uint16_t *colour)
{
    unsigned c, result = 0;

    if (rule == RT_COLOURS_GAMBATTE)
        return gambatte_colour(px, colour);
    for (c = 0; c < 3u; c++) {
        unsigned level = px[c] >> 3;

        if ((level << 3 | level >> 2) != px[c])
            return 0;
        result |= level << (5u * c);
    }
    *colour = (uint16_t)result;
    return 1;
}

int rt_reference_to_colours(
    const uint8_t *rgba, uint32_t width, uint32_t height, rt_colour_rule rule,
    uint16_t colours[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT], char *err,
    size_t errlen)
{
    uint32_t scale = width / GB_SCREEN_WIDTH;
    uint32_t x, y, bx, by;

    if (rule != RT_COLOURS_REPLICATE && rule != RT_COLOURS_GAMBATTE) {
        snprintf(err, errlen, "no colour rule was declared");
        return 0;
    }
    if (scale == 0 || width != scale * GB_SCREEN_WIDTH
        || height != scale * GB_SCREEN_HEIGHT) {
        snprintf(err, errlen,
                 "reference is %lux%lu, expected %ux%u or a whole multiple "
                 "of it",
                 (unsigned long)width, (unsigned long)height, GB_SCREEN_WIDTH,
                 GB_SCREEN_HEIGHT);
        return 0;
    }
    for (y = 0; y < GB_SCREEN_HEIGHT; y++) {
        for (x = 0; x < GB_SCREEN_WIDTH; x++) {
            const uint8_t *px =
                rgba + 4u * ((size_t)y * scale * width + (size_t)x * scale);
            uint16_t colour;

            if (!pixel_colour(px, rule, &colour)) {
                snprintf(err, errlen,
                         "reference pixel (%lu,%lu) #%02X%02X%02X is not a "
                         "15-bit colour under the declared rule",
                         (unsigned long)x, (unsigned long)y, px[0], px[1],
                         px[2]);
                return 0;
            }
            for (by = 0; by < scale; by++) {
                for (bx = 0; bx < scale; bx++) {
                    if (memcmp(px + 4u * ((size_t)by * width + bx), px, 3u)
                        != 0) {
                        snprintf(err, errlen,
                                 "reference pixel (%lu,%lu) holds more than "
                                 "one colour in its %lux%lu block",
                                 (unsigned long)x, (unsigned long)y,
                                 (unsigned long)scale, (unsigned long)scale);
                        return 0;
                    }
                }
            }
            colours[(size_t)y * GB_SCREEN_WIDTH + x] = colour;
        }
    }
    return 1;
}

rt_verdict rt_colours_verdict(const gb_pixel *actual, const uint16_t *expected,
                              rt_colours_diff *diff)
{
    unsigned long mismatches = 0;
    size_t i;

    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++) {
        if (actual[i] == expected[i] && (actual[i] & 0x8000u) == 0u)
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

void rt_after_stop_init(rt_after_stop *a, unsigned long frames)
{
    a->frames = frames;
    a->seen = 0;
}

int rt_after_stop_signal(rt_after_stop *a)
{
    a->seen = 1;
    return a->frames == 0;
}

int rt_after_stop_vblank(rt_after_stop *a)
{
    if (!a->seen || a->frames == 0)
        return 0;
    return --a->frames == 0;
}

/* --- outaudio ------------------------------------------------------------- */

void rt_audio_mix(const uint8_t values[GB_AUDIO_WHAT_COUNT], int32_t *left,
                  int32_t *right)
{
    unsigned nr50 = values[GB_AUDIO_NR50], nr51 = values[GB_AUDIO_NR51];
    int32_t left_volume = (int32_t)((nr50 >> 4) & 7u) + 1;
    int32_t right_volume = (int32_t)(nr50 & 7u) + 1;
    unsigned ch;

    *left = 0;
    *right = 0;
    for (ch = 0; ch < 4u; ch++) {
        int32_t dac;
        if (!(values[GB_AUDIO_DACS] & (1u << ch)))
            continue;
        dac = 15 - 2 * (int32_t)(values[GB_AUDIO_CH1 + ch] & 0x0Fu);
        if (nr51 & (0x10u << ch))
            *left += dac * left_volume;
        if (nr51 & (1u << ch))
            *right += dac * right_volume;
    }
}

void rt_outaudio_init(rt_outaudio *a, uint64_t window_start,
                      uint64_t window_end)
{
    memset(a, 0, sizeof *a);
    a->window_start = window_start;
    a->window_end = window_end;
}

/* Compares the mix after every change at a->clock with the window's
 * first. */
static void outaudio_settle(rt_outaudio *a)
{
    int32_t left, right;

    if (!a->unsettled)
        return;
    a->unsettled = 0;
    if (a->clock <= a->window_start || a->clock >= a->window_end)
        return;
    rt_audio_mix(a->values, &left, &right);
    if (left != a->start_left || right != a->start_right)
        a->changed = 1;
}

/* The mix as the window opens, before any change inside it. */
static void outaudio_open(rt_outaudio *a)
{
    if (a->has_start)
        return;
    rt_audio_mix(a->values, &a->start_left, &a->start_right);
    a->has_start = 1;
}

void rt_outaudio_change(rt_outaudio *a, uint64_t clock, gb_audio_what what,
                        uint8_t value)
{
    if ((unsigned)what >= GB_AUDIO_WHAT_COUNT || clock >= a->window_end)
        return;
    if (a->unsettled && clock != a->clock)
        outaudio_settle(a);
    if (clock > a->window_start)
        outaudio_open(a);
    a->values[what] = value;
    a->clock = clock;
    a->unsettled = 1;
}

rt_verdict rt_outaudio_verdict(rt_outaudio *a, int sound)
{
    outaudio_settle(a);
    return (a->changed != 0) == (sound != 0) ? RT_PASS : RT_FAIL;
}

/* --- Gambatte's hexadecimal result ------------------------------------------
 */

/* Gambatte's font, row by row, bit 7 the leftmost pixel, a set bit black
 * (testrunner.cpp, tileFromChar(), transcribed). The test protocol's
 * glyphs, not observed results. */
/* clang-format off */
static const uint8_t hex_font[16][8] = {
    {0x00, 0x7F, 0x41, 0x41, 0x41, 0x41, 0x41, 0x7F}, /* 0 */
    {0x00, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08}, /* 1 */
    {0x00, 0x7F, 0x01, 0x01, 0x7F, 0x40, 0x40, 0x7F}, /* 2 */
    {0x00, 0x7F, 0x01, 0x01, 0x3F, 0x01, 0x01, 0x7F}, /* 3 */
    {0x00, 0x41, 0x41, 0x41, 0x7F, 0x01, 0x01, 0x01}, /* 4 */
    {0x00, 0x7F, 0x40, 0x40, 0x7E, 0x01, 0x01, 0x7E}, /* 5 */
    {0x00, 0x7F, 0x40, 0x40, 0x7F, 0x41, 0x41, 0x7F}, /* 6 */
    {0x00, 0x7F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}, /* 7 */
    {0x00, 0x3E, 0x41, 0x41, 0x3E, 0x41, 0x41, 0x3E}, /* 8 */
    {0x00, 0x7F, 0x41, 0x41, 0x7F, 0x01, 0x01, 0x7F}, /* 9 */
    {0x00, 0x08, 0x22, 0x41, 0x7F, 0x41, 0x41, 0x41}, /* A */
    {0x00, 0x7E, 0x41, 0x41, 0x7E, 0x41, 0x41, 0x7E}, /* B */
    {0x00, 0x3E, 0x41, 0x40, 0x40, 0x40, 0x41, 0x3E}, /* C */
    {0x00, 0x7E, 0x41, 0x41, 0x41, 0x41, 0x41, 0x7E}, /* D */
    {0x00, 0x7F, 0x40, 0x40, 0x7F, 0x40, 0x40, 0x7F}, /* E */
    {0x00, 0x7F, 0x40, 0x40, 0x7F, 0x40, 0x40, 0x40}, /* F */
};
/* clang-format on */

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

int rt_hex_digits_valid(const char *digits)
{
    size_t n = 0;

    while (digits[n] != '\0') {
        if (hex_digit(digits[n]) < 0)
            return 0;
        n++;
    }
    return n >= 1u && n <= RT_HEX_MAX_DIGITS;
}

rt_verdict rt_hex_verdict(const gb_pixel *frame, const char *digits,
                          int colours)
{
    const gb_pixel white = colours ? 0x7FFFu : 0u;
    const gb_pixel black = colours ? 0x0000u : 3u;
    size_t i;

    for (i = 0; digits[i] != '\0'; i++) {
        int d = hex_digit(digits[i]);
        unsigned x, y;
        if (d < 0)
            return RT_FAIL;
        for (y = 0; y < 8u; y++) {
            for (x = 0; x < 8u; x++) {
                gb_pixel want = (hex_font[d][y] & (0x80u >> x)) ? black : white;
                if (frame[y * GB_SCREEN_WIDTH + i * 8u + x] != want)
                    return RT_FAIL;
            }
        }
    }
    return RT_PASS;
}

/* --- battery-ram -----------------------------------------------------------
 */

rt_verdict rt_battery_verdict(const uint8_t *ram, size_t ram_len,
                              const uint8_t *dump, size_t dump_len,
                              rt_battery_diff *diff)
{
    rt_battery_diff d = {0, 0, 0, 0};
    size_t i;

    for (i = 0; i < dump_len; i++) {
        int actual = i < ram_len ? ram[i] : -1;

        if (actual == dump[i])
            continue;
        if (d.mismatches++ == 0u) {
            d.offset = i;
            d.actual = actual;
            d.expected = dump[i];
        }
    }
    if (diff != NULL)
        *diff = d;
    return dump_len > 0u && d.mismatches == 0u ? RT_PASS : RT_FAIL;
}
