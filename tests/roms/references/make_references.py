#!/usr/bin/env python3
"""Writes the reference pictures that tests/roms states from a suite's
prose, where the suite publishes no picture, and those that restate a
published one whose colours or size cannot be compared as they are
(docs/research/phase-15.md, "Evidence: reference pictures that live only
in a README").

Not part of the build: the pictures are committed, and this script records
how they were made. Run it from this directory with any Python 3:

    python3 make_references.py
"""
import hashlib
import struct
import sys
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


# The pictures below restate a published one by a rule. They are rewritten
# only when a directory with the published files is given as the argument,
# and need Pillow to read them:
#
#     python3 make_references.py DIRECTORY
#
# mbc3-tester/mbc3-tester-cgb.png and scribbltests/scxly/scxly-cgb.png are
# in c-sp's game-boy-test-roms v7.0; whichboot-cgb.png in gb-cycle at
# fca4fb1; hardware_screenshot.jpg and
# oam_internal_priority_expected_sameboy.png in MagenTests at 3f9c090,
# images/ (their addresses are in ../sources.cmake). The pictures under
# gambatte/ are c-sp's too, at the same paths.
PUBLISHED = {
    "hardware_screenshot.jpg":
        "779553756d20bfd07a591048be3c254a6ea5957ecbc3d667aebfb48159de848b",
    "mbc3-tester-cgb.png":
        "48f0389d5664080ea7ea76bb8aaa08b8e32cbab3f569f723bae86f72429b7997",
    "oam_internal_priority_expected_sameboy.png":
        "b3becd39550f97782c92dc0cb06a8add1f4ad392e9c66ce135a3c5381ba0ecaa",
    "scxly-cgb.png":
        "6f4c4a8d7fe7a7b989aaee3486a26963685d7c24453fdd6cbdd3309fdfe623b1",
    "whichboot-cgb.png":
        "c3fe62acd00e254cac882a62662ec3159c492ae8b342f5fb451dad1c822b69e6",
    "gambatte/dmgpalette_during_m3/dmgpalette_during_m3_2_gba.png":
        "1324ee4b6a1ee8a284bdaed73dacb320ed53f02afc4ee5211ac847d53928e4e6",
    "gambatte/dmgpalette_during_m3/dmgpalette_during_m3_3_gba.png":
        "2ba3649d1c3c02ca79b34db78b57be3972964ba4028ca40860238ced2d33d756",
    "gambatte/dmgpalette_during_m3/dmgpalette_during_m3_4_gba.png":
        "a6ce3ae62674b144ac94abcacaa1610971b4bf84ee6105566a61ae2139a4b050",
    "gambatte/dmgpalette_during_m3/dmgpalette_during_m3_5_gba.png":
        "185525a756dd11cb7e91b5cbec8dcde93ee3587096b050ccffa3dd0d5f91f20f",
    "gambatte/dmgpalette_during_m3/lycint_dmgpalette_during_m3_1_gba.png":
        "0d04518ed24e84ce55f064c9bf4b9a99201ba9bfeba037db8099d84a0fd9ec41",
    "gambatte/dmgpalette_during_m3/lycint_dmgpalette_during_m3_2_gba.png":
        "10aa53c0eb863842e6dd77774749d15fb3b9545d06e86a8fb1a6d74a284ade00",
    "gambatte/dmgpalette_during_m3/lycint_dmgpalette_during_m3_3_gba.png":
        "78999eadf07c9cb8ae01c487db7f839d68acf917e47fc3aef2b6af2c3776b47e",
    "gambatte/dmgpalette_during_m3/lycint_dmgpalette_during_m3_4_gba.png":
        "b468f69228496834d7a0218b9f0724831b1feae9d02f1a294cf1332aa962df2a",
    "gambatte/dmgpalette_during_m3/scx3/dmgpalette_during_m3_1_gba.png":
        "c2496e1cace1454040ac839017e4ebdb6081f080b458b948d34d4d63914ba3e1",
    "gambatte/dmgpalette_during_m3/scx3/dmgpalette_during_m3_2_gba.png":
        "4595487710f5b5a89578a4bc8367a3df339268696cfce00f86b0e2df175f737f",
    "gambatte/dmgpalette_during_m3/scx3/dmgpalette_during_m3_3_gba.png":
        "6c0184c040034c22310f205ec1dc42c6b3acc96fbc8b3be4eda0c9519e5b143f",
    "gambatte/dmgpalette_during_m3/scx3/dmgpalette_during_m3_4_gba.png":
        "dba3c30e590d8c9d29c6fa1c7373f9ab02a0ffac70a570afa6c3e0afea7ac59f",
    "gambatte/dmgpalette_during_m3/scx3/dmgpalette_during_m3_5_gba.png":
        "0884e5671c18f316cbbde507fddfd1bff8f773d7b6bd115e0073efcad44ec02c",
}


def check(directory):
    """Stops unless each published file is the one the rules were written
    for."""
    for name, digest in PUBLISHED.items():
        with open(f"{directory}/{name}", "rb") as f:
            if hashlib.sha256(f.read()).hexdigest() != digest:
                sys.exit(f"{name}: not the published file")


def recolour(source, name, colours):
    """The same picture with each of its colours restated."""
    from PIL import Image
    picture = Image.open(source).convert("RGB")
    write_png(name, [
        b"".join(bytes(colours[picture.getpixel((x, y))])
                 for x in range(160)) for y in range(144)])


def restate(directory):
    from PIL import Image
    white, black = (255, 255, 255), (0, 0, 0)
    # The how-to beside it gives the light colour as #7BFF31, the palette
    # of a game with no colour; the picture has #7BFF4A in its place.
    recolour(f"{directory}/mbc3-tester-cgb.png", "mbc3-tester-cgb.png",
             {white: white, black: black, (123, 255, 74): (123, 255, 49)})
    # Taken with a green palette of two shades, where the how-to gives a
    # CGB's lightest and darkest as white and black.
    recolour(f"{directory}/scxly-cgb.png", "scribbltests-scxly-cgb.png",
             {(152, 192, 15): white, (15, 56, 15): black})
    # Its grey is no 15-bit colour; the CGB-0's fixture has it as $4210.
    recolour(f"{directory}/whichboot-cgb.png", "whichboot-cgb-e.png",
             {white: white, black: black, (131, 133, 131): (132, 132, 132)})
    # A photograph of a CGB's screen at four times its size, inside black
    # bars: one sample of each 4x4 block, each channel cut at half. The
    # ROM's green and blue are $03E0 and $7C00 (src/common.asm).
    photo = Image.open(f"{directory}/hardware_screenshot.jpg").convert("RGB")
    write_png("magen-bg-oam-priority.png", [
        bytes(255 if level > 127 else 0 for x in range(160)
              for level in photo.getpixel((161 + 4 * x, 33 + 4 * y)))
        for y in range(144)])
    # SameBoy's window at twice the screen's size, cut two columns and one
    # row short, eight rows down: only white is missing. Its green is
    # SameBoy's correction of $03E0.
    shot = Image.open(
        f"{directory}/oam_internal_priority_expected_sameboy.png")
    shot = shot.convert("RGB")
    colours = {white: white, (0, 213, 0): (0, 255, 0),
               (255, 0, 0): (255, 0, 0)}
    write_png("magen-oam-internal-priority.png", [
        b"".join(bytes(colours[shot.getpixel((2 * x, 8 + 2 * y))]
                       if 2 * x < shot.width and 8 + 2 * y < shot.height
                       else white) for x in range(160))
        for y in range(144)])
    # Gambatte's <ROM>_gba.png of dmgpalette_during_m3/. Each ROM writes $FF
    # to BGP before the line and $00 in mode 3 (its .asm), so its lines
    # start black and turn white, as its own _dmg08.png shows; the GBA's
    # picture has the two the other way round, as if the values were
    # swapped. The ROMs of halt/, which do write $00 and then $FF, have
    # them right, with the same pictures. Gambatte's own runner reads no
    # _gba.png. The columns where the colour changes are what the picture
    # measures, and they stay.
    for source in PUBLISHED:
        if source.startswith("gambatte/"):
            name = source.removeprefix("gambatte/dmgpalette_during_m3/")
            name = "gambatte-" + name.replace("/", "-").replace("_", "-")
            recolour(f"{directory}/{source}", name,
                     {white: black, black: white})


if len(sys.argv) > 1:
    check(sys.argv[1])
    restate(sys.argv[1])
