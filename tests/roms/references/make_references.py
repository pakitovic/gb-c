#!/usr/bin/env python3
"""Writes the reference pictures that tests/roms states from a suite's
prose, where the suite publishes no picture (docs/research/phase-15.md,
"Evidence: reference pictures that live only in a README").

Not part of the build: the pictures are committed, and this script records
how they were made. Run it from this directory with any Python 3:

    python3 make_references.py
"""
import struct
import zlib


def chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(
        ">I", zlib.crc32(body) & 0xFFFFFFFF)


def write_png(name, rows):
    header = struct.pack(">IIBBBBB", 160, 144, 8, 2, 0, 0, 0)
    raw = b"".join(b"\x00" + row for row in rows)
    with open(name, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def widen(level):
    """A 5-bit channel as eight bits, the rule gb-romtest calls replicate
    (docs/research/phase-15.md, D10)."""
    return (level << 3) | (level >> 2)


# MagenTests 0.5.0 (alloncm/MagenTests at 3f9c090): the README says of
# key0_lock_after_boot "The screen should be all green!", and the ROM's
# source loads GREEN, $03E0 (src/common.asm), into background palette 0's
# colour 1, the only colour its tiles draw: every pixel is $03E0.
GREEN = bytes((widen(0x03E0 & 31), widen((0x03E0 >> 5) & 31),
               widen(0x03E0 >> 10)))
write_png("magen-all-green.png", [GREEN * 160 for _ in range(144)])
