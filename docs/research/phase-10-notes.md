# Phase 10 pre-research notes: uncommon DMG mappers

Notes from the refinement that moved the DMG uncommon mappers ahead of the
link-port phases (2026-12-10). They seed the phase 10 dossier, which absorbs
and replaces this file (`AGENTS.md`, phase cycle). Sources read: SameBoy
`ea667ad7` (`Core/mbc.c`, `Core/memory.c`, `Core/gb.c`), docboy at its
current `HEAD` (`src/docboy/docboy/cartridge/`, `tests/roms/`), mGBA
(`src/gb/mbc.c`, `src/gb/overrides.c`) and gb-cycle `fca4fb1` as a register
of lessons only (`AGENTS.md`, oracles).

## Inventory

| Board | Games | CGB-only | Infrared | SameBoy | docboy | Tests |
|---|---|---|---|---|---|---|
| MBC1M | Momotarou Collection, Mortal Kombat I & II, Bomberman Collection | No | No | Yes (`mbc.c:253-258`) | Yes (`mbc1m.h`) | Mooneye `multicart_rom_8Mb` |
| MMM01 | Momotarou Collection 2, Taito Variety Pack, Mani 4 in 1 (four) | No | No | Yes (`mbc.c:161-178`) | Yes | none |
| M161 | Mani 4 in 1 (Tetris, Alleyway, Yakuman, Tennis) | No | No | No | Yes (`m161.tpp`) | none |
| MBC30 | Pokémon Crystal (Japan) | The game | No | Yes (`mbc.c:260-265`) | Yes | docboy `zoomten/mbc30`, c-sp `mbc3-tester` |
| HuC1 | Pokémon Card GB, Pocket Bomberman, Daikaijuu Monogatari II | No | On the cartridge | Yes | Yes (always dark) | none |
| HuC3 | Pocket Family GB, Robopon | No | On the cartridge, with RTC and a tone | Yes | Yes | docboy `mbc/huc3/*` (9) |
| MBC7 | Kirby Tilt 'n' Tumble, Command Master | Yes | No | Yes | Yes | docboy `cgb/docboy/mbc/mbc7/*` (17) |
| MBC6 | Net de Get | Yes | No | No | No | none |
| TAMA5 | Tamagotchi 3 | No | No | No ("Todo") | No | none |

## Decisions (maintainer, 2026-12-10)

1. **Scope.** Phase 10 takes MBC1M, MMM01, M161, MBC30, HuC1 and HuC3. MBC30
   enters although its only game is CGB-only: the chip is a wider MBC3 with
   no CGB dependency, and docboy's `zoomten/mbc30` runs on a DMG. MBC6 and
   MBC7 stay after the CGB (phase 21); TAMA5 has no oracle in the table and
   is not planned; the Pocket Camera keeps its own phase (15).
2. **Infrared.** HuC1 and HuC3 carry their LED and receiver on the
   cartridge, not the CGB's `RP` port. The receiver reads dark and the LED
   is ignored, as docboy does (`huc1.tpp`: "just return C0") and as
   SameBoy does with no `infrared_callback`; SameBoy wires the cartridge
   and `RP` to the same callback, so the link between consoles is phase 20.
3. **Board detection in the loader.** Every emulator read detects these
   boards in its core, at load time: SameBoy from repeated logos and the
   trailing header, docboy adding menu titles, mGBA a CRC32 table and the
   GBX footer, gb-cycle a table of titles. A detection outside the core
   would have to be repeated by every host (SDL3, libretro, the bsnes
   plugin). So rule 3 gains one scoped exception, the loader in `cart.c`,
   once, when the ROM is loaded (`AGENTS.md`). The rules, in this order:
   - MMM01: a header in the trailing 32 KiB whose logo equals the first
     one's and whose type is `$0B`–`$0D`, or `$11` (SameBoy,
     `mbc.c:161-178`). Checked first.
   - MBC1M: type `$01`–`$03`, at least `$44000` bytes, and the logo at
     `$40104` equal to `$0104`'s (SameBoy, `mbc.c:253-258`).
   - MBC30: an MBC3 with more than 2 MiB of ROM or 32 KiB of RAM (SameBoy,
     `mbc.c:260-265`). This supersedes phase 7's D10 ("an MBC3 is never
     MBC30") and admits c-sp's `mbc3-tester`, a 4 MiB MBC3 with no RAM that
     gb-cycle refused because it looked only at the RAM size.
   - M161: a menu titled `TETRIS SET` (docboy, `is_m161()`,
     `cartridge/factory.cpp`). SameBoy has no M161; the Mani cartridge
     declares `$10`, an MBC3 with clock, so the header alone misleads.
   The order matters: the four Mani 4 in 1 dumps on the maintainer's
   machine also pass the MBC1M check, and SameBoy takes them as MMM01
   because the trailing header is read first. With SameBoy's `$11` case,
   docboy's second title rule (`BOUKENJIMA2 SET`) is not needed.
4. **M161 oracle.** docboy, since SameBoy does not emulate it; everything
   else follows SameBoy, with docboy read beside it.
5. **Renumbering.** Phase 10 is this one, save states move to 11 (agreed
   with the thread that advances them), and the rest move up by two, to
   homebrew at 23. All references in the documents and comments follow.
6. **Gate.** The test ROMs above, unit tests for each detection rule and
   mapper, the `.sav` byte for byte against SameBoy, and one local
   commercial ROM per board compared frame by frame (M161 against docboy).
7. **Budget.** The cartridge is counted per file: `cart.c` 500, each mapper
   file 350, in a folder `src/core/cart/` moved at the start of the phase.
   A variant goes in its chip's file (MBC1M in `mbc1.c`, MBC30 in
   `mbc3.c`), as the RTC went in `mbc3.c`. A rough estimate of the new code:
   MBC1M 20 lines, MBC30 10, M161 40, MMM01 120, HuC1 70, HuC3 200, detection
   60.

## Local ROMs (maintainer's machine, `/Users/pakitovic/emu/roms`)

| Board | ROM | Type, ROM, RAM | Note |
|---|---|---|---|
| MBC1M | Momotarou Collection (Japan) (SGB Enhanced) | `$03`, `$05`, `$02` | logo at `$40104` |
| MMM01 | Momotarou Collection 2 (Japan) (SGB Enhanced) | `$01` front, `$0D` "MOMOCOL2" at the end | |
| MMM01 | Mani 4 in 1: Bubble Bobble, Gambaruger, R-Type II (512 KiB each), Bouken-jima II (1 MiB) | `$01` front, `$11` "... SET" at the end | also pass the MBC1M check |
| M161 | Mani 4 in 1 (Tetris, Alleyway, Yakuman, Tennis) | `$10`, `$03`, `$00`, 256 KiB | title `TETRIS SET` |
| HuC1 | Pokémon Card GB, Pocket Bomberman, Daikaijuu Monogatari II | `$FF` | |
| HuC3 | Pocket Family GB (Japan) (SGB Enhanced) | `$FE`, `$04`, `$03` | gb-cycle `.gbsav` save, not readable |
| MBC30 | Pocket Monsters Crystal (Japan) | `$10`, `$06`, `$05` | CGB-only: not usable in this phase |

## Lessons from gb-cycle

- It split the work the same way: MMM01, MBC1M, HuC1, HuC3 and M161 before
  the CGB; MBC30, MBC7 and MBC6 after it; the HuC infrared seam left out.
- Its detection used tables of titles (M161's known subtitles, Mani menus
  ending in ` SET`): what rules 2 and 3 forbid and the scoped exception
  above still does not allow beyond M161's one title.
- HuC1 is not an MBC1 with infrared, nor HuC3 an MBC3: each kept its own
  state (RAM or infrared mode; HuC3's mailbox and 256-nibble MCU window).
- HuC3 saves in its own `.gbsav` format: gb-c writes SameBoy's layout, the
  RAM followed by `GB_huc3_rtc_time_t` (`gb.c:833-864`).

## Open questions for the dossier

- Whether the mapper structs in `core.h` count toward their mapper's file,
  or move to a header of their own in `src/core/cart/`.
- HuC3's tone (SameBoy ignores it), its undocumented commands, and where
  SameBoy and docboy disagree on the nine docboy ROMs.
- MMM01's mapped-mode masks and lock, and Taito Variety Pack's layout.
- The held-out tests.
