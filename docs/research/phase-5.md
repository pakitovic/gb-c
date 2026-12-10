# Phase 5 research dossier — DMG OAM corruption bug

This is the phase 5 dossier required by the phase cycle in `AGENTS.md`. It is
written before any phase 5 code and reviewed by the maintainer first. It
lists the hardware mechanism in scope, how SameBoy and docboy model it and
where they differ, the pitfalls gb-cycle hit, what the oracles do on the gate
tests (measured, not assumed), the test lists, and the decisions taken with
the maintainer (D-numbers, decision log at the end). It absorbs and replaces
the pre-research notes `docs/research/phase-5-notes.md` (2026-12-03), which
this change deletes; every note was checked against its source and is
either confirmed below or corrected.

**Status: reviewed, 2026-12-04; closing review done, 2026-12-05.** D1–D5
were accepted at the review; Q1–Q6 were put to the maintainer one at a time
and are decided (D6–D10, Q6 confirming D5's budgets). D5's five steps are
done; the held-out run brought M5 in (D11, maintainer's decision). See "Closing review" and
"Held-out run". **Phase 5 closed by the maintainer, 2026-12-05.**

Phase 5 adds one CPU–PPU interaction: while the PPU scans OAM in mode 2, a
CPU access to `$FE00-$FEFF`, or an IDU cycle whose 16-bit value is in that
range, corrupts the OAM row the PPU is reading. DMG only (DMG, MGB, SGB,
SGB2): CGB and AGB are not affected, even in DMG mode (Pan Docs, "OAM
Corruption Bug"). gb-c is a DMG-B (`AGENTS.md`).

Metaphor: OAM is a filing cabinet of 20 drawers that the PPU opens one per
M-cycle during mode 2. The CPU is not allowed in, but on a DMG its address
lines still reach the cabinet. If the CPU's address lands in the cabinet
while a drawer is open, the open drawer and its neighbour short together: the
open drawer comes out holding a mix of its own first card and its
neighbour's cards. Which drawer is open is all that matters, not which
card the CPU aimed at.

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| Pan Docs | `gbdev/pandocs`, `master` of 2026-12-04 | "OAM Corruption Bug" (`src/OAM_Corruption_Bug.md`), "Accessing VRAM and OAM" |
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/memory.c` (`bitwise_glitch*`, `GB_trigger_oam_bug`, `GB_trigger_oam_bug_read`, `read_high_memory`, `write_high_memory`), `Core/display.c` (`accessed_oam_row`), `Core/sm83_cpu.c` (`cycle_oam_bug` and its callers) |
| docboy | commit `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | `src/docboy/docboy/bus/oambus.tpp`, `cpu/idu.h`, `tests/config/dmg.json`, `tests/roms/dmg/docboy/oam_bug/` (268 ROMs, no sources in the repository) |
| Blargg `oam_bug` | sources in `retrio/gb-test-roms` (`oam_bug/source/*.s`, `common/shell.s`, `readme.txt`); ROMs from c-sp v7.0 (`tests/roms/sources.cmake`), byte-identical | the eight tests, the shell's `$A000` text output |
| c-sp `game-boy-test-roms` | v7.0 | `blargg/game-boy-test-roms-howto.md` (the aggregate verified on a DMG-C, DMG-CPU-08, 21 s), `blargg/oam_bug/oam_bug-dmg.png` |
| AGE test ROMs | `c-sp/age-test-roms`, `master` of 2026-12-04 | `src/oam/oam-write-dmgC.asm`, `oam-write.inc` |
| GBEmulatorShootout | commit `e7e6d807` | `testroms/blargg.py` (7 commented out: "This test is broken.") |
| gb-cycle | local checkout | `docs/hardware/PPU.md` ("OAM corruption" sections), `BUS.md`, `CPU.md`, `docs/TODO.md` (`OAM-CORRUPTION-ORACLE`): lessons only (`AGENTS.md`, oracles) |

GBCTR has no section on the bug; it only matters here for what it draws on the
address bus during IDU cycles (`docs/research/phase-2.md`, D4).

## Mechanisms in scope

### M1. Two triggers, three kinds of access

- **CPU access to `$FE00-$FEFF` during the scan.** A read or a write,
  including `$FEA0-$FEFF`, corrupts the row being scanned; the read still
  returns `$FF` and the write is still dropped (Pan Docs; SameBoy
  `read_high_memory`, `write_high_memory`, `memory.c:546-552`, `1373-1378`).
- **IDU cycle.** The 16-bit increment/decrement unit drives its value on the
  address bus, so an IDU cycle with a value in `$FE00-$FEFF` acts as a write
  (Pan Docs). gb-c already reports these cycles with their address
  (`gb_cpu_cycle_idu()`, `cpu.h`; `docs/research/phase-2.md`, D4):
  `INC rr`/`DEC rr`, `LD SP,HL`, the internal cycle of `PUSH`/`CALL`/`RST`,
  the taken `JR`, and two cycles of interrupt dispatch. SameBoy's
  `cycle_oam_bug()` sites are the same list (`sm83_cpu.c:326-333` and its
  callers).
- **Kinds.** Pan Docs distinguishes a write (or a write with an IDU step in
  the same M-cycle, which behaves as one write), a read, and a **read with an
  IDU step** (`LD A,[HL+]`, `LD A,[HL-]`, the first read of `POP`/`RET`, a
  fetch from OAM), which has its own pattern. SameBoy and docboy have no
  read-with-IDU kind: their `LD A,[HL+]` is a plain read and `POP` two plain
  reads (`sm83_cpu.c:770-780`, `1056-1063`); see M3.
- **Not triggers:** 16-bit adds (`ADD HL,rr`, `ADD SP,e`, `LD HL,SP+e`) use
  the ALU, not the IDU (Blargg `3-non_causes`, readme); VBlank lines; the LCD
  off; mode 3 (Pan Docs, gb-cycle `PPU.md`); CGB and AGB.

### M2. The row the PPU is reading

The pattern depends on the OAM row (8 bytes, two entries) the scan is
reading. SameBoy exposes it as `accessed_oam_row`, a byte offset
(`display.c:1767-1826`), and gb-c's dots are SameBoy's (phase 4, rung 3):

| Dots of a visible line (lines 0–143, not the first line after LCD on) | `accessed_oam_row` |
|---|---|
| 0–5 (from the line start until entry 0 is read) | `$00` |
| after entry `i` is read, at dot `6 + 2i` (`i` = 0…37) | `8 * (i / 2) + 8`, `$08`…`$98` |
| after entries 38 and 39 (dots 82–83) | `$A0` |
| from mode 3 (dot 84), VBlank, LCD off, the first line after LCD on | none (`$FF`) |

Three consequences for gb-c:

- **The row is one ahead of the entries read.** After entries 0 and 1 (row 0
  of OAM) SameBoy reports `$08`: the row the scan reads in the next M-cycle.
  `ppu.c` currently says "the row the scan is reading is `scan_index / 2`",
  which is SameBoy's value only for even `scan_index`; the dossier adopts
  SameBoy's definition (D2) and the comment is corrected with the code.
- **Rows `$00` and `$A0` are edges.** Row `$00` is reported before the scan
  starts and row `$A0` (past the 160 bytes of OAM) after it ends; a CPU
  access there is outside the write lock (M5). The write and IDU formula
  skips rows below `$08` (Pan Docs: "objects 0 and 1 are not affected").
- **SameBoy writes past OAM at row `$A0`.** `GB_trigger_oam_bug()` does not
  check the lock, so an IDU cycle at dots 82–83 runs the write pattern with
  `base = oam + $A0`: it writes 8 bytes after `oam[0xA0]`, into
  `background_palettes_data`, CGB palette memory unused on DMG
  (`gb.h:569-570`). No OAM byte changes. gb-c must not reproduce the
  out-of-bounds write (`AGENTS.md`, rule 3): row `$A0` leaves OAM untouched
  for writes and IDU cycles.

### M3. The patterns

OAM is read as 16-bit words; `row` is the current row, `prev` the one before,
`prev2` two before (word indices 0–3 in each).

- **Write** (Pan Docs, SameBoy `GB_trigger_oam_bug`, docboy `oam_bug_write`,
  all three equal): `row[0] = ((row[0] ^ prev[2]) & (prev[0] ^ prev[2])) ^
  prev[2]` (the bitwise majority of the three words, as docboy writes it),
  `row[1..3] = prev[1..3]`. Rows `$08`–`$98` (and `$A0`, M2).
- **Read**, Pan Docs: `row[0] = prev[0] | (row[0] & prev[2])`,
  `row[1..3] = prev[1..3]`.
- **Read**, SameBoy and docboy, on rows whose offset has bit 3 set (`$08`,
  `$18`, …, `$98`): the same value is also written to `prev[0]`
  (`memory.c:231-238`; docboy `oam_bug_read`). Pan Docs does not say it.
- **Read with IDU**, Pan Docs: unless the row is one of the first four or the
  last, `prev[0] = (prev[0] & (prev2[0] | row[0] | prev[2])) | (prev2[0] &
  row[0] & prev[2])`, `prev` is copied to `row` and `prev2`, then a normal
  read corruption.
- **Row-dependent reads**, SameBoy (`GB_trigger_oam_bug_read`,
  `memory.c:196-250`), by the row's bits 4–3 and the model, for **every**
  read:
  - `row & $18 == $10` (`$10`, `$30`, `$50`, `$70`, `$90`): the "secondary"
    corruption, which is Pan Docs' read-with-IDU pattern, applied to plain
    reads too;
  - `row & $18 == $00` (`$20`, `$40`, `$60`, `$80`): "tertiary" and
    "quaternary" formulas over up to five rows, with the comment
    "Everything in this specific case is *extremely* revision and instance
    specific"; for a DMG-B: row `$20` `tertiary_read_2`, `$40`
    `quaternary_read_dmg` (whose comment says the author's DMG is
    non-deterministic there and SameBoy emulates "the DMGs that output
    zeros"), `$60` `tertiary_read_3`, `$80` `tertiary_read_1`, and row `$80`
    also copies itself over row 0;
  - after every case the whole of `prev` is copied over `row`.
- **docboy** has the same structure keyed by the PPU's address instead of
  SameBoy's row (`oambus.tpp`, `read_word_request`): a read at a row that is
  a multiple of 16 takes the read-with-IDU pattern, copied to `row - 32`
  and to row 0 on multiples of 32 and 64, whatever the CPU instruction.

**The three oracles disagree on what selects the complex pattern:** Pan Docs
says the IDU step, SameBoy and docboy say the row. The two emulators were
each fitted to hardware tests by their authors, independently, and agree on
the structure; Pan Docs is prose without a test. This is Q1.

### M4. When inside the M-cycle

SameBoy applies every trigger at the start of the M-cycle, with the PPU
synced to that point: `cycle_read`, `cycle_write` (`GB_CONFLICT_READ_OLD`
for every address below `$FF00`) and `cycle_oam_bug` all advance the pending
clocks first (`sm83_cpu.c:85-94`, `113-135`, `326-333`), the lazy model gb-c
already has (`docs/research/phase-3.md`, D4). Both of SameBoy's
`cycle_oam_bug` sites carry "Todo: test T-cycle timing". docboy needs the
CPU's write one T-cycle before the PPU's read for its row 0 cases
(`flush_write_request`). gb-c follows SameBoy (D3).

Two places where SameBoy's IDU trigger is not where gb-c reports the IDU
cycle (Q4):

- **Interrupt dispatch.** SameBoy runs `cycle_oam_bug(PC)` and then
  `GB_trigger_oam_bug(SP)` with no clocks in between, so both triggers hit
  the same instant, the start of the dispatch's second M-cycle; its third
  M-cycle is `cycle_no_access` (`sm83_cpu.c:1664-1669`). gb-c reports
  `IDU(PC)` in the second M-cycle and `IDU(SP)` in the third (`cpu.c`,
  `dispatch()`), as GBCTR draws the SP decrement.
- **Taken `JR cc`.** SameBoy's `jr_cc_r8` adds the offset before
  `cycle_oam_bug(PC)`, so the IDU address is the target; its `jr_r8` puts PC
  before the add, as gb-c does for both (`sm83_cpu.c:672-703`). GBCTR draws
  "PCH" for both (the note of PR #50). Each only matters with PC or the target
  in `$FE00-$FEFF`.

### M5. The edges of mode 2 (address-dependent cases)

SameBoy has four cases outside the write lock where the CPU's address
matters, against Pan Docs' "the actual read/write address … ha[s] no effect":

- a read while OAM reads are locked but writes are not, at row `$00` (dot 3)
  or row `$A0` (dots 82–83): `memory.c:561-614`, with "Probably instance
  specific" on four of its sub-cases (at row `$98`, dots 80–81, the same
  window corrupts nothing);
- a write that goes through (writes unlocked) at row `$00` (dots 0–3) or
  row `$A0` (dots 82–83): `memory.c:1390-1417`, which also corrupts rows.

docboy has its own address-dependent cases at the PPU's addresses `$00` and
`$9C` (`oam_bug_write_00_*`, `oam_bug_read_9c_*`, `oam_bug_write_9c_*`), and
its own suite tests them (`*_fe5b`, `*_noisy`). The two emulators do not agree
with each other here. No gate test reaches these cases (see "What the oracles
do on the gate tests"); the roadmap's rule kept them out until one did (D4).
The held-out run did: SameBoy's four cases entered at closing (D11).

### M6. Interactions

- **OAM DMA.** SameBoy checks the write lock before the DMA, so a CPU access
  in mode 2 corrupts even with a transfer running, and an IDU cycle never
  looks at the DMA ("Todo: Does reading from OAM during DMA causes the OAM
  bug?", `memory.c:548-557`, `1375-1383`). gb-c's bus checks the DMA first
  (`read_oam`, `bus.c`). Following SameBoy means checking the lock first
  (D3). docboy's `oam_bug_dma` ROM is held-out.
- **HALT and STOP entry.** SameBoy's untimed read of `[PC]` on `HALT` and
  `STOP` entry goes through `GB_read_memory()` and would trigger with PC in
  OAM; gb-c does not emit it (`docs/research/phase-2.md`, D6, D7). No test
  needs it; it stays not emitted and is recorded as unobservable by any
  listed test.
- **Executing from OAM.** Pan Docs: a fetch from OAM is a read with an IDU
  step. SameBoy: a plain read (`cycle_read(pc++)`). Follows Q1.
- **`$FEA0-$FEFF`.** A read there during the scan triggers too (Pan Docs,
  SameBoy); the value read stays `$FF`.

## How SameBoy and docboy are built

- **SameBoy:** the PPU publishes `accessed_oam_row`; the bus calls the read
  or write function from `read_high_memory`/`write_high_memory`; the CPU
  calls the write function from `cycle_oam_bug()`. About 230 lines, half of
  them MGB and SGB2 variants. The kind is "read" or "write"; the IDU is a
  write.
- **docboy:** lockstep at T-cycle level; the OAM bus holds the CPU's and the
  IDU's requests (`W<Idu>`) and decides at the PPU's read from the PPU's
  address, the CPU's address and the request kinds. It models a DMG whose
  revision it does not state ("tested on a real DMG"), with
  address-dependent cases.
- **gb-c** fits SameBoy's shape: the PPU reports the row (D2), the bus applies
  the corruption from the access kind and the row (`docs/ROADMAP.md`:
  "never from a list of opcodes"), the CPU already reports IDU cycles.

## Pitfalls gb-cycle hit (lessons only)

- gb-cycle wrote the Pan Docs formulas, then added SameBoy's mirror into
  `prev[0]` "gated to odd rows" while leaving out SameBoy's secondary and
  tertiary paths: a hybrid neither oracle has (`PPU.md`, "OAM corruption
  pattern baseline", marked `[inference]`).
- It kept `7-timing_effect` green with framebuffer fixtures it pinned itself
  and records "independent oracle comparison is still missing"
  (`docs/TODO.md`, `OAM-CORRUPTION-ORACLE`). A self-made reference proves
  only that nothing changed.
- What holds from its notes, all confirmed above by Pan Docs or SameBoy: the
  bug is a mode 2 phenomenon, not every OAM lock; the PPU owns the row; the
  bus classifies triggers from micro-events, never from an opcode list.

## What the oracles do on the gate tests

Measured on 2026-12-04 with SameBoy `ea667ad7` (`GB_MODEL_DMG_B`, official
boot ROM, power-on seed 0 as `tools/sameboy-compare` sets it) through scratch
harnesses kept outside the repository, and with `gb-romtest` on `main`
(`fc88432`, no OAM bug yet). The held-out ROMs were not run on either core.

**Baseline.** gb-c passes `1-lcd_sync`, `3-non_causes` and `6-timing_no_bug`
(no corruption needed) and fails `2`, `4`, `5`, `7`, `8` and the aggregate
(2,271 pixels off `oam_bug-dmg.png`). SameBoy passes the seven singles other
than `7` on `$A000`, and the aggregate reports `01:ok … 08:ok`, "Passed",
and matches `oam_bug-dmg.png` pixel for pixel.

**Which of SameBoy's paths the gate reaches** (SameBoy instrumented, counts
by kind and `accessed_oam_row`):

| ROM | IDU / write pattern | Reads | Edge cases (M5) |
|---|---|---|---|
| `1-lcd_sync`, `3`, `4`, `5`, `6`, `7` | IDU at every row `$00`–`$A0` | none | none |
| `2-causes` | IDU, every row | rows `$20` (×2), `$28` | none |
| `8-instr_effect` | IDU, every row; writes at `$38`, `$40` | rows `$30` (×2), `$38`, `$50` | none |

**Pan Docs' model in SameBoy's place.** SameBoy rebuilt with Pan Docs' read
and read-with-IDU patterns (the read-with-IDU kind flagged for `LD A,[HL±]`
and the first read of `POP`/`RET`), everything else unchanged:

- every single other than `7` still passes on `$A000`, and the aggregate
  still reports "Passed" with the same final picture: **the `$A000` results
  and the aggregate image do not tell Pan Docs from SameBoy**;
- instruction by instruction (registers hashed at every instruction for
  1,200 frames), `1`, `3`–`8` stay identical to SameBoy, but **`2-causes` and
  the aggregate diverge**: they compare OAM after the test, and the OAM
  differs;
- `2-causes` matches SameBoy again only with both SameBoy's base read (the
  extra write into `prev[0]`, row `$28`) and its DMG row `$20` case
  (`tertiary_read_2`, one of the "extremely revision and instance specific"
  ones); either alone still diverges;
- with SameBoy's reads everywhere except the `$10`-class rows, which keep Pan
  Docs' read-with-IDU, all eight singles and the aggregate are identical to
  SameBoy. The read-with-IDU question (Q1) is not settled by the gate: every
  read the gate makes at a `$10`-class row comes with an IDU step.

So gate criterion 3 (`sameboy-compare` on the singles) is the criterion that
pulls SameBoy's cases in, as the roadmap intends ("a row- or revision-specific
case enters only when a gate test fails for it"), and it pulls exactly two:
the base read's `prev[0]` write and row `$20` (Q2).

**`7-timing_effect` cannot report on `$A000`.** It runs its corruption at 116
successive timings and, for each timing whose OAM differs from the fill
pattern, prints the whole OAM through the shell's text output, which appends
to `$A004` with no bound (`write_text_out`, `common/shell.s:208-224`). The
cartridge has 8 KiB of RAM (`$0149` = 2); on SameBoy the text fills
`$A004-$BFFF` at frame 1,110 and runs on into `$C000`, the WRAM the test's
code runs from (`PC` in `$C0xx-$C8xx`), which crashes the test at frame
~1,144: `$A000` never leaves `$80`, the RAM ends disabled, the screen white.
Any emulator that corrupts OAM as the hardware does, and the hardware itself,
must overflow the same way: the more faithful the model, the surer the crash.
The aggregate does not print per timing, runs the same test to "07:ok", and
is the one c-sp verified on a DMG-C. This is the evidence the roadmap asked
for before keeping or dropping `7` (Q3), and most likely what the shootout
means by "broken".

**AGE `oam-write-dmgC`** measures OAM writes at the mode 2 edges for every
`SCX` over two frames (`oam-write.inc`); its author notes that on DMG-C one
line "seems to depend on when the LCD was last switched off". It reaches
M5's edge cases. SameBoy fails it with the same final registers as gb-c
(`docs/research/phase-4.md`, "Held-out run"); it stays `EXPECT fail` (D4),
and still fails as SameBoy does with M5's cases in (D11).

**Alleyway** (local ROM): `INC BC` with BC = `$FEDF` at `$0FBB` in mode 2
(LY 29) at frame 3,245 from power-on; SameBoy corrupts OAM row `$40` (row 8)
with the write pattern and the picture changes on lines 29–30
(`docs/research/phase-4.md`, "Held-out run"). gb-c and SameBoy run the same
code there only once `JOYP` reads as SameBoy's, which is phase 6 (Q5).

## Decisions

### D1. The bus applies the corruption from the access kind and the row

The CPU keeps reporting accesses and IDU cycles with their addresses; the bus
classifies each one (read, write, IDU) when its address is in
`$FE00-$FEFF`, and asks the PPU for its row; the PPU owns the row and the
formulas live in one place. No opcode list, no address or value in the
formula outside what D4 lets in. DMG-B only (`gb_core_t` holds one model
today; the model check is added when MGB/SGB land, phases 16–17).

### D2. SameBoy's `accessed_oam_row`, measured, not derived

The PPU exposes the row as SameBoy defines it (M2 table), including `$00`
before the scan and `$A0` after it, guarded by unit tests that sweep every
dot of a line against SameBoy's value read with the local probe used in
phase 4 (rung 3, a probe that steps SameBoy one clock at a time). Row `$A0` never writes outside OAM.

Measured at `ea667ad7` (DMG-B, official boot ROM, two frames from `$0100`):
all 288 visible lines, line 0 included, give the M2 table exactly, with dot
4 where STAT reads mode 2. `gb_ppu_oam_row()` (`ppu.c`) derives it from the
scan's entry count, so it also runs while an OAM DMA keeps the scan from
reading OAM, as SameBoy's does (`display.c:1810-1816`). Unit tests in
`tests/unit/test_ppu.c`: "OAM row by dot" (every dot of lines 1, 2, 143,
VBlank and line 0), "OAM row with the LCD off and on its first line", "OAM
row runs during DMA".

### D3. Trigger timing and order as SameBoy's

The corruption is applied at the start of the access's M-cycle with the PPU
synced there (M4), and a CPU access to OAM in mode 2 corrupts before the OAM
DMA is considered (M6). The HALT and STOP entry reads stay not emitted
(phase 2, D6, D7).

### D4. The roadmap's rule for SameBoy's special cases, applied literally

A row-, revision- or address-specific case from SameBoy enters only when a
gate test fails for it, cites its SameBoy line and has a test that turns red
without it (`docs/ROADMAP.md`, phase 5 deliverables). Today that is SameBoy's whole DMG-B
read (D7) and nothing from M5: the edge cases, MGB/SGB2 variants and
docboy's address cases stay out, and AGE `oam-write-dmgC` stays `EXPECT
fail`. (Amended at closing by D11, which lets M5's cases in.) Each case
added is listed in this dossier with the test that needed
it (gate criterion 5).

### D5. Order of the work

1. Lists and bench: the eight singles (`memory-byte`, `$A000`) and the
   aggregate (`framebuffer`, `oam_bug-dmg.png`, the Blargg palette, 1,500
   frames: SameBoy shows "Passed" ~1,260 frames after `$0100`) registered
   `PHASE 5`, pending; `sameboy-compare` tests for the singles; docboy's
   held-out ROMs fetched file by file with SHA-256 and registered disabled.
2. The row (D2) with its unit tests.
3. The write and IDU triggers (write pattern): `4`, `5`, `7`-in-aggregate.
4. The read trigger (Q1's model), then Q2's cases as criterion 3 demands
   them: `2`, `8`, the aggregate, the eight `sameboy-compare` runs.
5. Unit tests per trigger (gate criterion 4), dossier review, held-out run.

**Third step, done (2026-12-05).** The bus applies the write pattern
(`oam_bug_write()`, `bus.c`) from two places: a CPU write to `$FE00-$FEFF`
that the PPU's OAM write lock drops, checked before the OAM DMA
(`cpu_write()`; SameBoy `write_high_memory`, `memory.c:1373-1383`), and an
IDU cycle with its value in that range, whatever the locks and the DMA
(`gb_cpu_cycle_idu()`; SameBoy `cycle_oam_bug`, `GB_trigger_oam_bug`). Both
take the row with the PPU caught up to the start of the M-cycle (D3). Rows
`$00` and `$A0` change nothing (M2); no SameBoy special case entered (D4).
Unit tests: `tests/unit/test_oam_bug.c` (the pattern on every row `$08`-`$98`,
any address in the range, the IDU cycle, rows `$00` and `$A0`, nothing
outside the scan or with the LCD off, the row at the start of the M-cycle,
a write during an OAM DMA). Blargg `4-scanline_timing` and `5-timing_bug`
pass on `$A000`; `sameboy-compare` agrees on `4`, `5` and `7`. The
aggregate, `2` and `8` wait for the read trigger.

`7-timing_effect` agrees with SameBoy for 6,657,763 instructions, through
the corruption, the text overflow and the crash, until its runaway code
(`copy_to_wram_then_run`, `common/shell.s`, from an address past `$FE00`)
reads `JOYP`: SameBoy reads `$CF` and gb-c, with no joypad until phase 6,
`$FF`. Its comparison runs 6,600,000 instructions until phase 6 models
`JOYP` and gives it the others' 10,000,000.

**Fourth step, done (2026-12-05).** A CPU read of `$FE00-$FEFF` that the
PPU's OAM write lock covers reads `$FF` and applies the read pattern of the
row (`oam_bug_read()`, `bus.c`), with the PPU caught up to the start of the
M-cycle and before the OAM DMA is considered (`cpu_read()`; SameBoy
`read_high_memory`, `memory.c:546-552`; D3): SameBoy's whole DMG-B
`GB_trigger_oam_bug_read` (D6, D7), byte by byte. Where only reads are
locked (dots 80-83, rows `$98` and `$A0`) nothing happens: SameBoy's
address-dependent cases there stay out (M5, D4). Blargg `2-causes`,
`8-instr_effect` and the aggregate pass, and `sameboy-compare` agrees on
all eight singles (`7` to its JOYP limit). Unit tests: "read takes its
row's pattern" (base and secondary rows, any address in the range), "read
rows $20, $40, $60 and $80" (16 OAM fills each) and "read outside the
write lock" (`tests/unit/test_oam_bug.c`); each removal in D7's table
turns them red too. D7's sweep
is three synthetic ROMs (`tools/sameboy-compare/oam_bug_rom.h`):
`oam-bug-read` (`LD A,(HL)`), `oam-bug-read-inc` (`LD A,(HL+)`, D6's read
with an IDU step) and `oam-bug-inc-bc` (D10). Each runs its access at 32
successive M-cycles from before line 1's scan to after it, on 32
pseudo-random OAM patterns per step, and reads OAM back through `A` in
the next VBlank. The reads use addresses past `$FEA0`, which trigger as
any other (M6) but reach none of SameBoy's address-dependent edge cases,
which exist only below `$FEA0` (`memory.c:561`); a write has an edge case
at every address (`memory.c:1390-1417`), so the sweep leaves writes to
Blargg's singles. Unit tests per trigger and the dossier review remain
(D5's fifth step).

AGE `oam-read-dmgC-cgbBC`, one of phase 4's held-out tests, passed until
this step and now fails: its reads of OAM in mode 2 corrupt it, and the
registers it ends with are wrong. SameBoy (`GB_MODEL_DMG_B`) ends the same
way: `sameboy-compare` from `$0100` finds no divergence over its 1,056,813
instructions, to its `LD B,B`. It was verified on a DMG-C, so the
difference is read as a revision's (`AGENTS.md`) and the test joins
`oam-write-dmgC` as `EXPECT fail` (`tests/roms/age.cmake`), as phase 4's
closing did for the failures SameBoy shares.

**Fifth step, done (2026-12-05).** Unit tests per trigger (gate criterion
4) in `tests/unit/test_oam_bug.c`, beside the owner-function cases of the
third and fourth steps: "read with and without an IDU step" (`LD A,(HL)`,
`LD A,(HL+)` and `LD A,(HL-)` run on the CPU and leave the same OAM at rows
`$28`, `$30` and `$20`; D6), "no read corruption without the scan" (LCD
off, the first line after LCD on, VBlank, HBlank), "read corrupts during
OAM DMA" (D3) and "triggers through instructions" (`LD (HL),A`, `INC rr`,
`DEC rr`, the IDU value being `rr` before the step). Each new case turns
red under a mutation of the core (the read skipped during a DMA,
`INC`/`DEC` reporting the stepped value). Then the closing review and the
held-out run (below), which brought D11.

### D6. The read pattern is selected by the row, as SameBoy's

Maintainer's decision (Q1, 2026-12-04). Every CPU read of `$FE00-$FEFF`
during the scan takes the pattern of the row it lands on, as SameBoy and
docboy model it (M3): no "read with IDU" kind, so the CPU contract stays as
phase 2 left it (`LD A,[HL±]` is a read, `POP` two reads, a fetch from OAM a
read). This amends the roadmap's "Pan Docs' three formulas first" for the
read: the write pattern is Pan Docs' (all three oracles agree), the read
starts from SameBoy's DMG-B function, and D4's rule still decides which of
its row-specific formulas enter (Q2). Gate criterion 4's "read with IDU"
unit test becomes a test that a read takes its row's pattern whether or not
an IDU step shares its M-cycle. docboy's held-out `ld_a_hl`/`ld_a_hli`
pairs are the evidence that can overturn it at closing.

### D7. SameBoy's whole DMG-B read, guarded by a synthetic row sweep

Maintainer's decision (Q2, 2026-12-04). The read takes all of SameBoy's
DMG-B function (`GB_trigger_oam_bug_read`, `memory.c:196-250`): the base read
with its `prev[0]` write, the secondary pattern on the `$10`-class rows, and
the four `$00`-class rows (`$20` `tertiary_read_2`, `$40`
`quaternary_read_dmg` with SameBoy's "DMGs that output zeros" choice, `$60`
`tertiary_read_3`, `$80` `tertiary_read_1` and its copy over row 0). The MGB
and SGB2 branches wait for their phases (15, 16). Leaving part of it out would
build the hybrid gb-cycle ended with. SameBoy's `$40` formula is a fixed,
deterministic choice that depends only on the row and the model, so it is
not the "instance-specific, non-deterministic" case the roadmap excludes.

D4's rule is met by a new gate test rather than waived: a synthetic
`sameboy-compare` ROM that reads OAM (with and without an IDU step) and runs
an IDU cycle at every M-cycle of mode 2, with OAM filled with a varied
pattern, and folds OAM into registers so a wrong row turns the comparison
red. Every formula is listed here with that test, and each turns it red when
removed (gate criterion 5). The mode 2 edge cases (M5) stayed out here: they
hang on the CPU's address, not on the row; they entered at closing with
their own sweep ROMs (D11).

The formulas, each removed in turn from `oam_bug_read()` (`bus.c`) on
2026-12-05; every removal makes `sameboy_compare_oam-bug-read` and
`sameboy_compare_oam-bug-read-inc` diverge within their 350,000
instructions:

| Formula (SameBoy, `memory.c`) | Rows | Removal tried |
|---|---|---|
| `bitwise_glitch_read`, written to the row and to `prev[0]` (`:34-37`, `:233-238`) | `$08`, `$18` … `$98` | `prev[0]` left alone |
| `oam_bug_secondary_read_corruption` (`:39-42`, `:111-122`) | `$10`, `$30` … `$90` | base read instead |
| the same, `prev` copied over `prev2` (`:119-121`) | `$10`, `$30` … `$90` | copy left out |
| `bitwise_glitch_tertiary_read_2` (`:57-60`, `:218-219`) | `$20` | `tertiary_read_1` instead |
| `bitwise_glitch_quaternary_read_dmg` (`:67-75`, `:211-215`) | `$40` | `tertiary_read_1` instead |
| `bitwise_glitch_tertiary_read_3` (`:62-65`, `:221-222`) | `$60` | `tertiary_read_1` instead |
| `bitwise_glitch_tertiary_read_1` (`:52-55`, `:224-225`) | `$80` | `tertiary_read_2` instead |
| the tertiary copy of `prev` over the row four before (`:169`, `:191`) | `$20` … `$80` | copy left out |
| row `$80` copied over row `$00` (`:242-244`) | `$80` | copy left out |

With 4 patterns per step instead of 32, replacing `$40`'s formula with
`tertiary_read_1` went unnoticed: the two differ only on a few bit
combinations, which is why the sweep runs 32.

### D8. `7-timing_effect` leaves the `$A000` criterion

Maintainer's decision (Q3, 2026-12-04). The single overflows its 8 KiB
`$A000` text buffer into the WRAM its own code runs from and never writes a
result (see "What the oracles do on the gate tests"): the evidence of a real
problem the roadmap asked for before dropping it. It is judged by `memory-byte`
no more. Test 7 stays covered twice: by the aggregate, which runs it to
"07:ok" and whose picture c-sp verified on a DMG-C, and by `sameboy-compare`
on the single from `$0100`, where gb-c must follow SameBoy instruction by
instruction, the overflow and crash included. docboy leaves it out too: its
`tests/config/dmg.json` lists Blargg's `oam_bug` singles `1`–`6` and `8`
only.

### D9. gb-c's IDU cycles stay as phase 2 left them

Maintainer's decision (Q4, 2026-12-04). The dispatch reports `IDU(PC)` in its
second M-cycle and `IDU(SP)` in its third, and a taken `JR cc` reports PC
before the offset is added, as `JR` does (GBCTR's order; `docs/research/
phase-2.md`, D4, D5). SameBoy's two differences (M4) are recorded as not
observed by any listed test: they need SP or PC in `$FE00-$FEFF` during mode
2. SameBoy marks both "Todo: test T-cycle timing" and treats `JR` and `JR cc`
differently. D7's synthetic ROM stays clear of both (no dispatch and no
taken `JR cc` with an OAM address), so it compares only what both cores
model alike; a hardware test that separates them would reopen this.

### D10. Alleyway: a synthetic ROM now, the game in phase 6

Maintainer's decision (Q5, 2026-12-04). A synthetic `sameboy-compare` ROM
runs `INC BC` with BC = `$FEDF` (Alleyway's case) at every M-cycle of mode 2,
OAM filled with a varied pattern and folded into registers afterwards, and
expects no divergence; it can share D7's generator. Alleyway itself, frame by
frame against SameBoy from power-on (local asset, `skipped` when missing),
joins phase 6's test lists, where `JOYP` lets both cores run the same code
(`AGENTS.md`: one phase at a time; anti-hack rule 6).

### D11. SameBoy's mode 2 edge cases enter with the held-out run

Maintainer's decision (2026-12-05), recommended at closing. The
held-out run (below) failed 81 of docboy's ROMs that SameBoy passes, and a
SameBoy rebuilt without its four mode 2 edge cases (M5) gives gb-c's 262
verdicts exactly: those cases are the whole difference. docboy verified its
ROMs on a DMG, so the hardware does depend on the CPU's address at the
edges, against Pan Docs' prose; SameBoy is the default oracle. gb-c takes
SameBoy's four cases (`oam_edge_read()`, `oam_edge_write()`, `bus.c`):

- a read where only reads are locked, below `$FEA0`: at row `$00` (dot 3)
  `read_high_memory`'s row 0 formula, at row `$A0` (dots 82–83) its four
  formulas by the address's bits 2–1, the DMG one for bits 0–1
  (`memory.c:561-614`), after the OAM DMA's own `$FF` (`:555-558`);
- a write that goes through (no write lock, no OAM DMA): below `$FEA0` the
  address's row corrupted before the write at row `$A0` and row 0 after it
  at row `$00`; at `$FEA0` and up, row `$00` takes the value at byte
  `addr & 7` (`memory.c:1390-1417`).

They depend only on the row, the address and the model, which the hardware
sees; SameBoy's "Probably instance specific" sub-cases are fixed formulas,
as D7's row `$40`, so they are not the non-deterministic cases the roadmap
excludes. Each statement keeps SameBoy's order on OAM in place, byte by
byte. This amends D4 (no M5 case until a gate test fails for it): by the
phase cycle, a debugged held-out test becomes a gate test, and these 81 do.
The roadmap's phase 5 scope and deliverables were amended to match (the
address matters at the edges; a debugged held-out test can bring a case in;
SameBoy's fixed "instance specific" formulas may enter).
Unit tests: "read edge at row `$00`", "read edge at row `$A0`", "write edge
at row `$00`", "write edge at row `$A0`", "no edge without the scan", each
red before the change, and "no read edge before the read lock" and "no edge
during OAM DMA" (SameBoy's read lock three clocks after the row turns `$00`,
`display.c:1768-1775`; the DMA's checks before the edges). Two more sweep
ROMs (`oam-bug-read-edge`, `LD A,(HL)` at `$FE13`, and `oam-bug-write-edge`,
`LD (HL),A` at `$FE5E`; `tools/sameboy-compare/oam_bug_rom.h`) access OAM
below `$FEA0`, so `sameboy-compare` meets the edges at the sweep's first and
last steps: removing the row `$00` or the row `$A0` case of the read or of
the write each turns one of them red. docboy's own address cases (at its PPU addresses
`$00` and `$9C`) stay out where they differ from SameBoy's.

## ROM test lists

| Test | Source | Detector | Label |
|---|---|---|---|
| Blargg `oam_bug/rom_singles/1-…8-` | c-sp v7.0 | `memory-byte` `$A000` with signature (`gb_blargg_memory`), 1,200 frames | gate (`1`–`6`, `8`; `7` not, D8) |
| Blargg `oam_bug/oam_bug.gb` | c-sp v7.0 | `framebuffer`, `oam_bug-dmg.png`, Blargg palette, 1,500 frames | gate |
| `sameboy-compare` on the eight singles from `$0100` | — | no divergence (registers and `CY`), 10,000,000 instructions | gate |
| `sameboy-compare --synthetic oam-bug-read`, `oam-bug-read-inc` (D7) | generated by the tool (`oam_bug_rom.h`) | no divergence, 350,000 instructions | gate |
| `sameboy-compare --synthetic oam-bug-inc-bc` (D10, Alleyway's case) | generated by the tool (`oam_bug_rom.h`) | no divergence, 350,000 instructions | gate |
| `sameboy-compare --synthetic oam-bug-read-edge`, `oam-bug-write-edge` (D11) | generated by the tool (`oam_bug_rom.h`) | no divergence, 350,000 instructions | gate |
| docboy `oam_bug/*` except the six `*_noisy` (262 ROMs) | docboy `63fba7b`, file by file, SHA-256 each | `memory-byte` `$FFF0`: `$01` pass, `$02` fail (`tests/config/dmg.json`) | held-out |

docboy's suite (262 after the noisy ones): `pop` 57, `ld_hli_a` 39, `ld_hl_a`
39 (42 each before the three `*_noisy` of each are left out), `ld_a_hli` 34,
`ld_a_hl` 34, `push` 25, `inc` 25 (round and address variants),
`bounds_lower` 4, `bounds_upper` 4, `dma` 1. The `ld_a_hl` and
`ld_a_hli` pairs are the first evidence able to settle Q1 (a plain read and a
read with IDU at the same timings), but only at closing. docboy models
address cases SameBoy does not (M5), so failures shared with SameBoy are
expected and are analysed by mechanism, as phase 4's were.

Wired in D5's first step (`tests/roms/docboy.cmake`): fetched from
`raw.githubusercontent.com` at the pinned commit, one SHA-256 each. The
result byte is confirmed upstream, closing phase 1's open question
(`docs/research/phase-1.md`, D1): docboy's `tests/config/dmg.json` gives all
268 ROMs `$FFF0` = 1 pass, 2 fail. They run with no boot ROM, from the
post-boot state: docboy's runner loads one only when built with
`ENABLE_BOOTROM`, which is off by default (`tests/testutils/testutils/
runners.h`), and gb-c's post-boot `$FFF0` is `$88`, neither result. Budget
1,424 frames, docboy's default `DEFAULT_MAX_DURATION` of 100,000,000
clocks. Disabled until the phase closes; none was run.

The singles and the aggregate before any phase 5 code (`asan-ubsan`,
2026-12-04): as the baseline above, `1`, `3` and `6` pass on `$A000` and
are registered as gate tests; `2`, `4`, `5`, `8` and the aggregate (2,271
pixels off) are pending. `sameboy-compare` already finds no divergence on
`1`, `3` and `6` in 10,000,000 instructions; `2`, `4`, `5`, `7` and `8`
diverge (first at instructions 227,159 to 282,520) and are pending: each
passes only while it reports a divergence, so a crash or sanitizer abort
is never green. `1`, `3` and `6` need no corruption, so they are gate tests
from the start and guard against the triggers. The two synthetic ROMs (D7,
D10) are registered with their generator, in D5's fourth step.

## Open questions (one at a time)

1. ~~**Q1 — What selects the complex read pattern.**~~ Decided (D6).
   **Q1 as asked:** Pan Docs: the IDU step in
   the same M-cycle (`LD A,[HL±]`, `POP`, a fetch from OAM); it needs the CPU
   to report a new cycle kind, "read with IDU". SameBoy and docboy: the row,
   for every read; no new CPU kind. The gate cannot tell them apart (every
   gate read at those rows has an IDU step). Recommended: model the read as
   SameBoy does, for every read, keyed by the row (the two emulators agree,
   the CPU contract stays as it is, and it is the default oracle), amending
   the roadmap's "Pan Docs' three formulas first" for the read, and record
   docboy's `ld_a_hl`/`ld_a_hli` held-out pairs as the evidence that can
   overturn it at closing.
2. ~~**Q2 — Row `$20`, a case SameBoy calls revision- and instance-specific.**~~ Decided (D7).
   **Q2 as asked:**
   Criterion 3 fails on `2-causes` without SameBoy's base read (`prev[0]`)
   and its DMG row `$20` case. The roadmap keeps instance-specific,
   non-deterministic cases out; SameBoy's row `$20` formula is deterministic
   and depends only on the row and the model. Recommended: let both in under
   D4 (row and model only, SameBoy line cited, a test red without each), the
   rest of SameBoy's row `$00`-class formulas (`$40`, `$60`, `$80`) staying
   out until a gate test fails for them.
3. ~~**Q3 — `7-timing_effect`.**~~ Decided (D8).
   **Q3 as asked:** Recommended: take the single out of the
   `$A000` criterion, recording the overflow as the evidence the roadmap asks
   for; keep `7` covered by the aggregate (hardware-verified image, "07:ok")
   and keep the single in criterion 3, where gb-c must follow SameBoy
   instruction by instruction, crash included.
4. ~~**Q4 — Dispatch and `JR cc` IDU timing (M4).**~~ Decided (D9).
   **Q4 as asked:** Recommended: keep gb-c's
   cycles (GBCTR's order, phase 2's contract) and record SameBoy's two
   differences as unobserved by any listed test; a synthetic `sameboy-compare`
   ROM would show them, so if the maintainer prefers strict alignment, the
   CPU reports the dispatch's SP trigger in the second M-cycle and the target
   for a taken `JR cc`.
5. ~~**Q5 — Alleyway.**~~ Decided (D10).
   **Q5 as asked:** Recommended: a synthetic `sameboy-compare` ROM now that
   runs `INC BC` with BC = `$FEDF` at every M-cycle of mode 2 (every row) and
   compares OAM through the picture or registers; Alleyway frame by frame
   against SameBoy (local asset, `skipped` when missing) registered in phase
   6's lists, when `JOYP` lets both cores run the same code.
6. ~~**Q6 — Bench details.**~~ Decided: D5's budgets as written.
   **Q6 as asked:** The aggregate's budget (1,500 frames from the
   `$0100` handoff) and the `sameboy-compare` length (10,000,000
   instructions, past every single's end). Recommended as written in D5.


## Held-out run

Run on 2026-12-05, at closing, with `GB_RUN_HELD_OUT=ON` (`asan-ubsan`,
clang, SameBoy on): docboy's 262 `oam_bug` ROMs other than the six
`*_noisy`, judged on `$FFF0`. SameBoy (`ea667ad7`, `GB_MODEL_DMG_B`,
official boot ROM, seed 0, `$FFF0` cleared at the handoff) was run on the
same ROMs through a scratch harness outside the repository.

| | gb-c, first run | SameBoy | SameBoy without M5 | gb-c with D11 |
|---|---|---|---|---|
| pass | 161 | 242 | 161 | 242 |
| fail | 101 | 20 | 101 | 20 |

The verdicts of "SameBoy without M5" (SameBoy with its read and write edge
cases removed from `read_high_memory` and `write_high_memory`) equal gb-c's
first run ROM by ROM, and gb-c with D11 equals SameBoy ROM by ROM.
`tools/sameboy-compare` from `$0100` finds no divergence on the 242 passing
ROMs in 1,500,000 instructions, and on the twenty failing ones none until
their failure path reads `JOYP` (SameBoy `$CF`, gb-c `$FF` until phase 6):
both cores fail them with the same OAM.

**The 81 first-run failures SameBoy passes, by mechanism:** M5's four
edge cases, all of them: `ld_a_hl`/`ld_a_hli` at rounds 3 and 23 (reads at rows `$00` and
`$A0`), `ld_hl_a`/`ld_hli_a` at rounds 3 and 23 (writes at the edges, by
address), `pop` at rounds 2, 3, 22 and 23, `push` at rounds 1, 2 and 21.
None was a fault in the row, the patterns or the timing of the triggers.

**The twenty shared failures**, registered `EXPECT fail`
(`tests/roms/docboy.cmake`), all in SameBoy's formulas that its author marks
revision- or instance-specific, where docboy's DMG (revision not stated,
"tested on a real DMG") differs from SameBoy's DMG-B:

- reads at row `$40` (`quaternary_read_dmg`, SameBoy's "DMGs that output
  zeros"): `ld_a_hl_round11`, `ld_a_hli_round11`, `pop_round10`,
  `pop_round11`;
- reads at row `$80` (`tertiary_read_1` and its copy over row 0):
  `ld_a_hl_round19`, `ld_a_hli_round19`, `pop_round19`;
- writes at row `$A0` with the address's bits 2–1 equal to 0 or 3:
  `ld_hl_a_round23_fe40`, `_fe46`, `_fe47`, `_fe48`, the same four of
  `ld_hli_a`, and `push_round22` (at `$FE60`);
- writes at row `$00` with bits 2–1 equal to 2 or 3: `ld_hl_a_round3_fe5c`,
  `_fe5f`, and the same two of `ld_hli_a`.

D6 holds: every `ld_a_hl` ROM has the verdict of its `ld_a_hli` twin, as a
row-keyed read predicts. AGE `oam-write-dmgC` and `oam-read-dmgC-cgbBC`
(phase 4) still fail as SameBoy does, and the rest of the closed phases'
held-out tests still pass (96 tests).

## Closing review

Every mechanism in this dossier against the code, 2026-12-05:

| Mechanism | Where | State |
|---|---|---|
| M1, triggers and kinds | `cpu_read()`, `cpu_write()`, `gb_cpu_cycle_idu()` (`bus.c`) | implemented from the cycle kind and the row; no opcode list; no read-with-IDU kind (D6) |
| M2, the row | `gb_ppu_oam_row()` (`ppu.c`) | SameBoy's `accessed_oam_row`, measured dot by dot (D2); row `$A0` never writes past OAM |
| M3, the patterns | `oam_bug_write()`, `oam_bug_read()` | write pattern of the three oracles; SameBoy's whole DMG-B read (D7) |
| M4, timing | the bus syncs the PPU to the start of the M-cycle | as SameBoy (D3); dispatch and `JR cc` differences recorded (D9) |
| M5, the edges | `oam_edge_read()`, `oam_edge_write()` | SameBoy's four cases (D11) |
| M6, interactions | lock checked before the OAM DMA; HALT/STOP entry reads not emitted | as SameBoy for the DMA (D3); the entry reads are unobservable by any listed test |

Open questions and loose ends, each resolved or deferred:

- Q1–Q6: decided (D6–D10).
- SameBoy's MGB and SGB2 branches: phases 16 and 17 (D7).
- `7-timing_effect`'s `sameboy-compare` run is limited to 6,600,000
  instructions until phase 6 models `JOYP` (D5, third step); phase 6 gives
  it back 10,000,000.
- Alleyway frame by frame against SameBoy: phase 6's lists (D10).
- The dispatch's and `JR cc`'s IDU timing against SameBoy (D9) and the
  HALT/STOP entry reads (M6): unobserved by any listed test; deferred until
  a test separates them.
- docboy's own address cases where they differ from SameBoy's (M5): out,
  with the twenty shared failures as their record; a DMG-B hardware result
  would reopen them, as it would AGE's two `dmgC` tests.

## Line budget

`AGENTS.md`: bus and memory map 1,000, PPU 4,000. At `fc88432`: bus 694
(`bus.c` 534, `cart.c` 160), PPU 1,491 (`ppu.c`). SameBoy's DMG-only share
of the bug is ~120 lines; the phase should stay well inside both budgets.
After D5's fourth step (2026-12-05): bus 880 (`bus.c` 720, `cart.c` 160),
PPU 1,541 (`ppu.c`). At closing, with D11 (2026-12-05): bus 977 (`bus.c`
817, `cart.c` 160) of 1,000, PPU 1,541 of 4,000. Both are within budget,
but the bus has 23 lines left and phase 7's mappers grow `cart.c`: the
budget, or where the mappers count, is a question for phase 7's start.

## Decision log

| Date | Change |
|---|---|
| 2026-12-04 | First draft: M1–M6, D1–D5 proposed, Q1–Q6 open. Absorbs `docs/research/phase-5-notes.md` (deleted). Findings: Pan Docs vs SameBoy/docboy on the read-with-IDU kind; SameBoy's row `$A0` writes past OAM; the gate needs SameBoy's base read and row `$20` (measured), nothing from the mode 2 edges; `7-timing_effect` overflows its 8 KiB text buffer into its own code. |
| 2026-12-04 | D6 (Q1, maintainer's decision): the read pattern is selected by the row for every read, as SameBoy and docboy do; no read-with-IDU kind; the roadmap's deliverable and gate criterion 4 amended to match. |
| 2026-12-04 | D7 (Q2, maintainer's decision): SameBoy's whole DMG-B read function enters, `$40`'s "zeros" choice included, guarded by a synthetic `sameboy-compare` ROM that sweeps every row of mode 2 (new gate criterion); MGB/SGB2 branches and the mode 2 edge cases stay out. |
| 2026-12-04 | D8 (Q3, maintainer's decision): `7-timing_effect` leaves the `$A000` criterion (its text output overflows into its own code); it stays covered by the aggregate and by `sameboy-compare` on the single. |
| 2026-12-04 | D9 (Q4, maintainer's decision): gb-c keeps its dispatch and `JR cc` IDU cycles (GBCTR's order); SameBoy's differences recorded as unobserved; D7's synthetic ROM avoids both. |
| 2026-12-04 | D10 (Q5, maintainer's decision): Alleyway's `INC BC` case becomes a synthetic `sameboy-compare` ROM now; the game, frame by frame against SameBoy, joins phase 6's lists. |
| 2026-12-04 | Q6 (maintainer's decision): D5's budgets confirmed (aggregate 1,500 frames from `$0100`, singles 1,200, `sameboy-compare` 10,000,000 instructions). No question open. |
| 2026-12-04 | D1–D5 accepted at the review (maintainer's decision). Dossier reviewed: no question open; development can start with D5's first step. |
| 2026-12-04 | D5's first step: the oam_bug singles and aggregate registered `PHASE 5` (`1`, `3`, `6` passing, the rest pending), `sameboy-compare` on the eight singles (`2`, `4`, `5`, `7`, `8` pending), docboy's 262 held-out ROMs fetched file by file and registered disabled; docboy's result byte confirmed, no boot ROM ("ROM test lists"). |
| 2026-12-04 | D5's second step: the PPU reports the OAM row (`gb_ppu_oam_row()`), measured against SameBoy dot by dot (D2); no trigger yet, so no ROM test changes. |
| 2026-12-05 | D5's third step: the write and IDU triggers (write pattern); `4` and `5` pass, `sameboy-compare` agrees on `4`, `5` and `7` (`7` limited to 6,600,000 instructions until phase 6 models `JOYP`, maintainer's decision). |
| 2026-12-05 | D5's fourth step: the read trigger, SameBoy's whole DMG-B read (D6, D7); `2`, `8` and the aggregate pass, `sameboy-compare` agrees on the eight singles and on D7's and D10's synthetic sweep ROMs; each read formula listed under D7 with the removal that turns the sweep red. |
| 2026-12-05 | AGE `oam-read-dmgC-cgbBC`, a phase 4 held-out test verified on a DMG-C, fails since the read trigger, with the registers SameBoy DMG-B ends with (`sameboy-compare`, no divergence to its `LD B,B`): registered `EXPECT fail` beside `oam-write-dmgC` under `AGENTS.md`'s revision rule. The formulas behind it are the ones SameBoy calls "*extremely* revision and instance specific", adopted by D7; a DMG-B hardware result would reopen it. |
| 2026-12-05 | D5's fifth step: unit tests per trigger through the CPU (read with and without an IDU step, no read without the scan, read during an OAM DMA, `LD (HL),A`/`INC rr`/`DEC rr`). |
| 2026-12-05 | Held-out run: docboy 161/262, SameBoy 242/262; SameBoy without its mode 2 edge cases gives gb-c's verdicts exactly. D11 (maintainer's decision): SameBoy's four edge cases enter, with unit tests and two edge sweep ROMs; docboy 242/262, ROM by ROM as SameBoy, the twenty shared failures `EXPECT fail`. Closing review done ("Closing review"). |
| 2026-12-05 | Phase 5 closed by the maintainer: every gate criterion met (PR #77); phase 6 active. docboy's `oam_bug` ROMs now run as gate tests, the twenty shared failures `EXPECT fail`. |
