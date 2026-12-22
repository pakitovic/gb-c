# Phase 3 research dossier — bus, memory map, timer and interrupts

This is the phase 3 dossier required by the phase cycle in `AGENTS.md`. It is
written before any phase 3 code and reviewed by the maintainer first. It
lists the hardware mechanisms in scope, how SameBoy and docboy model them and
where they differ, the pitfalls gb-cycle hit, and the decisions taken with
the maintainer (D-numbers, decision log at the end).

**Status: closed, 2026-12-03.** D1 and D3 were accepted at the first
review; Q1–Q6 were put to the maintainer one at a time and are decided
(D2, D4–D8); D9 was decided while building D8's third change. The closing
review found every mechanism in scope implemented as a mechanism, and
deferred the `STOP` reset of `DIV` (M4). The 55 held-out tests passed on
their first run.

Phase 3 connects the phase 2 CPU to a minimal DMG system with no PPU and no
APU: memory map, cartridge (no mapper and MBC1), `IF`/`IE`, the timer and the
serial port, plus the public API of `include/gb/gb.h` behind them. The gate
is in `docs/ROADMAP.md`; its 48 ROM tests start as pending
(`tests/roms/pending.cmake`) and its 55 gbmicrotest held-out tests are
disabled until closing (`docs/research/phase-1.md`, D7).

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/sm83_cpu.c` (`cycle_read`, `cycle_write`, conflict maps, `GB_cpu_run`), `Core/timing.c` (timer, serial edge, `GB_emulate_timer_glitch`), `Core/memory.c` (I/O reads and writes) |
| docboy | commit `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | `timers/timers.cpp`, `serial/serial.cpp`, `bus/cpubus.cpp` |
| Pan Docs | commit `8d8f5d10` | "Timer and Divider Registers", "Timer obscure behaviour", "Serial Data Transfer", "Interrupts", "Memory Map", "MBC1", "Power Up Sequence" |
| GBCTR (Gekkio) | Typst source, commit `8a7a0128` | `console/clocks.typ`, `console/memory-buses.typ` (undriven bus), `cartridges/mbc1.typ`, `appendix/memory-map.typ`. It has no timer chapter |
| Mooneye Test Suite | commit `31510e12`, sources | the gate tests' `.s` files, `common/lib/quit.s`, `emulator-only/mbc1/*` |
| c-sp `game-boy-test-roms` | v7.0 (`tests/roms/sources.cmake`) | headers and wait loops of the gate ROMs |
| gb-cycle | local checkout | `docs/hardware/TIMER.md`, `SERIAL.md`, `BUS.md`, `INTERRUPTS.md`: lessons only (`AGENTS.md`, oracles) |

## One clock, one counter

Everything phase 3 adds hangs from one 16-bit **system counter** that counts
T-cycles: `DIV` is its upper byte, the timer watches bit 9, 3, 5 or 7, and the
serial port's internal clock is bit 7 (Pan Docs, "Timer obscure behaviour";
SameBoy `GB_set_internal_div_counter`, `timing.c:271-295`; docboy
`Timers::set_div`, `Serial::tick`). The two lowest bits are never watched, so
on DMG the counter is in effect an M-cycle counter: SameBoy adds 4 to it once
per M-cycle (`timers_run`, `timing.c:297-322`), and Pan Docs says the system
counter "is constantly incrementing every M-cycle".

Metaphor: a single gearbox shaft. `DIV` is the shaft's window; the timer and
the serial port are two gears cut at different teeth. Resetting the shaft
(writing `DIV`) moves every gear at once, which is why a `DIV` write can make
the timer tick (below).

## Mechanisms in scope

### M1. The bus and the M-cycle

- Every CPU access is one M-cycle, announced through `src/core/cpu.h`. The
  bus is the owner that implements it in the core and advances the rest of
  the system by that M-cycle (phase 1 contract; `AGENTS.md`, timing model).
- **When inside the M-cycle the access acts.** SameBoy (`sm83_cpu.c:85-94`):
  `cycle_read()` first advances the T-cycles left pending by the previous
  M-cycle, then reads, then leaves 4 T-cycles pending. The access sits at the
  start of its M-cycle and its own time is paid lazily before the next one.
  Writes do the same by default (`GB_CONFLICT_READ_OLD`), with per-register
  offsets of −2 to +1 T-cycles listed in a conflict map
  (`dmg_conflict_map`, `sm83_cpu.c:56-68`). On DMG every entry but `IF` is a
  PPU register (phase 4).
- docboy, in T-cycle lockstep, puts the address out at T0, commits a write at
  T1 and latches a read at T3 (`cpubus.cpp`; recorded in phase 2 as a
  phase 3 reference).
- **Why the choice matters in phase 3:** gate criterion 3 compares gb-c with
  SameBoy instruction by instruction **including `CY`**, and Blargg
  `instr_timing`/`mem_timing` measure each access against the timer. Any
  model works only if the access point and the post-boot phase of the system
  counter are chosen together (D-numbers below, Q1).
- **What phase 3 cannot observe.** In SameBoy's model the system counter
  steps 3 T-cycles after a `DIV` reset and every 4 after that
  (`GB_SLEEP(gb, div, 1, 3)`, then 4), so every timer and serial event lands
  at the same T-phase of every M-cycle. With no PPU, those are the only
  interrupt sources, so the sub-M-cycle details below give the same results
  as sampling at the M-cycle boundary. They become observable in phase 4,
  when STAT and VBlank requests arrive at other T-phases:
  - `IF` written one T-cycle late (`GB_CONFLICT_WRITE_CPU`), so a CPU write
    to `IF` wins over a request raised earlier in the same M-cycle.
  - A halted DMG CPU sampling `IF` in the middle of its M-cycle (2 + 2
    T-cycles, `sm83_cpu.c:1621-1633`; deferred from phase 2, M7).
  - Interrupt dispatch clearing `IF` 2 T-cycles into its last M-cycle
    (`sm83_cpu.c:1690-1693`), which decides whether a second request from the
    same source during dispatch survives (deferred from phase 2, D5).
  - The PCL push landing on `IF` (SP = `$FF10`) during dispatch, where SameBoy
    picks the vector from `IF` before that write (`cycle_write_if`,
    `sm83_cpu.c:96-111`; deferred from phase 2).

### M2. Memory map

DMG map (Pan Docs, "Memory Map"; GBCTR, memory map appendix):

| Range | Phase 3 |
|---|---|
| `$0000–$7FFF` | Cartridge ROM (M5) |
| `$8000–$9FFF` | VRAM, plain 8 KiB RAM (no PPU, no locking until phase 4) |
| `$A000–$BFFF` | Cartridge RAM (M5) |
| `$C000–$DFFF` | WRAM, 8 KiB |
| `$E000–$FDFF` | Echo of `$C000–$DDFF` (Pan Docs, "Echo RAM") |
| `$FE00–$FE9F` | OAM, plain 160 bytes (no locking until phase 4) |
| `$FEA0–$FEFF` | Unusable; its DMG read value depends on the PPU mode (Pan Docs, "FEA0–FEFF range"), so phase 4 |
| `$FF00–$FF7F` | I/O registers (M3) |
| `$FF80–$FFFE` | HRAM |
| `$FFFF` | `IE` |

- **Unmapped reads.** GBCTR ("Undriven bus values"): the internal bus is
  precharged at the start of each M-cycle, so an undriven bit reads 1; a
  missing I/O register reads `$FF`. On the external bus (cartridge) undriven
  bits are pulled up but may still show a recent 0 for a while. SameBoy
  models a decaying data bus (`data_bus`, `data_bus_decay_countdown`,
  `timing.c`); no phase 3 gate test reads it.
- **Power-on contents** of WRAM and HRAM are garbage on hardware. gb-c keeps
  them deterministic, aligned with SameBoy's tester (randomness off;
  `docs/research/phase-1.md`, D5 as built).

### M3. I/O registers and their unused bits

What reads back, per Pan Docs and GBCTR's register tables, cross-checked with
SameBoy's `read_high_memory()` (`memory.c:620-680`):

| Register | Reads | Notes |
|---|---|---|
| `SB` `$FF01` | all 8 bits | |
| `SC` `$FF02` | bits 7 and 0, others 1 (`\| $7E` on DMG) | bit 1 (clock speed) is CGB only |
| `DIV` `$FF04` | upper byte of the system counter | any write resets the whole counter |
| `TIMA` `$FF05`, `TMA` `$FF06` | all 8 bits | `TIMA` reads `$00` during the reload delay (M4) |
| `TAC` `$FF07` | bits 2–0, others 1 (`\| $F8`) | |
| `IF` `$FF0F` | bits 4–0, others 1 (`\| $E0`) | |
| `IE` `$FFFF` | all 8 bits | GBCTR: bits 7–5 are `IE_UNUSED`, plain read/write storage |

Mooneye `if_ie_registers` and `bits/reg_f` check these masks.

### M4. Timer

From Pan Docs ("Timer obscure behaviour", DMG schematic), SameBoy and docboy:

- **Tick source.** `TIMA` increments on the **falling edge** of
  `TAC.enable AND system_counter[bit]`, with bit 9, 3, 5, 7 for `TAC` = 0–3
  (4,096 / 262,144 / 65,536 / 16,384 Hz).
- **Consequences of the edge detector, not extra rules** (Pan Docs):
  - Writing `DIV` resets the counter; if the selected bit was 1, that is a
    falling edge and `TIMA` ticks (Mooneye `tim*_div_trigger`, `div_write`).
  - Writing `TAC` so that the AND goes from 1 to 0 (disable, or select a bit
    that is 0) ticks `TIMA` (Mooneye `rapid_toggle`). This is DMG behaviour;
    CGB differs (phase 15).
- **Overflow and reload, one M-cycle late** (Pan Docs, "Timer overflow
  behavior"; cycles A and B):
  - Cycle A (the overflow): `TIMA` reads `$00`; `IF` is not set yet. Writing
    `TIMA` during A cancels the reload and the interrupt.
  - Cycle B: `TIMA` ← `TMA`, `IF` bit 2 set. Writing `TIMA` during B is lost;
    writing `TMA` during B also lands in `TIMA`.
  - Mooneye `tima_reload`, `tima_write_reloading`, `tma_write_reloading`.
- **How each source encodes it** (same observable behaviour):
  - SameBoy: `TIMA` ← `TMA` already at overflow with state `RELOADING`, a read
    returns 0 while in it (`memory.c:669-673`), `IF` set when it advances to
    `RELOADED` (`timing.c:195-213`). The `TAC` case is a separate function
    that emulates "the glitch" (`GB_emulate_timer_glitch`, `timing.c:565-583`,
    "based on the expected results of mooneye-gb rapid_toggle").
  - docboy: one `last_div_bit_and_tac_enable` latch checked after every
    `DIV` step, `DIV` write and `TAC` write (`Timers::on_falling_edge_inc_tima`);
    `TIMA` stays `$00` in `Pending` and takes `TMA` at `Reload`.
  - Pan Docs explains the reload through the circuit itself: the "Load"
    signal is held for all of cycle B, and a CPU write to `TIMA` masks the
    bit-7 falling edge that would schedule the reload.
- **STOP resets `DIV`** (Pan Docs, "Reducing Power Consumption"; deferred
  from phase 2, D7). SameBoy also holds the reset 4 T-cycles longer when IME
  is clear, marked "I don't trust this if" (`enter_stop_mode`,
  `sm83_cpu.c:357-361`). No gate test covers STOP. **Deferred at the
  closing review** (maintainer's decision, 2026-12-03) to phase 6
  (joypad): in phase 3 nothing wakes the CPU from `STOP`, so no
  program can read `DIV` after it and no test can fail before the change.
  The same goes for freezing the counter while stopped (SameBoy's
  `timers_run` returns early, `timing.c:299`): gb-c's keeps running, so a
  timer or serial event can still reach `IF` or the frontend's
  `serial_byte` during `STOP`, but no program sees it.

### M5. Cartridge: no mapper and MBC1

- **No mapper** (`$00`): 32 KiB at `$0000–$7FFF`, writes ignored.
- **MBC1** (GBCTR, "MBC1 mapper chip"; Pan Docs, "MBC1"): registers decoded
  from A13–A15 only, write-only.
  - `RAMG` (`$0000–$1FFF`): `$xA` in the low nibble enables RAM. Disabled RAM
    ignores writes and reads the undriven external bus.
  - `BANK1` (`$2000–$3FFF`): 5 bits, `0` becomes `1`; the check uses all 5
    bits, even on ROMs that need fewer.
  - `BANK2` (`$4000–$5FFF`): 2 bits, upper ROM bank bits or RAM bank.
  - `MODE` (`$6000–$7FFF`): in mode 1, `BANK2` also applies to `$0000–$3FFF`
    and to RAM.
  - Bank numbers are masked to the ROM and RAM sizes. As built, the ROM
    wraps on the file size rounded up to a power of two (SameBoy's
    `rounded_rom_size`), and RAM on the size in the header.
- **MBC1M multicarts** wire `BANK2` one bit lower and are not detectable from
  the header (GBCTR, "MBC1 multicarts"). Out of scope (Q5).
- Gate ROMs: Blargg `cpu_instrs` and `mem_timing` are MBC1 (type `$01`,
  64 KiB); `mem_timing-2` is MBC1 + RAM + battery (type `$03`, 8 KiB RAM),
  where it reports through `$A000`. The individual Blargg ROMs are type `$01`
  with 32 KiB, and Mooneye's are type `$00`.
- **Battery saves** have no API in `gb.h` and no phase 3 test needs them
  persisted: phase 7 (mappers) or 9 (frontend).

### M6. Serial port (internal clock only)

- Internal clock on DMG: bit 7 of the system counter. SameBoy toggles a
  master clock on each falling edge of that bit and shifts one bit on every
  second one, 8,192 bits per second (`GB_serial_master_edge`,
  `timing.c:238-269`); docboy the same (`Serial::tick`). After 8 bits `SC`
  bit 7 clears and `IF` bit 3 is set.
- **The counter is never restarted by writing `SC`**: it is the free-running
  system counter, so a transfer's edges align with the reset time (Mooneye
  `serial/boot_sclk_align-dmgABCmgb`, whose header says so). SameBoy's `SC`
  write resets the bit count and drives the divide-by-two stage low; if it
  was high, that is its shifting edge, taken with the old `SC`
  (`memory.c:1747-1757`). docboy also clears its toggle on an `SC` write
  (`Serial::write_sc`). So a transfer started in the second half of a bit
  period ends 256 clocks later than one started in the first half.
- With nothing connected, each received bit is 1 (Pan Docs, "Serial Data
  Transfer": a master with no partner reads `$FF`; SameBoy shifts in 1 without
  a callback; docboy `input_bit = true`).
- External clock (no partner ever clocks it) and CGB fast clock: out of
  scope; an externally clocked transfer simply never completes.

### M7. Interrupts with real sources

- `IF` (`$FF0F`) and `IE` (`$FFFF`) become real registers behind the phase 2
  interrupt inputs (`gb_cpu_interrupt_enable()`, `gb_cpu_interrupt_flags()`,
  `gb_cpu_clear_interrupt_flag()`; phase 2, D3; the last replaced by
  `gb_cpu_cycle_dispatch_push()` in phase 4, the CPU/IF change).
- Sources in phase 3: timer (bit 2) and serial (bit 3). VBlank and STAT come
  with the PPU (phase 4); joypad with phase 6.
- The CPU side is done (phase 2, D2, D5): Mooneye `ei_sequence`, `ei_timing`,
  `rapid_di_ei`, `halt_ime1_timing`, `reti_intr_timing` and `intr_timing` are
  the external referee the phase 2 dossier promised. A disagreement is fixed
  in the mechanism and in the phase 2 unit test, never by special-casing the
  ROM.

### M8. Post-boot state without a boot ROM

- In phases 2–3 gb-c cannot run the boot ROM (it waits on `LY`), so
  `gb_reset()` without a boot ROM starts at `$0100` in a post-boot state the
  core produces itself, checked against SameBoy's committed dumps
  (`tests/sameboy-compare/post-boot-dmg-checksum-{zero,nonzero}.txt`;
  phase 1, D5 as built). `gb.h` has no call to inject state.
- The dumps hold the CPU registers, IME, `$FF00–$FF7F`, `IE` and
  `DIV_COUNTER = $ABCC`, the latter sampled when SameBoy read the opcode at
  `$0100`, i.e. 4 T-cycles before that entry's `CY`.
- docboy seeds the same `$ABCC` when it skips the boot ROM
  (`Timers::reset`, "[mooneye/boot_div-dmgABCmgb.gb]").
- Gate tests that depend on it: Mooneye `boot_regs-dmgABC`,
  `boot_div-dmgABCmgb` (the phase of `DIV` against the first post-boot
  instructions) and `serial/boot_sclk_align-dmgABCmgb` (the phase of the
  serial clock).
- Which dump fields phase 3 compares, open since phase 1, is settled by D6.

### M9. The public API behind the core

`include/gb/gb.h` gets its first real implementation: `gb_core_size`,
`gb_init`, `gb_reset`, `gb_load_rom`, `gb_step`, `gb_run_frame`,
`gb_set_callbacks` (`serial_byte`, `instruction`), `gb_peek`,
`gb_get_cpu_regs`, `gb_clock_count`. With no PPU there is no `vblank` event,
so `gb_run_frame()` runs `GB_CLOCKS_PER_FRAME` clocks, as the header already
says for an LCD that is off. `gb-romtest` budgets are in frames
(`docs/research/phase-1.md`, D2), so a frame of 70,224 clocks is what they
count.

## Pitfalls gb-cycle hit (lessons only)

Each was confirmed against Pan Docs, SameBoy or docboy before being listed
(`AGENTS.md`, oracles):

- **Two seeds for one counter.** gb-cycle seeds its timer counter at
  `$ABC8` and, separately, a "serial hidden clock counter" at `$ABCC` "so
  Mooneye's `boot_sclk_align` timing window matches" (`TIMER.md`,
  `SERIAL.md`). SameBoy and docboy derive both from one counter with one seed.
  A second seed is a patch for one test; gb-c has one counter (D1).
- **An offset for one consumer.** gb-cycle adds "a narrow 2 T-cycle offset"
  after a CPU `DIV` write, used only by the APU frame sequencer (`TIMER.md`).
  Not phase 3, but the same smell: one event seen at two times by two
  consumers.
- **Byte-level serial.** gb-cycle lists "treating transfer as an atomic byte
  exchange" as a pitfall (`SERIAL.md`): `SB` read mid-transfer shows the
  bits shifted so far. Pan Docs, SameBoy and docboy shift bit by bit (D3).
- **Instant reload.** "implementing reload from TMA instantaneously at
  overflow" and "mixing interrupt request timing with reload semantics"
  (`TIMER.md`). Pan Docs' cycles A and B are the model (M4).
- **Startup values as literals.** "setting the visible direct-boot `DIV`
  register without also choosing a coherent hidden `system_counter`"
  (`TIMER.md`). `DIV` is derived from the counter, never stored (D1).

## Decisions

### D1. One system counter, owned by the timer, M-cycle granular

Maintainer's decision (2026-12-02, at the dossier review; SameBoy, docboy and
Pan Docs agree).

- One 16-bit counter, stepped by 4 once per M-cycle. `DIV` reads its upper
  byte; the timer and the serial port watch its bits; the APU will (phase 8).
  No component keeps a counter of its own.
- Every change of the counter (its M-cycle step, a `DIV` write, the STOP
  reset) goes through one function that compares the old and new values and
  reports falling edges to the timer and the serial port, as SameBoy's
  `GB_set_internal_div_counter()` does.
- Advanced in blocks: the bus advances the timer by the M-cycles it owes,
  never component by component per T-cycle (`AGENTS.md`, timing model).
- **Rejected:** a counter per consumer (gb-cycle's two seeds).

### D2. Timer as one edge detector and an explicit reload state

Maintainer's decision (Q2, 2026-12-02): docboy's and Pan Docs' structure,
which gives SameBoy's results. Aligned with SameBoy's behaviour, not with its
encoding.

- One latch holds the last value of `TAC.enable AND counter[bit]`. It is
  re-evaluated after every counter change and every `TAC` write, and a 1 → 0
  change increments `TIMA`. So the `DIV`-write tick and the `TAC`-write tick
  are the same mechanism, not two (SameBoy has a separate
  `GB_emulate_timer_glitch()`; its comment says it reproduces `rapid_toggle`).
- Overflow state: `RUNNING → OVERFLOWED (cycle A, TIMA = $00) → RELOADED
  (cycle B, TIMA ← TMA, IF |= 4) → RUNNING`, with the `TIMA` and `TMA` write
  rules of M4 attached to those states.
- **Rejected:** copying SameBoy's encoding (`TIMA` already holding `TMA`
  while reads return 0): same behaviour, but it hides cycle A behind a read
  special case.
- **One difference from SameBoy, settled for Pan Docs and docboy**
  (maintainer's decision, 2026-12-02, while building D8's second change): a
  `TIMA` write in cycle A cancels the reload **and** the interrupt (Pan
  Docs, "Timer overflow behavior"; docboy `Timers::write_tima` returns to
  `None`). SameBoy keeps the written value but leaves the state at
  `RELOADING`, so `IF` bit 2 is still set and cycle B still follows
  (`memory.c`, `GB_IO_TIMA` write). No gate or held-out test observes it:
  `tima_write_reloading` checks `TIMA` only, and gbmicrotest
  `timer_tima_write_*` do not read `IF`. Pinned by `test_timer`, and since
  phase 15 observed on hardware by Gambatte's `tima/tc01_late_tima_irq_1`,
  which gb-c passes on the CGB-C and SameBoy fails (`phase-15.md`, "Step
  17, Gambatte: the results by family"). An
  increment inside cycle A, where the two encodings would also differ,
  cannot happen: the edge that overflows `TIMA` leaves the input low, and
  an overflow made by a write is reloaded at the end of that write's
  M-cycle.

### D3. Serial: bit by bit inside, one callback per byte outside

Maintainer's decision (2026-12-02, at the dossier review).

- Inside the core the port shifts one bit per two falling edges of counter
  bit 7 (M6), so `SB` mid-transfer is right and the end lands on the right
  M-cycle for `boot_sclk_align`.
- The bits shifted in are 1 (nothing connected). At the eighth bit the core
  calls `serial_byte(user, sent)` (`gb.h`, already in the API) with the 8
  bits actually shifted out (the byte that was in `SB` when the transfer
  started, unless `SB` was written mid-transfer); a non-NULL callback's return
  value replaces `SB`, which equals the shifted-in bits when it returns
  `$FF`. That is all Blargg's serial detector needs.
- **Recorded for the Game Link phase (phase 14):** the byte callback cannot express
  slave mode (an external clock) or a peer's bits mid-transfer. That phase
  replaces it with a bit-level endpoint: outgoing bit at start, incoming bit
  at end (SameBoy's `serial_transfer_bit_start/end` callbacks), external clock
  pulses and a disconnected state, layered as gb-cycle does (serial hardware,
  endpoint, attachment such as a printer or cable, linked session;
  `SERIAL.md`). Phase 3 has no test for any of it (test first), and the API is
  0.x.
- **Rejected for now:** SameBoy's per-bit callbacks in `gb.h` already (no
  phase 3 test can tell them apart from the byte callback).
- **Discrepancy noted:** gb-cycle keeps a serial divider that a `DIV` write
  does not rephase (`SERIAL.md`). Pan Docs, SameBoy (`GB_set_internal_div_counter`
  reports serial edges) and docboy derive the serial clock from the system
  counter, so a `DIV` write moves it too (D1).

### D4. Bus timing: SameBoy's lazy model

Maintainer's decision (Q1, 2026-12-02). An access acts at the start of its
M-cycle: the bus first advances the system by the T-cycles the previous
M-cycle left pending, then reads or writes, then leaves 4 T-cycles pending
(SameBoy `cycle_read()`, `sm83_cpu.c:85-94`; default write path
`GB_CONFLICT_READ_OLD`). The post-boot system counter is `$ABCC` at the
`$0100` opcode fetch, exactly as the committed dump records it (phase 1, D5
as built), which settles phase 1's open question on the access point.

- The idle cycle functions (`gb_cpu_cycle_no_access()`, `gb_cpu_cycle_idu()`)
  only add 4 pending T-cycles, as SameBoy's `cycle_no_access()`.
- The sub-M-cycle cases of M1 (`IF` written one T-cycle late, halted `IF`
  sampling at 2 + 2, `IF` cleared 2 T-cycles into the last dispatch M-cycle,
  the PCL push onto `IF`) are not modelled in phase 3: with only the timer and
  the serial port as sources, every request lands at the same T-phase of the
  M-cycle, so they cannot change a result. Deferred to phase 4, where PPU
  sources make them observable.
- **Rejected:** docboy's T1 write and T3 read with sub-M-cycle advance (a new
  `DIV` seed, and `CY` would need reconciling with SameBoy for gate
  criterion 3), and advancing first with the access at the end of the
  M-cycle (shifts `DIV`'s phase against SameBoy and needs another seed).

### D5. Registers of subsystems that do not exist yet

Maintainer's decision (Q3, 2026-12-02): PPU, APU and joypad registers read
`$FF` and ignore writes in phase 3, because nothing drives the bus for them
(GBCTR, "Undriven bus values": the internal bus is precharged to 1 at the
start of each M-cycle). Each phase that builds a subsystem takes its
registers over.

- Mooneye's `quit` then reads `LY` = `$FF` (≥ 160), takes its "PPU missing"
  path and reports through registers only (`common/lib/quit.s`,
  `is_ppu_broken`). Blargg's `wait_vbl` loop on `LY = $90` gives up after its
  `BC` timeout (from `$FB1E`).
- **Rejected:** plain storage seeded with post-boot values: `LY` would read
  `$00` and send Mooneye into `LY` = 143 waits with no timeout.

### D6. Post-boot state compared in phase 3

Maintainer's decision (Q4, 2026-12-02), settling phase 1's open question.

- Compared with the committed dumps: CPU registers, IME, `DIV_COUNTER`
  (`$ABCC` at the `$0100` fetch, D4), `SB`, `SC`, `TIMA`, `TMA`, `TAC`, `IF`
  and `IE`.
- Each subsystem sets its own post-boot values in its reset (Pan Docs,
  "Power Up Sequence", cross-checked with the dump); there is no global table
  of register literals, and `DIV` is derived from the counter, never stored.
- PPU, APU, `P1` and wave RAM fields are compared by the phase that builds
  them; until then they read `$FF` (D5).
- **Rejected:** CPU and IME only (leaves `DIV_COUNTER`, which `boot_div`
  depends on, unchecked against the oracle), and the whole dump (would need
  PPU and APU values that D5 makes read `$FF`).

### D7. MBC1 coverage in the gate

Maintainer's decision (Q5, 2026-12-02): Mooneye `emulator-only/mbc1/*`
joins the phase 3 gate, except `multicart_rom_8Mb`.

- 12 ROMs: `bits_bank1`, `bits_bank2`, `bits_mode`, `bits_ramg`, `ram_64kb`,
  `ram_256kb`, `rom_512kb`, `rom_1Mb`, `rom_2Mb`, `rom_4Mb`, `rom_8Mb`,
  `rom_16Mb`. Their sources say the results were verified on a flash
  cartridge with a genuine MBC1B1 chip, and none waits on `LY`.
- They are registered in `tests/roms/mooneye.cmake` as gate tests and listed
  as pending, in the change that adds MBC1, and the roadmap's Mooneye gate
  line names them.
- `multicart_rom_8Mb` (MBC1M) goes to phase 7: an MBC1M cannot be told from
  the header (GBCTR, "MBC1 multicarts"), so supporting it now would mean
  guessing from ROM contents, against anti-hack rule 3.
- **Rejected:** Blargg alone (mode 1, `BANK2` and RAM banking untested).

### D8. Order of the work

Maintainer's decision (Q6, 2026-12-02): four changes, each removing its
tests from `tests/roms/pending.cmake` (test first, as phase 2's D10):

1. **Core skeleton:** `gb.h` lifecycle, bus (D4), memory map, no mapper and
   MBC1, `IF`/`IE`, absent registers (D5), serial (D3). Done when Blargg
   `cpu_instrs` (all but `02-interrupts`) and the Mooneye MBC1 tests (D7)
   pass.
2. **Timer** (D1, D2): Mooneye `acceptance/timer/*` and `div_timing`, Blargg
   `instr_timing`, `mem_timing`, `mem_timing-2` and `cpu_instrs/02-interrupts`.
3. **Post-boot state** (D6): `boot_regs`, `boot_div`, `boot_sclk_align`, the
   dump comparison and the `cpu_instrs` comparison with SameBoy (gate
   criterion 3).
4. **CPU and interrupt tests against real sources:** `ei_sequence`,
   `ei_timing`, `halt_ime1_timing`, `intr_timing`, `reti_intr_timing`,
   `rapid_di_ei`, `pop_timing`, `if_ie_registers`, `bits/reg_f`, `instr/daa`.

Rejected: serial in a change of its own (the skeleton would then have only
the MBC1 tests as proof, since Blargg reports over serial).

### D9. The `cpu_instrs` comparison stops at the first `LY` read

Maintainer's decision (2026-12-03, while building D8's third change).

- Run against the pinned SameBoy with the official boot ROM, the combined
  `cpu_instrs` agrees on every register and `CY` until entry 69, the
  instruction after `LDH A,($44)` in Blargg's `wait_vbl` loop: SameBoy
  reads `LY` = `$01`, gb-c reads `$FF` (D5). Each individual ROM diverges
  the same way, at entry 16,508. With no PPU this divergence cannot be
  avoided, and it is not a CPU, bus or timer fault.
- Phase 3's gate criterion 3 therefore stops at that read:
  `sameboy_compare_cpu_instrs_until_ly` passes only when the first
  divergence is `A` alone, right after an entry that fetched `F0 44`.
  The full comparison moves to phase 4's gate, where the PPU drives `LY`.
- **Rejected:** a comparator that tolerates differences after reads of
  registers gb-c does not build yet (more tool code, and it could hide
  real faults); a minimal `LY` counter in phase 3 (PPU work ahead of its
  phase, against D5).

## Open questions (one at a time)

1. ~~**Q1 — Bus timing model.**~~ Decided (D4).
   **Q1 as asked:** Where inside the M-cycle an access acts and how
   the rest is advanced. Recommended: SameBoy's lazy model (access at the
   start of the M-cycle; the bus advances the system by the previous
   M-cycle's 4 T-cycles first), with the post-boot counter at `$ABCC` at the
   `$0100` fetch exactly as the dump records it. Alternatives: docboy's
   T1/T3 points with sub-M-cycle advance; or advance first, access at the end.
   The sub-M-cycle cases of M1 (IF write offset, halted sampling, IF clear
   during dispatch, PCL on IF) would be recorded as unobservable in phase 3
   and deferred to phase 4.
2. ~~**Q2 — Timer structure (D2).**~~ Decided (D2).
   **Q2 as asked:** Single edge detector plus explicit reload
   state, or SameBoy's encoding with its separate glitch function.
3. ~~**Q3 — Registers of subsystems that do not exist yet.**~~ Decided (D5).
   **Q3 as asked:** PPU, APU and
   joypad registers in phase 3: read `$FF` and ignore writes (nothing drives
   the bus; GBCTR), or plain storage seeded with post-boot values.
   Recommended `$FF`: Mooneye's `quit` then sees `LY` ≥ 160, takes its "PPU
   missing" path and reports through registers only (`common/lib/quit.s`,
   `is_ppu_broken`); Blargg's `wait_vbl` loop on `LY = $90` has a timeout
   (`BC` from `$FB1E`) and moves on. Stored values would let `LY` read `$00`
   and send Mooneye into loops waiting for `LY` = 143 with no timeout.
4. ~~**Q4 — Post-boot fields compared in phase 3.**~~ Decided (D6).
   **Q4 as asked:** Recommended: CPU registers,
   IME, `DIV_COUNTER`, `SB`, `SC`, `TIMA`, `TMA`, `TAC`, `IF` and `IE`; PPU,
   APU, joypad and wave RAM fields left to the phase that builds them. Each
   subsystem sets its own post-boot values on reset (Pan Docs, "Power Up
   Sequence", plus the dump), no global table of register literals.
5. ~~**Q5 — MBC1 coverage.**~~ Decided (D7).
   **Q5 as asked:** The deliverable "MBC1" is only exercised by
   Blargg's bank switching. Recommended: add Mooneye `emulator-only/mbc1/*`
   to the gate (12 ROMs, verified on a real MBC1B1, no `LY` waits), leaving
   `multicart_rom_8Mb` (MBC1M, not detectable from the header) to phase 7.
6. ~~**Q6 — Order of the work.**~~ Decided (D8).
   **Q6 as asked:** Recommended, one change each, every one
   removing its tests from `pending.cmake`:
   1. Core skeleton: `gb.h` lifecycle, bus, memory map, no mapper and MBC1,
      `IF`/`IE`, absent registers (Q3), serial (D3). Done when Blargg
      `cpu_instrs` (all but `02-interrupts`) and the MBC1 tests (Q5) pass.
   2. Timer (D1, D2): Mooneye `acceptance/timer/*`, `div_timing`, Blargg
      `instr_timing`, `mem_timing`, `mem_timing-2`, `cpu_instrs/02-interrupts`.
   3. Post-boot state (Q4): `boot_regs`, `boot_div`, `boot_sclk_align`, the
      dump comparison, and the `cpu_instrs` comparison with SameBoy (gate
      criterion 3).
   4. CPU and interrupt tests against real sources: `ei_*`, `halt_ime1_timing`,
      `intr_timing`, `reti_intr_timing`, `rapid_di_ei`, `pop_timing`,
      `if_ie_registers`, `bits/reg_f`, `instr/daa`.

Deferred, not phase 3:

- Sub-M-cycle IF timing (M1): phase 4, when PPU interrupt sources make it
  observable.
- `$FEA0–$FEFF`, VRAM and OAM locking: phase 4. OAM DMA: phase 4.
- STOP with joypad, the `DIV` reset on `STOP` and SameBoy's extra 4
  T-cycles of it with IME clear: phase 6 (joypad).
- Battery-backed RAM persistence: phase 7 or 9. MBC1M: phase 7.
- Decaying external data bus (M2): when a test reads it.

## Held-out

Already decided in phase 1 (D7): gbmicrotest `timer_*` (46), `int_timer_*`
(7) and `div_inc_timing_*` (2), registered disabled until closing and run
with `-DGB_RUN_HELD_OUT=ON` (`ctest -L held-out`). Nothing in this dossier
reads their results.

**Result (2026-12-03, closing run).** The 55 ROMs pass on their first run,
with the `asan-ubsan` preset (C17, ASan and UBSan) and every other test of
the suite green beside them. None was debugged, so none moves to the gate
through the decision log; they run as gate tests from phase 4 on, as every
held-out test of a closed phase does (`cmake/GbRomTest.cmake`).

## Line budget

`AGENTS.md`: timer + interrupts 500 lines, bus + memory map 1,000. Serial is
counted with the timer (it is a consumer of the same counter) and the
cartridge with the bus. SameBoy's whole `timing.c` is 583 lines with APU,
RTC, camera and IR included.

## Decision log

| Date | Change |
|---|---|
| 2026-12-02 | First draft: M1–M9, D1–D3 proposed (SameBoy, docboy and Pan Docs agree), Q1–Q6 open. |
| 2026-12-02 | D4 (Q1, maintainer's decision): SameBoy's lazy bus timing, access at the start of the M-cycle, post-boot counter `$ABCC` at the `$0100` fetch; sub-M-cycle `IF` cases deferred to phase 4. |
| 2026-12-02 | D2 accepted (Q2, maintainer's decision): one falling-edge latch on `TAC.enable AND counter[bit]` re-evaluated after every counter change and `TAC` write, and explicit overflow states A and B; SameBoy's separate glitch function and read-time special case rejected. |
| 2026-12-02 | D5 (Q3, maintainer's decision): PPU, APU and joypad registers read `$FF` and ignore writes until their phase. |
| 2026-12-02 | D6 (Q4, maintainer's decision): the post-boot check compares CPU registers, IME, `DIV_COUNTER`, `SB`, `SC`, `TIMA`, `TMA`, `TAC`, `IF` and `IE`; each subsystem sets its own post-boot values. |
| 2026-12-02 | D7 (Q5, maintainer's decision): Mooneye `emulator-only/mbc1/*` joins the gate (12 ROMs); `multicart_rom_8Mb` deferred to phase 7. |
| 2026-12-02 | D8 (Q6, maintainer's decision): phase 3 lands in four changes (skeleton with serial, timer, post-boot state, CPU and interrupt tests). The roadmap's Mooneye gate line adds the MBC1 tests (D7). |
| 2026-12-02 | D1 accepted by the maintainer: one system counter with one seed; `DIV`, timer and serial derived from it. |
| 2026-12-02 | D3 accepted by the maintainer: serial shifts bit by bit inside and keeps `gb.h`'s byte callback; the Game Link phase (phase 14) replaces it with a bit-level endpoint layered as gb-cycle's. gb-cycle's DIV-independent serial divider recorded as a discrepancy. |
| 2026-12-02 | M6 corrected while building D8's first change: an `SC` write also drives SameBoy's divide-by-two stage low (`memory.c:1747-1757`), not only the bit count. |
| 2026-12-02 | D2 refined while building D8's second change (maintainer's decision): a `TIMA` write in cycle A cancels the reload and the interrupt (Pan Docs, docboy); SameBoy still sets `IF` there. Recorded as a known difference; no gate or held-out test observes it. |
| 2026-12-02 | D8's second change (timer) also made `halt_ime1_timing`, `intr_timing` and `pop_timing` pass, since they time the CPU against timer interrupts; with the other seven already passing since the first change, the fourth change has no test left and reduces to the dossier review. |
| 2026-12-03 | D8's third change (post-boot state): `F` follows the boot ROM's final `ADD A,($014D)`, so a checksum with a zero low nibble hands over H clear (`$90` for `$20`, confirmed against SameBoy), unlike Pan Docs' "`$B0` for any non-zero checksum". The serial divide-by-two stage's post-boot value is unobservable (an `SC` write drives it low before any transfer) and stays low. |
| 2026-12-03 | D9 (maintainer's decision): the `cpu_instrs` comparison of gate criterion 3 stops at the first `LY` read; the full comparison moves to phase 4's gate. |
| 2026-12-03 | Closing review (gate criterion 4): M1–M9 implemented as mechanisms, D1–D9 met, `tests/roms/pending.cmake` empty, line budgets kept. The `STOP` reset of `DIV` is deferred to the joypad phase (phase 6) (maintainer's decision), since nothing wakes the CPU from `STOP` in phase 3. Stale text in the status line, M5, M8 and D3 (the callback gets the bits shifted out) corrected. |
| 2026-12-03 | Held-out run (gate criterion 5): the 55 gbmicrotest ROMs pass on their first run under ASan and UBSan. The maintainer closed phase 3 and phase 4 became active. |
