# Phase 7 research dossier — Mappers and `.sav`

This is the phase 7 dossier required by the phase cycle in `AGENTS.md`. It is
written before any phase 7 code and reviewed by the maintainer first. It
lists the hardware mechanisms in scope, how SameBoy and docboy model them and
where they differ, the pitfalls gb-cycle hit, what SameBoy does on the gate
tests (measured, not assumed), the test lists, and the decisions proposed to
the maintainer (D-numbers, decision log at the end). It absorbs and replaces
the pre-research notes `docs/research/phase-7-notes.md` (2026-12-05), which
this change deletes; every note was checked against its source and is
either confirmed below or corrected.

**Status: reviewed, 2026-12-06.** D1–D9 were taken by the maintainer while
the roadmap was refined (PR #85). D10–D19 were accepted at the review.
Q1–Q6 were put to the maintainer one at a time and are decided (D20–D25).
Development can start with D18's first step. Closing (D18, seventh step,
2026-12-07): the commercial ROMs, the held-out run, D26 and the closing
review are recorded below. **Phase 7 closed by the maintainer, 2026-12-07.**

Phase 7 adds the mappers of the DMG library beside the no-mapper and MBC1
cartridges phase 3 built: MBC2, MBC3 with its real-time clock, MBC5 with
rumble, and ROM+RAM; and the battery-backed `.sav` buffer the frontend
stores. DMG only; gb-c is a DMG-B (`AGENTS.md`).

Metaphor: the cartridge is a library with one reading desk. The CPU can only
see one shelf at a time through the `$4000–$7FFF` window; the mapper is the
librarian who swaps the shelf when the CPU writes a note into the
`$0000–$7FFF` slot. MBC3 also keeps a clock on the wall, with its own
battery and crystal: it runs whether the reader is awake, asleep in `STOP`
or gone home (the console off). To read it without the hands moving
mid-read, the reader asks the librarian for a photograph (the latch).

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| Pan Docs | `gbdev/pandocs` `190746a8` | `MBCs.md`, `nombc.md`, `MBC1.md`, `MBC2.md`, `MBC3.md`, `MBC5.md`, `The_Cartridge_Header.md` |
| GBCTR | `8a7a0128e6cf3ca59cdfdf802d08cf9c53c01d21` | `chapter/cartridges/mbc1.typ`, `mbc2.typ`, `mbc5.typ`; `mbc3.typ` is a stub; `chapter/console/memory-buses.typ` ("Undriven bus values") |
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/mbc.c` (`GB_cart_defs`, `GB_update_mbc_mappings`, `GB_configure_cart`, `GB_reset_mbc`), `Core/memory.c` (`read_mbc_rom` `:288`, `read_mbc_ram` `:355-458`, open bus `:809-818`, `write_mbc` `:840-900`, `write_mbc_ram` `:1243-1317`), `Core/timing.c` (`GB_rtc_set_time` `:345-418`, `rtc_run` `:420-450`, bus decay `:543-550`, `rtc_run` call `:560`), `Core/gb.c` (`rtc_save_t` `:789-813`, `GB_save_battery_size` `:827`, `GB_save_battery_to_buffer` `:846-881`, `GB_load_battery_from_buffer` `:970-1072`) |
| docboy | commit `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | `src/docboy/docboy/cartridge/` (`nombc`, `mbc1`, `mbc2`, `mbc3`, `mbc5`), `tests/config/dmg.json`; history of `tests/results/dmg/cpp/latch-rtc-test.png` (`82d3ad4`, `f42b3b2`) |
| docboy-test-suite | commit `e417e4e7cf1bf9f978b028a8f72204c7e1bfc5dd` | `source/dmg/mbc/mbc3/*.asm` |
| CasualPokePlayer test-roms | branch `latch-rtc-test` at `0f5f4e09` | `src/intro.asm` |
| GBEmulatorShootout | commit `e7e6d80768bfea8139bfe1fb51e53acb508ab27a` | `testroms/cpp.py`, `testroms/cpp/` (ROMs and references); history of `latch-rtc-test.png` (`836ec3c`, 2021) |
| Mooneye Test Suite | c-sp v7.0 | `emulator-only/mbc2`, `mbc5`; `acceptance/oam_dma/sources-GS` |
| gbmicrotest | c-sp v7.0 | `mbc1_rom_banks`, `mbc1_ram_banks` (`$FF82`) |
| gb-cycle | `fca4fb1f` | `docs/hardware/CARTRIDGES-MBC.md`, `docs/roadmap/06-cartridges.md`, `docs/TODO.md`: lessons only (`AGENTS.md`, oracles) |

## Where gb-c stands

- `src/core/cart.c` (161 lines) holds the header check, the lent ROM, the
  cartridge RAM, no-mapper and MBC1. `src/core/bus.c` (836 lines) only calls
  `gb_cart_read()` and `gb_cart_write()` for `$0000–$7FFF` and
  `$A000–$BFFF`.
- **Line budgets.** The phase 5 and 6 dossiers left "bus 977 of 1,000" for
  this phase: that figure counted `cart.c` with the bus. The roadmap
  refinement gave the cartridge its own row of 1,000 lines and took `cart.c`
  out of the bus row (D8, `AGENTS.md`), so the bus stands at 836 of 1,000
  and the cartridge at 161 of 1,000. The question is closed; D19 estimates
  the phase's cost.
- Cartridge RAM lives in `gb_core_t`, capped at 32 KiB (`GB_CART_RAM_MAX`,
  `src/core/core.h`) and filled with `$FF` at load, as SameBoy and docboy
  (`mbc.c`, `GB_configure_cart`; docboy `6f66c58`); docboy's
  `mbc1_initial_ram` checks it and passes on SameBoy.
- Disabled or absent RAM reads `$FF` (`docs/research/phase-3.md`, D5).
- The loader refuses any header type but `$00`–`$03`
  (`GB_ERR_UNSUPPORTED`).

## Mechanisms in scope

### M1. MBC2

- Two registers inside `$0000–$3FFF`, chosen by address bit 8: RAMG with
  A8 = 0, ROMB with A8 = 1 (GBCTR; Pan Docs; SameBoy `addr & 0x4100`,
  `memory.c:853-856`; docboy `test_bit<8>`). Writes to `$4000–$7FFF` go
  nowhere.
- RAMG: 4 bits, `%1010` enables (GBCTR). ROMB: 4 bits, `%0000` becomes
  `%0001` (GBCTR, SameBoy `mbc.c:82-87`, docboy).
- RAM: 512 × 4 bits inside the chip, addressed by A0–A8, echoed over
  `$A000–$BFFF`. On a read the upper nibble is undriven and "usually 1"
  (GBCTR); SameBoy and docboy return `value | $F0`. SameBoy stores the whole
  byte written (`write_mbc_ram`), docboy too; only the read masks.

### M2. MBC3 banking

- RAMG at `$0000–$1FFF`, low nibble `$A` enables (Pan Docs; SameBoy
  `memory.c:860`; docboy `mbc3.tpp:40`). CasualPokePlayer's
  `ramg-mbc3-test` checks the width and passes on SameBoy.
- ROMB at `$2000–$3FFF`: 7 bits, 0 → 1 (Pan Docs; SameBoy masks with `$7F`
  then maps 0 to 1, `mbc.c:88-97`). docboy keeps 8 bits
  (`mbc3.tpp:44`), which is MBC30's width; no gate test writes bit 7.
- RAMB at `$4000–$5FFF`: SameBoy keeps 3 bits and bit 3 as "RTC mapped"
  (`memory.c:862-865`). RAM banks 0–3; on an MBC3 with RTC, banks 4–7 read
  `$FF` and ignore writes (`memory.c:450`, `:1311`), without RTC they alias
  banks 0–3. With bit 3 set, selectors `$08`–`$0C` map S, M, H, DL, DH, and
  `$0D`–`$0F` read open bus (`memory.c:414-424`). docboy keeps 4 bits and
  answers `$FF` for anything else (`mbc3.h:83`). CasualPokePlayer's
  `rtc-invalid-banks-test` covers exactly these selectors and passes on
  SameBoy (the open bus it reads has decayed to `$FF`, M7).
- Latch at `$6000–$7FFF`: M4.

### M3. MBC3 real-time clock

- Registers (Pan Docs): S 0–59, M 0–59, H 0–23 (6, 6 and 5 bits), DL the
  low 8 bits of the day counter, DH bit 0 day bit 8, bit 6 halt, bit 7 day
  carry. Reads return only those bits: SameBoy masks the latched copy on
  every read (`memory.c:417-421`), docboy masks on read and on write.
- **Width on write.** SameBoy stores the whole byte written
  (`rtc_real.data[bank] = value`, `memory.c:1294`) and counts on that
  byte; docboy keeps only the register's bits (`mbc3.tpp:116-130`). They
  differ when a write sets an unused bit: docboy's
  `mbc3_rtc_write_out_of_range_tick` writes `$7B` to S and expects 0 one
  second later (6 bits keep `$3B` = 59, which rolls to 0); SameBoy counts
  `$7B` → `$7C` and reads `$3C` = 60, and fails. Pan Docs gives the ranges,
  not the widths of the cells. Decided by Q2 (D21).
- **Counting.** One second is 4,194,304 clocks (SameBoy
  `rtc_second_length = clock_rate × 2` in its 8 MiHz units, `timing.c:425`;
  docboy `Specs::Frequencies::CPU`). Each second increments S; S = 60 rolls
  into M, M = 60 into H, H = 24 into the 9-bit day counter, whose overflow
  sets the carry, which stays until the program clears it (Pan Docs;
  SameBoy `GB_rtc_set_time`, `timing.c:388-417`; docboy `tick_rtc`). An
  out-of-range value counts up until it wraps at the width (SameBoy at 8
  bits, docboy and gb-c at the register's bits after the write mask; D21).
- **Halt.** With DH bit 6 set nothing counts and the sub-second counter
  holds (SameBoy `timing.c:435-438`; docboy `on_tick`). docboy's
  `mbc3_rtc_stopped` and `_stopped_recover` check it.
- **Sub-second counter.** A write to S clears it in both (SameBoy
  `memory.c:1291-1293`; docboy `mbc3.tpp:118`). docboy's
  `reset_on_write_*` tests check it to the M-cycle (`round1`, `round2`).
  It is not saved in the `.sav` footer.
- **Own crystal.** The RTC runs from the cartridge's 32.768 kHz crystal, so
  it counts while the CPU halts or stops: SameBoy runs `rtc_run` on every
  advance, `STOP` included (`timing.c:560`); docboy since `88b2033`
  ("RTC is ticked even while STOPped"). docboy's
  `interactive/mbc3_rtc_gb_stopped_recover` checks it, with a button press
  to leave `STOP` (phase 6's input script).
- **Time source.** SameBoy's `GB_RTC_MODE_ACCURATE` counts emulated clocks
  (`timing.c:434-443`); `GB_RTC_MODE_SYNC_TO_HOST` reads `time(NULL)`.
  `AGENTS.md` rule 7 allows only the first (D3).
- **Power-on.** All registers 0, halt clear (SameBoy zeroes its `mbc`
  section, `mbc.c`; docboy). docboy's `mbc3_rtc_initial_values` passes on
  SameBoy. The 4 µs access delay Pan Docs recommends has no test and no
  model in SameBoy or docboy.

### M4. The RTC latch: three models, two references

| Source | What latches | Where |
|---|---|---|
| Pan Docs | writing `$00` then `$01` | `MBC3.md`, "6000-7FFF" |
| SameBoy | any write to `$6000–$7FFF` | `memory.c:866-869` |
| docboy | a rising edge of bit 0 of the value written | `mbc3.tpp:55-60` |

Measured on SameBoy with each model in turn (harness below), on the six
docboy latch ROMs and CasualPokePlayer's `latch-rtc-test`:

| Test | SameBoy | rising edge | `$00`→`$01` |
|---|---|---|---|
| docboy `latch_0_to_1`, `0_to_3`, `4_to_3` | pass | pass | `0_to_1` only |
| docboy `latch_0_to_2`, `1_to_0`, `1_to_1` | fail | pass | pass |
| `latch-rtc-test`, shootout reference | pass | fail | fail |
| `latch-rtc-test`, docboy reference | fail | pass | fail |

The two references are pictures of the same ROM (SHA-256 `2df0db7b…`) and
contradict each other. `latch-rtc-test` writes random values into the RTC,
reads the latched copy back and latches with one random write, 52 times
(`src/intro.asm`). GBEmulatorShootout's picture has been there since 2021
(`836ec3c`, Daid) and every row of it differs, as when every write latches.
docboy used the same picture until `f42b3b2` (2025-10-17, "improve
emulation of RTC"), which replaced it with its own model's output together
with its new latch ROMs. Neither picture nor any docboy ROM is said to come
from hardware, and Pan Docs' sequence fails both sets. Decided by Q1
(D20).

### M5. MBC5

- RAMG at `$0000–$1FFF` is a full 8-bit compare: only `$0A` enables
  (GBCTR, "it is a full 8-bit register so upper bits matter"; SameBoy
  `memory.c:874`). docboy compares the low nibble (`mbc5.tpp:61`). No gate
  test writes `$xA` with a high nibble; GBCTR and SameBoy agree, so gb-c
  follows them.
- ROMB: low 8 bits at `$2000–$2FFF`, bit 8 at `$3000–$3FFF`; bank 0 is
  valid in `$4000–$7FFF` (GBCTR; SameBoy; docboy). Power-on ROMB is 1
  (SameBoy `GB_reset_mbc`; Pan Docs).
- RAMB at `$4000–$5FFF`: 4 bits, 16 banks of 8 KiB. With rumble, bit 3
  drives the motor and bits 0–2 select RAM (SameBoy `memory.c:877-884`;
  docboy, which calls a rumble callback on each change of the bit).
- ROM sizes up to 8 MiB (Mooneye `rom_64Mb`, docboy `mbc5_8mb_banks`); RAM
  up to 128 KiB (header code `$04`), which D5 lets `gb_core_t` hold.

### M6. ROM+RAM (`$08`, `$09`)

Pan Docs: up to 8 KiB of RAM "connected at `$A000–BFFF`, using a discrete
logic decoder in place of a full MBC chip": no gate, always on. docboy
agrees (`nombc.tpp:27-44`). SameBoy never enables it: `GB_NO_MBC` returns
from `write_mbc` and `mbc_ram_enable` stays false, so every read is open
bus and every write is lost (`memory.c:843`, `:401-406`,
`:1271-1272`). No commercial game and no test uses these types. Decided
by Q4 (D23).

### M7. Open bus at `$A000–$BFFF`

GBCTR ("Undriven bus values"): the external data lines have pull-ups; an
undriven read returns 1 bits, except that bits driven low shortly before
may still read 0 or 1. SameBoy models it as its last main-bus value, which
becomes `$FF` 12 clocks after the last driven read (`memory.c:809-818`,
`timing.c:543-550`), for disabled RAM, absent RAM and unmapped RTC
selectors, and calls it "very naïve due to my lack of a cart that properly
handles open-bus scenarios". gb-c reads `$FF` (`docs/research/phase-3.md`,
D5); OAM DMA from `$A0`–`$BF` with no RAM follows the same read (phase 4,
closing review).

Measured: on every gate ROM, each open-bus read SameBoy answers is `$FF`.
Mooneye `mbc2/bits_ramg` makes 139,008 of them, `mbc2/ram` 32,
`ramg-mbc3-test` 240, `rtc-invalid-banks-test` 48, all `$FF`: the reading
instruction's last driven byte is more than 12 clocks old, or was `$FF`.
Forcing every open-bus read to `$FF` changes no verdict. Decided by Q5
(D24).

### M8. The header

- Types in scope: `$00`–`$03` (built), `$05`, `$06` (MBC2), `$08`, `$09`
  (ROM+RAM), `$0F`–`$13` (MBC3), `$19`–`$1E` (MBC5). Battery types:
  `$03`, `$06`, `$09`, `$0F`, `$10`, `$13`, `$1B`, `$1E` (Pan Docs;
  SameBoy `GB_cart_defs`).
- RAM size at `$0149`: 0, 2, 8, 32, 128, 64 KiB for codes 0–5 (Pan Docs;
  SameBoy `ram_sizes`). MBC2 always has 512 cells. A RAM size smaller than
  a bank wraps (SameBoy masks with `mbc_ram_size - 1`); `ramg-mbc3-test`
  declares 2 KiB on an MBC3.
- SameBoy repairs headers: a type without RAM but a non-zero RAM size
  becomes the type with RAM (`mbc.c:199-206`); a type `$00` ROM over 32 KiB
  becomes MBC3 (`mbc.c:189-192`); an MBC3 over 2 MiB or with more than
  32 KiB of RAM becomes MBC30 (`mbc.c:260-264`); MBC1M and MMM01 are
  guessed from the ROM's contents (`mbc.c:165-178`, `:254-257`). The
  roadmap already rules these out: no fallback to a nearby mapper and no
  detection of the ROM's content (`AGENTS.md`, rule 3; D10).

### M9. The `.sav` buffer

- Layout (D1): the cartridge RAM as is (MBC2: 512 bytes, one cell per byte
  as written), then for MBC3 with RTC the 48-byte footer of BGB and VBA-M:
  live S, M, H, DL, DH, then latched S, M, H, DL, DH, each a little-endian
  32-bit word, then a 64-bit little-endian Unix time (`gb.c:789-813`,
  `:868-880`). Size 0 for a cartridge without battery, and for a battery
  with neither RAM nor RTC (`GB_save_battery_size`, `gb.c:827-844`).
- **Save.** SameBoy writes `time(NULL)` into the footer (`gb.c:879`).
  gb-c's frontend passes the Unix time instead (D3).
- **Load.** SameBoy copies the RAM; then, with a 48-byte footer, restores
  both register sets and advances the live clock from the footer's time to
  `time(NULL)` (`GB_rtc_set_time`, which does nothing while halted and
  steps whole days, then seconds). With no footer, a wrong size, a time in
  the future or a time before 1997-01-01 ("there weren't any RTC games
  that time"), it resets the time to now and sets DH's carry bit, "a hint
  that the clock should be reset" (`gb.c:1054-1069`). SameBoy also reads
  a 44-byte VBA footer and its own legacy one; D1 reads only the 48-byte
  one.
- **Comparing with SameBoy.** The footer's time is the one field that
  cannot match byte for byte, since SameBoy writes the host clock. And as
  gb-c masks RTC writes (D21), a ROM that writes unused RTC bits leaves
  different register words in the two footers. Decided by Q3 (D22).

### M10. Rumble

SameBoy keeps a strength and averages the motor bit over time for its
callback (`Core/rumble.c`; `rumble_on_cycles`, `timing.c:540-541`), since
games pulse the motor to set its force. docboy calls a callback with the
new state on each change. D9: gb-c reports each change of the motor line
with the clock of the change; any averaging is the frontend's.

## How SameBoy and docboy are built

SameBoy keeps every mapper in one `switch` over the cartridge type, in
`write_mbc()`, `GB_update_mbc_mappings()` and `read_mbc_ram()`, with the
banks resolved into `mbc_rom_bank`, `mbc_rom0_bank` and `mbc_ram_bank` after
each register write; reads index the ROM with them. The RTC lives beside
the mapper registers and is advanced from `GB_advance_cycles()`. docboy
has one class template per mapper, instantiated per ROM and RAM size, with
`read_rom`/`write_rom`/`read_ram`/`write_ram` and an `on_tick()` for the
RTC. gb-c's shape (D2, D11) sits between them: one file per mapper, called
from `cart.c` through a mapper number, with the banks kept in the mapper's
registers and resolved on the read, as `cart.c` does for MBC1 today.

## Pitfalls gb-cycle hit (lessons only)

- Admission policies (`Strict`, `Permissive`, `Experimental`) and a typed
  classifier for every family, mostly for mappers outside this phase. A
  small loader that refuses what it does not support is enough (D10).
- A "legacy relatch" rule (after a first `$00`→`$01`, any non-zero write
  latches again) and MBC3 selectors `$04`–`$07` kept reserved, both to pass
  CasualPokePlayer's ROMs and both left open in its TODO: the same
  contradiction M4 measures, met from the other side.
- `mbc3-tester` stayed red because its loader capped MBC3 at 2 MiB; that ROM
  needs MBC30, phase 10.
- A `rumble_on` flag polled once a frame, which samples the motor's pulses
  at random (D9).

## What SameBoy does on the gate tests

Harness: SameBoy `ea667ad7`, `GB_MODEL_DMG_B`, the official boot ROM, then
from `$0100`, RTC in `GB_RTC_MODE_ACCURATE`, joypad bounce off; verdicts by
each suite's own rule (Mooneye registers at `LD B,B`, `$FF82` for
gbmicrotest, `$FFF0` for docboy, a picture compare for the CasualPokePlayer
ROMs). Scratch code in `/mnt/project-files/phase7-dossier/` (`sbmbc.c`,
`cmp.py`), outside the repository.

| Tests | SameBoy |
|---|---|
| Mooneye `mbc2/*` (7), `mbc5/*` (8), `oam_dma/sources-GS` | 16 of 16 pass |
| gbmicrotest `mbc1_rom_banks`, `mbc1_ram_banks` | 2 of 2 pass |
| docboy `mbc1/*` (12), `mbc5/mbc5_8mb_banks` | 13 of 13 pass |
| docboy `mbc3/*` (20) and `interactive/mbc3_rtc_gb_stopped_recover` (B at clock 22,020,188 from `$0100`) | 17 of 21 pass; `latch_0_to_2`, `latch_1_to_0`, `latch_1_to_1` (M4) and `write_out_of_range_tick` (M3) fail |
| CasualPokePlayer `latch-rtc-test`, `ramg-mbc3-test`, `rtc-invalid-banks-test` (GBEmulatorShootout pictures) | 3 of 3 match |

With docboy's rising-edge latch and its write mask grafted onto SameBoy
(through SameBoy's memory callbacks), all 21 docboy MBC3 ROMs pass and
`ramg-mbc3-test` and `rtc-invalid-banks-test` still match, but
`latch-rtc-test` no longer matches the shootout's picture (it matches
docboy's). The write mask alone changes nothing but
`write_out_of_range_tick`. So the gate as the roadmap lists it cannot pass
whole on any of the three latch models: Q1 (D20) decided which side is
registered `EXPECT fail`.

The docboy ROMs are judged without a boot ROM in gb-c (docboy's runner
starts at `$0100`), while SameBoy ran its boot ROM first, so the RTC's
sub-second counter starts at a different phase (the boot ROM's length,
modulo whole seconds). Every docboy timing ROM sets
or waits on S itself, and all pass on both, so the starting phase does not
show (D14).

## Decisions

D1–D9 were taken by the maintainer while the roadmap was refined
(2026-12-03 to 2026-12-06; `docs/ROADMAP.md`, PR #85):

1. **D1.** `.sav`: raw cartridge RAM, then the 48-byte BGB/VBA-M footer for
   MBC3 with RTC, as SameBoy writes it; nothing else read or converted.
2. **D2.** Mappers outside the bus: the bus calls `gb_cart_read()` and
   `gb_cart_write()`; `cart.c` keeps the header, ROM, RAM, `.sav` and the
   dispatch; one file per mapper.
3. **D3.** RTC time: emulated clocks, as `GB_RTC_MODE_ACCURATE`; the
   frontend passes the Unix time when it saves and loads the `.sav`, and
   the core advances the RTC by the time elapsed in between.
4. **D4.** MBC1M and MBC30 move to phase 10; `multicart_rom_8Mb` leaves the
   gate.
5. **D5.** Cartridge RAM stays in `gb_core_t`, `GB_CART_RAM_MAX` 128 KiB.
6. **D6.** RTC latch: SameBoy's model to start with; the gate's latch tests
   settle the disagreement, each one documented (measured in M4; D20).
7. **D7.** Gate and held-out as the roadmap lists them, with F-1 Race,
   Pokémon Gold and Pokémon Pinball compared frame by frame with SameBoy on
   the maintainer's machine (frame count and input: D25).
8. **D8.** One `AGENTS.md` row "Cartridge + mappers", 1,000 lines; the bus
   row no longer counts `cart.c`.
9. **D9.** Rumble: a callback with the motor line and the clock of each
   change; any averaging is the frontend's.

Proposed for the review and accepted (2026-12-06):

### D10. A strict loader

The loader maps the header type to a mapper and its RAM, battery, RTC and
rumble flags from Pan Docs' table, and refuses every other type with
`GB_ERR_UNSUPPORTED`. None of SameBoy's header repairs (M8) enters: they
change the mapper from the ROM's size or contents (`AGENTS.md`, rule 3) or
fall back to a nearby type (`docs/ROADMAP.md`). An MBC3 is never MBC30
here: its ROMB keeps 7 bits whatever the ROM's size, as SameBoy's
non-MBC30 path. No gate ROM depends on a repair: their headers are
`$05`/`$06`, `$10`/`$13`, `$19`/`$1B` with matching RAM codes (checked).

### D11. Files and interface

`cart.c` keeps the header, the lent ROM, the RAM, the `.sav` buffer and a
`switch` on the mapper number; `mbc1.c`, `mbc2.c`, `mbc3.c` (with the RTC)
and `mbc5.c` each export a read of `$0000–$7FFF`, a read and a write of
`$A000–$BFFF`, a register write and a reset, on the `gb_cart` they share.
Each mapper's registers sit in a `union` inside `gb_cart` (one mapper per
cartridge), with fixed-width members (`AGENTS.md`, rule 2). No function
pointers: a `switch` keeps the dispatch visible and costs nothing on the
targets. The RTC advances through `gb_cart_advance(cart, clocks)`, called
where the timer is advanced, in blocks, `STOP` and `HALT` included (M3).

### D12. MBC2 and MBC3 banking as SameBoy's

MBC2 as M1, keeping the whole byte written in its RAM and reading
`value | $F0`, as SameBoy and docboy (the `.sav` then holds what SameBoy's
holds). MBC3 as SameBoy's (M2): RAMG low nibble, ROMB 7 bits with 0 → 1,
RAMB 3 bits plus the RTC bit, banks 4–7 reading `$FF` with an RTC and
aliasing without one, selectors `$0D`–`$0F` reading as disabled RAM does
(`$FF`, D24).

### D13. MBC5 as GBCTR and SameBoy

Full-byte RAMG, 9-bit ROMB with bank 0 valid and power-on 1, 4-bit RAMB;
with rumble, bit 3 drives the motor line (D9) and bits 0–2 select RAM.
docboy's nibble compare is not followed (M5).

### D14. The RTC counts from power-on

The RTC's registers, latched copy and sub-second counter start at 0 when
the cartridge is loaded, and count every clock from then, the boot ROM's included. A reset (`gb_reset()`) keeps them: the
clock runs on the cartridge's battery and crystal, and SameBoy keeps its
`rtc` section through `GB_reset()` (`gb.c:1713-1716`), zeroing only the
mapper registers (amended after the fifth step's review, maintainer's
decision, 2026-12-07). Without a boot ROM
the core starts at the post-boot state with the sub-second counter at 0;
no gate ROM sees the difference (above). The counter is part of
`gb_cart` and of the save state of phase 11, not of the `.sav`.

### D15. Loading and saving the `.sav`, as SameBoy

`gb_battery_size()`, `gb_save_battery(gb, buffer, size, unix_time)` and
`gb_load_battery(gb, buffer, size, unix_time)` in `gb.h`. Saving writes
D1's layout with `unix_time` in the footer. Loading copies the RAM and,
for MBC3 with RTC, takes the 48-byte footer and advances the live clock
from the footer's time to `unix_time` as `GB_rtc_set_time` does (nothing
while halted; whole days, then seconds, a bounded loop); with no footer, a
wrong size, a footer time after `unix_time` or before 852,076,800
(1997-01-01), it sets DH's carry bit and takes `unix_time` as the clock's
time, as SameBoy's `reset_rtc`. The carry is SameBoy's convention for a
lost clock, not a cartridge mechanism; it is followed so the same `.sav`
loads the same way on both.

Three details settled when the sixth step landed (D18). The footer's
register words load keeping each register's bits, as a write does (D21),
where SameBoy keeps the raw byte. The whole days are added to the day
counter at once, carry included, landing where SameBoy's day-by-day loop
lands, so a load takes the same time whatever the elapsed time; at most a
day of seconds is then counted one by one, as SameBoy's second loop. The
sub-second counter is left as it is, as SameBoy's `rtc_cycles`, which
loading does not touch. Saving takes a `const` core while the clock runs
lazily (D14): it writes the clock as a copy run up to the current clock,
and loading first runs the clock up to the load, so no stretch is counted
twice or lost.

### D16. Rumble callback

A `rumble` member in `gb_callbacks`: `void (*)(void *user, int on,
uint64_t clock)`, called when MBC5's bit 3 changes, with `gb_clock_count()`
at that write. Nothing is called for a write that leaves the bit as it was
(SameBoy and docboy compare with the previous state).

### D17. Test lists

- Already fetched (c-sp v7.0): Mooneye `emulator-only/mbc2/*`, `mbc5/*`,
  `acceptance/oam_dma/sources-GS`; gbmicrotest `mbc1_*`. Each registered
  pending (`GB_ROM_PENDING`) until its mapper lands.
- docboy, file by file from `63fba7b0` with SHA-256 (`docboy.cmake`, as
  phase 5): `mbc/mbc1/*` (12), `mbc/mbc3/*` (20),
  `mbc/mbc3/interactive/mbc3_rtc_gb_stopped_recover` (B pressed at clock
  22,020,188 from `$0100`, docboy's `trigger_at_tick`),
  `mbc/mbc5/mbc5_8mb_banks`.
  docboy's MBC1 ROMs pass on gb-c's MBC1 today; they are registered as
  gate tests at once.
- CasualPokePlayer's three ROMs and pictures from GBEmulatorShootout
  `e7e6d807` with the SHA-256 of the notes (`gb_rom_source(gbemu-shootout)`,
  `sources.cmake`), judged by `framebuffer` at the last complete frame
  after 0.5 s, the shootout's runtime (`cpp.py`). docboy's copy of
  `ramg-mbc3-test.gb` differs from the shootout's (`40117ff6…` against
  `638dc9e3…`); the shootout's is the one registered:

  ```text
  latch-rtc-test.gb          2df0db7b8cc5719a208bd59a2a0e3096cc278fe8614c0ee986b587e7803bffa5
  latch-rtc-test.png         268f295d7f530e4f3c725e0d6d8fac53dbafd696659faffe40b8694658e96193
  ramg-mbc3-test.gb          638dc9e3bcfdcae6dbed6481b37b066f911494c0937835b79403dd2d0d349ced
  ramg-mbc3-test.png         0108c6759326505814b3f9555231e25ff6c636c54025c27837845028c1d5c290
  rtc-invalid-banks-test.gb  353c72be3227f6dcd85939b54efcf31b745c20beb821a1d370eb8a7797f47bd1
  rtc-invalid-banks-test.png e7a4df7816a7eb7c1c7328e4f58a88f0a6611104d2ac2590c03826021a558e60
  ```
- Held-out, registered disabled: c-sp `rtc3test` (three subtests through
  the input script) and Mealybug `mbc/mbc3_rtc`. Not run until closing.
- Local commercial ROMs, `skipped` when missing: F-1 Race, Pokémon Gold,
  Pokémon Pinball, named by SHA-256 (`--rom-sha256`, phase 6).

### D18. Order of the work

1. Lists and bench: D17's lists, the `sameboy-compare` hooks for the
   `.sav` (D22) and the battery API stubs returning `GB_ERR_UNSUPPORTED`.
2. `cart.c` split: `mbc1.c` out of `cart.c`, the strict loader (D10),
   `GB_CART_RAM_MAX` 128 KiB with a `_Static_assert`, ROM+RAM (D23). No
   behaviour change for MBC1 (its tests stay green).
3. MBC2 (M1).
4. MBC5 and the rumble callback (M5, D16).
5. MBC3 banking and the RTC (M2–M4, D14).
6. `.sav` and elapsed time (M9, D15).
7. Closing: the three commercial ROMs on the maintainer's Mac, dossier
   review, held-out run.

Each code step goes through an independent review before it merges.

### D19. Budget

Estimate: `cart.c` about 250 (header, loader, `.sav`, dispatch), `mbc1.c`
60, `mbc2.c` 50, `mbc3.c` about 300 with the RTC, `mbc5.c` 70: about 730
of 1,000. Bus unchanged at 836 of 1,000.

### D20. The latch as SameBoy's (Q1)

Any write to `$6000–$7FFF` copies the live registers into the latched
ones (SameBoy `memory.c:866-869`). `latch-rtc-test` is judged against
GBEmulatorShootout's picture, the only reference that predates the model
it would test; docboy's `mbc3_rtc_latch_0_to_2`, `latch_1_to_0` and
`latch_1_to_1`, which need a rising edge of bit 0, are registered
`EXPECT fail` with M4's analysis (maintainer's decision, 2026-12-06).
Hardware evidence for either model would reopen it.

### D21. The RTC keeps only its registers' bits (Q2)

A write to S or M keeps 6 bits, to H 5, to DH bits 0, 6 and 7; DL keeps 8
(docboy `mbc3.tpp:116-130`). The registers are that wide in every source
(Pan Docs' ranges; SameBoy's and docboy's read masks), and a cell that
does not exist cannot hold a bit: so a write of `$7B` to S leaves 59,
which rolls to 0 a second later (docboy `write_out_of_range_tick`, which
SameBoy fails). Counting then wraps at each register's width. Grafted
onto SameBoy, the mask changes no other gate verdict (measured). It
departs from SameBoy only after a write of unused bits, where the `.sav`
footer's register words differ (D22) (maintainer's decision, 2026-12-06).

### D22. Comparing the `.sav` with SameBoy (Q3)

`tools/sameboy-compare` saves both batteries after the same ROM and
compares the RAM and the footer's 40 register bytes byte for byte; the
footer's 8-byte time is checked apart (gb-c's equals the time passed in;
SameBoy's is its host clock, `gb.c:879`). It runs after the gate's battery
ROMs that write no unused RTC bit (D21), and then loads each buffer back
into both cores and compares what the ROM reads. Wrapping SameBoy's
`time()` at link time was set aside: Apple's linker has no `--wrap`
(maintainer's decision, 2026-12-06).

### D23. ROM+RAM: RAM always on (Q4)

Header types `$08` and `$09` map up to 8 KiB of RAM at `$A000–$BFFF`
with no gate and ignore writes to `$0000–$7FFF`, as Pan Docs' discrete
decoder and docboy (`nombc.tpp:27-44`). SameBoy, which never enables
that RAM (M6), is not followed: its type table gives the RAM and nothing
reaches it, which reads as an omission rather than a model. A unit test
pins it; no ROM test or game tells them apart (maintainer's decision,
2026-12-06).

### D24. Open bus stays `$FF`, deferred (Q5)

Disabled or absent cartridge RAM, MBC3 selectors `$0D`–`$0F`, and an OAM
DMA from `$A0`–`$BF` with no RAM keep reading `$FF`
(`docs/research/phase-3.md`, D5). SameBoy's decaying bus is deferred: no
gate test sees anything but `$FF` (M7, measured), SameBoy calls its model
naïve and GBCTR calls the real bus non-deterministic. If a commercial
ROM's frames diverge because of it, it enters then, cited, with a test
that turns red without it, as phase 5's D11. This settles the open
question phase 4 carried (maintainer's decision, 2026-12-06).

**Reopened in phase 8 (maintainer's decision, 2026-12-08).** A gate test
now sees the decaying bus: Blargg `oam_bug/7-timing_effect`, compared with
SameBoy to 10,000,000 instructions (phase 8 gate), pops from disabled
cartridge RAM at entry 9,111,755 from power-on and SameBoy gives E the
byte the `POP` opcode left on the bus. gb-c now models SameBoy's external
data bus for CPU accesses and the OAM DMA's reads, so a DMA from `$A0`
with no RAM copies the bus, as in SameBoy (`src/core/bus.c`, `dma.c`;
`docs/research/phase-8.md`, step 8).

### D25. The commercial ROMs play (Q6)

F-1 Race, Pokémon Gold and Pokémon Pinball are compared frame by frame
with SameBoy from power-on with an input script each that reaches play
(phase 6's bench): F-1 Race starts a race, Pokémon Gold sets the clock and
walks, Pokémon Pinball launches a ball so the motor runs. The script sits
beside the test, and each ROM's frame count, at least 4,000 as Alleyway's,
is fixed in this dossier after both cores are measured on the
maintainer's Mac at closing (maintainer's decision, 2026-12-06).

Fixed at closing (2026-12-07), from the handoff, in frames of 70,224
clocks; the scripts and their plans are in `tests/sameboy-compare/scripts/`:

| ROM | Script | Frames compared |
|---|---|---|
| F-1 Race | Start through the menus, a Grand Prix race with the accelerator held 4,000 frames and the wheel turned both ways | 5,000 |
| Pokémon Gold (Spanish "Edición Oro", the maintainer's) | New game, the clock set at 10:00 (the RTC written), Oak's speech, a name, the player's room at about frame 7,800, then walking | 10,000 |
| Pokémon Pinball (European rumble release) | English, the Red field, the ball launched and the flippers working | 6,000 |

`sameboy-compare frames` takes the script (`--input-file`); it refuses
`ld-b-b` and `ld-c-c` inputs, since SameBoy runs `frames` without the
execution callback that sees those opcodes.

### D26. SameBoy's STAT write case at the HBlank to OAM edge (hack H2)

F-1 Race differs from SameBoy at frame 914 on a DMG `STAT` write at the
clock where a visible line starts and STAT still reads mode 0 (see
"Commercial ROMs (D25)" below). gb-c takes SameBoy's case as a rule 8
hack, H2 (`docs/HACKS.md`): at that clock, with the mode 0 select set and
the mode 2 select clear, the write's first clock is `~$20` instead of
`$FF`, as `GB_CONFLICT_STAT_DMG` at `display_state` 7 (`sm83_cpu.c:153-159`),
which SameBoy itself calls a hack. It is guarded by
`sameboy_compare_stat-write-edge`, a synthetic ROM that sweeps the write
across that clock with four sets of selects, two of them with LYC
matching the next line (`tools/sameboy-compare/stat_rom.c`); without H2
it diverges at entry 2,097, and with the case applied whenever mode 0
is selected at 11,265 (the PR #98 review, B1). No other listed test
reaches that clock (maintainer's decision,
2026-12-07).

## ROM test lists

| List | Tests | Judged by | Phase 7 role |
|---|---|---|---|
| Mooneye `emulator-only/mbc2` | 7 | registers | gate |
| Mooneye `emulator-only/mbc5` | 8 | registers | gate |
| Mooneye `acceptance/oam_dma/sources-GS` | 1 | registers | gate |
| gbmicrotest `mbc1_rom_banks`, `mbc1_ram_banks` | 2 | `$FF82` | gate |
| docboy `mbc/mbc1` | 12 | `$FFF0` | gate |
| docboy `mbc/mbc3` + interactive | 21 | `$FFF0` | gate; three latch ROMs `EXPECT fail` (D20) |
| docboy `mbc/mbc5/mbc5_8mb_banks` | 1 | `$FFF0` | gate |
| CasualPokePlayer (shootout) | 3 | `framebuffer` | gate |
| c-sp `rtc3test` | 3 subtests | `framebuffer` | held-out |
| Mealybug `mbc/mbc3_rtc` | 1 | registers | held-out |
| F-1 Race, Pokémon Gold, Pokémon Pinball | 3 | frames against SameBoy | gate, local (D25) |

Outside this phase: c-sp `mbc3-tester` and docboy `zoomten/mbc30` need
MBC30, docboy `mbc/huc3/*` needs HuC3, Mooneye `multicart_rom_8Mb` needs
MBC1M (all phase 10); docboy's `rtc3test-{1,2,3}` are ax6's `rtc3test`
with the subtest preselected, the same ROM as the held-out. Blargg,
SameSuite, AGE, wilbertpol and gambatte have no mapper test for this phase
(gambatte's `sram` and `srambankchange` are about OAM DMA from RAM).

## Proposed amendments to the roadmap

Applied to `docs/ROADMAP.md` in the same change as D20–D25:

- Gate criterion 3: docboy's `latch_0_to_2`, `latch_1_to_0` and
  `latch_1_to_1` registered `EXPECT fail` (D20).
- Gate criterion 4: GBEmulatorShootout's pictures are the reference, not
  "photographed on hardware": nothing in the shootout or the author's
  branches says so (M4).
- Gate criterion 6: the `.sav` compared byte for byte but for the footer's
  time, checked apart (D22).
- Gate criterion 7: an input script per ROM and a frame count per ROM
  fixed after measuring (D25).
- The MBC3 deliverable records D20 and D21; the open question from phase 4
  is settled by D24; ROM+RAM's RAM is always on (D23).

## Held-out run

Run on 2026-12-07, at closing, with `GB_RUN_HELD_OUT=ON` (`asan-ubsan`,
GCC, SameBoy `ea667ad7` on, official boot ROM):

| ROM | gb-c, first run |
|---|---|
| c-sp `rtc3test`, basic tests | pass |
| c-sp `rtc3test`, range tests | pass |
| c-sp `rtc3test`, sub-second writes | pass |
| Mealybug `mbc/mbc3_rtc` | pass |

All four pass on the first run, with no change to the core; nothing was
debugged. The 364 held-out tests of earlier phases, which run as gate
tests, pass in the same run.

## Commercial ROMs (D25)

On the maintainer's machine, 2026-12-07, with the scripts above
(`sameboy_frames_f1_race`, `_pokemon_gold`, `_pokemon_pinball`):

- **Pokémon Gold:** no frame differs in 10,000. The clock is set and
  written through the RTC registers about 4,000 frames from power-on,
  and the game reads it back from then on.
- **Pokémon Pinball:** no frame differs in 6,000. The motor line rises 43
  times in gb-c's callback, and SameBoy reports a non-zero rumble
  amplitude on 209 frames (measured with a scratch build, outside the
  repository).
- **F-1 Race:** frame 914 differs (frame 1,459 with no input, in its
  attract mode). Not the mapper: the game writes `STAT` = `$40` with only
  the mode 0 select set, at the clock where line 88 starts and STAT still
  reads mode 0 while the mode 2 condition is already evaluated (gb-c's
  line-start event, SameBoy's `display_state` 7). gb-c writes `$FF` for
  that clock (`GB_CONFLICT_STAT_DMG`), the mode 2 select rises the line
  and requests a STAT interrupt; SameBoy writes `~$20` at that state when
  only the mode 0 select is set ("The OAM interrupt seems to be blocked by
  HBlank interrupts in that case", `sm83_cpu.c:153-159`), which phase 4's
  D8 did not copy as one of SameBoy's admitted hacks. docboy reaches
  SameBoy's result its own way: the STAT line is not lowered at the OAM
  transition unless LYC matches the next line (`update_stat_irq_for_oam_
  mode`, `ppu.cpp:751-771`). With SameBoy's case, hack H2 (D26), no
  frame differs in 8,000 (no input) or 5,000 (the script), and every
  other test of the repository still passes: no listed test but H2's
  guard reaches that clock.

## Closing review

Every mechanism in this dossier against the code, 2026-12-07:

| Mechanism | Where | State |
|---|---|---|
| M1, MBC2 | `src/core/mbc2.c` | address bit 8 picks RAMG or ROMB, 4-bit ROMB with 0 as 1, 512 cells reading `value \| $F0` (D12) |
| M2, MBC3 banking | `src/core/mbc3.c` | RAMG's low nibble, 7-bit ROMB, RAMB 3 bits plus the clock map, banks 4–7 by clock (D12) |
| M3, the clock | `mbc3.c` | emulated clocks, 4,194,304 a second, halt, day carry, sub-second cleared by S, running through HALT and STOP, kept by `gb_reset()` (D14, amended) |
| M4, the latch | `mbc3.c` | any write to `$6000–$7FFF`, as SameBoy's; docboy's three edge-only ROMs `EXPECT fail` (D20) |
| M5, MBC5 | `src/core/mbc5.c` | full `$0A` RAMG, 9-bit ROMB with bank 0 valid, 4-bit RAMB, bit 3 the motor with rumble (D13) |
| M6, ROM+RAM | `src/core/cart.c` | RAM always on, no decoder at `$0000–$7FFF` (D23) |
| M7, open bus | `cart.c`, `bus.c` | `$FF` (D24); SameBoy's decaying bus for CPU and OAM DMA accesses since phase 8 (D24, reopened) |
| M8, the header | `cart.c` | strict loader, `GB_ERR_UNSUPPORTED` for any other type, no repair (D10) |
| M9, the `.sav` | `cart.c`, `mbc3.c` | RAM then SameBoy's 48-byte footer; load advances the clock by the elapsed time (D1, D15, D22) |
| M10, rumble | `gb_callbacks.rumble` | each change of the line with its clock; averaging is the frontend's (D9, D16) |

Open questions and loose ends, each resolved or deferred:

- Q1–Q6: decided (D20–D25).
- The latch model (M4): SameBoy's, until hardware evidence picks one of the
  three models (D20).
- The width of an RTC write (M3): docboy's, departing from SameBoy on one
  docboy ROM, whose `.sav` comparison expects that difference (D21).
- Open bus at `$A000–$BFFF` and an OAM DMA from absent RAM: `$FF`,
  deferred until a commercial ROM needs SameBoy's decay (D24).
- MBC1M and MBC30: phase 10, with Mooneye `multicart_rom_8Mb`, c-sp
  `mbc3-tester` and docboy `zoomten/mbc30`.
- The 4 µs RTC access delay Pan Docs recommends: no test and no model in
  SameBoy or docboy; not emulated.
- The STAT write at the HBlank to OAM edge (F-1 Race, above): a phase 4
  mechanism the commercial ROM exposes, taken as SameBoy's case, hack H2
  (D26).

## Line budget

Cartridge and mappers at closing (2026-12-07): 833 of 1,000 (`cart.c`
290, `mbc1.c` 85, `mbc2.c` 71, `mbc3.c` 294, `mbc5.c` 93). Bus 860 of
1,000. Both within budget.

## Decision log

| Date | Decision |
|---|---|
| 2026-12-03 | D1 (maintainer): the `.sav` layout. |
| 2026-12-05 | D2 (maintainer): mappers outside the bus. |
| 2026-12-05 | D3 (maintainer): RTC on emulated clocks, Unix time from the frontend at save and load. |
| 2026-12-06 | D4–D9 (maintainer, roadmap refinement, PR #85). |
| 2026-12-06 | D20 (Q1, maintainer's decision): the latch as SameBoy's; docboy's three edge-only latch ROMs `EXPECT fail`. |
| 2026-12-06 | D21 (Q2, maintainer's decision): RTC writes keep only each register's bits, as docboy's. |
| 2026-12-06 | D22 (Q3, maintainer's decision): the `.sav` compared byte for byte with SameBoy's but for the footer's time, checked apart. |
| 2026-12-06 | D23 (Q4, maintainer's decision): ROM+RAM's RAM always on, as Pan Docs and docboy. |
| 2026-12-06 | D24 (Q5, maintainer's decision): open bus stays `$FF`, SameBoy's decaying bus deferred; phase 4's open question settled. |
| 2026-12-06 | D25 (Q6, maintainer's decision): the commercial ROMs run with an input script that reaches play; frame counts fixed at closing. Roadmap amended (D20–D25). |
| 2026-12-06 | Draft: SameBoy measured on the gate (M4, "What SameBoy does on the gate tests"); D10–D19 proposed; Q1–Q6 open. The pre-research notes are absorbed and deleted. |
| 2026-12-06 | Review (maintainer): D10–D19 accepted; the dossier is reviewed. |
| 2026-12-06 | D18, first step: lists and bench. Lists (D17): Mooneye `mbc2/*`, `mbc5/*` and `oam_dma/sources-GS` (budgets about twice SameBoy's frames to `LD B,B`); gbmicrotest `mbc1_*`; docboy's 33 MBC ROMs file by file at `63fba7b` (`mbc3_rtc_gb_stopped_recover` with B at 22,020,188 clocks, dmg.json's `trigger_at_tick`); CasualPokePlayer's three ROMs and pictures from the shootout at `e7e6d807`, judged at 30 frames as daid's. docboy's twelve MBC1 ROMs and gbmicrotest's two pass on the phase 3 MBC1 and are gate tests at once; the 41 others are pending, the loader refusing their header types, docboy's three edge-only latch ROMs among them with their `EXPECT fail` (D20). Held-out, disabled: Mealybug `mbc/mbc3_rtc` and `rtc3test`'s three subtests (c-sp's `rtc3test` folder added to the archive's paths), whose presses, an eighth of a second apart from one second after `$0100`, make SameBoy match all three DMG pictures. Battery API in `gb.h` (D15) as stubs: size 0, `GB_ERR_UNSUPPORTED`. `sameboy-compare battery` (D22): both cores from power-on for N frames, the two `.sav` compared byte for byte but for the footer's time, checked apart; then, equal, loaded as one buffer into fresh cores compared instruction by instruction from power-on, the load retried until it falls within one `time()` second, since SameBoy advances a loaded clock by host time. SameBoy's side now runs its RTC in `GB_RTC_MODE_ACCURATE`. 37 battery ROMs registered pending (they pass only on "battery differs"); left out: five that leave unused RTC bits in SameBoy's footer (docboy's `write_out_of_range_tick`, `write_read_out_of_range`, `write_read_out_of_range_unused_bits`; `latch-rtc-test`, `rtc-invalid-banks-test`; measured), `mbc5_8mb_banks` (nothing to save) and the interactive `mbc3_rtc_gb_stopped_recover`. The three commercial ROMs wait for D25's input scripts and frame counts (seventh step). |
| 2026-12-06 | D18, first step, independent review: after the boot ROM most gate ROMs write their RAM before reading it, so the instruction-by-instruction reload missed a load that drops the RAM (measured with a mutated SameBoy); both reloaded cores now save back at once and must give the buffer they loaded, which SameBoy does on all 37. SameBoy's battery is checked before gb-c's refusal, the success line counts the entries compared, and a footer-only `.sav` is unit-tested. |
| 2026-12-06 | D18, first step, review M2: five gate ROMs leave bits a register lacks in SameBoy's RTC footer, where gb-c keeps only the register's bits (D21). They are compared with `sameboy-compare battery --rtc-width-mask`, which cuts both footers' live and latched words to each register's width, so their RAM and the rest of the footer still count (maintainer's decision). |
| 2026-12-06 | D18, second step: MBC1 moves to `mbc1.c` behind `cart.c`'s switch, its registers in a union of `gb_cart` (D11), with no change of behaviour. The loader decodes the type byte into mapper, RAM and battery and refuses every other type, repairing no header (D10). `GB_CART_RAM_MAX` is 128 KiB with a `_Static_assert`; the RAM size is the header's, uncapped, so an MBC1 with code `$04` holds 128 KiB as in SameBoy, though its bank bits reach 32 KiB (D5). ROM+RAM (`$08`, `$09`) loads, its RAM always on and `$0000–$7FFF` undecoded (D23). Unit tests: `test_cart`. |
| 2026-12-06 | D18, third step: MBC2 in `mbc2.c` behind `cart.c`'s switch (M1, D12). The loader takes `$05` and `$06` (battery on `$06`) and gives both the chip's 512 cells whatever `$0149` says (SameBoy `mbc.c:211-212`). Address bit 8 picks RAMG or ROMB inside `$0000–$3FFF`, `$4000–$7FFF` decodes nothing; ROMB keeps 4 bits with 0 read as 1; a cell keeps the whole byte written and reads `value \| $F0`; disabled RAM reads `$FF` (D24). Mooneye's seven `emulator-only/mbc2` ROMs pass and leave the pending list. Unit tests: `test_mbc2`, and `test_cart`'s loader, battery and reset cases. Cartridge and mappers: 342 of 1,000 lines. |
| 2026-12-06 | D18, fourth step: MBC5 in `mbc5.c` behind `cart.c`'s switch (M5, D13). The loader takes `$19`-`$1E` (RAM on `$1A`, `$1B`, `$1D`, `$1E`; battery on `$1B`, `$1E`; a motor on `$1C`-`$1E`; SameBoy `GB_cart_defs`, `mbc.c:30-35`). RAMG enables only on a full `$0A` (GBCTR; SameBoy `memory.c:874`); ROMB's low 8 bits at `$2000-$2FFF` and bit 8 at `$3000-$3FFF`, bank 0 valid in `$4000-$7FFF`, power-on 1 (`mbc.c:98-101`, `:278-282`); RAMB 4 bits at `$4000-$5FFF`; `$6000-$7FFF` decodes nothing. With a motor, RAMB bit 3 is the motor line and bits 0-2 select RAM (`memory.c:877-884`). The bus compares the line before and after each cartridge register write and calls `gb_callbacks.rumble` with the new line and `gb_clock_count()` at the write (D9, D16); nothing on reset or load. Mooneye's eight `emulator-only/mbc5` ROMs, `acceptance/oam_dma/sources-GS` and docboy's `mbc5_8mb_banks` pass and leave the pending list; `sameboy-compare --from 0000` finds no divergence on the ten in 4,000,000 instructions (`mbc5_8mb_banks` to its end, 2,254,423). Unit tests: `test_mbc5`, and `test_cart`'s loader and battery cases. Cartridge and mappers: 463 of 1,000 lines; bus 847 of 1,000. |
| 2026-12-06 | D18, fourth step, independent review: `gb_reset()` and a successful `gb_load_rom()` call the rumble callback with 0 when the motor was on, so a frontend following the calls stops it, as SameBoy's reset zeroes `rumble_strength` and its next report is 0 (`Core/rumble.c`); with a motor, RAMB keeps bits 0-2 and the line is held apart, as SameBoy's `ram_bank` and `rumble_strength` (`memory.c:877-884`), which phase 11's save states will meet. `sameboy-compare --from 0000` on Mooneye `mbc5/rom_64Mb` and `oam_dma/sources-GS` is registered (3,300,000 instructions). |
| 2026-12-06 | D18, fifth step: MBC3 and its clock in `mbc3.c` behind `cart.c`'s switch (M2-M4, D12, D14, D20, D21). The loader takes `$0F`-`$13` (the clock on `$0F` and `$10`, RAM on `$10`, `$12`, `$13`, a battery on `$0F`, `$10`, `$13`; SameBoy `GB_cart_defs`, `mbc.c:20-24`). RAMG's low nibble `$A` enables; ROMB keeps 7 bits with 0 read as 1, never MBC30 (D10); RAMB keeps 3 bits and bit 3 maps the clock: selectors `$08`-`$0C` show the latched S, M, H, DL and DH, `$0D`-`$0F` read `$FF` and keep nothing; with a clock RAM banks 4-7 reach nothing, without one they alias 0-3 and bit 3 maps no clock (SameBoy `memory.c:414-452`, `:858-870`, `:1286-1314`). Any write to `$6000`-`$7FFF` latches (D20). A register write keeps only its bits and a write to S clears the sub-second counter; a second is 4,194,304 clocks; S, M and H wrap at their widths after the increment (D21), so 63 in S becomes 0 with no carry. docboy keeps the 8-bit sum and masks on read, so the two part 60 seconds after such a write; no test sees it. DH bit 6 halts the clock and holds the sub-second counter. The clock runs lazily: only a write can see it (a read shows the latched copy), so the bus runs it up to the current clock before each write to the cartridge (`gb_cart_advance()`), STOP and HALT included, and `gb_reset()` and `gb_load_rom()` restart it (D14). docboy's 21 MBC3 ROMs pass (the three edge-only latch ROMs to their `EXPECT fail`), with CasualPokePlayer's three, and the pending list is empty; `sameboy-compare --from 0000` finds no divergence on 23 of the 24 in up to 4,000,000 instructions (`mbc3_rtc_gb_stopped_recover` with B at 22,020,188 clocks after `$0100`, to its end), and on `write_out_of_range_tick` diverges where D21 departs from SameBoy. `--from 0100` diverges on clock ROMs, since SameBoy's clock has run through its boot ROM and gb-c's starts at `$0100`. Unit tests: `test_mbc3`, and `test_cart`'s loader case. Cartridge and mappers: 679 of 1,000 lines; bus 860 of 1,000. |
| 2026-12-07 | D18, fifth step, independent review (h1, h2): `gb_reset()` cleared the clock, where SameBoy keeps its `rtc` section through `GB_reset()` (`gb.c:1713-1716`) and the hardware keeps it on the cartridge's battery. D14 amended (maintainer's decision): `gb_reset()` runs the clock up to the reset and keeps it, registers, latched copy and sub-second counter; only `gb_cart_load()` starts it at 0. New `test_mbc3` cases cover the reset and `gb_load_rom()` restarting the clock at the current clock, whose mutant had survived (h2). |
| 2026-12-07 | D18, sixth step: the `.sav` (M9, D1, D15). `gb_battery_size()` is the RAM plus 48 bytes with MBC3's clock, 0 without a battery or with neither (SameBoy `GB_save_battery_size()`, `gb.c:827-844`). `gb_save_battery()` writes the RAM, then the live and latched registers as little-endian words and the time passed in (`gb.c:846-890`); a NULL or short buffer is `GB_ERR_INVALID_ARGUMENT`, as SameBoy's `EIO`. `gb_load_battery()` runs the lazy clock up to the load, copies as much RAM as the buffer holds (`gb.c:974`), and with exactly 48 bytes after the RAM takes both register sets, each to its bits (D21), and advances the live clock from the footer's time as `GB_rtc_set_time()` (`timing.c:345-417`), the days at once; with no such footer, or a time after the one passed in or before 1997, it sets DH's carry (`gb.c:1054-1069`). The core-level code is in `cart.c` and `mbc3.c`; cartridge and mappers: 833 of 1,000 lines. Unit tests: `test_battery` (19 cases). `sameboy-compare battery` leaves its pending list empty: 40 of the 41 battery ROMs give SameBoy's `.sav` byte for byte but the time, and reload to the same reads; docboy's `mbc3_rtc_write_out_of_range_tick` differs where D21 departs from SameBoy (S written `$7B`: gb-c keeps 59 and carries, SameBoy counts on from 123), registered expecting that one difference. |
| 2026-12-07 | D18, sixth step, independent review: no blockers. s1: a unit case pins SameBoy's split of an exact number of days into one day fewer and 86,400 seconds, visible only with S, M or H out of range (D21); the mutant `elapsed / DAY` it kills had survived. s2 (compare the elapsed-time path with SameBoy in `sameboy-compare battery`) is left optional: the review's differential harness found no mismatch in 200,000 cases. s3 is D1; s4, SameBoy's promotion of a type without RAM, is already ruled out in M8 and D10. |
| 2026-12-07 | D18, seventh step: closing. `sameboy-compare frames` takes an input script (`--input`, `--input-file`; clock inputs only); D25's frame counts fixed. Pokémon Gold (10,000 frames) and Pokémon Pinball (6,000) match SameBoy frame by frame on the maintainer's machine; F-1 Race differs at frame 914 on a DMG `STAT` write at the HBlank to OAM edge (SameBoy's `display_state` 7 case, not copied by phase 4's D8). Held-out run: all four pass on the first run. Dossier review done (above). |
| 2026-12-07 | D26 (maintainer's decision): F-1 Race's `STAT` write at the HBlank to OAM edge takes SameBoy's `display_state` 7 case as hack H2 (`docs/HACKS.md`), guarded by `sameboy_compare_stat-write-edge`; F-1 Race then matches SameBoy for 5,000 frames with its script. |
| 2026-12-07 | PR #98 independent review: B1 applied (H2's guard gains two passes with LYC matching the next line, so H2 applied with the mode 2 select set diverges), S1 (the `$58` pass pins the select test), S2 and S3 noted in `docs/HACKS.md`. |
| 2026-12-07 | Phase 7 closed by the maintainer: every gate criterion met (PR #98); phase 8 active. `rtc3test`'s three subtests and Mealybug `mbc/mbc3_rtc` now run as gate tests. |
