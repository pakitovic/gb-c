# Phase 10 research dossier — Uncommon DMG mappers

This is the phase 10 dossier required by the phase cycle in `AGENTS.md`. It
is written before any phase 10 code and reviewed by the maintainer first.
It lists the boards in scope, how SameBoy and docboy model them and where
they differ, what Pan Docs says, the pitfalls gb-cycle hit, what SameBoy
does on the gate tests (measured, not assumed), the test lists, and the
decisions proposed to the maintainer (D-numbers, decision log at the end).
It absorbs and replaces the pre-research notes
`docs/research/phase-10-notes.md` (2026-12-10), which this change deletes;
every note was checked against its source and is either confirmed below or
corrected. Their decisions 1–7 keep their numbers as D1–D7.

**Status: reviewed, 2026-12-10; closing review done the same day
("Closing review"). Phase 10 closed by the maintainer, 2026-12-10.** D1–D7 were taken by the maintainer
while the roadmap was refined (PR #132). Q1–Q4 were put to the maintainer
one at a time and are decided (D17–D20). D8–D16 were confirmed one at a
time when phase 10 became active, D15 with steps 3–6 in parallel and D16
amended at step 1.

Phase 10 was drafted while phase 9 waited for the maintainer's checklist
(maintainer's permission, 2026-12-10); it became active when phase 9
closed (PR #144).

Metaphor: phase 7's cartridges were a library with one librarian. The
boards of this phase are odd libraries. An MBC1M is an MBC1 whose shelves
were renumbered by a cheaper wiring; an MBC30 is an MBC3 with a bigger
building; MMM01 and M161 are a lobby (the menu) that hands the visitor the
key to one wing and then locks the lobby behind the visitor; HuC1 and HuC3 add a
window with a lamp (infrared), and HuC3 a little clerk with his own
notebook and clock (a 4-bit microcontroller) who answers notes slipped
through a mailbox.

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| Pan Docs | `gbdev/pandocs` `7edc65a` | `MBC1.md` ("MBC1M"), `MBC3.md` (MBC30), `MMM01.md`, `M161.md`, `HuC1.md`, `HuC3.md`, `The_Cartridge_Header.md` |
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/mbc.c` (`GB_cart_defs` `:6-44`, `GB_update_mbc_mappings` MBC1M `:65-79`, MMM01 `:106-139`, HuC1 `:140-143`, HuC3 `:144-147`; `GB_configure_cart` `:157-267`; `GB_reset_mbc` `:270-294`), `Core/memory.c` (`read_mbc_ram` `:355-458`, `write_mbc` MMM01 `:905-938`, HuC1 `:940-945`, HuC3 `:947-955`, `huc3_write` `:1027-1105`, `write_mbc_ram` `:1243-1317`), `Core/timing.c` (`GB_rtc_set_time` `:345-418`, `rtc_run` `:420-450`), `Core/gb.c` (`GB_save_battery_size` `:827`, `GB_save_battery_to_buffer` `:846-881`, HuC3 load `:995-1011`, `reset_rtc` `:1067-1076`, `reset_internal` `:1709-1722`), `Core/gb.h` (`GB_huc3_rtc_time_t` `:89-95`, the `mbc` section's union `:440-510`) |
| docboy | commit `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` (the one `tests/roms/docboy.cmake` pins) | `src/docboy/docboy/cartridge/` (`factory.cpp`, `mbc1/mbc1m.h`, `mbc1/mbc1.tpp`, `mbc3/mbc3.tpp`, `mmm01/mmm01.tpp`, `m161/m161.tpp`, `huc1/huc1.tpp`, `huc3/huc3.{h,tpp}`), `tests/config/dmg.json` |
| docboy-test-suite | commit `e417e4e7cf1bf9f978b028a8f72204c7e1bfc5dd` | `source/dmg/mbc/huc3/*.asm`, `inc/mbc/huc3.inc` |
| c-sp game-boy-test-roms | v7.0 (already fetched) | `mbc3-tester/` (ROM, `mbc3-tester-dmg.png`, readme), `mooneye-test-suite/emulator-only/mbc1/multicart_rom_8Mb.gb` |
| GBE+ | commit `4db249feade51e827d9690b28106b1273f2feebe`; Shonumi's site, 2026-12-10 | `src/dmg/huc1.cpp`, `huc3.cpp`, `mmm01.cpp` (with M161), `mbc1.cpp` (MBC1M, MBC1S), `mbc3.cpp` (MBC30), `mmu.cpp` (board choice, `.sav`); Dan Docs (`src/docs/technical/dandocs.html`, the same as the site's); "Edge of Emulation: GBKISS LINK" (`articles/art38.html`), "Infrared Madness" (`art11`), "Pocket Sonar" (`art13`) |
| gb-cycle | `fca4fb1f` | the lessons in the pre-research notes only (`AGENTS.md`, oracles) |

## Where gb-c stands

- `src/core/cart.c` (310 lines) holds the header check, the strict loader
  (phase 7's D10), the `.sav` buffer and the switch on the mapper number;
  `mbc1.c` (86), `mbc2.c` (78), `mbc3.c` (307, with the RTC) and `mbc5.c`
  (99) hold one chip each. The mapper registers are structs in
  `src/core/core.h`, in a union inside `gb_cart` (phase 7, D11): about 45
  lines that no budget row counts today (Q1).
- The loader refuses any header type it does not list
  (`GB_ERR_UNSUPPORTED`): `$0B`–`$0D` (MMM01), `$FE` (HuC3) and `$FF`
  (HuC1) are refused today, and an MBC1M or MBC30 loads as a plain MBC1 or
  MBC3 (phase 7, D10).
- The cartridge RAM is in `gb_core_t`, up to 128 KiB (`GB_CART_RAM_MAX`),
  filled with `$FF` at load as SameBoy's.
- Reads that no cartridge drives return the external data bus as SameBoy's
  (`gb_cart_drives()`; phase 8, D30).
- The ROM is lent by the frontend and never copied (`AGENTS.md`, rule 6):
  any remapping of a dump is done by address arithmetic.

## Mechanisms in scope

### M1. MBC1M (MBC1 multicart wiring)

- The MBC1's 5-bit BANK1 drives only 4 ROM address lines: bank 4 of BANK1
  is not wired, and BANK2 lands on ROM lines 18–19 instead of 19–20
  (Pan Docs, "MBC1", "MBC1M"; GBCTR, "MBC1 multicarts").
- SameBoy (`mbc.c:65-79`): `$4000–$7FFF` maps `(BANK1 & $F) | BANK2 << 4`;
  in mode 1, `$0000–$3FFF` maps `BANK2 << 4`; the 0 → 1 rule looks at the
  whole 5-bit BANK1 (so BANK1 `$10` maps bank `$x0` of the game, which is
  how the menu reaches each game's bank 0); RAM is always bank 0.
- docboy (`mbc1.tpp`, `RomBankSelectorBits = 4`): the same ROM mapping;
  RAM banked by BANK2 in mode 1, as a plain MBC1. No known MBC1M cartridge
  has more than 8 KiB of RAM (Momotarou Collection: `$02`), so nothing the
  gate sees tells them apart.
- Detection differs (D3, M7): SameBoy, at least `$44000` bytes and the
  logo at `$40104` equal to `$0104`'s; docboy, exactly a 1 MiB header and
  at least two of the four 256 KiB quarters starting with a logo.

### M2. MBC30

- An MBC3 whose ROMB has 8 bits and RAMB 3 bits (4 MiB ROM, 64 KiB RAM),
  with the RTC unchanged (Pan Docs, "MBC3"). Only Pokémon Crystal (Japan)
  uses it, a CGB-only game.
- SameBoy (`mbc.c:260-265`, `memory.c:447-452`, `:1305-1311`): `is_mbc30`
  when the file is over 2 MiB or the RAM over 32 KiB; ROMB then keeps 8
  bits, and RAM banks 4–7 reach RAM instead of reading `$FF` (with an RTC)
  or aliasing 0–3 (without).
- docboy (`mbc3.tpp`): every MBC3 keeps 8 ROMB bits and 4 RAMB bits and
  masks by the declared sizes (commit `201d669a`, "support up to 4MB");
  no separate MBC30 type. For ROMs of at most 2 MiB and 32 KiB the two
  agree; docboy's `mbc3_*` ROMs passed on phase 7's 7-bit MBC3.
- Both gate ROMs are MBC30 by SameBoy's rule: `zoomten/mbc30.gb` declares
  `$13`, 4 MiB (`$07`), 64 KiB (`$05`); `mbc3-tester.gb` declares `$11`,
  4 MiB, no RAM.

### M3. MMM01

Pan Docs ("MMM01") describes the chip as an MBC1 with extra register bits
that the menu sets while the cartridge is "unmapped", then freezes by
setting the mapping-enable bit (`$0000` bit 6). Unmapped, `$0000–$7FFF`
shows the last 32 KiB of the ROM, where the menu and the real header live.

| Register | Bits (unmapped only, then frozen) | Bits always writable |
|---|---|---|
| `$0000–$1FFF` | 6 map enable, 5–4 RAM bank mask | 3–0 RAM enable (`$A`) |
| `$2000–$3FFF` | 6–5 ROM bank mid | 4–0 ROM bank low, but the bits the ROM mask covers |
| `$4000–$5FFF` | 6 mode write lock, 5–4 ROM bank high, 3–2 RAM bank high | 1–0 RAM bank low, but the bits the RAM mask covers |
| `$6000–$7FFF` | 6 multiplex, 5–2 ROM bank mask | 0 mode, unless locked |

SameBoy (`memory.c:905-938`, `mbc.c:106-139`) and docboy (`mmm01.tpp`)
agree on the registers and on unmapped mode, and differ in four places:

1. **RAM bank low under its mask.** SameBoy writes
   `value | ~mask` (the bits the mask leaves free are forced to 1);
   docboy and Pan Docs keep the masked bits and write the free ones.
2. **The 0 → 1 rule in `$4000–$7FFF`.** SameBoy adds 1 when the
   `$4000` bank equals the `$0000` bank; docboy and Pan Docs set bit 0 when
   the bits of ROM bank low outside the mask are 0. They differ when a
   game's bank 0 sits at an odd game-select value, which no known
   cartridge does.
3. **RAM banking in mode 0.** docboy and Pan Docs mask RAM bank low by
   the RAM mask in mode 0; SameBoy's two branches are the same (no mask).
4. **Dump order.** SameBoy also accepts dumps with the menu first (front
   header `$0B`–`$0D`), rotating its copy (`mbc.c:161-167`); docboy only
   the menu last. Every local dump has the menu last.

The RAM size comes from the trailing header's `$0149` in both. Neither
models Pan Docs' unverified note that ROM bank low's bit 0 reaches
`$4000–$7FFF` while unmapped. No test ROM exists for MMM01: the gate
judges it by Momotarou Collection 2 and a Mani 4 in 1 against SameBoy
frame by frame (D6).

### M4. M161

- A 74HC161A used as a latch (Pan Docs, "M161", from tauwasser's
  schematic): the first write to `$0000–$7FFF` latches data bits 0–2 as
  the 32 KiB bank of the whole `$0000–$7FFF`, and the fourth input, tied
  high, holds the latch closed until power-off. Bank 0 at power-on. No
  RAM.
- docboy (`m161.tpp`) is exactly that: `locked` and a 3-bit bank, RAM
  reads `$FF`. SameBoy has no M161 and runs the cartridge as the MBC3 its
  header claims (`$10`), so the comparison is against docboy (D4).
- The only cartridge, Mani's 4 in 1 (Tetris, Alleyway, Yakuman, Tennis),
  declares `$10`, 256 KiB, no RAM, title `TETRIS SET`; its last 32 KiB hold
  no header (checked on the maintainer's dump), so no MMM01 or MBC1M rule
  catches it.

### M5. HuC1

Pan Docs ("HuC1", from jrra.zone): `$0000–$1FFF` selects IR mode with
`$xE` and RAM mode with anything else (no RAM enable); `$2000–$3FFF` a ROM
bank of at least 6 bits; `$4000–$5FFF` a RAM bank of at least 2 bits;
`$6000–$7FFF` nothing. In IR mode `$A000–$BFFF` reads `$C0` (dark) or
`$C1` (light) and a write's bit 0 drives the LED.

| | SameBoy (`memory.c:940-945`, `:409-411`, `:1274-1282`; `mbc.c:140-143`) | docboy (`huc1.tpp`) |
|---|---|---|
| ROM bank | 6 bits, bank 0 allowed in `$4000–$7FFF` | 6 bits, 0 → 1 |
| RAM bank | 3 bits | 2 bits |
| RAM enable | none: RAM mode always reads and writes | the same |
| IR read | `$C0 \| input`, `$C0` with no peer | `$C0` |
| IR write | to the infrared callback | ignored |
| RAM at load | `$FF` | `$00` |

The three local games declare 32 KiB of RAM (`$03`), four banks, so the
RAM bank width does not show; bank 0 in `$4000–$7FFF` shows only if a game
writes 0.

### M6. HuC3

Pan Docs ("HuC3", from the GBDev forum thread) describes a 4-bit
microcontroller behind a mailbox: `$0000–$1FFF` selects what `$A000–$BFFF`
shows (`$0` RAM read-only, `$A` RAM, `$B` command and argument, write;
`$C` command and result, read; `$D` semaphore; `$E` IR; anything else open
bus); ROM bank 7 bits with bank 0 allowed; RAM bank at least 2 bits. A
write in `$B` only stores the command (bits 6–4) and argument (bits 3–0);
writing `$D` with bit 0 clear makes the MCU execute it; reading `$D` shows
bit 0 set when ready; reading `$C` gives the last command in bits 6–4 and
the result in bits 3–0. Commands: `$1` read and increment, `$3` write and
increment, `$4`/`$5` set the address's low/high nibble, `$6` extended
(`$60` copies the time to `$00–$06`, `$61` copies `$00–$06` to the time,
`$62` a status the games want as 1, `$6E` twice starts the tone), over a
256-nibble memory; the time of day at `$10–$12` (minutes) and `$13–$15`
(days), the alarm ("event") at `$58–$5D`.

SameBoy and docboy model it differently:

| | SameBoy (`memory.c:361-376`, `:947-955`, `:1027-1105`) | docboy (`huc3.tpp`) |
|---|---|---|
| Execution | at the `$B` write, at once | at a `$D` write with bit 0 clear, as Pan Docs |
| Memory | none: index 0–2 are the live minutes, 3–6 the live days, `$58`–`$5E` the alarm, `$5F` bit 0 alarm on; other indices read nothing | 256 nibbles, the time kept apart and copied by `$60`/`$61` |
| `$62` | sets a flag that makes `$C` read 1 | the result nibble becomes 1 |
| `$C` read | the result nibble alone | `$80 \| command << 4 \| result` |
| `$D` read / write | 1 / ignored | 1 / executes |
| `$E` read | the IR input, `$00` with no peer | `$C0` |
| Other modes | read 1 | read `$FF` |
| RAM bank | 4 bits | 2 bits |
| Days | 16 bits | 12 bits |

Both run the clock in minutes and days (1,440 minutes a day) and ignore
the tone. SameBoy's clock has two quirks that are not hardware:

- **In `GB_RTC_MODE_ACCURATE` the HuC3 clock never advances.**
  `rtc_run()` asks `GB_rtc_set_time()` for `last_rtc_second + 1` every
  emulated second, and the HuC3 branch moves `last_rtc_second` only when
  it crosses a multiple of 60 (`timing.c:347-357`), so it stays put
  unless it was seeded on second 59 of a minute. Measured: on docboy's
  `huc3_tick`, 61 emulated seconds leave `last_rtc_second` and the minutes
  unchanged. In `GB_RTC_MODE_SYNC_TO_HOST` it works, from host time.
  `tools/sameboy-compare` runs SameBoy in accurate mode (phase 7, D18).
- **`GB_reset()` clears the HuC3 clock and alarm**: they live in the
  `mbc` section's union (`gb.h:492-502`), which `reset_internal` zeroes
  (`gb.c:1715`), while MBC3's clock sits in the `rtc` section it keeps
  (phase 7, D14).
- A third is an artifact of C bitfields: in RAM mode a write with RAM
  bank bit 3 set is dropped, because `mbc3.rtc_mapped` aliases that bit of
  `huc3.ram_bank` in the union (`memory.c:1284`). Not a mechanism.

The `.sav` footer (`GB_huc3_rtc_time_t`, `gb.c:864-876`) is 17 packed
bytes after the RAM: the 64-bit Unix time of the last minute counted,
then 16-bit minutes, days, alarm minutes and alarm days, and one byte
alarm on, all little-endian. A load with no footer, a short one or a time
in the future sets days `$FFFF`, minutes `$FFF` and the alarm off
(`gb.c:1067-1076`), SameBoy's hint to the game that the clock was lost.

### M7. Detection

Each rule is taken by the loader once, at load, under rule 3's scoped
exception (`AGENTS.md`; D3). Measured on the maintainer's dumps
(`/Users/pakitovic/emu/roms`, 2026-12-10):

| Dump | Front header | Trailing 32 KiB | SameBoy's MBC1M test | Board |
|---|---|---|---|---|
| Momotarou Collection | `$03`, 1 MiB | no header | logo at `$40104` | MBC1M |
| Momotarou Collection 2 | `$01`, 1 MiB | `$0D` `MOMOCOL2`, logo, RAM `$02` | no | MMM01 |
| Mani 4 in 1 Bubble Bobble, Gambaruger, R-Type II (512 KiB) and Bouken-jima II (1 MiB) | `$01` | `$11` `… SET`, logo | yes | MMM01 (`$11`) |
| Mani 4 in 1 Tetris | `$10`, 256 KiB, `TETRIS SET` | no header | no | M161 |
| Pokémon Card GB, Pocket Bomberman, Daikaijuu Monogatari II | `$FF` | — | no | HuC1 |
| Pocket Family GB | `$FE`, RAM `$03` | — | no | HuC3 |

So the order is: MMM01 (front `$0B`–`$0D`, or a trailing header with the
first one's logo and type `$0B`–`$0D` or `$11`), then M161 (title), then
the header's type, refined by MBC1M (type `$01`–`$03`) and MBC30 (type
`$0F`–`$13`). The Mani MMM01 dumps pass SameBoy's MBC1M test, so MMM01 must
come first, as SameBoy and docboy both check it first. A 32 KiB ROM is
never MMM01 (SameBoy requires more than `$8000` bytes: a 32 KiB ROM's
"trailing" header is its own).

### M8. Infrared

HuC1 and HuC3 carry their own LED and receiver. With no peer (phase 20),
the receiver reads dark and the LED goes nowhere: HuC1 `$C0`, HuC3 as Q2
settles (D2). That is docboy's model, not SameBoy's: SameBoy's receiver
sees the cartridge's own LED (`ir_run()`, `Core/timing.c:142-193`, whose
input is `infrared_input || cart_ir || RP & 1`, `cart_ir` being the LED a
write's bit 0 drives in IR mode, `memory.c:1274-1281`), after a warm-up of
`IR_WARMUP` clocks and with a decay after `IR_DECAY`, each edge blurred by a
noise of its own formula, so a game that lights its LED reads `$C1`.
HuC3's mode `$E` goes through the same function. Found by the review of
step 4; the echo moves to phase 20 (D22).

### M9. HuC3's tone generator, and what GBE+ adds

The HuC3 has a tone generator of its own on the cartridge: the alarm rings
from it at the set time even with the console off or the cartridge out of
it, and Pocket Family GB's downloadable alarm tune plays through it
(Shonumi, "Edge of Emulation: GBKISS LINK"). The game reaches it with
command `$6E`, twice (Pan Docs, "HuC3"; GBE+ `huc3.cpp` counts the writes
and plays nothing). SameBoy, docboy and GBE+ leave it silent. Like the
LED, it is an output of the cartridge that never passes through the
console, so it does not change emulated state the gate can see.

GBE+, read beside SameBoy and docboy (`AGENTS.md`, oracles), adds nothing
for this phase's boards: the board is chosen in its settings, not
detected (`config::cart_type`); its MMM01 and M161 are simpler than
SameBoy's and docboy's (disabled MMM01 RAM reads `$00`); its HuC3 reads
the host clock, which rule 7 forbids, leaves `$61` empty and writes a
`.sav` footer of its own; its HuC1 is docboy's (ROM bank 0 → 1, RAM bank
2 bits). The Dan Docs have no chapter on these boards. Its value is for
later phases: the GBKISS infrared protocol of the HuC cartridges (phase
20), the MBC6 (phase 21, Dan Docs "Net de Get" with endrift's notes, and
`mbc6.cpp`), and two DMG boards with no phase yet: TAMA5 (`tama5.cpp`) and
the Pocket Sonar's MBC1S (Dan Docs, "Pocket Sonar"), an MBC1 whose RAM
registers drive a sonar.

## How SameBoy and docboy are built

SameBoy keeps one `GB_cartridge_t` per header type and a union of
register structs; board detection lives in `GB_configure_cart()`, which
also repairs headers (phase 7, M8; not followed, phase 7, D10). docboy
builds one C++ template per board and size from `factory.cpp`, detecting
MMM01, M161 and Wisdom Tree before the header's type, and MBC1M inside the
MBC1 case. Wisdom Tree (an unlicensed board docboy detects as a no-mapper
header with a larger file) and MBC7's EEPROM size by title are outside
this phase.

## Pitfalls gb-cycle hit (lessons only)

From the pre-research notes: it split the boards the same way, detected
with title tables (forbidden here beyond M161's one title, rule 3), kept
HuC1 and HuC3 as boards of their own rather than MBC1 and MBC3 variants,
and wrote HuC3 saves in a format of its own (`.gbsav`) that nothing else
reads. gb-c writes SameBoy's layout (D1 of phase 7, D13 here).

## What SameBoy does on the gate tests

SameBoy `ea667ad7`, DMG-B, official boot ROM, accurate RTC mode, run with
phase 7's scratch harness (`sbmbc.c`), 2026-12-10:

| Test | Verdict | Note |
|---|---|---|
| Mooneye `emulator-only/mbc1/multicart_rom_8Mb` | pass | registers at `LD B,B` |
| c-sp `mbc3-tester` | pass | `mbc3-tester-dmg.png`, 0 pixels differ at 10 s with the boot ROM; the picture is redrawn about every 140 frames, so the list judges frame 700, settled with and without the boot ROM (D14) |
| docboy `zoomten/mbc30` (ROM picture, tick 19,044,673) | pass | `mbc30_rom.png`, 0 pixels differ |
| docboy `zoomten/mbc30` (RAM picture, tick 41,257,572) | pass | `mbc30_ram.png`, 0 pixels differ |
| docboy `huc3_command_10`, `_3x`, `_4x`, `_62`, `huc3_ram_ro`, `_rw`, `huc3_scratchpad` | pass (7) | `$FFF0` = 1 |
| docboy `huc3_command_5x` | **fail** | writes nibble `$20` and reads it back: SameBoy keeps no memory there |
| docboy `huc3_tick` | **fail** | the clock does not advance in accurate mode (M6) |

docboy's `huc3_*` ROMs were written with docboy's model (commit
`f42b3b26`); neither the suite nor the commit says they were checked on a
cartridge. `zoomten/mbc30`'s pictures are docboy's results; c-sp's
`mbc3-tester-dmg.png` is c-sp's reference. No MMM01, M161 or HuC1 test ROM
exists.

## Decisions

D1–D7 were taken by the maintainer while the roadmap was refined
(2026-12-10, PR #132):

1. **D1. Scope.** MBC1M, MMM01, M161, MBC30, HuC1 and HuC3. MBC6 and MBC7
   stay for phase 21; TAMA5 has no oracle and is not planned; the Pocket
   Camera keeps phase 17.
2. **D2. Infrared.** The HuC receivers read dark and the LEDs go nowhere;
   the link between consoles is phase 20.
3. **D3. Board detection in the loader**, once at load, under rule 3's
   scoped exception, with SameBoy's rules and docboy's for M161, each
   cited and unit-tested (M7). It supersedes phase 7's D10 for MBC30.
4. **D4. Oracles.** M161 follows docboy; everything else SameBoy, with
   docboy read beside it and each disagreement documented.
5. **D5. Renumbering.** Done in PR #132 (save states 11, the rest +2).
6. **D6. Gate.** The test ROMs above, unit tests for each detection rule
   and mapper, the `.sav` byte for byte against SameBoy, and one local
   commercial ROM per board compared frame by frame (M161 against docboy).
7. **D7. Budget.** Counted per file in `src/core/cart/`: `cart.c` 500,
   each mapper file 350; variants in their chip's file.

Proposed for the review:

### D8. The move to `src/core/cart/`

The first step moves `cart.c` and `mbc{1,2,3,5}.c` to `src/core/cart/`
(`sources.mk` gains the folder prefix) in a `refactor:` commit with no
change of behaviour, every test green before and after. The mapper
structs move with them (Q1, D17).

### D9. The loader's table and order

The strict table of phase 7 (D10) gains `$0B`–`$0D` (MMM01; RAM on `$0C`,
`$0D`; battery on `$0D`), `$FE` (HuC3; RAM, battery, clock) and `$FF`
(HuC1; RAM, battery), from SameBoy's `GB_cart_defs` (`mbc.c:20-43`).
Detection runs in M7's order, each rule a small function of the image
and its size with a unit test that matches and one that misses by a byte:

1. MMM01: front type `$0B`–`$0D` (the menu first, mapped by address
   arithmetic, never by copying the lent ROM), or a file over 32 KiB
   whose trailing 32 KiB carry the first header's 48-byte logo and type
   `$0B`–`$0D` or `$11` (`mbc.c:161-178`). Its RAM, battery and RAM size
   come from the trailing header; `$11` is taken as `$0B` (no RAM).
2. M161: title `TETRIS SET` at `$0134` (docboy `is_m161()`), whatever the
   type byte.
3. The type byte; then MBC1M for `$01`–`$03` with at least `$44000` bytes
   and the logo at `$40104` (`mbc.c:253-258`); MBC30 for `$0F`–`$13` with a
   file over 2 MiB or RAM over 32 KiB (`mbc.c:260-265`).

None of SameBoy's header repairs enters (phase 7, D10). The board, once
chosen, never changes while the core runs.

As built (step 2), detection is a unit of its own, `src/core/cart/board.c`
with `board.h`: the type table and the three rules, a pure function of the
image that returns the board, and a budget row of 250 lines in
`AGENTS.md`. With them `cart.c` and `cart.h` reached 542 lines against
their strict 500 and would grow again with the dispatch of steps 4-6
(maintainer's decision, 2026-12-10). The rules read SameBoy's image, the
file rounded up to a power of two and padded with `$FF`, so a file that is
not a power of two has its "last 32 KiB" in the padding. MBC1M and MBC30
are refused until step 3, as the other boards until theirs; an MBC3 of
more than 2 MiB that phase 7 ran as a plain MBC3 is now an MBC30. docboy's
second title rule for MMM01 (`BOUKENJIMA2 SET`, `factory.cpp:182`) does not
enter: SameBoy's `$11` rule already finds that menu, and rule 3's
exception allows one title (D3). The board records whether an MMM01's menu
was dumped first (`menu_first`), so that step 5 maps it by address
arithmetic without reading the ROM again (rule 3). SameBoy's repair that
turns a `$0B` into `$0C` when the first game's `$0149` is not 0
(`mbc.c:192-198`) reaches the Mani `$11` menus; like every repair it does
not enter (phase 7, D10), so step 5 checks both `$0149` bytes of the local
MMM01 dumps before comparing them with SameBoy.

### D10. MBC1M and MBC30 as SameBoy's

MBC1M in `mbc1.c` as M1's SameBoy column: RAM always bank 0. MBC30 in
`mbc3.c`: ROMB 8 bits, RAM banks 4–7 reach RAM, the clock unchanged
(M2). One flag in `gb_cart` selects each wiring; nothing else differs.

As built (step 3): `gb_cart` gains `mbc1m` and `mbc30`, copied from the
board at load. `mbc1.c` shifts BANK2 by 4 and masks BANK1 to 4 bits on an
MBC1M, with the 0 → 1 rule on all 5 bits and RAM bank 0 in both modes;
`mbc3.c` stores ROMB's 8 bits and maps 7 of them on an MBC3, and on an
MBC30 lets RAM banks 4–7 reach RAM, wrapped on its size, clock or not.
Mooneye's `multicart_rom_8Mb`, `mbc3-tester` and zoomten's two `mbc30`
pictures pass, and `sameboy-compare battery` on zoomten's `mbc30` (64 KiB
of RAM) finds no difference.

### D11. MMM01 as SameBoy's

All four of M3's differences follow SameBoy, the gate's oracle for the
two commercial MMM01 ROMs, each documented beside its line. Unmapped,
`$0000–$7FFF` maps the last 32 KiB (SameBoy's banks −2 and −1 under the
ROM mask). A reset (`gb_reset()`) returns the chip to unmapped with every
register 0, as SameBoy's `reset_internal` zeroes the `mbc` section: on the
hardware a reset is a power cycle.

As built (step 5), `src/core/cart/mmm01.c` holds SameBoy's registers with
their widths (`gb.h:468-483`) and derives the banks on every access, as
`GB_update_mbc_mappings()` would after each write. The reset leaves the RAM
bank mask at 3, as `GB_reset_mbc()` sets it (`mbc.c:277`), and every other
register at 0. Unmapped, the RAM bank is 0, the value SameBoy's
`mbc_ram_bank` keeps until the lock. A menu dumped first is mapped by
adding 32 KiB to the chip's address, wrapped on the image, which is what
SameBoy's rotated copy holds. The local dumps' `$0149` were checked on the
maintainer's Mac: the four Mani `$11` menus and their first games all hold
`$00`, so SameBoy's repair (D9) never gives them RAM and gb-c's board is
SameBoy's; Momotarou Collection 2's menu declares `$0D` with 8 KiB.

### D12. M161 as docboy's, HuC1 as SameBoy's

M161 as M4 (docboy, Pan Docs): the latch and its lock, cleared by a
reset. HuC1 as M5's SameBoy column: ROM bank 6 bits with bank 0 allowed,
RAM bank 3 bits masked by the RAM size, no RAM enable, IR mode reading
`$C0` and ignoring writes. The RAM starts at `$FF` as every board's.

As built (step 4), each in a file of its own, `cart/m161.c` and
`cart/huc1.c`, with `test_m161` and `test_huc1`. M161 has no RAM, so
nothing drives `$A000–$BFFF` and the external data bus answers with its
last value (phase 8, D30), as with ROM only, where docboy returns a driven
`$FF` (`read_ram()`, `m161.tpp`); a write there does not close the latch. HuC1's IR mode drives the bus even with no
RAM, as SameBoy reads the port before it looks for RAM (`memory.c:409-411`).
HuC1 powers on with ROM bank 1 in its register, as docboy (`reset()`,
`huc1.tpp:175-180`). SameBoy maps bank 1 at reset too (`GB_reset_mbc()`,
`mbc.c:291`) but keeps `bank_low` at 0 and maps it at its next write to
the cartridge (`memory.c:1014`), so the two part only if a game writes
`$0000–$1FFF` or `$4000–$7FFF` before its first ROM bank. Pokémon Card GB
does not tell them apart: its `Start` switches to bank 1 before anything
else touches the cartridge (pret/poketcg, `src/home/start.asm:10-11`). The
register keeps 1 (D23).

### D13. The `.sav` of the new boards

MMM01, HuC1: the raw RAM, as SameBoy. HuC3: the RAM then SameBoy's
17-byte footer (M6), the time passed in by the frontend as phase 7's
`gb_save_battery()` and `gb_load_battery()` already take it. A load with
no valid footer sets SameBoy's lost-clock values. Compared byte for byte
with SameBoy but for the footer's time (phase 7, D22). How the clock
advances on load is Q3.

### D14. Test lists

- Already fetched (c-sp v7.0): Mooneye `emulator-only/mbc1/multicart_rom_8Mb`
  (registers), `mbc3-tester` with `mbc3-tester-dmg.png` (`framebuffer`;
  SameBoy matches after 10 s, the exact stop fixed in the first step:
  frame 700, as built, inside a settled window between the ROM's
  periodic redraws, with and without the boot ROM).
- docboy, file by file from `63fba7b0` with SHA-256: `zoomten/mbc30.gb`
  judged twice by `framebuffer`, at docboy's ticks 19,044,673
  (`mbc30_rom.png`) and 41,257,572 (`mbc30_ram.png`); `mbc/huc3/*` (9),
  result byte `$FFF0`, all nine expected to pass (D18).
- `sameboy-compare battery` on every new battery ROM (HuC3's nine,
  `zoomten/mbc30`).
- Local commercial ROMs, `skipped` when missing, by SHA-256, each with an
  input script that reaches play and a frame count fixed at closing (as
  phase 7's D25): Momotarou Collection (MBC1M), Momotarou Collection 2
  and Mani 4 in 1 Bouken-jima II (MMM01; the 1 MiB one, whose games have
  different sizes), Pokémon Card GB (HuC1), Pocket Family GB (HuC3)
  against SameBoy; Mani 4 in 1 Tetris (M161) against docboy with
  `tools/docboy-compare frames`.
- Held-out: D20.

### D15. Order of the work

1. Lists and bench: D14's lists registered pending, the move to
   `src/core/cart/` (D8) and the structs' new home (Q1), no behaviour
   change.
2. Detection and the loader's table (D9), with its unit tests; the new
   boards still refused until their step lands.
3. MBC1M and MBC30 (D10).
4. M161 and HuC1 (D12).
5. MMM01 (D11).
6. HuC3: registers, MCU, clock and `.sav` (Q2, Q3, D13).
7. Closing: the commercial ROMs on the maintainer's Mac, dossier review,
   held-out run.

Steps 3–6 touch separate files and go in parallel once step 2 has
merged (maintainer's decision, 2026-12-10); each code step goes through
an independent review before it merges.

As built, step 1 registers the gate's test ROMs (D14) pending; the
`sameboy-compare battery` comparisons of the new battery boards join in
the steps that land them, since SameBoy's side needs gb-c to load the
ROM, and the local commercial ROMs join at closing with their frame
counts, as in phase 7.

As built, step 6 lands the HuC3 in `src/core/cart/huc3.c` with
`huc3.h`, 350 of 350 lines: the mailbox, memory and `$C`/`$D`/`$E` reads
as D18, the clock as D19, the footer as D13. Details the dossier left
open, each settled by the oracles:

- Commands `$0` and `$2`, which Pan Docs does not list (Pocket Family GB2
  uses `$2`), read and write without stepping the address, as docboy's;
  SameBoy's `$2` also writes without a step (`memory.c:1044-1072`).
- `$60` copies six nibbles (`$00–$05`) and `$61` takes them back without
  touching the alarm, as docboy's; Pan Docs' "update event time" on `$61`
  is not modelled by any oracle.
- The mode register keeps its low nibble, as Pan Docs ("Only the lower
  4 bits are significant") and docboy (`keep_bits<4>`); SameBoy stores
  the whole byte (`memory.c:950`), so `$1A` is an unknown mode there and
  RAM read and write here.
- The clock is kept apart from the memory, as docboy's, rather than at
  Pan Docs' inferred `$10–$15`; days are stored in 16 bits and cut to 12
  when they count or `$61` sets them.
- A lost clock (minutes `$FFF`, days `$FFFF`) reads lost only until its
  first emulated minute: docboy's `tick_rtc()` divides by 1,440, so
  4,096 minutes become day 1 at 1,216. SameBoy keeps day `$FFFF` for
  good: its accurate clock never counts (M6), and its sync-to-host count
  rolls the day only at exactly 1,440 minutes (`timing.c:349-353`). A
  departure from SameBoy, pinned by `test_huc3` ("a lost clock after a
  minute"), kept by the maintainer's decision.
- A reset puts back the chip's registers (mode 0, ROMB 1, RAMB 0, the
  mailbox's command and argument) and keeps what the microcontroller
  holds on the coin cell: memory, address, last result and clock (D19).
- A load reads a footer of at least 17 bytes, as SameBoy's
  (`gb.c:995-998`), where MBC3's reads exactly 48 (phase 7, D1), and has
  no 1997 floor, which SameBoy's HuC3 branch lacks too.
- `sameboy-compare battery` learns the HuC3 footer, its time first.
  `ram_ro` and `ram_rw` match; the six others differ by D18 and are
  registered with their measured first difference
  (`tests/sameboy-compare/CMakeLists.txt`): four write the nibbles that
  are SameBoy's live minutes and run with both footers' minutes cleared,
  so the rest of the footer must match; all six then diverge, reloaded,
  at their read of `$C`. `huc3_tick` is left out, since only gb-c's
  clock counts its minute (M6).

### D16. Budget estimate

`cart.c` 310 → about 400 of 500 (table, detection, HuC3's footer
dispatch); `mbc1.c` 86 → about 110; `mbc3.c` 307 → about 320 of 350
(MBC30; the tightest); new `mmm01.c` about 130, `m161.c` about 40,
`huc1.c` about 70, `huc3.c` about 250 (the MCU, the clock, the footer).
If `mbc3.c` would pass 350, the RTC moves to a file of its own before the
step lands.

Amended at step 1 (maintainer's decision, 2026-12-10): the estimate
counted no headers, which D17 adds to each file. With them, `mbc3.c` was
already at 352, so the clock moved to `cart/mbc3_rtc.c` in step 1, with no
behaviour change: `mbc3` 167, `mbc3_rtc` 224. `cart.c` with `cart.h`
starts at 404, so the loader's additions have about 95 lines.

## Open questions (put to the maintainer one at a time)

### Q1. Where the mapper structs go and what they count against

Today each chip's registers are a struct in `core.h` (about 45 lines for
four chips) that no row counts. Options:

- **A (recommended).** One header per mapper in `src/core/cart/`
  (`mbc3.h` with `gb_mbc3` and its functions), counted with its `.c`
  against the 350; `cart/cart.h` holds `gb_cart`, its union and the
  loader's interface, counted with `cart.c` against the 500. `core.h`
  includes `cart/cart.h`. Each budget then measures everything a board
  costs, and a new board touches only its own files and the union.
- B. Structs stay in `core.h`, uncounted, as today.
- C. One `cart/cart.h` with every struct, counted with `cart.c`.

### Q2. HuC3's microcontroller: SameBoy's model or Pan Docs and docboy's

SameBoy executes a command at the `$B` write and keeps no MCU memory
(M6); Pan Docs and docboy execute at the `$D` write over a 256-nibble
memory, with `$60`/`$61` copying the time. SameBoy fails two of docboy's
nine HuC3 ROMs (`_5x`, `_tick`); docboy's model passes all nine, but
neither model nor ROMs were checked on a cartridge. Games use the full
sequence (`$B`, `$D`, poll, `$C`, mask the low nibble), which both models
answer the same way, so the Pocket Family GB comparison should not tell
them apart.

- **A (recommended).** Pan Docs and docboy's mailbox, memory and `$C`/`$E`
  read values; every other detail (register widths, bank 0, the reads of
  other modes, the footer) SameBoy's. All nine docboy ROMs in the gate.
  A departure from the "SameBoy by default" rule, justified by Pan Docs,
  docboy and a test SameBoy fails.
- B. SameBoy's model; `huc3_command_5x` and `huc3_tick` registered
  `EXPECT fail`, analysed here.

### Q3. HuC3's clock on emulated time

SameBoy's accurate clock never advances (M6), so it cannot be the
reference for the clock's running, and gb-c counts only emulated clocks
(rule 7; phase 7, D3). Proposed: the clock counts clocks into the second
and seconds into the minute (`gb_cart` state, saved by phase 11), adding a
minute every 60 emulated seconds and a day every 1,440 minutes, days
wrapping at 12 bits (docboy) or 16 (SameBoy) as Q2 settles. The footer's
time is the Unix time passed in minus the seconds into the minute, and a
load adds the whole minutes since then, as SameBoy's sync-to-host branch
(`timing.c:347-357`). `gb_reset()` keeps the clock and alarm, as phase
7's D14 for MBC3 (battery-backed), where SameBoy clears them as a side
effect of its layout. Consequence: `sameboy-compare frames` on Pocket
Family GB holds only while no emulated minute ends with the clock shown
(SameBoy's stays frozen); its frame count is chosen under 3,600 frames
from power-on, or the first difference is documented as this one.

- **A (recommended)** as above.
- B. Follow SameBoy's accurate mode (a frozen clock): passes the frame
  comparison at any length, but no HuC3 game's clock would ever run.

### Q4. The held-out tests

Proposed, not debugged while the phase is developed and run at closing:
Pocket Bomberman and Daikaijuu Monogatari II (HuC1), and the three other
Mani 4 in 1 MMM01 dumps (Bubble Bobble, Gambaruger, R-Type II), each
compared frame by frame with SameBoy from power-on with an input script
that reaches play (local, `skipped` in CI). No test ROM is held out: the
gate's test ROMs are the only ones these boards have.

## Decisions taken on the open questions

### D17. One header per mapper, counted with its file (Q1)

Each mapper's registers leave `core.h` for a header of its own in
`src/core/cart/` (`mbc3.h` with `gb_mbc3` and the functions `mbc3.c`
exports), counted with its `.c` against the 350 lines; `cart/cart.h`
holds `gb_cart`, its union and the loader's interface, counted with
`cart.c` against the 500. `core.h` includes `cart/cart.h` so that
`gb_core_t` still holds the whole machine by value (`AGENTS.md`, rules 5
and 6). The move is part of D8's `refactor:` step. The other units'
units (APU, PPU, timer, serial, joypad, DMA, bus) left `core.h` for one
header each in a separate `refactor:` outside this phase, so that every
budget counts its header (maintainer's decision, 2026-12-10): after it,
`core.h` holds only `gb_core_t` and the cartridge's declarations, which
this step moves out.

### D18. HuC3's microcontroller as Pan Docs and docboy's (Q2)

The mailbox follows Pan Docs ("HuC3") and docboy (`huc3.tpp`): a `$B`
write stores the command and argument; a `$D` write with bit 0 clear
executes it; `$D` reads 1 (always ready); `$C` reads
`$80 | command << 4 | result`; the MCU keeps a 256-nibble memory, with
commands `$1`, `$3`, `$4`, `$5` and the extended `$60` (time to `$00–$06`),
`$61` (`$00–$06` to the time) and `$62` (result 1); `$E` reads `$C0`
(dark, as HuC1). Everything else follows SameBoy (M6): ROM bank 7 bits
with bank 0 allowed, RAM bank masked by the RAM size, RAM mode `$0`
read-only and `$A` read and write, reads in any other mode 1, and the
`.sav` footer's layout (D13), whose alarm fields are taken from the
memory's `$58–$5E` and its alarm flag from `$5F` bit 0, where SameBoy
keeps them. docboy's nine `huc3_*` ROMs are gate tests expected to pass.
A departure from SameBoy by default (`AGENTS.md`, oracles), justified by
Pan Docs' description, docboy's model and `huc3_command_5x`, which
SameBoy fails for want of the memory (maintainer's decision, 2026-12-10).

### D19. HuC3's clock runs on emulated time (Q3)

The clock counts clocks into the second (4,194,304 a second, as MBC3's) and
seconds into the minute, adds a minute every 60 emulated seconds and a day
every 1,440 minutes, with days kept in 12 bits, the three nibbles Pan Docs
gives them (`$13–$15`) and docboy keeps (`huc3.tpp`, `tick_rtc`). It runs
lazily from the bus as MBC3's (phase 7, D14), `STOP` and `HALT` included,
and `gb_reset()` keeps it with the alarm, since the MCU runs on the
cartridge's coin cell; only `gb_cart_load()` clears it. The `.sav` footer
keeps SameBoy's layout (D13): its time is the Unix time passed in minus
the seconds into the minute, the moment of the last minute counted; a load
adds the whole minutes since then, as SameBoy's sync-to-host branch
(`timing.c:347-357`), the days at once, and keeps the remainder as seconds
into the minute. SameBoy's accurate-mode clock, which never advances (M6),
and its reset, which clears the clock, are not followed. Pocket Family
GB's frame comparison is held under 3,600 frames from power-on, so no
emulated minute ends on either core, or its first difference is shown to
be this one and documented (maintainer's decision, 2026-12-10).

### D20. Five commercial ROMs held out (Q4)

Not debugged while the phase is developed and run at closing: Pocket
Bomberman and Daikaijuu Monogatari II (HuC1), and the three other Mani 4
in 1 MMM01 dumps (Bubble Bobble, Gambaruger, R-Type II), each compared
frame by frame with SameBoy from power-on with an input script that
reaches play; local, `skipped` in CI, checked on the maintainer's
machine, with the frame count fixed when they are run. No test ROM is
held out, since the gate's are the only ones these boards have
(maintainer's decision, 2026-12-10).

### D21. HuC3's tone generator stays out, with the LED

The tone generator (M9) is not modelled in this phase: command `$6E` is
accepted and plays nothing, as SameBoy, docboy and GBE+ do. Like the
infrared LED (D2), it is an output of the cartridge, and it moves to phase
20 with the HuC cartridges' infrared link. GBE+ is read for phases 20 and
21 (M9) (maintainer's decision, 2026-12-10).

### D22. The receiver reads dark; SameBoy's echo moves to phase 20

HuC1's and HuC3's receivers read dark whatever their own LED does, as
docboy's, against SameBoy's echo of the cartridge's LED (M8). The echo is
a mechanism of the receiver, which phase 20 models with the infrared link;
its noise is SameBoy's formula of its own `div_counter` and
`display_cycles`, and no gate test or game of this phase sees it
(maintainer's decision, 2026-12-10, review of step 4).

### D23. HuC1's ROM bank powers on at 1

HuC1's ROM bank register powers on at 1, as docboy's (`reset()`,
`huc1.tpp:175-180`). SameBoy's register powers on at 0 and its mapping
shows bank 1 only until its next write to the cartridge remaps it
(`GB_reset_mbc()`, `mbc.c:291`; `memory.c:1014`): a cache of SameBoy's,
not a mechanism of the chip (`AGENTS.md`, rule 1). Only a game that writes
`$0000–$1FFF` or `$4000–$7FFF` before its first ROM bank would see the
difference; none of the gate does (maintainer's decision, 2026-12-10,
review of step 4).

## Commercial ROMs (D14)

Run on the maintainer's Mac at closing, 2026-12-10, from power-on with the
official boot ROM, each named by its SHA-256 in
`tests/sameboy-compare/CMakeLists.txt` and `skipped` without
`GB_LOCAL_ROMS` (`AGENTS.md`, rule 10). Every game was played with one
script, `scripts/menu-start-6000.txt` (Start, then A, alternately every
120 frames from 300 frames after the `$0100` handoff, about frame 635 from
power-on, each held 4 frames): it picks a multicart
menu's first game and takes every game past its title, which the frames
saved at closing show.

| ROM | Board | Frames | Against | Result | Where it gets |
|---|---|---|---|---|---|
| Momotarou Collection | MBC1M | 6,000 | SameBoy | no difference | a platform level |
| Momotarou Collection 2 | MMM01 (`$0D`, menu last) | 6,000 | SameBoy | no difference | Momotarou Densetsu Gaiden's intro and menu |
| Mani 4 in 1 Bouken-jima II (1 MiB) | MMM01 (`$11`) | 6,000 | SameBoy | no difference | Higgins in level 1 |
| Pokémon Card GB | HuC1 | 6,000 | SameBoy | no difference | Dr. Ooyama's laboratory |
| Pocket Family GB | HuC3 | 3,500 (D19) | SameBoy | no difference | the house, with the clock and the telephone menu |
| Mani 4 in 1 Tetris | M161 | 4,000 each | docboy | no difference | each of its four games in play |

The M161's menu waits for a button: with no input it stays on the menu
for 4,000 frames and never writes the latch, so it is played with
`scripts/m161-{tetris,alleyway,yakuman,tennis}.txt` (Down to the game's
entry, A, then Start and A). `tools/docboy-compare` had stopped building
when the input script moved to `tools/common` in phase 9, and its `frames`
compared gb-c's `GB_PIXEL_LCD_OFF` with docboy's white from the first blank
frame; both are fixed at closing, and `frames` takes `--input` and
`--input-file` as `sameboy-compare frames` does, landing them at every
M-cycle while docboy is halted or stopped (review of PR #153, S1). The tool stays outside
CTest, so this comparison is run by hand.

The `.sav` (D13), with `sameboy-compare battery` for 3,000 frames and
2,300,000 instructions reloaded (no input: `battery` takes none):
Pokémon Card GB (HuC1, 32 KiB), Momotarou Collection 2 (MMM01, 8 KiB) and
Momotarou Collection (MBC1M, 8 KiB) save the same bytes and run alike
reloaded. Only Pokémon Card GB's holds data the game wrote: it fills
32,765 of its 32,768 bytes in its first 3,000 frames. Neither Momotarou
writes its RAM in 6,000 frames, with or without the script, so their
comparison sees the load's `$FF` on both sides and shows only that the
`.sav` has the right size and reloads (review of PR #153, S4). The MMM01's
and MBC1M's RAM mapping is covered by `test_mmm01` and `test_mbc1`, and
their `.sav` is the raw RAM, the code path phase 7's MBC1 ROMs check;
the maintainer accepted it so (2026-12-10). Pocket Family GB's 32 KiB of RAM match and its footer differs in
one byte, the days' high byte (32,779): SameBoy `$1000`, gb-c 0. The game
writes 1 to nibble 6 of the microcontroller's memory, which SameBoy reads
as its live days (`memory.c:1044-1072`) and gb-c, as Pan Docs and docboy,
keeps in the memory (D18), the same departure as docboy's six HuC3 ROMs.
With both footers' minutes and days cleared the rest matches, alarm
included, and reloaded the two run alike for 2,300,000 instructions, with
and without the script. Registered with `--rtc-width-mask`, which on a
HuC3 now clears both footers' minutes and days (D18's live clock in
SameBoy), so the RAM, the footer's time and the alarm stay compared and
the reload runs under CTest (maintainer's decision, 2026-12-10; review of
PR #153, S2). docboy's four HuC3 ROMs that already ran with the mask keep
passing with days cleared too.

## Held-out run

D20's five ROMs, run once at closing, 6,000 frames from power-on against
SameBoy with `menu-start-6000.txt`, 2026-12-10:

| ROM | Board | Result | Where it gets |
|---|---|---|---|
| Pocket Bomberman | HuC1 | no difference | Bomberman in a level |
| Daikaijuu Monogatari II | HuC1 | no difference | its name entry |
| Mani 4 in 1 Bubble Bobble | MMM01 (`$11`) | no difference | round 01 |
| Mani 4 in 1 Gambaruger | MMM01 (`$11`) | no difference | a robot fight in the city |
| Mani 4 in 1 R-Type II | MMM01 (`$11`) | no difference | a level, paused by Start |

Five of five match SameBoy on the first run. Daikaijuu Monogatari II
stops at its name entry: no script tried (A held 4, 8 or 30 frames,
Right or Down with A, Start to the end mark) wrote a kana, on either core,
and with every one of them the two cores stay alike for 6,000 frames. It is
not a difference, so it is not debugged; reaching play needs that screen
understood or a `.sav` past it. The five stay registered with the
generic script, as normal tests now that the phase is closing.

## Closing review

Every mechanism in this dossier against the code, 2026-12-10:

| Mechanism | Where | State |
|---|---|---|
| M1, MBC1M | `src/core/cart/mbc1.c` (`mbc1m` flag) | SameBoy's wiring: BANK1's four lines, BANK2 on lines 18–19, the 0 → 1 rule on all five bits, RAM bank 0 (D10) |
| M2, MBC30 | `cart/mbc3.c` (`mbc30` flag) | 8-bit ROMB, RAM banks 4–7 reaching RAM (D10) |
| M3, MMM01 | `cart/mmm01.c` | SameBoy's four choices (D11), menu-first dumps through `menu_first` |
| M4, M161 | `cart/m161.c` | docboy's latch (D12) |
| M5, HuC1 | `cart/huc1.c` | SameBoy's registers (D12), the receiver dark (D22), ROM bank 1 at power-on (D23) |
| M6, HuC3 | `cart/huc3.c` | Pan Docs' and docboy's mailbox and memory (D18), the clock on emulated time kept across a reset (D19), SameBoy's footer (D13) |
| M7, detection | `cart/board.c` (`gb_cart_detect()`) | once, at load: MMM01, then M161 by title, then the header refined by MBC1M and MBC30 (D9) |
| M8, infrared | `huc1.c`, `huc3.c` | dark, as docboy; SameBoy's echo moves to phase 20 (D22) |
| M9, tone generator | `huc3.c` | `$6E` accepted, silent; phase 20 (D21) |

The gate, criterion by criterion:

| Criterion | State |
|---|---|
| `multicart_rom_8Mb`, `mbc3-tester`, `zoomten/mbc30`, `mbc/huc3/*` (9) | pass (steps 3 and 6); `ctest -L phase10`: 28 of 28 |
| Unit tests per rule, mapper, HuC1's dark infrared, HuC3's commands, clock and alarm | `test_cart` (detection and the loader), `test_mbc1`, `test_mbc3`, `test_mmm01`, `test_m161`, `test_huc1`, `test_huc3` |
| The `.sav` byte for byte | zoomten's MBC30 and `ram_ro`, `ram_rw` match; the six other HuC3 ROMs differ by D18 alone, each registered with its measured first difference; Pocket Family GB matches with D18's minutes and days masked; HuC1, MMM01 and MBC1M on the commercial ROMs match |
| Commercial ROMs, one per board | above |
| Dossier review | this section |
| Held-out | five of five, above |
| Line budgets | below |

Open questions and loose ends, each resolved or deferred:

- Q1–Q4: decided (D17–D20).
- An MMM01 dumped menu first with type `$0B` and RAM declared only by its
  first game: SameBoy's header repair gives it RAM (`mbc.c:192-198`),
  gb-c's loader repairs nothing (phase 7, D10). No local dump is like that
  (the four Mani `$11` menus and their first games all declare `$00`);
  deferred until a dump shows it (review of PR #146, S1; of PR #148).
- MMM01 and MBC1M RAM banking where SameBoy and docboy part (M1, M3): no
  known cartridge has the RAM that shows it.
- M161: the latch's three bits on a ROM over 256 KiB, and `$A000–$BFFF`
  reading the external data bus where docboy reads `$FF` (review of
  PR #150, S1, S2): no M161 cartridge has more ROM or any RAM.
- HuC1's ROM bank at power-on (D23) and HuC3's lost clock after its first
  minute (step 6): departures from SameBoy taken by the maintainer, each
  pinned by a unit test; no game of the gate or the held-out shows them.
- The infrared echo and the tone generator: phase 20 (D21, D22).
- `battery` takes no input script, so the `.sav` comparisons run the games
  without input; the frame comparisons with input cover what the games
  write while played.

## Line budget

At closing, with each unit's header (`AGENTS.md`; D17), in lines:

| File | Lines | Budget |
|---|---|---|
| `cart.c` + `cart.h` | 397 | 500 |
| `board.c` + `board.h` | 240 | 250 |
| `mbc1.c` + `.h` | 128 | 350 |
| `mbc2.c` + `.h` | 106 | 350 |
| `mbc3.c` + `.h` | 178 | 350 |
| `mbc3_rtc.c` + `.h` | 224 | 350 |
| `mbc5.c` + `.h` | 130 | 350 |
| `mmm01.c` + `.h` | 191 | 350 |
| `m161.c` + `.h` | 68 | 350 |
| `huc1.c` + `.h` | 131 | 350 |
| `huc3.c` + `.h` | 350 | 350 |

`huc3.c` sits exactly at its budget: the tone generator and the infrared
link of phase 20 will need room of their own.

## Proposed amendments to the roadmap

Phase 10's deliverables say "MMM01, M161, HuC1 and HuC3, one file each.
M161 follows docboy; HuC3's microcontroller follows Pan Docs and docboy
(D18); the others follow SameBoy, with docboy read beside it and every
disagreement documented." HuC3's clock follows D19:
"HuC3's clock on emulated time, kept across a reset, its alarm and `.sav`
footer as SameBoy writes them". The held-out criterion names D20's five
ROMs.

## Decision log

| Date | Decision |
|---|---|
| 2026-12-10 | D1–D7 (maintainer, roadmap refinement, PR #132). |
| 2026-12-10 | D17 (Q1, maintainer's decision): one header per mapper in `src/core/cart/`, counted with its file; `gb_cart` in `cart/cart.h`, counted with `cart.c`. Splitting the rest of `core.h` per unit is a separate refactor. |
| 2026-12-10 | D18 (Q2, maintainer's decision): HuC3's microcontroller as Pan Docs and docboy's mailbox and memory; the rest of HuC3 as SameBoy's. |
| 2026-12-10 | D19 (Q3, maintainer's decision): HuC3's clock on emulated time, minutes every 60 s and 12-bit days, kept across a reset; footer as SameBoy's with the time of the last minute; Pocket Family GB compared under 3,600 frames. |
| 2026-12-10 | D20 (Q4, maintainer's decision): held out Pocket Bomberman, Daikaijuu Monogatari II (HuC1) and the Mani 4 in 1 Bubble Bobble, Gambaruger and R-Type II (MMM01), against SameBoy; no test ROM held out. |
| 2026-12-10 | D21 (maintainer's decision): HuC3's tone generator not modelled, moved to phase 20 with the infrared; GBE+ and Shonumi's articles read (M9), for phases 20 and 21. |
| 2026-12-10 | D22 (maintainer's decision, review of step 4): HuC1's and HuC3's receivers read dark, as docboy's; SameBoy's echo of the cartridge's own LED (`ir_run()`) moves to phase 20. |
| 2026-12-10 | D23 (maintainer's decision, review of step 4): HuC1's ROM bank powers on at 1, as docboy's, not SameBoy's remap of `bank_low` (0) at its first cartridge write. |
| 2026-12-10 | D8–D16 confirmed one at a time by the maintainer as proposed, but D15: steps 3–6 go in parallel once step 2 has merged. |
| 2026-12-10 | D16 amended at step 1 (maintainer's decision): with its header (D17), `mbc3.c` reached 352 of 350, so the MBC3's clock moved to `cart/mbc3_rtc.c` before any board landed. |
| 2026-12-10 | HuC3 at step 6 (maintainer's decision, review of #149): a lost clock reads lost until its first emulated minute, as docboy's `tick_rtc()` (D19), not for good as SameBoy's; recorded as a departure and pinned by `test_huc3`. |
| 2026-12-10 | Closing (D15, step 7): the five commercial ROMs match SameBoy and the M161 docboy, all in play; the `.sav` matches but for Pocket Family GB's days, registered as D18's departure (maintainer's decision); `docboy-compare` built again and given an input script; held-out five of five; dossier reviewed; budgets within. |
| 2026-12-10 | Phase 10 closed by the maintainer: every gate criterion met (PR #153); phase 11 active. The five held-out ROMs carry the gate label as normal tests. |
| 2026-12-10 | Draft: SameBoy measured on the gate ("What SameBoy does on the gate tests"); the maintainer's dumps checked against the detection rules (M7); D8–D16 proposed; Q1–Q4 open. The pre-research notes are absorbed and deleted. Phase 9 stays active until the maintainer closes it. |
