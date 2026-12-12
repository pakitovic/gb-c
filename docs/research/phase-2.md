# Phase 2 research dossier — SM83 CPU in isolation

This is the phase 2 dossier required by the phase cycle in `AGENTS.md`. It is
written before any CPU code and reviewed by the maintainer first. It lists the
hardware mechanisms in scope, how SameBoy, docboy and SingleStepTests model
them, the pitfalls gb-cycle hit, and the decisions taken with the maintainer
(D-numbers, decision log at the end).

**Status: reviewed at the close of phase 2, 2026-12-02.** Q1–Q6 were answered
one at a time; D1, D5 and D8, first proposed as SameBoy defaults, were then
reviewed and accepted the same way. At closing, every mechanism (M1–M9) was
checked against the code and its tests, and every open question is answered
or deferred to a named phase.

Phase 2 builds the CPU only, on the fake flat memory of the SingleStepTests
runner (`docs/research/phase-1.md`, D6). There is no bus, no timer, no I/O:
anything that needs them is phase 3 or later and is listed as deferred.

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| SingleStepTests `sm83` | commit `f9c30210`, `v1/` | README and all 500 files (500,000 cases), analysed by script |
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/sm83_cpu.c`, all 1,719 lines |
| GBCTR (Gekkio) | Typst source, commit `8a7a0128` | `chapter/cpu/*.typ` (instruction tables, fetch/execute overlap). Its HALT and interrupt dispatch sections are still `TODO` |
| Pan Docs | commit `f5cfcbca` | "CPU Instruction Set", "Interrupts", "halt", "Reducing Power Consumption" (STOP) |
| docboy | commit `63fba7b0` | `cpu/cpu.cpp`, `cpu.h`, `idu.h`, `bus/cpubus.cpp` |
| Ares | commit `1875ec6e` | `component/processor/sm83/`, read only to explain where SingleStepTests' quirks come from |
| gb-cycle | local checkout | `docs/hardware/CPU.md`, `INTERRUPTS.md`, `docs/roadmap/02-cpu.md`: lessons only (`AGENTS.md`, oracles) |

The working notes behind this dossier (in Spanish, not part of the
repository) were kept in the project's shared files as `notas-fase-2.md`.

## Three models of the same CPU

Every source below slices the same instruction stream differently. Knowing
where each one cuts explains most of their disagreements.

| Source | CPU granularity | Rest of the system | Instruction boundary |
|---|---|---|---|
| GBCTR | M-cycle tables per instruction | — | The next opcode fetch overlaps the last M-cycle of the current instruction |
| SameBoy | One handler per opcode, one call per M-cycle access | Advanced in blocks (`pending_cycles`), lazily, before the next access | Fetch first: `GB_cpu_run()` starts by reading the opcode |
| docboy | Micro-ops, one function per M-cycle (`xxx_m0…m5`) | T-cycle lockstep | Literal overlap: each instruction's last micro-op fetches the next opcode |
| Ares (SingleStepTests) | Instruction-level interpreter with `read`/`write`/`idle` hooks | T-cycle lockstep with cooperative threads | Fetch first |

gb-c already chose SameBoy's slice in phase 1: `gb_cpu_run()` fetches first
and the bus advances time (`src/core/cpu.h`). docboy confirms that the overlap
is a modelling choice, not hardware: both slices give the same timings, and
the overlapped one simply carries the already-fetched opcode in its state.

Metaphor: one loading dock (the bus) and an assembly line. While one piece is
being finished, the next is already being unloaded. GBCTR and docboy start the
clock when painting starts; SameBoy and SingleStepTests start it when the
piece is unloaded. Same line, cut at a different point.

## What SingleStepTests measures

The phase 2 gate is "100% of SingleStepTests SM83, including per-cycle bus
activity". Phase 1 settled what the runner trusts (phase 1, D6 as built):
registers, final RAM and, per M-cycle, the kind of cycle, plus address and
data on reads and writes. Internal (`---`) cycles repeat the last address
because Ares' `idle()` takes none, so only their kind is compared.

What SingleStepTests **does not cover** at all: interrupt dispatch, HALT exit,
the HALT bug, the EI delay observed against a real interrupt, and STOP with
joypad or speed switch. It runs one instruction with no interrupt pending.
That is half of the phase 2 deliverables (see D2).

Where its data comes from Ares without independent support, phase 1 recorded a
closed list of exceptions (EI with IME set, HALT cycles, STOP not run). This
dossier revisits HALT and STOP (D6, D7).

## Mechanisms in scope

### M1. Register file and flags

- `A F B C D E H L SP PC`; `F` holds Z N H C in bits 7–4, bits 3–0 always read
  0 (Pan Docs, "CPU Registers and Flags"). SingleStepTests never sets them.
  `POP AF` masks them (SameBoy: `& 0xFFF0`).
- Kept as separate bytes in `gb_cpu` (phase 1 contract, `AGENTS.md` rule 4).

### M2. Instruction timing: one call per M-cycle

- Every M-cycle is exactly one call to `gb_cpu_cycle_read()`,
  `gb_cpu_cycle_write()` or an internal-cycle function; the CPU never counts
  time (phase 1 contract). An instruction's length is its number of calls.
- Order and content of accesses follow GBCTR's instruction tables. The phase 2
  notes checked the position of every internal cycle in SingleStepTests
  against GBCTR for every family that has one (`LD SP,HL`, `PUSH`,
  `LD HL,SP+e`, `ADD SP,e`, `INC/DEC rr`, `ADD HL,rr`, `JP`, `JR`, `CALL`,
  `RET`, `RET cc`, `RETI`, `RST`): they all agree.
- Known traps, all covered by SingleStepTests:
  - `JP HL` is 1 M-cycle (no memory read).
  - `JP cc`, `CALL cc` read both operand bytes even when the condition is
    false; `RET cc` spends one internal cycle evaluating the condition and
    does not read the stack when it is false (`RET cc` = 2 or 5).
  - `CB xx (HL)`: `BIT` is 3 M-cycles (no write); the others are 4 (read,
    then write).
  - `PUSH` writes the high byte first at `SP−1`; `LD (nn),SP` writes the low
    byte first.

### M3. ALU, IDU and flags

- `ADD SP,e` and `LD HL,SP+e`: H and C come from the **unsigned** addition of
  the low byte of SP and `e`; Z = N = 0 (GBCTR, instruction descriptions).
- `DAA` depends on N, H and C (Pan Docs, "CPU Instruction Set"); 1,000 cases in
  SingleStepTests.
- The IDU (increment/decrement unit) is separate from the ALU and drives the
  address bus with the 16-bit value it works on (GBCTR; docboy `idu.h`). That
  is why `INC rr`, `DEC rr`, `PUSH`, `CALL`, `RST` and `LD SP,HL` put `rr`,
  `SP` or `HL` on the bus during their internal cycle, and why the DMG OAM
  corruption bug (phase 5) is triggered by them.
- C integer promotion: `uint8_t + uint8_t` is `int`. Every result is masked
  and no shift is done on a signed value (`AGENTS.md` rule 3; UBSan in CI).

### M4. Internal cycles and the address bus

What the CPU drives on the address bus during a cycle with no memory access:

| Instruction | GBCTR | SameBoy | docboy | SingleStepTests |
|---|---|---|---|---|
| `INC rr`, `DEC rr` | `rr` | `rr` (`cycle_oam_bug`) | `rr` (IDU) | last address |
| `PUSH`, `CALL`, `RST` internal cycle | `SP` | `SP` (`cycle_oam_bug`) | `SP` (IDU) | last address |
| `LD SP,HL` | `HL` | `HL` | `HL` | last address |
| `JR e`, `JR cc` taken | "PCH" | `PC` | — | last address |
| `JP nn`, `RET`, `RETI`, `ADD HL,rr`, `ADD SP,e`, `LD HL,SP+e` | `$0000` | unchanged (`cycle_no_access` leaves `address_bus` alone) | — | last address |

SameBoy has **two** internal-cycle functions (`sm83_cpu.c:321-334`):
`cycle_no_access()` only adds 4 T-cycles, while `cycle_oam_bug(reg)` puts the
register on the address bus and calls `GB_trigger_oam_bug()`. The phase 1
contract has one function carrying an address. See D4.

### M5. EI, DI, RETI

- **EI** enables IME after the following instruction (Pan Docs, "Interrupts").
  SameBoy: `ei()` sets `ime_toggle` only when `!ime && !ime_toggle`
  (`sm83_cpu.c:1352-1358`); at the start of the next `GB_cpu_run()` the
  interrupt check uses the old IME, then IME is set (`:1636-1640`). So
  `EI; EI` does not restart the delay (gb-cycle `CPU.md` says the same).
  docboy: a state machine `Disabled → Requested → Pending → Enabled` that
  only leaves `Disabled`. Ares/SingleStepTests set `ei` unconditionally: the
  only split, and unobservable with IME already set (phase 1 exception kept).
- **DI** is immediate and cancels a pending EI. SameBoy: "DI is NOT delayed,
  not even on a CGB" (`:1345-1350`).
- **RETI** sets IME immediately, no delay (SameBoy `reti()` = `ret()` +
  `ime = true`, `:1249-1253`; GBCTR `IME ← 1` in M4; SingleStepTests `D9` has
  final `ime = 1` and no `ei`). Pan Docs' "like `ei` followed by `ret`" reads
  as if it were delayed; it is not.

### M6. Interrupt dispatch

Five M-cycles in every source; the order inside differs.

| M | SameBoy (`GB_cpu_run`, `:1654-1700`) | docboy (`isr_m0…m4`) | Pan Docs |
|---|---|---|---|
| 1 | Read `[PC]`, PC++ (aborted fetch) | (the overlapped fetch of the previous instruction) | wait |
| 2 | Internal, PC on the bus (`cycle_oam_bug(PC)`), PC−− | PC−− through the IDU | wait |
| 3 | Internal, SP on the bus (`GB_trigger_oam_bug(sp)`) | SP−− through the IDU | push |
| 4 | Write PCH at `SP−1` | Write PCH | push |
| 5 | Write PCL at `SP−2`; then pick the vector from `IE` (read after the PCH write) and `IF` (read after the PCL write), clear that `IF` bit, PC = vector; nothing left → PC = `$0000` | Write PCL, read `IE & IF`, pick vector, clear IF | PC = vector |

- **Cancellation through IE** (Mooneye `ie_push`): when the PCH push lands on
  `$FFFF`, the new IE decides the vector; with nothing pending the CPU jumps to
  `$0000`. SameBoy and docboy both model it. Pan Docs does not mention it.
- **IF is cleared at the end, not at acceptance.** gb-cycle clears IF at
  acceptance and then needs to *restore* it when the PCH push cancels the
  dispatch (`gb-cycle/docs/hardware/CPU.md`, interrupt acceptance). That
  restore is a correction layer for a wrong ordering; SameBoy and docboy need
  none because they choose the vector after the pushes. Pitfall to avoid.
- Priority: lowest bit wins (VBlank, STAT, Timer, Serial, Joypad); vector
  `$40 + 8·bit` (Pan Docs).
- IME is cleared by the dispatch.

### M7. HALT and the HALT bug

- **Entry** (Pan Docs, "halt"; SameBoy `halt()`, `:1032-1055`; docboy):
  - no interrupt pending (`IE & IF & $1F = 0`): the CPU halts;
  - pending and IME = 1: no halt, PC points back at the HALT, the interrupt is
    dispatched next and returns to the HALT, which runs again;
  - pending and IME = 0: no halt, **HALT bug**: the next opcode fetch does not
    increment PC, so the byte after HALT is read twice.
- **While halted**: one M-cycle per `gb_cpu_run()` (phase 1 contract, as
  SameBoy). With IME = 0 a pending interrupt wakes the CPU without a dispatch;
  with IME = 1 it is dispatched.
- **HALT bug as a fetch effect, not a PC patch**: the flag is consumed by the
  next fetch (SameBoy: `halt_bug` checked right after the fetch, `:1711-1714`;
  gb-cycle `CPU.md` lists the shortcut as a pitfall).
- **The read on entry.** SameBoy's `halt()` does `cycle_read(pc)` without
  incrementing PC and then sets `pending_cycles = 0`: a read that costs no
  time. It is the hardware's overlapped fetch of the next opcode (GBCTR's
  model; docboy reads `[PC]` there as part of that fetch), which SameBoy's
  fetch-first slice would otherwise count twice. Its only side effect is
  setting `address_bus`. SingleStepTests shows `r-m, ---, ---`: the fetch of
  HALT and two halted cycles. See D6.
- **`HALT` followed by `RST`** with the HALT bug: the RST pushes the address
  of the RST itself, because PC was not incremented by its fetch, so the
  routine returns to the RST (Pan Docs, "halt"). It falls out of the fetch
  mechanism above, with no special case, and is one of the D2 unit tests.
- **Deferred to phase 3:** on DMG, SameBoy advances a halted M-cycle as 2 + 2
  T-cycles and samples `IF` in the middle (`:1621-1633`). That decides wake-up
  latency against the timer and needs a real bus.

### M8. STOP

- Pan Docs ("Reducing Power Consumption", diagram by Lior Halphon): the
  outcome depends on a pressed button (JOYP), a pending speed switch (KEY1,
  CGB) and a pending interrupt. With none of them, STOP **is 2 bytes**, enters
  STOP mode and resets DIV; with an interrupt pending it is 1 byte. Some
  branches behave like HALT or lock the CPU.
- SameBoy `stop()` (`:385-453`): reads `[PC]` without time, decides from JOYP,
  KEY1 and `IE & IF`, enters stop mode (DIV reset) and reads the second byte
  only when no interrupt is pending. While stopped, `GB_cpu_run()` advances 4
  T-cycles and leaves when JOYP shows a pressed button.
- docboy: an 8-case table (KEY1 × joypad × interrupt) equivalent to Pan Docs.
- Ares/SingleStepTests: always 1 byte, PC+1, 3 M-cycles. Against Pan Docs,
  SameBoy and docboy in the common case. Phase 1 does not run `10.json`.
- Phase 2 has no JOYP, KEY1 or DIV. See D7 for what "minimal STOP" means.

### Not taken from docboy

- **Interrupt latency table.** docboy resolves when an interrupt request
  becomes visible to the CPU with a table of ticks per source, per T-cycle and
  per state (`INTERRUPTS_TIMINGS`), some cells marked unknown, "not tested" or
  "just guessing". That is a table of observed results (`AGENTS.md`,
  anti-hack rule 2). It can be read to understand the cases; gb-c derives
  that latency from the mechanism (when the bus advances the source and when
  the CPU samples IF), in phase 3.
- **Its lockstep scheduler** (`AGENTS.md`, oracles).

What is taken from docboy, for phase 3: inside an M-cycle the CPU puts the
address on the bus at T0, a write takes effect at T1 and a read is latched at
T3 (`cpubus.cpp`). That is why the contract lets the CPU announce an access
and leaves to the bus *when* within the M-cycle it takes effect (phase 1
contract; SameBoy's per-register write offsets, `sm83_cpu.c`, `cycle_write`).

### M9. Illegal opcodes

`D3 DB DD E3 E4 EB EC ED F4 FC FD` lock the CPU (Pan Docs). SameBoy `ill()`
clears IE and halts for ever (`:346-351`), so no interrupt can wake it. gb-c
uses its own `locked` flag instead (D8). That is
the `hang` verdict of `gb-romtest` (phase 1, D2). SingleStepTests has no file
for them.

## Decisions

### D1. Architecture: SameBoy's slice, handlers per opcode

Maintainer's decision (2026-12-02, at the dossier review). Rejected: a
512-case `switch`, which hides the SM83's regular bit encoding (Pan Docs,
"CPU Instruction Set"; GBCTR opcode tables) and repeats code per register,
and docboy-style micro-ops, which only pay off with lockstep.


- `gb_cpu_run()` as in phase 1: one dispatch, or one instruction with its
  fetch, or one halted/stopped M-cycle.
- Decoding by a 256-entry handler table plus a `CB` table, with handlers that
  decode the register from opcode bits (SameBoy `opcodes[]`), so one handler
  covers a whole family. Not a micro-op engine like docboy: per-M-cycle
  precision already comes from one call per M-cycle, and the bus applies any
  sub-M-cycle offset (phase 1, contract; `AGENTS.md`, timing model).
- No lockstep, no time counting in the CPU.
- **Line budget** 2,000 (`AGENTS.md`). SameBoy's file is 1,719 lines with CGB
  speed switch, debugger hooks and HDMA wake-up included; the phase 2 target
  is ≤ 1,500 so phases 3 and 5 have room.

### D2. What proves the deliverables SingleStepTests does not cover

Maintainer's decision (Q1, 2026-12-02): **own unit tests in phase 2, with a
gate criterion of their own.** Deferring them to phase 3 would mean writing
the code without a test that fails first; running SameBoy on the same
scenarios needs a full system, which gb-c only has from phase 3.

- Where: `tests/unit/`, linked with the CPU and a fake flat memory that, unlike
  the SingleStepTests one, can raise interrupt requests (D3).
- What: interrupt dispatch (order and content of its 5 M-cycles, priority,
  cancellation through IE when the PCH push lands on `$FFFF`), EI delay
  (`EI; NOP` with an interrupt pending, `EI; EI`, `EI; DI`), DI immediate,
  RETI immediate, HALT entry in its three cases, HALT exit with IME = 0 and
  IME = 1, the HALT bug (`HALT` with IME = 0 and a pending request reads the
  next byte twice; `EI; HALT` returns to the HALT), minimal STOP (D7) and an
  illegal opcode locking the CPU.
- How: each test states the expected M-cycle trace (kind, address, data), PC,
  IME and the CPU state flags, and **cites its source** in a comment: the Pan
  Docs section and the SameBoy line, plus GBCTR or docboy where they say it.
  A test without a source is not accepted (`AGENTS.md`, anti-hack rule 4).
- Risk and its check: these tests encode our reading of the sources, not the
  hardware. The external referee comes in phase 3: Mooneye `ei_sequence`,
  `ei_timing`, `rapid_di_ei`, `halt_ime1_timing`, `reti_intr_timing` and
  `intr_timing` are already in its gate list (`tests/roms/mooneye.cmake`). A
  disagreement found there is fixed in the mechanism and in the unit test,
  never by special-casing the ROM.
- Gate: a new criterion in `docs/ROADMAP.md`, phase 2: "Unit tests for
  interrupt dispatch, EI/DI/RETI, HALT, the HALT bug, minimal STOP and illegal
  opcodes pass, each citing its hardware source."

### D3. How the CPU sees pending interrupts

Maintainer's decision (Q2, 2026-12-02): **functions implemented by the CPU's
owner, as SameBoy reads them.** IE and IF live outside the CPU (the bus from
phase 3); the CPU reads them without spending an M-cycle, as SameBoy reads
`gb->interrupt_enable` and `io_registers[GB_IO_IF]` directly.

```c
/* Implemented by the CPU's owner (bus or fake memory), no M-cycle each. */
uint8_t gb_cpu_interrupt_enable(gb_cpu *cpu); /* IE, $FFFF */
uint8_t gb_cpu_interrupt_flags(gb_cpu *cpu);  /* IF, $FF0F, bits 4-0 */
void gb_cpu_clear_interrupt_flag(gb_cpu *cpu, uint8_t bit);
```

Replaced in phase 4 by `gb_cpu_cycle_dispatch_push()`, the PCL push's
M-cycle, in which the owner samples IF and clears the bit taken
(`docs/research/phase-4.md`, decision log, the CPU/IF change).

- **Why two reads and not one `IE & IF`:** during dispatch SameBoy reads IE
  right after the PCH push and IF after the PCL push (`sm83_cpu.c:1672-1681`).
  A PCH push to `$FFFF` can therefore cancel the dispatch and a PCL push to
  `$FFFF` cannot (Mooneye `ie_push`; gb-cycle `INTERRUPTS.md` reached the same
  rule). One combined read would lose that ordering.
- **Rejected:** IE inside the CPU, as GBCTR draws it (where IE lives is not
  observable by software, only when it is read; in SingleStepTests `$FFFF` is
  flat RAM, so the runner would need to keep two copies in sync), and `ie`/`if`
  fields in `gb_cpu` kept up to date by the owner (every write to `$FFFF` and
  `$FF0F` would have to remember to copy, which is exactly what `ie_push`
  tests).
- **SingleStepTests runner:** both reads return 0. No case ever dispatches,
  which is what SingleStepTests assumes (it ignores `initial.ie`), and HALT
  always halts.
- **Unit tests of D2:** a fake memory whose IE and IF a test can set, and
  which maps writes to `$FFFF` and `$FF0F` onto them, so the `ie_push`
  cancellation can be tested.
- Joined at link time, like `gb_cpu_cycle_*()` (phase 1 contract).

### D4. Internal cycles in the contract

Maintainer's decision (Q3, 2026-12-02): **two functions, as SameBoy**
(`cycle_no_access()` and `cycle_oam_bug()`, `sm83_cpu.c:321-334`).

```c
/* Implemented by the CPU's owner. One M-cycle each. */
void gb_cpu_cycle_no_access(gb_cpu *cpu);         /* ALU-only cycle */
void gb_cpu_cycle_idu(gb_cpu *cpu, uint16_t addr); /* IDU drives addr */
```

- **IDU cycles** carry the 16-bit value the IDU works on, which is on the
  address bus: `rr` for `INC rr`/`DEC rr`, `SP` for the internal cycle of
  `PUSH`, `CALL`, `RST` and of interrupt dispatch, `HL` for `LD SP,HL`, `PC`
  for `JR` and for the second cycle of interrupt dispatch. GBCTR, SameBoy and
  docboy agree on all of them except `JR`, where GBCTR writes "PCH"; SameBoy
  uses PC (`:675`) and so does gb-c. "PCH" is recorded as a GBCTR discrepancy
  with no effect unless code runs from `$FExx`.
- **ALU-only cycles** carry no address (`JP nn`, `RET`, `RETI`, `RET cc`,
  `ADD HL,rr`, `ADD SP,e`, `LD HL,SP+e`, the halted M-cycle). GBCTR gives
  `$0000`; SameBoy leaves the bus unchanged. Neither is in `$FE00-$FEFF`, so
  the difference is not observable through the OAM bug.
- In phase 5 the bus applies the OAM corruption bug on IDU cycles (and on
  reads and writes), from the cycle kind alone, never from a list of opcodes
  (gb-cycle `CPU.md`, known pitfalls).
- SingleStepTests compares only the kind of `---` cycles, so both functions
  are `---` for the runner; it records the IDU address and never compares it.
- `src/core/cpu.h` changed accordingly in the first phase 2 code change,
  replacing phase 1's `gb_cpu_cycle_no_access(cpu, addr)`, whose comment
  deferred the question to this dossier.

### D5. Interrupt dispatch

Maintainer's decision (2026-12-02, at the dossier review). Rejected: Pan
Docs' order (no aborted fetch, no `ie_push` cancellation) and gb-cycle's IF
clear at acceptance with a restore on cancellation (a correction layer).


SameBoy's order (M6): aborted fetch of `[PC]`, internal cycle with PC on the
bus, internal cycle with SP on the bus, PCH push, PCL push, then the vector
from IE read after the PCH push and IF read after the PCL push, IF cleared
there. No IF restore (pitfall from gb-cycle). Exercised by the tests of D2.

Consequence recorded as an open question for phase 3: clearing IF at the end
also clears a second request from the same source raised during the five
M-cycles (gb-cycle kept it pending). No hardware evidence found either way;
SameBoy and docboy agree on clearing at the end.

### D6. HALT entry and the SingleStepTests HALT exception

Maintainer's decision (Q4, 2026-12-02): **the zero-time read on HALT entry is
not emitted, and the HALT exception of phase 1 is lifted.**

- SameBoy's `halt()` reads `[PC]` and then sets `pending_cycles = 0`
  (`sm83_cpu.c:1034-1036`): the read costs no time. It is the overlapped fetch
  of the next opcode (GBCTR's model; docboy reads `[PC]` there as part of that
  fetch), which SameBoy's fetch-first slice would otherwise count twice. Its
  only effect is setting `address_bus`. gb-c's HALT is therefore one M-cycle
  (its fetch), and the time is the same as SameBoy's.
- **Rejected:** an extra contract function for an untimed read (an effect
  nobody has observed, and the exception would stay), and a normal read (4
  T-cycles the hardware does not spend).
- **SingleStepTests:** the runner sees no interrupts (D3), so HALT always
  halts. `76.json` records `r-m, ---, ---` with PC+1: the fetch of HALT and two
  halted M-cycles. After the instruction, the runner keeps calling
  `gb_cpu_run()` while the CPU is halted until the log has as many M-cycles as
  the case lists; each halted call is one `gb_cpu_cycle_no_access()`, as each
  halted `GB_cpu_run()` is 4 T-cycles with no access in SameBoy. `76.json` is
  then compared in full and the `cycles` exception goes (phase 1, D6 as built,
  updated when the runner changes).
- Matching SingleStepTests does not validate HALT: Ares cut the halted loop at
  two cycles by convention. It only shows gb-c does not contradict it. The
  validation is the unit tests of D2 and Mooneye `halt_ime1_timing` in phase 3.
- Reopened in phase 5 only if evidence shows that entry read triggers the
  OAM bug.

### D7. Minimal STOP

Maintainer's decision (Q5, 2026-12-02): **SameBoy's DMG branch with no button
pressed and no speed switch** (`stop()`, `sm83_cpu.c:385-453`), the only case
that can be shown without JOYP, KEY1 or DIV.

- Opcode fetch; then, if no interrupt is pending (`IE & IF & $1F = 0`, D3), a
  normal read of the second byte (PC+2); with one pending, no second read
  (PC+1). In both cases the CPU enters STOP mode (`stopped = 1`). Pan Docs
  ("Reducing Power Consumption") and docboy agree.
- SameBoy's untimed read of `[PC]` before deciding is not emitted, as for HALT
  (D6).
- While stopped, each `gb_cpu_run()` is one `gb_cpu_cycle_no_access()`. In
  phase 2 nothing wakes it: waking is a pressed button seen in JOYP.
- **Deferred:** the DIV reset (with the timer, phase 3), the joypad wake-up and
  the branches that depend on a pressed button (phase 6, joypad), the speed
  switch (phase 15), and whether the entry read triggers the OAM bug
  (phase 5).
- **Rejected:** STOP as SingleStepTests models it (1 byte, NOP-like), which
  contradicts Pan Docs, SameBoy and docboy and would be a patch for a test; and
  leaving STOP as a lock-up, which misses the deliverable.
- `10.json` stays not run (phase 1, D6 as built). The unit tests of D2 cover
  STOP with and without a pending interrupt.

### D8. Observable state

Maintainer's decision (2026-12-02, at the dossier review): `gb_cpu` keeps its
phase 1 fields and adds three flags.

- `halt_bug`: set by HALT with IME = 0 and an interrupt pending, consumed by
  the next opcode fetch (D6; SameBoy `gb->halt_bug`). It is observable: a
  `gb_cpu_run()` boundary falls between the HALT and that fetch, and
  SameBoy's flag is 1 there.
- `stopped`: STOP mode (D7; SameBoy `gb->stopped`).
- `locked`: an illegal opcode was executed (M9); like `halted`, but nothing
  wakes it. SameBoy gets the same effect by clearing IE in `ill()`; gb-c
  cannot (IE belongs to the bus, D3), and clearing IE is an implementation
  device, not hardware: software reading IE would see it change.

Rejected: one `mode` enum (it would rename the phase 1 `halted` field and need
translation against SameBoy; the tests of D2 check instead that `halted`,
`stopped` and `locked` are never set together), and keeping `halt_bug`
internal (it would hide a real difference from SameBoy).

### D9. Held-out tests

Maintainer's decision (Q6, 2026-12-02): **three SingleStepTests files are held
out**, reopening phase 1, D7 ("none: SingleStepTests is exhaustive").

| File | Instruction | Mechanism it checks |
|---|---|---|
| `27.json` | `DAA` | Decimal adjust from N, H and C (Pan Docs, "CPU Instruction Set"; GBCTR) |
| `e8.json` | `ADD SP,e` | H and C from the unsigned addition of SP's low byte and `e`; Z = N = 0 (GBCTR) |
| `f8.json` | `LD HL,SP+e` | Same flags as `ADD SP,e` (GBCTR) |

- **Why:** because SingleStepTests gives 1,000 expected results per opcode,
  the temptation is to fix red cases one by one until a flag formula fits.
  That is how DAA tables and hand-tuned half-carry conditions end up in
  emulators. These three are implemented from the GBCTR and Pan Docs
  descriptions only, and their tests are not looked at until the phase
  closes.
- **Scope, honestly:** a weak check (3 of 500 files, same generator), but it
  costs only discipline and sits where cheating is most common.
- They still count for the 100% of the gate; only when they run changes. They
  got the `held-out` label next to `phase2` in `tests/sst/CMakeLists.txt` in
  the first phase 2 code change. A failure at closing is analysed by mechanism
  and the file becomes a normal gate test (phase 1, D7).

### D10. SingleStepTests while the CPU is built family by family

Maintainer's decision (2026-12-02, when splitting the CPU work): the CPU
lands in seven changes, one instruction family each (8-bit loads with the
fetch/decode skeleton; 16-bit loads and the stack; 8-bit ALU; 16-bit ALU;
jumps, calls and returns; the `CB` prefix; EI, DI, HALT, STOP, dispatch and
illegal opcodes with the unit tests of D2). Each change is done when its
SingleStepTests files pass.

- The runner links the real CPU from the first change on. Opcode files of
  families not implemented yet are listed as **pending** in
  `tests/sst/CMakeLists.txt`; each change removes its block, which turns
  those tests red until the family passes (test first).
- A pending test passes while **at least one** of its cases fails (CTest
  `WILL_FAIL`), not while every case fails (`--expect-fail`): an opcode that
  is not implemented yet only fetches, and that already matches the few
  cases where the instruction changes nothing (`SCF` with C set and N, H
  clear; `DI` with IME clear).
- A pending file runs **without its exceptions** (phase 1, D6 as built):
  they mask fields of a finished instruction, and with HALT's `cycles`
  exception an opcode that only fetches already passes all of `76.json`.
- Rejected: registering only implemented files (a family passing by
  accident, or a missing file, would go unseen), and keeping the empty CPU
  until the last change (no change would have a red test first).
- The list is empty when phase 2 closes; held-out files keep their label
  while pending and are still not looked at (D9).
- Maintainer's decision (2026-12-02, with the 8-bit ALU): a held-out file
  whose family is implemented leaves the pending list but is registered
  **disabled**, as the ROM tests of later phases are (phase 1, D4), so no
  local run or CI job shows its result before closing. The phase is closed
  with `-DGB_SST_RUN_HELD_OUT=ON`, which runs them.

## Open questions

Put to the maintainer one at a time, all answered:

1. ~~Q1 — Deliverables without SingleStepTests coverage~~ (D2): decided, own
   unit tests with a gate criterion.
2. ~~Q2 — Interrupt inputs~~ (D3): decided, owner functions for IE, IF and
   clearing an IF bit.
3. ~~Q3 — Internal cycles~~ (D4): decided, two functions (ALU-only and IDU).
4. ~~Q4 — HALT entry~~ (D6): decided, no entry read; HALT exception lifted.
5. ~~Q5 — Minimal STOP~~ (D7): decided, SameBoy's DMG branch without joypad.
6. ~~Q6 — Held-out~~ (D9): decided, SingleStepTests `27`, `e8`, `f8`.

Deferred, not phase 2:

- A same-source interrupt request raised during dispatch: lost (SameBoy,
  docboy) or kept pending (gb-cycle)? Phase 3, with the timer as a real
  source (D5).

- Wake-up latency from HALT (DMG half-M-cycle sampling), EI/HALT interplay
  against real interrupt sources: phase 3, with Mooneye and the gbmicrotest
  held-out.
- STOP with JOYP, DIV reset and KEY1: phase 6, joypad (DIV
  reset with the timer, phase 3; speed switch, phase 15).
- Whether the HALT and STOP entry reads trigger the OAM bug: phase 5.
- A dispatch whose PCL push lands on IF (`$FF0F`, SP = `$FF10`): SameBoy
  picks the vector from IF as it was *before* that write (`cycle_write_if`,
  `sm83_cpu.c:1674-1677`), while gb-c reads IF after the write, as for any
  other address. Which value the dispatch sees depends on when within the
  M-cycle the write lands and IF is sampled, which is the bus's job:
  phase 3, with the real IF register, never as an address check in the CPU.

## Decision log

| Date | Change |
|---|---|
| 2026-12-02 | First draft from the phase 2 study notes; D1, D5 and D8 proposed (SameBoy by default), Q1–Q6 open. |
| 2026-12-02 | D2 (Q1, maintainer's decision): deliverables that SingleStepTests does not cover are proven by own unit tests in phase 2, each citing its source; new phase 2 gate criterion; Mooneye confirms them in phase 3. |
| 2026-12-02 | D3 (Q2, maintainer's decision): the CPU reads IE and IF through owner functions with no M-cycle, separately, as SameBoy; the SingleStepTests runner returns 0. |
| 2026-12-02 | D4 (Q3, maintainer's decision): internal cycles split into `gb_cpu_cycle_no_access()` and `gb_cpu_cycle_idu(addr)`, as SameBoy; `JR` drives PC; GBCTR's `$0000` and "PCH" recorded as unobservable discrepancies. |
| 2026-12-02 | D6 (Q4, maintainer's decision): SameBoy's zero-time read of `[PC]` on HALT entry is not emitted; the runner steps halted M-cycles up to the case's length and the phase 1 HALT exception is lifted. |
| 2026-12-02 | D7 (Q5, maintainer's decision): minimal STOP is SameBoy's DMG branch with no button and no speed switch (2 bytes, or 1 with an interrupt pending; enters STOP mode, never woken in phase 2); DIV reset, joypad wake and speed switch deferred; `10.json` still not run. |
| 2026-12-02 | D9 (Q6, maintainer's decision): SingleStepTests `27.json` (DAA), `e8.json` (`ADD SP,e`) and `f8.json` (`LD HL,SP+e`) are the phase 2 held-out, implemented from GBCTR and Pan Docs only; reopens phase 1, D7. |
| 2026-12-02 | Checked against the whole phase 2 study thread: added the `HALT; RST` case, docboy's interrupt-latency table as an anti-pattern not to copy, and docboy's T0/T1/T3 access timing as a phase 3 reference. |
| 2026-12-02 | D1 accepted by the maintainer: handler table per family with bit-field decoding, as SameBoy; target ≤ 1,500 lines. |
| 2026-12-02 | D5 accepted by the maintainer: SameBoy's dispatch order, IF cleared after the PCL push; same-source re-request during dispatch deferred to phase 3. |
| 2026-12-02 | D8 accepted by the maintainer: `halt_bug`, `stopped` and `locked` added to the observable state; `locked` replaces SameBoy's IE clear for illegal opcodes. |
| 2026-12-02 | D10 (maintainer's decision): the CPU lands in seven changes by instruction family; SingleStepTests files of families not implemented yet are listed as pending and pass while at least one case fails. |
| 2026-12-02 | D10 extended (maintainer's decision): implemented held-out files are registered disabled until phase 2 closes, then run with `GB_SST_RUN_HELD_OUT=ON`. |
| 2026-12-02 | Last CPU change (D10): EI, DI, HALT, the HALT bug, minimal STOP, interrupt dispatch and illegal opcodes, with the unit tests of D2 in `tests/unit/test_cpu_control.c`. The pending list is empty and its handling removed; HALT's SingleStepTests exception is lifted (D6). As in SameBoy, a halted CPU woken with IME set dispatches in the same `gb_cpu_run()`, after its halted M-cycle. A PCL push onto IF during dispatch deferred to phase 3. |
| 2026-12-02 | Dossier review at closing (maintainer's decision): M1–M9 implemented as mechanisms, D1–D10 as built, deferred questions each name their phase; stale future-tense text updated. Gate criterion 1 confirmed with `10.json` not run (D7) and the `fb.json` exception (phase 1, D6), both noted in the roadmap. |
| 2026-12-02 | Held-out run (D9) with `GB_SST_RUN_HELD_OUT=ON`: `27.json`, `e8.json` and `f8.json` pass 1,000 of 1,000 cases each on the first run, under ASan and UBSan. Nothing was debugged against them. |
| 2026-12-02 | Phase 2 closed and phase 3 made active (maintainer's decision). The held-out files now run as gate tests, so `GB_SST_RUN_HELD_OUT` is gone. D10 applied to ROM tests so phase 3 starts green without hiding anything: its 48 gate tests are pending (`tests/roms/pending.cmake`, `WILL_FAIL`), each removed by the change that lands its mechanism, and its 55 gbmicrotest held-out tests are disabled until phase 3 closes with `GB_RUN_HELD_OUT=ON` (`cmake/GbRomTest.cmake`). |
