/*
 * png.c - minimal PNG decoder (see png.h).
 *
 * Format: PNG specification, third edition (W3C), sections 5 (datastream),
 * 7 (encoding the image), 9 (filtering) and 11 (chunks). Compression: zlib
 * (RFC 1950) wrapping deflate (RFC 1951). The inflater follows the
 * structure of zlib's reference decoder puff.c (Mark Adler), rewritten
 * here: canonical Huffman codes decoded bit by bit, which is slow but
 * small, and references are 160x144 pixels.
 */
#include "png.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Largest image accepted: far beyond 160x144, and small enough that every
 * size computed below fits a 32-bit size_t. */
#define PNG_MAX_DIMENSION 4096u

/* --- Errors --------------------------------------------------------------- */

typedef struct png_error {
    char *text;
    size_t size;
} png_error;

static int fail(png_error *e, const char *fmt, ...)
{
    va_list ap;

    if (e->size > 0) {
        va_start(ap, fmt);
        vsnprintf(e->text, e->size, fmt, ap);
        va_end(ap);
    }
    return 0;
}

/* --- Inflate (RFC 1951) --------------------------------------------------- */

#define MAX_BITS   15u  /* longest Huffman code, RFC 1951 3.2.7 */
#define MAX_LITLEN 288u /* literal/length symbols, fixed code included */
#define MAX_DIST   30u  /* distance symbols */

typedef struct huffman {
    uint16_t count[MAX_BITS + 1u]; /* codes of each length */
    uint16_t symbol[MAX_LITLEN];   /* symbols ordered by code */
} huffman;

typedef struct inflater {
    const uint8_t *in;
    size_t in_len;
    size_t in_pos;
    uint32_t bit_buf;
    unsigned bit_count;
    uint8_t *out;
    size_t out_len;
    size_t out_pos;
    png_error *error;
} inflater;

/* Reads n bits (n <= 13), least significant first (RFC 1951 3.1.1). */
static int get_bits(inflater *s, unsigned n, unsigned *value)
{
    uint32_t v = s->bit_buf;

    *value = 0; /* defined on every path, as GCC's flow analysis wants */
    while (s->bit_count < n) {
        if (s->in_pos == s->in_len)
            return fail(s->error, "deflate data ends early");
        v |= (uint32_t)s->in[s->in_pos++] << s->bit_count;
        s->bit_count += 8u;
    }
    *value = (unsigned)(v & ((UINT32_C(1) << n) - 1u));
    s->bit_buf = v >> n;
    s->bit_count -= n;
    return 1;
}

/* Builds the canonical code for n symbols from their code lengths (RFC 1951
 * 3.2.2). An over-subscribed set of lengths is an error; an incomplete one
 * is accepted, and reading one of its unused codes is an error later. */
static int build(inflater *s, huffman *h, const uint8_t *length, unsigned n)
{
    uint16_t offset[MAX_BITS + 1u];
    long left = 1;
    unsigned i;

    memset(h->count, 0, sizeof h->count);
    for (i = 0; i < n; i++)
        h->count[length[i]]++;
    for (i = 1; i <= MAX_BITS; i++) {
        left = 2 * left - (long)h->count[i];
        if (left < 0)
            return fail(s->error, "over-subscribed Huffman code");
    }
    offset[1] = 0;
    for (i = 1; i < MAX_BITS; i++)
        offset[i + 1u] = (uint16_t)(offset[i] + h->count[i]);
    for (i = 0; i < n; i++) {
        if (length[i] != 0)
            h->symbol[offset[length[i]]++] = (uint16_t)i;
    }
    return 1;
}

/* Decodes one symbol, reading the code one bit at a time, most significant
 * bit first (RFC 1951 3.1.1). */
static int decode(inflater *s, const huffman *h, unsigned *symbol)
{
    long code = 0, first = 0, index = 0;
    unsigned len, bit;

    *symbol = 0;
    for (len = 1; len <= MAX_BITS; len++) {
        if (!get_bits(s, 1, &bit))
            return 0;
        code |= (long)bit;
        if (code - (long)h->count[len] < first) {
            *symbol = h->symbol[index + (code - first)];
            return 1;
        }
        index += h->count[len];
        first = (first + h->count[len]) << 1;
        code <<= 1;
    }
    return fail(s->error, "invalid Huffman code");
}

static int put_byte(inflater *s, uint8_t byte)
{
    if (s->out_pos == s->out_len)
        return fail(s->error, "more image data than the header declares");
    s->out[s->out_pos++] = byte;
    return 1;
}

/* Literal/length and distance symbols to values (RFC 1951 3.2.5). */
static const uint16_t length_base[29] = {
    3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t length_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1,
                                         1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
                                         4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t dist_base[30] = {
    1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
    33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t dist_extra[30] = {0, 0, 0,  0,  1,  1,  2,  2,  3,  3,
                                       4, 4, 5,  5,  6,  6,  7,  7,  8,  8,
                                       9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static int inflate_codes(inflater *s, const huffman *litlen,
                         const huffman *dist)
{
    for (;;) {
        unsigned symbol, extra, d;
        size_t len, distance;

        if (!decode(s, litlen, &symbol))
            return 0;
        if (symbol < 256u) {
            if (!put_byte(s, (uint8_t)symbol))
                return 0;
            continue;
        }
        if (symbol == 256u)
            return 1;
        symbol -= 257u;
        if (symbol >= 29u)
            return fail(s->error, "invalid length symbol");
        if (!get_bits(s, length_extra[symbol], &extra))
            return 0;
        len = (size_t)length_base[symbol] + extra;

        if (!decode(s, dist, &d))
            return 0;
        if (d >= 30u)
            return fail(s->error, "invalid distance symbol");
        if (!get_bits(s, dist_extra[d], &extra))
            return 0;
        distance = (size_t)dist_base[d] + extra;
        if (distance > s->out_pos)
            return fail(s->error, "distance reaches before the data");
        while (len-- > 0) {
            if (!put_byte(s, s->out[s->out_pos - distance]))
                return 0;
        }
    }
}

static int inflate_stored(inflater *s)
{
    size_t len, nlen;

    /* Stored blocks start on a byte boundary (RFC 1951 3.2.4). */
    s->bit_buf = 0;
    s->bit_count = 0;
    if (s->in_len - s->in_pos < 4u)
        return fail(s->error, "deflate data ends early");
    len = (size_t)s->in[s->in_pos] | (size_t)s->in[s->in_pos + 1u] << 8;
    nlen = (size_t)s->in[s->in_pos + 2u] | (size_t)s->in[s->in_pos + 3u] << 8;
    s->in_pos += 4u;
    if (len != (~nlen & 0xFFFFu))
        return fail(s->error, "stored block length check failed");
    if (s->in_len - s->in_pos < len)
        return fail(s->error, "deflate data ends early");
    if (s->out_len - s->out_pos < len)
        return fail(s->error, "more image data than the header declares");
    memcpy(s->out + s->out_pos, s->in + s->in_pos, len);
    s->in_pos += len;
    s->out_pos += len;
    return 1;
}

static int inflate_fixed(inflater *s)
{
    uint8_t length[MAX_LITLEN];
    huffman litlen, dist;
    unsigned i;

    /* RFC 1951 3.2.6. */
    for (i = 0; i < 144u; i++)
        length[i] = 8;
    for (; i < 256u; i++)
        length[i] = 9;
    for (; i < 280u; i++)
        length[i] = 7;
    for (; i < MAX_LITLEN; i++)
        length[i] = 8;
    if (!build(s, &litlen, length, MAX_LITLEN))
        return 0;
    for (i = 0; i < MAX_DIST; i++)
        length[i] = 5;
    if (!build(s, &dist, length, MAX_DIST))
        return 0;
    return inflate_codes(s, &litlen, &dist);
}

static int inflate_dynamic(inflater *s)
{
    /* Order of the code length code lengths (RFC 1951 3.2.7). */
    static const uint8_t order[19] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                      11, 4,  12, 3, 13, 2, 14, 1, 15};
    uint8_t length[MAX_LITLEN + MAX_DIST];
    huffman lencode, litlen, dist;
    unsigned nlen, ndist, ncode, i, v;

    if (!get_bits(s, 5, &nlen) || !get_bits(s, 5, &ndist)
        || !get_bits(s, 4, &ncode))
        return 0;
    nlen += 257u;
    ndist += 1u;
    ncode += 4u;
    if (nlen > 286u || ndist > MAX_DIST)
        return fail(s->error, "too many length or distance codes");

    memset(length, 0, sizeof length);
    for (i = 0; i < ncode; i++) {
        if (!get_bits(s, 3, &v))
            return 0;
        length[order[i]] = (uint8_t)v;
    }
    if (!build(s, &lencode, length, 19))
        return 0;

    for (i = 0; i < nlen + ndist;) {
        unsigned symbol, repeat;
        uint8_t value = 0;

        if (!decode(s, &lencode, &symbol))
            return 0;
        if (symbol < 16u) {
            length[i++] = (uint8_t)symbol;
            continue;
        }
        if (symbol == 16u) {
            if (i == 0)
                return fail(s->error, "repeated code length with no previous");
            value = length[i - 1u];
            if (!get_bits(s, 2, &repeat))
                return 0;
            repeat += 3u;
        } else if (symbol == 17u) {
            if (!get_bits(s, 3, &repeat))
                return 0;
            repeat += 3u;
        } else {
            if (!get_bits(s, 7, &repeat))
                return 0;
            repeat += 11u;
        }
        if (i + repeat > nlen + ndist)
            return fail(s->error, "too many code lengths");
        while (repeat-- > 0)
            length[i++] = value;
    }
    if (length[256] == 0)
        return fail(s->error, "no end-of-block code");
    if (!build(s, &litlen, length, nlen)
        || !build(s, &dist, length + nlen, ndist))
        return 0;
    return inflate_codes(s, &litlen, &dist);
}

static uint32_t adler32(const uint8_t *data, size_t len)
{
    uint32_t a = 1, b = 0;
    size_t i;

    /* RFC 1950 8.2. */
    for (i = 0; i < len; i++) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8
           | (uint32_t)p[3];
}

/* Inflates a zlib stream (RFC 1950) into exactly out_len bytes. */
static int zlib_inflate(const uint8_t *in, size_t in_len, uint8_t *out,
                        size_t out_len, png_error *e)
{
    inflater s;
    unsigned last, type;

    if (in_len < 2u)
        return fail(e, "zlib stream too short");
    if ((in[0] & 0x0Fu) != 8u || (in[0] >> 4) > 7u
        || ((unsigned)in[0] * 256u + in[1]) % 31u != 0 || (in[1] & 0x20u) != 0)
        return fail(e, "not a deflate zlib stream without dictionary");

    s.in = in;
    s.in_len = in_len;
    s.in_pos = 2;
    s.bit_buf = 0;
    s.bit_count = 0;
    s.out = out;
    s.out_len = out_len;
    s.out_pos = 0;
    s.error = e;
    do {
        int ok;
        if (!get_bits(&s, 1, &last) || !get_bits(&s, 2, &type))
            return 0;
        if (type == 0)
            ok = inflate_stored(&s);
        else if (type == 1)
            ok = inflate_fixed(&s);
        else if (type == 2)
            ok = inflate_dynamic(&s);
        else
            ok = fail(e, "invalid deflate block type");
        if (!ok)
            return 0;
    } while (!last);

    if (s.out_pos != out_len)
        return fail(e, "less image data than the header declares");
    if (s.in_len - s.in_pos < 4u)
        return fail(e, "zlib checksum missing");
    if (be32(s.in + s.in_pos) != adler32(out, out_len))
        return fail(e, "zlib checksum mismatch");
    return 1;
}

/* --- PNG ------------------------------------------------------------------ */

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len)
{
    size_t i;
    unsigned b;

    /* PNG specification, annex D: CRC-32 with polynomial 0xEDB88320,
     * computed bit by bit; references are a few kilobytes. */
    for (i = 0; i < len; i++) {
        crc ^= data[i];
        for (b = 0; b < 8u; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

static unsigned paeth(unsigned a, unsigned b, unsigned c)
{
    /* PNG specification, 9.4: predictor closest to a + b - c. */
    long p = (long)a + (long)b - (long)c;
    long pa = labs(p - (long)a), pb = labs(p - (long)b), pc = labs(p - (long)c);

    if (pa <= pb && pa <= pc)
        return a;
    return pb <= pc ? b : c;
}

/* Reverses the row filters in place (PNG specification, section 9). raw
 * holds height rows of 1 filter byte plus stride bytes. */
static int unfilter(uint8_t *raw, uint32_t height, size_t stride, size_t bpp,
                    png_error *e)
{
    uint32_t y;

    for (y = 0; y < height; y++) {
        uint8_t *row = raw + (size_t)y * (stride + 1u) + 1u;
        const uint8_t *up = y > 0 ? row - (stride + 1u) : NULL;
        unsigned filter = row[-1];
        size_t x;

        for (x = 0; x < stride; x++) {
            unsigned a = x >= bpp ? row[x - bpp] : 0u;
            unsigned b = up != NULL ? up[x] : 0u;
            unsigned c = (up != NULL && x >= bpp) ? up[x - bpp] : 0u;
            unsigned pred;

            switch (filter) {
            case 0:
                pred = 0;
                break;
            case 1:
                pred = a;
                break;
            case 2:
                pred = b;
                break;
            case 3:
                pred = (a + b) / 2u;
                break;
            case 4:
                pred = paeth(a, b, c);
                break;
            default:
                return fail(e, "row %lu has unknown filter type %u",
                            (unsigned long)y, filter);
            }
            row[x] = (uint8_t)((row[x] + pred) & 0xFFu);
        }
    }
    return 1;
}

typedef struct png_header {
    uint32_t width, height;
    unsigned depth, color_type, channels;
} png_header;

static int read_header(const uint8_t *p, uint32_t len, png_header *h,
                       png_error *e)
{
    unsigned depth, color;

    if (len != 13u)
        return fail(e, "IHDR has length %lu", (unsigned long)len);
    h->width = be32(p);
    h->height = be32(p + 4);
    h->depth = depth = p[8];
    h->color_type = color = p[9];
    if (h->width == 0 || h->height == 0 || h->width > PNG_MAX_DIMENSION
        || h->height > PNG_MAX_DIMENSION)
        return fail(e, "unsupported size %lux%lu", (unsigned long)h->width,
                    (unsigned long)h->height);
    if (p[10] != 0 || p[11] != 0)
        return fail(e, "unknown compression or filter method");
    if (p[12] != 0)
        return fail(e, "interlaced PNGs are not supported");

    /* Allowed combinations: PNG specification, table 11.1. */
    switch (color) {
    case 0:
        h->channels = 1;
        if (depth != 1 && depth != 2 && depth != 4 && depth != 8 && depth != 16)
            break;
        return 1;
    case 3:
        h->channels = 1;
        if (depth != 1 && depth != 2 && depth != 4 && depth != 8)
            break;
        return 1;
    case 2:
    case 4:
    case 6:
        h->channels = color == 2 ? 3u : color == 4 ? 2u : 4u;
        if (depth != 8 && depth != 16)
            break;
        return 1;
    default:
        return fail(e, "unknown colour type %u", color);
    }
    return fail(e, "bit depth %u not allowed for colour type %u", depth, color);
}

/* Sample c of pixel x of a row, as stored (0 to 2^depth - 1). */
static unsigned sample(const uint8_t *row, const png_header *h, uint32_t x,
                       unsigned c)
{
    size_t index = (size_t)x * h->channels + c;

    if (h->depth == 16u)
        return (unsigned)row[2u * index] << 8 | row[2u * index + 1u];
    if (h->depth == 8u)
        return row[index];
    {
        size_t bit = index * h->depth;
        unsigned shift = 8u - h->depth - (unsigned)(bit % 8u);
        return (row[bit / 8u] >> shift) & ((1u << h->depth) - 1u);
    }
}

/* A sample scaled to 8 bits: 16-bit keeps its high byte, lower depths are
 * scaled so that the maximum maps to 255. */
static uint8_t to8(unsigned v, unsigned depth)
{
    if (depth == 16u)
        return (uint8_t)(v >> 8);
    return (uint8_t)(v * 255u / ((1u << depth) - 1u));
}

static int convert(const uint8_t *raw, const png_header *h, size_t stride,
                   const uint8_t *palette, unsigned palette_size, uint8_t *rgba,
                   png_error *e)
{
    uint32_t x, y;

    for (y = 0; y < h->height; y++) {
        const uint8_t *row = raw + (size_t)y * (stride + 1u) + 1u;
        for (x = 0; x < h->width; x++) {
            uint8_t *px = rgba + ((size_t)y * h->width + x) * 4u;
            switch (h->color_type) {
            case 0:
                px[0] = px[1] = px[2] = to8(sample(row, h, x, 0), h->depth);
                px[3] = 255;
                break;
            case 2:
                px[0] = to8(sample(row, h, x, 0), h->depth);
                px[1] = to8(sample(row, h, x, 1), h->depth);
                px[2] = to8(sample(row, h, x, 2), h->depth);
                px[3] = 255;
                break;
            case 3: {
                unsigned i = sample(row, h, x, 0);
                if (i >= palette_size)
                    return fail(e, "palette index %u out of range", i);
                px[0] = palette[3u * i];
                px[1] = palette[3u * i + 1u];
                px[2] = palette[3u * i + 2u];
                px[3] = 255;
                break;
            }
            case 4:
                px[0] = px[1] = px[2] = to8(sample(row, h, x, 0), h->depth);
                px[3] = to8(sample(row, h, x, 1), h->depth);
                break;
            default: /* 6 */
                px[0] = to8(sample(row, h, x, 0), h->depth);
                px[1] = to8(sample(row, h, x, 1), h->depth);
                px[2] = to8(sample(row, h, x, 2), h->depth);
                px[3] = to8(sample(row, h, x, 3), h->depth);
                break;
            }
        }
    }
    return 1;
}

static int decode_png(const uint8_t *data, size_t len, png_image *out,
                      png_error *e, uint8_t **idat_out, uint8_t **raw_out)
{
    static const uint8_t signature[8] = {0x89, 'P',  'N',  'G',
                                         '\r', '\n', 0x1A, '\n'};
    png_header h;
    uint8_t palette[3u * 256u];
    unsigned palette_size = 0;
    uint8_t *idat = NULL, *raw;
    size_t idat_len = 0, pos = 8, stride, raw_len;
    int have_header = 0, have_end = 0;

    memset(&h, 0, sizeof h);
    if (len < 8u || memcmp(data, signature, 8) != 0)
        return fail(e, "not a PNG file");

    /* Chunks (PNG specification, 5.3): length, type, data, CRC. */
    while (!have_end) {
        uint32_t chunk_len, crc;
        const uint8_t *type, *body;

        if (len - pos < 12u)
            return fail(e, "file ends inside a chunk");
        chunk_len = be32(data + pos);
        if (chunk_len > len - pos - 12u)
            return fail(e, "file ends inside a chunk");
        type = data + pos + 4u;
        body = type + 4;
        crc = crc32_update(0xFFFFFFFFu, type, 4u + (size_t)chunk_len)
              ^ 0xFFFFFFFFu;
        if (crc != be32(body + chunk_len))
            return fail(e, "CRC mismatch in chunk %.4s", (const char *)type);
        pos += 12u + (size_t)chunk_len;

        if (!have_header && memcmp(type, "IHDR", 4) != 0)
            return fail(e, "first chunk is not IHDR");
        if (memcmp(type, "IHDR", 4) == 0) {
            if (have_header)
                return fail(e, "more than one IHDR");
            if (!read_header(body, chunk_len, &h, e))
                return 0;
            have_header = 1;
        } else if (memcmp(type, "PLTE", 4) == 0) {
            if (chunk_len % 3u != 0 || chunk_len > sizeof palette
                || chunk_len == 0)
                return fail(e, "PLTE has length %lu", (unsigned long)chunk_len);
            memcpy(palette, body, chunk_len);
            palette_size = (unsigned)(chunk_len / 3u);
        } else if (memcmp(type, "IDAT", 4) == 0) {
            uint8_t *grown = realloc(idat, idat_len + chunk_len + 1u);
            if (grown == NULL)
                return fail(e, "out of memory");
            idat = grown;
            *idat_out = idat;
            memcpy(idat + idat_len, body, chunk_len);
            idat_len += chunk_len;
        } else if (memcmp(type, "IEND", 4) == 0) {
            have_end = 1;
        } else if ((type[0] & 0x20u) == 0) {
            /* Bit 5 of the first byte clear: a critical chunk, which a
             * decoder must understand (PNG specification, 5.4). */
            return fail(e, "unknown critical chunk %.4s", (const char *)type);
        }
    }
    if (idat == NULL)
        return fail(e, "no IDAT chunk");
    if (h.color_type == 3u && palette_size == 0)
        return fail(e, "palette image without PLTE");

    stride = ((size_t)h.width * h.channels * h.depth + 7u) / 8u;
    raw_len = (size_t)h.height * (stride + 1u);
    raw = malloc(raw_len);
    if (raw == NULL)
        return fail(e, "out of memory");
    *raw_out = raw;
    if (!zlib_inflate(idat, idat_len, raw, raw_len, e))
        return 0;
    if (!unfilter(raw, h.height, stride, (h.channels * h.depth + 7u) / 8u, e))
        return 0;

    out->rgba = malloc((size_t)h.width * h.height * 4u);
    if (out->rgba == NULL)
        return fail(e, "out of memory");
    out->width = h.width;
    out->height = h.height;
    return convert(raw, &h, stride, palette, palette_size, out->rgba, e);
}

int png_decode(const uint8_t *data, size_t len, png_image *out, char *err,
               size_t errlen)
{
    png_error e;
    uint8_t *idat = NULL, *raw = NULL;
    int ok;

    e.text = err;
    e.size = errlen;
    if (errlen > 0)
        err[0] = '\0';
    out->width = 0;
    out->height = 0;
    out->rgba = NULL;
    ok = decode_png(data, len, out, &e, &idat, &raw);
    free(idat);
    free(raw);
    if (!ok)
        png_free(out);
    return ok;
}

void png_free(png_image *image)
{
    free(image->rgba);
    image->rgba = NULL;
    image->width = 0;
    image->height = 0;
}
