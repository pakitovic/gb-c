# Phase 7 pre-research notes — Mappers and `.sav`

**This is not the phase 7 dossier.** These are notes gathered on 2026-12-05,
while refining phase 7 in `docs/ROADMAP.md`, before phase 6 closed. Nothing
here has been reviewed as a decision except the list below. When phase 7 starts,
its research dossier `docs/research/phase-7.md` confirms each point against
its source, absorbs what holds, and this file is deleted (git history keeps
it).

Sources read: Pan Docs `190746a` (`MBC1.md`, `MBC2.md`, `MBC3.md` with its
MBC30 section, `MBC5.md`, `MBCs.md`, `The_Cartridge_Header.md`); GBCTR
`8a7a012` (`chapter/cartridges/`: `mbc1.typ`, `mbc2.typ`, `mbc5.typ`;
`mbc3.typ` is a one-paragraph stub); SameBoy `ea667ad7` (`Core/mbc.c`,
`Core/memory.c` `read_mbc_ram()`, `write_mbc()`, `write_mbc_ram()`,
`GB_read_memory()`, `Core/timing.c` `rtc_run()`, `GB_rtc_set_time()`,
`Core/gb.c` `GB_save_battery_to_buffer()`, `GB_load_battery_from_buffer()`,
`Core/rumble.c`); docboy `63fba7b0` (`cartridge/mbc*/`, `tests/config/dmg.json`);
docboy-test-suite `e417e4e7` (`source/dmg/mbc/`); Mooneye Test Suite `main`
(`emulator-only/mbc1`, `mbc2`, `mbc5` sources); c-sp game-boy-test-roms v7.0;
GBEmulatorShootout `e7e6d807` (`testroms/cpp.py`, `testroms/cpp/`);
CasualPokePlayer/test-roms (branches `latch-rtc-test`, `ramg-mbc3-test`,
`rtc-invalid-banks-test`); Mealybug Tearoom `70e88fb9`
(`src/mbc/mbc3_rtc.asm`); gb-cycle `fca4fb1f`
(`docs/hardware/CARTRIDGES-MBC.md`, `docs/roadmap/06-cartridges.md`,
`docs/TODO.md`; lessons only).

## Decisions taken while refining the roadmap

Maintainer's decisions, 2026-12-03 to 2026-12-06; the dossier records them
in its decision log:

1. `.sav`: raw RAM plus the 48-byte BGB/VBA-M RTC footer, nothing else read
   or converted (2026-12-03).
2. Mappers outside the bus: `cart.c` plus one file per mapper (2026-12-05).
3. RTC time: emulated clocks; the frontend passes the Unix time when it
   saves and loads the `.sav`, and the core advances the RTC by the time
   elapsed in between.
4. MBC1M moves to phase 20 with MBC30; `multicart_rom_8Mb` leaves this gate.
5. Cartridge RAM stays inside `gb_core_t`, capped at 128 KiB.
6. RTC latch: start from SameBoy's model; the latch tests in the gate
   settle the disagreement with docboy and Pan Docs.
7. Gate and held-out as in `docs/ROADMAP.md`, with three local commercial
   ROMs compared frame by frame against SameBoy: F-1 Race (MBC2), Pokémon
   Gold (MBC3 with RTC), Pokémon Pinball (MBC5 with rumble).
8. Budget: one `AGENTS.md` row "Cartridge + mappers", 1,000 lines; the bus
   row no longer counts `cart.c`.
9. Rumble: a callback with the motor line and the clock of each change;
   any averaging is the frontend's.

## Where gb-c stands

- `src/core/cart.c` (160 lines) already holds the header, the ROM, the
  cartridge RAM, no-mapper and MBC1; `src/core/bus.c` (826 lines) only calls
  `gb_cart_read()`/`gb_cart_write()` for `$0000–$7FFF` and `$A000–$BFFF`.
  Bus and cartridge together sit at about 986 of the 1,000 lines of the
  "Bus + memory map" row. Maintainer's decision (2026-12-05): mappers stay
  out of the bus, in `cart.c` plus one file per mapper with its own budget.
- Cartridge RAM lives inside `gb_core_t`, capped at 32 KiB
  (`GB_CART_RAM_MAX`, `src/core/core.h`); MBC5 reaches 128 KiB. The ROM is
  lent by the frontend and never copied (`gb_load_rom()`, `gb.h`).
- Disabled or absent RAM reads `$FF` (`docs/research/phase-3.md`, M5).
- Phase 3 left MBC1M to this phase (`docs/research/phase-3.md`, D7), phase 4
  left Mooneye `oam_dma/sources-GS` (MBC5 + RAM, header type `$1B`) and the
  open bus question (`docs/research/phase-4.md`, D7, closing review).

## Mappers in scope

| Mapper | Header types | Pan Docs | GBCTR | SameBoy |
|---|---|---|---|---|
| MBC2 | `$05`, `$06` | yes | yes | `mbc.c`, `memory.c` |
| MBC3 (+RTC) | `$0F`–`$13` | yes | stub | `mbc.c`, `memory.c`, `timing.c` |
| MBC5 (+rumble) | `$19`–`$1E` | yes | yes | `mbc.c`, `memory.c`, `rumble.c` |
| ROM+RAM | `$08`, `$09` | yes | — | `GB_NO_MBC` with RAM |

MBC1M, MBC30, MBC6, MBC7, MMM01, M161, HuC1, HuC3 and TAMA5 are phase 20
(MBC1M and MBC30 moved there by decision 4).

- **MBC2:** register chosen by address bit 8 inside `$0000–$3FFF`; 4-bit
  ROM bank, 0 → 1; built-in 512 × 4-bit RAM echoed over `$A000–$BFFF`,
  upper nibble reads 1 (SameBoy `ret |= 0xF0`).
- **MBC3:** 7-bit ROM bank, 0 → 1; RAM banks 0–3; `$08`–`$0C` map the RTC
  registers. SameBoy returns `$FF` for RAM banks 4–7 on an MBC3 with RTC,
  and open bus for an unmapped RTC selector. CasualPokePlayer's
  `rtc-invalid-banks-test` (hardware photo) reads 4-bit `RAMB` with open bus
  on `$04`–`$07` and `$0D`–`$0F`; Pan Docs lists `$00`–`$07` as RAM banks.
- **MBC5:** 9-bit ROM bank where bank 0 is valid in `$4000–$7FFF`;
  `RAMG` compares the whole byte with `$0A` in SameBoy (MBC1 and MBC3 only
  the low nibble); with rumble, bit 3 of the RAM bank register drives the
  motor and only bits 0–2 select RAM.
- **MBC1M (moved to phase 20):** `BANK2` wired one bit lower (GBCTR). It cannot be told from the
  header; Mooneye's `multicart_rom_8Mb` says any emulator needs "heuristics
  or some configuration". SameBoy guesses it from the ROM's content (a copy
  of the header logo and title at `$40104`, `mbc.c:250-258`), which is the
  kind of detection `AGENTS.md` rule 3 forbids inside the core.
- **MBC30:** SameBoy treats an MBC3 as MBC30 when the ROM is over 2 MiB or
  the RAM over 32 KiB (`mbc.c:260-264`). gb-cycle's lesson: `mbc3-tester`
  declares a 4 MiB MBC3 with no RAM and needs MBC30 to pass.

## MBC3 real-time clock

- Registers (Pan Docs): S, M, H, DL, DH (day bit 8, halt bit 6, carry
  bit 7). Reads are masked to their widths (SameBoy `read_mbc_ram()`;
  docboy keeps the masked bits on write too).
- **Latch, three readings:**

  | Source | What latches |
  |---|---|
  | Pan Docs | writing `$00` then `$01` |
  | SameBoy | any write to `$6000–$7FFF` (`memory.c:866-868`) |
  | docboy | a rising edge of bit 0 (`mbc3.tpp`, `write_rom`) |

  Tests that tell them apart: docboy `mbc3_rtc_latch_{0_to_1, 0_to_2,
  0_to_3, 1_to_0, 1_to_1, 4_to_3}`, and CasualPokePlayer's
  `latch-rtc-test`, which latches "using a single write". gb-cycle kept a
  "legacy relatch" rule to pass the latter (`docs/TODO.md`).
- **Time source:** SameBoy has two modes. `GB_RTC_MODE_ACCURATE` counts
  emulated clocks (one second every `2 × clock rate` units of its counter);
  `GB_RTC_MODE_SYNC_TO_HOST` reads `time(NULL)`. Writing the seconds
  register clears the sub-second counter in both SameBoy and docboy, which
  `rtc3test`'s "sub-second writes" and docboy's `reset_on_write_*` test.
  `AGENTS.md` rule 7 keeps clocks out of the core, so only the first mode
  fits; the elapsed time while powered off comes from the time the frontend
  passes in (decision 3).
- **STOP:** the RTC runs on its own crystal, so it keeps counting while the
  CPU is stopped (docboy `interactive/mbc3_rtc_gb_stopped_recover`; phase 6
  notes). The access delay Pan Docs recommends (4 µs between accesses) has
  no test and no model in SameBoy or docboy.

## `.sav`

- Decided (maintainer, 2026-12-03): raw cartridge RAM, followed for MBC3
  with RTC by the 48-byte footer of BGB and VBA-M as SameBoy writes it:
  live and latched S, M, H, DL, DH as five little-endian 32-bit words each,
  then a 64-bit little-endian Unix time (`gb.c`, `rtc_save_t.vba64`). No
  other format is read or converted.
- SameBoy's loader also accepts a 44-byte footer (32-bit time) and its own
  legacy one; under the decision above gb-c reads only the 48-byte one.
- MBC2 RAM is 512 bytes, one nibble per byte as SameBoy stores it.
- The footer's time is the one point where host time enters. SameBoy
  writes `time(NULL)` and, on load, advances the clock to the present
  (`GB_load_battery_from_buffer()`); gb-c's core cannot read a clock.

## Open bus at `$A000–$BFFF`

SameBoy returns its last main-bus value, which decays to `$FF` after 12
clocks (`data_bus_decay`, `memory.c:809-818`, `timing.c:543-550`), for
disabled RAM, absent RAM and unmapped RTC selectors, and calls it "very
naïve due to my lack of a cart that properly handles open-bus scenarios".
gb-c reads `$FF` (`docs/research/phase-3.md`, D5). `rtc-invalid-banks-test`
reads from HRAM precisely to see `$FF` there instead of the last opcode.
To be settled with a test (phase 4 closing review).

## Tests found

| Source | Tests | Judged by | Note |
|---|---|---|---|
| Mooneye | `emulator-only/mbc2/*` (7) | registers | Genuine MBC2A |
| Mooneye | `emulator-only/mbc5/*` (8) | registers | Genuine MBC5, 512 Kib to 64 Mib |
| Mooneye | `emulator-only/mbc1/multicart_rom_8Mb` | registers | MBC1B1; needs MBC1M: phase 20 |
| Mooneye | `acceptance/oam_dma/sources-GS` | registers | MBC5 + RAM |
| gbmicrotest | `mbc1_rom_banks`, `mbc1_ram_banks` | `$FF82` | MBC1, never registered |
| docboy | `mbc/mbc1/*` (12) | `$FFF0` | MBC1, already implemented |
| docboy | `mbc/mbc3/*` (20) and `interactive/mbc3_rtc_gb_stopped_recover` | `$FFF0` | Latch, halt, out-of-range values, sub-second reset, STOP |
| docboy | `mbc/mbc5/mbc5_8mb_banks` | `$FFF0` | |
| docboy | `aaaaaa123456789/rtc3test-{1,2,3}` | framebuffer | ax6's `rtc3test` with the subtest preselected |
| c-sp | `rtc3test` | framebuffer, DMG PNGs | Subtest chosen by buttons (phase 6 input script) |
| shootout | `cpp/latch-rtc-test`, `ramg-mbc3-test`, `rtc-invalid-banks-test` | framebuffer | Hardware photos in the author's READMEs |
| Mealybug | `mbc/mbc3_rtc` | registers | Expected values in the source |
| c-sp | `mbc3-tester` | framebuffer | 4 MiB, needs MBC30: phase 20 |
| docboy | `zoomten/mbc30`, `mbc/huc3/*` | framebuffer, `$FFF0` | Phase 20 |

SHA-256 of the shootout files at `e7e6d807`:

```text
latch-rtc-test.gb         2df0db7b8cc5719a208bd59a2a0e3096cc278fe8614c0ee986b587e7803bffa5
latch-rtc-test.png        268f295d7f530e4f3c725e0d6d8fac53dbafd696659faffe40b8694658e96193
ramg-mbc3-test.gb         638dc9e3bcfdcae6dbed6481b37b066f911494c0937835b79403dd2d0d349ced
ramg-mbc3-test.png        0108c6759326505814b3f9555231e25ff6c636c54025c27837845028c1d5c290
rtc-invalid-banks-test.gb 353c72be3227f6dcd85939b54efcf31b745c20beb821a1d370eb8a7797f47bd1
rtc-invalid-banks-test.png e7a4df7816a7eb7c1c7328e4f58a88f0a6611104d2ac2590c03826021a558e60
```

- docboy's RTC tests run with `limit_speed` in docboy's runner, but docboy
  builds without `ENABLE_RTC_SYSTEM_TIME` and counts emulated ticks, so
  they do not need host time.
- docboy does not say whether its MBC ROMs were checked on hardware.
- Blargg, SameSuite, AGE, wilbertpol and gambatte have no mapper test for
  this phase (gambatte's `sram`/`srambankchange` are about OAM DMA from RAM).

## Rumble

SameBoy averages the motor bit over time into a strength for its rumble
callback (`Core/rumble.c`), because games pulse the motor to set its force.
gb-cycle kept a `rumble_on` flag the frontend polled once a frame, which
samples those pulses at random. Decision 9 gives the frontend every change
with its clock, so it can measure the duty cycle exactly.

## Lessons from gb-cycle (not hardware truth)

- It built `Strict`/`Permissive`/`Experimental` admission policies and a
  typed classifier for every family; most of it served mappers outside this
  phase. A small loader that refuses what it does not support is enough.
- It kept MBC3 selectors `$04`–`$07` reserved and a "relatch" rule (any
  non-zero write latches again after a first `$00`→`$01`) only to pass the
  CasualPokePlayer ROMs; both were recorded as open in its TODO.
- `mbc3-tester` stayed red because its loader capped MBC3 at 2 MiB.
