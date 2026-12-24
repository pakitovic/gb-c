#!/usr/bin/env python3
"""Writes the fixtures of tests/romtest: the PNG files (test_png.c) and a
battery RAM dump.

Not part of the build: the fixtures are committed, and this script records
how they were made. The PNG files are written by hand (struct + zlib)
instead of with an imaging library, so that every row filter, every colour
type and bit depth and the three deflate block kinds are each present on
purpose. Run it from this directory with any Python 3:

    python3 make_fixtures.py

The pixel patterns are recomputed by test_png.c; keep both in step.
"""
import struct
import zlib

W, H = 13, 11  # odd sizes: rows that end inside a byte at low depths


def sample(x, y, c, depth):
    if depth == 16:
        return (x * 1031 + y * 4099 + c * 257 + x * y * 31) & 0xFFFF
    return (x * 7 + y * 13 + c * 5 + x * y) % (1 << depth)


def palette_entry(i):
    return ((i * 37) & 255, (i * 71) & 255, (i * 113) & 255)


def chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(
        ">I", zlib.crc32(body) & 0xFFFFFFFF)


def pack_row(values, depth):
    if depth == 16:
        return b"".join(struct.pack(">H", v) for v in values)
    if depth == 8:
        return bytes(values)
    out, acc, bits = bytearray(), 0, 0
    for v in values:
        acc = (acc << depth) | v
        bits += depth
        if bits == 8:
            out.append(acc)
            acc, bits = 0, 0
    if bits:
        out.append(acc << (8 - bits))
    return bytes(out)


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def filter_row(kind, row, prev, bpp):
    out = bytearray()
    for i, v in enumerate(row):
        a = row[i - bpp] if i >= bpp else 0
        b = prev[i] if prev is not None else 0
        c = prev[i - bpp] if prev is not None and i >= bpp else 0
        pred = [0, a, b, (a + b) // 2, paeth(a, b, c)][kind]
        out.append((v - pred) & 0xFF)
    return bytes([kind]) + bytes(out)


def write_png(path, width, height, color_type, depth, rows, palette=None,
              level=9, strategy=zlib.Z_DEFAULT_STRATEGY, extra=b""):
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    bpp = max(1, channels * depth // 8)
    raw, prev = bytearray(), None
    for y, row in enumerate(rows):
        raw += filter_row(y % 5, row, prev, bpp)
        prev = row
    comp = zlib.compressobj(level, zlib.DEFLATED, 15, 9, strategy)
    data = comp.compress(bytes(raw)) + comp.flush()
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, depth,
                                      color_type, 0, 0, 0))
    png += extra
    if palette is not None:
        png += chunk(b"PLTE", b"".join(bytes(e) for e in palette))
    # Two IDAT chunks: the stream may be split anywhere.
    half = len(data) // 2
    png += chunk(b"IDAT", data[:half]) + chunk(b"IDAT", data[half:])
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def pattern(color_type, depth):
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    return [pack_row([sample(x, y, c, depth) for x in range(W)
                      for c in range(channels)], depth)
            for y in range(H)]


CASES = [
    (0, 1), (0, 2), (0, 4), (0, 8), (0, 16),
    (2, 8), (2, 16),
    (3, 1), (3, 2), (3, 4), (3, 8),
    (4, 8), (4, 16),
    (6, 8), (6, 16),
]

for color_type, depth in CASES:
    palette = None
    if color_type == 3:
        palette = [palette_entry(i) for i in range(1 << depth)]
    # tEXt is an ancillary chunk the decoder must skip.
    extra = chunk(b"tEXt", b"Comment\x00gb-c fixture")
    write_png("type%d-depth%d.png" % (color_type, depth), W, H, color_type,
              depth, pattern(color_type, depth), palette, extra=extra)

# zlib at level 9 writes these small images as fixed-Huffman blocks and
# the 160x144 reference below as a dynamic-Huffman block; level 0 gives the
# third kind, stored blocks.
write_png("type0-depth8-stored.png", W, H, 0, 8, pattern(0, 8), level=0)

# A 160x144 reference with the four colours of a DMG-green palette,
# shade(x, y) = (x // 8 + y // 8) % 4: the e2e framebuffer reference.
GREENS = [(0xE0, 0xF8, 0xD0), (0x88, 0xC0, 0x70), (0x34, 0x68, 0x56),
          (0x08, 0x18, 0x20)]
rows = [b"".join(bytes(GREENS[(x // 8 + y // 8) % 4]) for x in range(160))
        for y in range(144)]
write_png("reference-greens.png", 160, 144, 2, 8, rows)

# A blank screen, all shade 0: a core that draws nothing must still fail
# against it, since gb-romtest marks every pixel as unwritten first.
rows = [bytes(GREENS[0]) * 160 for y in range(144)]
write_png("reference-blank.png", 160, 144, 2, 8, rows)

# A 160x144 reference of a CGB's picture: 15-bit colours, each 5-bit
# channel widened to eight bits as (X << 3) | (X >> 2), the rule gb-romtest
# calls replicate (docs/research/phase-15.md, D10). Red follows the column,
# green the row and blue their sum, so every level of each channel is there.
def widen(level):
    return (level << 3) | (level >> 2)


rows = [b"".join(bytes((widen(x % 32), widen(y % 32), widen((x + y) % 32)))
                 for x in range(160)) for y in range(144)]
write_png("reference-colours.png", 160, 144, 2, 8, rows)

# A battery RAM dump, for the battery-ram detector on the empty core, whose
# cartridge has no RAM to compare with it.
with open("battery.dump", "wb") as f:
    f.write(bytes(range(16)))
