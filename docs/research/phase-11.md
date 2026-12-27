# Phase 11 research dossier — Save states

This is the phase 11 dossier required by the phase cycle in `AGENTS.md`. It
is written before any phase 11 code and reviewed by the maintainer first.
It describes what a save state must hold and what it must leave out, how
SameBoy and docboy build theirs and where gb-c departs from them, the
pitfalls gb-cycle hit, the test lists, and the decisions proposed to the
maintainer (D-numbers, decision log at the end). It absorbs and replaces
the pre-research notes `docs/research/phase-11-notes.md` (2026-12-10),
which this change deletes; every note was checked against its source and
is either confirmed below or corrected. Their decisions 1–6 keep their
numbers as D1–D6.

**Status: reviewed, 2026-12-10.** D1–D6 were taken by the maintainer
while the roadmap was refined (PR #133). Q1–Q7 were put to the maintainer
one at a time and are decided (D17–D23). D7–D16 were confirmed one at a
time, as proposed, when the phase 11 code started (2026-12-10). Step 1 of
D16 landed in PR #158, step 2 in PR #159, step 3 in PR #160 and step 4
in PR #161; how steps 1 to 4 read their decisions is under D16, and the
held-out run and closing review are at the end. Phase 11 closed by the
maintainer, 2026-12-11.

Metaphor: the rewind of phase 9 is a photocopy of the machine, good only
on the photocopier that made it. A save state is a letter: written field
by field in a language every reader shares (explicit byte order, fixed
sizes), with an envelope that says who it is for (the ROM) and which
edition of the language it uses (the version). A reader that does not
speak that edition sends the letter back unopened, and its own desk stays
as it was.

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/gb.h` (`header` section `:349-357`, `unsaved` section from `:659`, `keys[]` `:684`), `Core/save_state.c` (`GB_get_save_state_size` `:296-309`, `verify_and_update_state_compatibility` `:311-376`, `sanitize_state` `:386-464`, `save_state_internal` `:580-`, BESS `INFO` on load `:1113-1130`, `load_state_internal` `:1321-1385`), `Core/gb.c` (`version = STRUCT_VERSION` `:1719`), `BESS.md` |
| docboy | commit `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` (the one `tests/roms/docboy.cmake` pins) | `src/utils/utils/parcel.{h,cpp}`, `src/docboy/docboy/core/core.cpp` (`save_state`, `load_state`, `parcelize_state` `:540-600`), each unit's `save_state(Parcel&)` |
| gb-cycle | `fca4fb1f` (lessons only, `AGENTS.md`) | `docs/roadmap/08-save-states.md`, `docs/ARCHITECTURE.md`, `crates/gb-core/src/save_state.rs`, commit `0a4c182d` (#89) |
| gb-c | `main` at `c7bec95` | `src/core/*.h`, `src/core/cart/*.h`, `include/gb/gb.h`, `include/gb/gb_persist.h`, `src/frontends/sdl3/loop/loop.c`, `rewind.c`, `tools/common/hashes.h`, `docs/research/phase-9.md` (D18, D20), `docs/research/persistence-layer.md` |

Pan Docs and GBCTR say nothing about save states: they are not hardware.
The only hardware question in this phase is which state the machine has,
and the units' headers already answer it.

## Where gb-c stands

- **One struct holds the machine** (`src/core/core.h`), assembled from one
  header per unit. Every field is a fixed-width unsigned integer or an
  array of them: 224 field lines in `src/core/*.h` and `src/core/cart/*.h`,
  no `bool`, no enum stored, no float, no signed type. Two pointers only,
  both lent: `framebuffer` and `cart.rom` (plus the callbacks' `user`
  and function pointers).
- **Lazy time is state.** The bus owes the PPU and the OAM DMA the clocks
  of M-cycles it has not handed over yet (`ppu_owed`, `dma_owed`,
  `dma_due`, `dma_paid`, `stretch_clock`, `ppu_clock`, `dma_bus_clock`),
  and the cartridge's clock runs lazily up to `cart_clock`. Between two
  `gb_step()` calls these are not zero: a state that drops them loses
  time.
- **The external data bus** (`ext_bus`, `ext_bus_clock`, phase 8, D30)
  decays against `clocks`; it is state like any other.
- **The APU's copy of what it reported** (`apu->reported[]`,
  `src/core/apu.h:121`) is state: the core reports a mixer value only when
  it differs from that copy (`src/core/apu.c:128`).
- **Not emulated state:** the lent ROM and framebuffer, the callbacks, the
  layer masks (`layer_bg_mask`, `layer_obj_mask`), the boot ROM's 256
  bytes and whether one is loaded (`boot_rom[]`, `boot_rom_loaded`), the
  power-on seed (`power_on_seed`, a constant set by `gb_init()`,
  `src/core/gb.c:31`), and what `gb_load_rom()` reads off the header
  (`rom_size`, `rom_mask`, `ram_size`, `mapper`, `battery`, `rumble`,
  `rtc`, `mbc1m`, `mbc30`, `menu_first`).
- **The rewind** (phase 9, D18) copies `gb_core_size()` bytes and a
  frontend shadow of eight values: the seven mixer values as last
  reported and the rumble line (`src/frontends/sdl3/loop/loop.c:145-174`).
  After a restore it lends the framebuffer and callbacks again, sets the
  layer mask and the joypad, and feeds the output module each shadowed
  value that differs from the module's copy on a timeline of its own.
- **The persistence library** (`include/gb/gb_persist.h`) has the codecs
  (53 of 300 lines) and atomic file writes (246 of 300). It reserves the
  save-state envelope (`docs/research/persistence-layer.md`, decision 1).
- **The benches** print two SHA-256 digests per run, frames and audio
  (`tools/common/hashes.h`), and the headless mode already compares them
  across a rewind (`tests/roms/frontend.cmake`, seven `headless-*` tests).
  `tools/common/sha256.c` is the bench's SHA-256.
- **Line budgets:** `src/core/state.c` 600 (new, strict), persistence
  codecs 53 of 300. The SDL3 frontend measures **5,045** lines today
  (`git ls-files src/frontends/sdl3` without `CMakeLists.txt`), already over
  its indicative 5,000: phase 9's closing table (4,674) was measured at
  PR #128, before the polish of PRs #129–#143. The maintainer set the
  figure to 6,500 for this phase's slots, hotkeys and menu entries
  (2026-12-10; D24).

## Mechanisms in scope

There is no hardware mechanism to model. What this phase must get right is
the boundary: which bytes are the machine, in what order, and what a load
may and may not touch.

### M1. What a state holds

Every emulated field of `gb_core_t`: the CPU, the bus's owed time, the
external bus, `IE`, `IF`, `boot_rom_mapped` (`$FF50`), `clocks`,
`cart_clock`, `stop_requested`, each unit's struct (timer, serial, joypad,
PPU, DMA, APU), the mapper registers of the cartridge's one mapper
(`cart.regs`, by `cart.mapper`), the cartridge RAM at `cart.ram_size`
bytes, VRAM, WRAM, OAM and HRAM.

A union member other than the active mapper's is not written: its bytes
mean nothing.

### M2. What a state leaves out

The list under "Where gb-c stands", **Not emulated state**. SameBoy
leaves out the same kinds of thing in its `unsaved` section (`Core/gb.h`
from `:659`): the ROM and every pointer, the cartridge's wiring
(`mbc1_wiring`, `is_mbc30`), the boot ROM, the callbacks and the keys
held (`keys[]`, `:684`). gb-c departs from SameBoy on the buttons held
(D12).

### M3. Encoding

Each field is written byte by byte, low byte first, at its width; arrays
in index order. No padding, no `sizeof` of a struct, no `memcpy` of
anything wider than a byte array (`AGENTS.md`, rules 2 and 4). The same
state then has the same bytes on all seven CI targets, which the gate
checks by SHA-256.

### M4. Validation before any write

"A load that fails leaves the core untouched" (ROADMAP, phase 11), with no
`malloc` in the core (rule 6) and no scratch buffer the size of the core.
So the load runs the same reader twice: a first pass reads every field
into nothing and checks it (lengths, version, model, ranges), a second
pass, reached only when the first passed, writes it. One reader, two
modes, so the two passes cannot drift apart.

### M5. Ranges

A state is untrusted input: a corrupt file must never index past an array
(rule 3, zero undefined behaviour). Every field used as an index or a
count (FIFO positions and lengths, the object buffer's count, a bank
number used to address RAM, the HuC3's nibble address, a step counter
that selects a table entry) has a range the hardware can reach; the first
pass refuses a value outside it. SameBoy instead clamps such fields after
the load (`sanitize_state()`, `Core/save_state.c:386-464`). Q5.

### M6. The clock and the RTC on load

`clocks` comes back as saved, so `gb_clock_count()` jumps, back or
forward. The MBC3's and HuC3's clocks come back as saved too, with no time
elapsed (D5), as SameBoy's accurate mode: in that mode its `RTC ` BESS
block does not catch up with the host (`Core/save_state.c:1169-1195`, the
catch-up only under `GB_RTC_MODE_SYNC_TO_HOST`).

### M7. The frontend's side of a load

What phase 9's rewind does after a restore, for a state from a file: lend
the framebuffer and callbacks again (they were never overwritten, since a
state does not carry them), set the layer mask (likewise kept), set the
joypad from the live input, and bring the output module to the loaded
mixer values on its own timeline. Only the last needs something the
frontend does not have for a file: the mixer values and the rumble line
the core last reported (Q3).

### M8. The envelope

Around the core's bytes, in the persistence codecs: a file magic, the
envelope's version and the ROM's fingerprint (D4). The core's own bytes
carry their own magic, format version and model, so the core refuses a
state of another version even when it reaches it without an envelope
(the rewind, `retro_serialize()` in phase 22). Q1, Q2.

## How SameBoy and docboy are built

| | SameBoy native | SameBoy BESS | docboy | gb-c (proposed) |
|---|---|---|---|---|
| Writing | Struct sections dumped as they are (`GB_SECTION`, `DUMP_SECTION`) | Tagged blocks of what the hardware shows | Field by field into a `Parcel`, each unit's `save_state()` | Field by field, one reader/writer per unit in `state.c` |
| Byte order | Native; the magic detects a foreign order and falls back to BESS | Little-endian | Native (`write(value)` copies the host's bytes, `parcel.cpp`) | Little-endian, explicit |
| Version | `STRUCT_VERSION`; another version is refused natively and tried as BESS (`:315`) | `BESS` footer, block versions | A watermark only | One format version, strict (D2) |
| ROM check | None in the native path | `INFO`: title and global checksum, a logged error, the load goes on (`:1113-1130`) | None | Fingerprint in the envelope, refused (Q2) |
| Corrupt values | Clamped after the load (`sanitize_state()`) | Parse errors refuse | Asserts in debug builds | Refused before any write (M4, M5; Q5) |
| Debugging aid | — | — | `ENABLE_STATE_DEBUG_SYMBOLS` writes each field's name before it (`parcel.h`) | A test-only dump of the same walk (D14) |
| Model | Refused when CGB/SGB differ, same family accepted (`:320-375`) | `CORE` block | Compile-time | Refused when it differs (D9) |

What gb-c keeps from each: SameBoy's split between the bytes and the
policy, its refusal of another version and its list of what is not
saved; docboy's field-by-field walk with one function per unit, which is
what makes byte order explicit; BESS's little-endian order, so phase 22's
footer reads the same integers.

## Pitfalls gb-cycle hit (lessons only)

Read from `docs/roadmap/08-save-states.md` and commit `0a4c182d` (#89).
gb-cycle's phase 8 took nine sub-phases (8.1–8.9) and touched about 90
files; the lessons:

| What happened | Lesson for gb-c |
|---|---|
| Subsystem snapshots were first clones of the runtime structs, then converted to explicit DTOs in a second pass (8.2), a schema break of its own. | Write the explicit form once, from the start (D7). |
| The snapshot first embedded the cartridge ROM's bytes, removed later (8.8). | The ROM is never in a state (M2). |
| Mandatory metadata grew to model, revision, operating mode, host platform, startup mode, execution mode, overrides, ROM and boot-ROM fingerprints. | The core's header holds only what changes how the bytes are read: magic, version, model (D9). |
| The fingerprint was the ROM's length and an FNV-1a 64 hash. | Q2. |
| Rewind kept full snapshots, then needed memory telemetry and caps. | gb-c's rewind already stores differences (phase 9, D18); it keeps its byte copy (D13). |
| Restore was validated by one "continuation harness": capture, fork, dirty, restore, compare; with explicit cases for HALT, mode 3, DMA, the timer's overflow, serial in flight. | The same idea, cheaper: cuts chained through one run (Q6). |
| Linked sessions were left without save states by design. | Phase 14 decides; each core serialises its own (notes, "Risks"). |

## Decisions

D1–D6 were taken by the maintainer on 2026-12-10 (PR #133), from the
pre-research notes:

### D1. Placement

Phase 11, right after the DMG mappers of phase 10, before the link-port
phases, so each later phase serialises the state it adds.

### D2. Strict version

A state of another format version is refused, as SameBoy's native format
does. SameBoy's BESS footer waits for phase 22, where libretro's
`retro_serialize()` and other emulators need it.

### D3. Forgotten fields are caught by a round-trip test

Not by generating the structs from a field list (X-macros). Saving, loading
into a core filled with garbage and running on must give the hashes of the
run that was never cut. From phase 12 on every phase's gate includes it
for the state it adds. Its shape is Q6.

### D4. Budget and placement

`src/core/state.c`, a strict row of 600 lines in `AGENTS.md`; the
envelope in the persistence codecs.

### D5. The RTC on load

The MBC3's clock, and the HuC3's (phase 10), come back exactly as saved;
loading the same state twice gives the same result. The `.sav` keeps
phase 7's elapsed time.

### D6. The frontend

Ten slots per ROM next to its `.sav`, saved and loaded with remappable
hotkeys and from the menu, restored with the rewind's protocol;
`gb-headless` can start from a state file. The SDL3 frontend may pass its
indicative figure, reported at closing.

The following were proposed by this dossier and confirmed by the
maintainer, as written, when the code started (2026-12-10):

### D7. One walk per unit, in `state.c`

`state.c` holds a small writer and reader (bytes, 16-, 32- and 64-bit
little-endian, byte arrays) and one function per unit that walks its
fields in declaration order, in one direction or the other through the
same function (a `dir` argument), so a field cannot be written and
forgotten on reading. The units' headers do not change. A unit that adds
a field adds a line to its walk; the round trip (D3) turns red if it does
not. `state.c` includes `core.h` and the units' headers, as `gb.c` does.

### D8. The core's header

The core's bytes start with a magic (`GBCS`), the format version (32
bits) and the model (8 bits). The version starts at 1 and goes up by one
on any change to what is written; the cross-target SHA-256 test (gate)
fails on any such change, so the commit that changes the bytes is the
commit that raises the version and the committed hashes. One change kept
the version, the joypad filter's (phase-6.md, D16). No section tags:
with a strict version they only cost lines; BESS brings tags in phase 22.

### D9. Model

A state of another model is refused (`GB_MODEL_DMG_B` only, until phase
12 adds models). SameBoy accepts any revision of the same family and
converts it (`Core/save_state.c:366-374`); gb-c's models differ in
mechanisms (`AGENTS.md`, rule for models), so the state of one is not
the state of another.

### D10. Cartridge RAM at its header's size

`cart.ram_size` bytes, never `GB_CART_RAM_MAX` (ROADMAP, phase 11). The
fingerprint (Q2) guarantees the loaded ROM declares the same size; the
first pass checks it again.

### D11. When a state may be taken

Between two calls of `gb_step()` or `gb_run_frame()`, never from inside a
callback (as every call but the listed few, `include/gb/gb.h`). The
frontend saves at a frame boundary; the benches may save after any
instruction (Q6).

### D12. The buttons held are saved

`joypad.buttons` is written with the rest of the joypad, unlike SameBoy's
`keys[]`: in gb-c the visible lines are derived from it on every read and
on the next selection switch (`src/core/joypad.h:14-19`), so a load that
kept the previous buttons would change what the restored machine sees
until the frontend calls `gb_set_joypad()`. The frontend still sets its
live input after a load, as after a rewind.

### D13. The rewind keeps its byte copy

The rewind runs inside one binary and copies `gb_core_size()` bytes
(phase 9, D18): it is faster than a walk and needs no envelope. It is not
changed by this phase. The round trip (Q6) is what proves the walk
equals the copy in what it restores.

### D14. A test-only field dump

A unit test walks a state and prints each field's unit and name with its
value, from a table built in the test, not in the core; when the
round trip turns red, the dump of the two states shows the first field
that differs. docboy's debug symbols do the same inside its format
(`parcel.h`); gb-c keeps the format free of names.

### D15. Load into a core with the same ROM

`gb_load_state()` needs the ROM already loaded with `gb_load_rom()`: the
state does not carry it, nor what the loader reads off the header (M2).
The core cannot tell a different ROM with the same header from the same
ROM; the envelope's fingerprint does (Q2). A frontend that calls the core
without the envelope (the rewind, the benches) is responsible for the
ROM.

### D16. Order of the work

1. **Lists and bench:** the round-trip harness (Q6) in `gb-romtest` and
   `gb-headless`, the ROM lists (Q7), every test registered pending.
2. **API and walk:** `gb.h`'s calls (Q1), `state.c` with every unit,
   the refusals (version, model, truncated, ranges; Q5), the boot ROM case
   (Q4), the mixer and rumble values for the frontend (Q3), the
   cross-target hashes committed.
3. **Envelope:** magic, version, fingerprint (Q2) in the codecs, with
   their unit tests.
4. **Frontend:** the ten slots, hotkeys and menu entries, the restore
   protocol, `gb-headless --state`.
5. **Closing:** the maintainer's checklist, dossier review, held-out run.

Steps 3 and 4 depend on 2; 3 and 4 may run in parallel with the
maintainer's permission.

How the first step reads it (maintainer's decision, 2026-12-10): the
bench needs the three calls of D17 to build, so `include/gb/gb.h`
declares them and `GB_ERR_BAD_STATE` in step 1, over a `state.c` that
keeps nothing and refuses every save and load (`GB_ERR_UNSUPPORTED`);
step 2 replaces it with the serialiser. The round trip of D22 is
`gb_state_test()` (`cmake/GbStateTest.cmake`, `tests/cmake/
compare_state.cmake`): `gb-romtest --state-every 7919 --scramble ...`
against the uncut run, with the scrambler in `tests/harness/scramble.c`,
and, for the five ROMs of phase 9's headless tests, the two headless
processes (`HEADLESS_AT`). Its gate tests are pending
(`tests/roms/pending.cmake`), its held-out tests disabled
(`tests/roms/state.cmake`). `gb-headless --save-state-at` and `--state`
come with the frontend in step 4, as listed above, and the cross-target
hashes with the serialiser in step 2, since no value exists before it.

How the second step reads it (2026-12-10): `src/core/state.c` has one
walker for four uses, counting the size, saving, and the two passes of a
load (M4), so a field cannot be read in one and forgotten in another. A
state is the 9-byte header of D8 (`GBCS`, version 1, model), then the CPU,
the core's own fields, the cartridge (its one mapper's registers, then its
RAM at the header's size), the timer, the serial port, the joypad, the
PPU, the OAM DMA and the APU, each in its header's declaration order, then
VRAM, WRAM, OAM and HRAM. The ranges of D21 come from reading every place
the core uses a saved value as an index, a count or a step: the PPU's
line, dot, modes, scan entry, object count and indices, object and
fetcher steps, FIFO counts, window map column, fetch address, window flag
and screen column, with drawing on lines 0–143 only (the framebuffer
write); the OAM DMA's next byte and phase; the timer's reload state; the
APU's duty position, wave sample, late-read nibble and shift, and its
1 MiHz phase; the MBC3's RAM bank, which selects a clock register. The
other mappers' registers reach the RAM only through an address masked by
its size, so they need no range. The core indexes with several fields at
once, so the first pass also checks the relations the PPU keeps (review
of PR #159, B1): an object fetch under way has an object selected; while
drawing, the screen column is at most the pixel count, and 0 while the
first tile's pixels are thrown away; a batched mode 3 is drawing, between
its start and end dots, at most 174 dots long. Counts that would make the
next step run for ever are refused too (B2): between two calls every step
has handed the PPU and the DMA all it owed them, so the owed counts are
0, and the cartridge's clock is never ahead of the core's. D19's two calls are `gb_mixer_value()`
and `gb_motor_line()`. D14's table and dump are in
`tests/unit/test_state.c`, for every board, with a check that each field
is stored by a load and written back by a save (S1); it also flips every
byte of a state, runs a
core that took a flipped one-byte field for 300 steps, refuses every
truncation, and cuts at every step of an OAM DMA, a HALT and its wakes,
and a STOP and its wake (D22, amended). The cross-target criterion uses
`gb-romtest --state-sha256`, the digest of the state where the uncut run
ends, committed per ROM in `tests/roms/state.cmake`. A forgotten field of
the bus's owed time does not show as differing hashes: garbage there makes
the next step run billions of clocks, so the round trip never ends and
CTest's timeout reports it (measured with `ppu_owed` left out).

How the third step reads it (2026-12-10): the envelope is a 44-byte header
before the core's state, little-endian as the state (M3): the magic
`GBSF`, the envelope's version (1), the ROM's SHA-256 (D18) and the length
of the state that follows (`include/gb/gb_persist.h`). The frontend writes
the header and saves the state right after it, so nothing is copied, and
`gb_persist_state_open()` hands back a pointer into the file for
`gb_load_state()`. A file shorter than its header, with another magic or
envelope version, or whose length is not the header's (truncated, or with
bytes after the state) is `GB_PERSIST_BAD_STATE`; a file of another ROM is
`GB_PERSIST_WRONG_ROM`, so the frontend can say which. The SHA-256 is one
shot in `src/persist/sha256.c`, counted with `codec.c` in the codecs' row
(220 of 300), checked against FIPS 180-4's examples and, at every length
from 0 to 300 bytes, against the bench's own (`tools/common/sha256.c`);
`test_persist_state` also takes a core's state through the envelope and
back, and refuses it against a ROM that differs in one byte past its
header.

How the fourth step reads it (2026-12-11): the frontend's loop loads a
state as it restores a rewind snapshot (`gbf_loop_load_state()`,
`src/frontends/sdl3/loop/loop.h`): the timeline goes on from where it was,
the framebuffer, callbacks and hidden layers are lent again, the output
module is fed the mixer values that differ (D19) and the rumble line is
read back with `gb_motor_line()`. The rewind buffer is kept, as SameBoy's
is on a state load, and a refused state leaves the loop as it was. Slot N
is the ROM's name with `.s0` to `.s9` for `.sav`
(`gb_persist_state_path()`, SameBoy's `SDL/main.c`,
`handle_pending_command()`), in the saves folder or beside the ROM, and
holds the envelope. Twenty remappable actions save and load them, bound by
default as SameBoy's SDL frontend binds them, Mod+N to save slot N and
Mod+Shift+N to load it (`handle_events()`), with no gamepad defaults; the
menu has a Save state and a Load state page of ten slots each, which go
back to the game so the message shows. A refused file says why: no state
in that slot, a state of another ROM, or a damaged state or another
version. The `.sav` policy writes the cartridge RAM it then finds, so the
`.sav` follows the state loaded, as SameBoy's does. `gb-headless
--save-state-at F FILE` writes the envelope after frame F and prints the
digests of what follows with a `state-` prefix; `--state FILE` starts a
new process from it, with digests counted from the load. The input script
resumes from the handoff (`rt_script_resume()`): clock inputs that landed
before the state land again at the first boundary, over the buttons the
state holds, so the core sees the same lines; inputs after `LD B,B` or
`LD C,C`, and clock inputs with a boot ROM, whose handoff clock the state
does not hold, are refused with `--state`. The five `*-headless` round
trips pass and the pending list is empty. The frontend has 5,446 lines
against its indicative 6,500 (5,045 when the phase started), and the
persistence files 266 of their 300.

## Open questions (put to the maintainer one at a time)

### Q1. The API and who checks what

Proposed, in `include/gb/gb.h`:

```c
/* gb_status gains GB_ERR_BAD_STATE: a state refused (another version,
 * model or length, a value out of range, the boot ROM case of Q4). */
size_t gb_state_size(const gb_core_t *gb);
gb_status gb_save_state(const gb_core_t *gb, uint8_t *buffer, size_t size);
gb_status gb_load_state(gb_core_t *gb, const uint8_t *buffer, size_t size);
```

`gb_state_size()` depends on the loaded cartridge (D10). Save writes
exactly that many bytes; load refuses any other length. The core checks
its magic, version, model, length and ranges; the envelope checks the
ROM. Named after `gb_save_battery()` / `gb_load_battery()`.
**Recommendation:** these three calls and one new status.

### Q2. The ROM fingerprint

- (a) BESS's `INFO`: title and global checksum. SameBoy only logs a
  mismatch. Test ROMs and homebrew often share a title and leave the
  checksum at 0, and a ROM hack keeps both.
- (b) SHA-256 of the whole ROM, as the project already verifies every
  asset. 32 bytes; the codecs would get a SHA-256 of their own (about 100
  lines of their 300), since `tools/common/sha256.c` is the bench's and
  `src/persist` may not depend on `tools/`.
- (c) gb-cycle's length + FNV-1a 64: short, but a hash chosen for speed,
  not for telling files apart.

**Recommendation:** (b), refused on mismatch.

### Q3. The mixer values and the rumble line after a load from a file

After a load the core's `apu->reported[]` holds the loaded values, but
the frontend's output module holds the old ones; the rewind fixes this
with its shadow (D18), which a file has not got.

- (a) A read-only inspection call, `void gb_get_mixer(const gb_core_t *,
  uint8_t out[GB_AUDIO_WHAT_COUNT])`, and the rumble line beside it; the
  frontend feeds the differences as after a rewind. The rewind could later
  use it and drop its shadow.
- (b) The envelope carries the frontend's shadow: a second copy of values
  the core already holds.
- (c) `gb_load_state()` reports through the callbacks each value that
  changed: no new call, but callbacks fire inside the load at a clock the
  frontend's timeline has not yet mapped.

**Recommendation:** (a).

### Q4. A state saved while the boot ROM is mapped

The boot ROM's bytes are never in a state (ROADMAP). A state with
`boot_rom_mapped` set, loaded into a core with no boot ROM, would run
cartridge bytes at `$0000`.

- (a) Refused (`GB_ERR_BAD_STATE`). With a boot ROM loaded it loads; the
  core cannot tell which boot ROM, and with only the DMG-B's there is one.
- (b) Loaded, running whatever is mapped.

**Recommendation:** (a). Phase 12, with more boot ROMs, may add the boot
ROM's SHA-256 to the envelope, as gb-cycle did.

### Q5. Out-of-range values

- (a) Refused by the first pass (M4, M5): the core stays untouched.
- (b) Clamped after the load, as SameBoy's `sanitize_state()`.

**Recommendation:** (a), with a unit test that flips each byte of a state
under ASan and UBSan and expects either `GB_OK` or a refusal, never a
fault.

### Q6. The shape of the round-trip test

A cut at one frame misses state that is only alive mid-frame (an OAM DMA
in flight, mode 3's FIFOs, the bus's owed time between instructions).
Proposed:

- **Chained cuts in one run.** `gb-romtest --state-every <n>` saves after
  every n-th instruction (n prime, 7,919 by default, so the cuts fall in
  every PPU mode, inside DMAs, HALT and STOP), loads the state into the
  scratched core and goes on; the run's frame and audio hashes must equal
  the uncut run's. One run per ROM, not one per cut.
- **Garbage.** Through the public API a core can only be had from
  `gb_init()`, which zeroes it (`src/core/gb.c:30`). So the bench links a
  private helper (`tests/harness/`, which includes `core.h`, as the unit
  tests do) that fills every byte of the core with a pattern ($A5, then
  $5A on a second run) and puts back only what M2 lists as lent or not
  emulated. A field a state forgets keeps the pattern and changes the
  hashes.
- **Headless.** `gb-headless --save-state-at <frame> <file>` on one run,
  then a second process with `--state <file>` that must print the same
  hashes from that frame on: it proves the file, the envelope and a fresh
  core, but not garbage, which a separate process cannot pour in through
  the public API. The roadmap's wording ("into a core filled with a
  garbage pattern ... in `gb-romtest` and in the headless mode") is
  amended to say so.

**Recommendation:** these three.

### Q7. The ROM lists and the held-out tests

Gate (round trip and cross-target hashes), one ROM per unit or board at
least, all from lists already fetched: dmg-acid2 (PPU), Blargg `cpu_instrs`
(CPU, timer, serial), Blargg `oam_bug/oam_bug.gb` (phase 5), Blargg
`dmg_sound` combined (APU), little-things-gb `tellinglys` (joypad, with
its input script), Mooneye `intr_2_mode0_timing_sprites` and
`oam_dma_restart` (PPU timing, OAM DMA), CasualPokePlayer `latch-rtc-test`
(MBC3 RTC), Mooneye `mbc1/multicart_rom_8Mb` (MBC1M), Mooneye `mbc5` one
ROM (MBC5), docboy `mbc/huc3` one ROM (HuC3), c-sp `mbc3-tester` (MBC30).
Unit tests for MBC2, MMM01, M161 and HuC1 states.

Held-out: docboy `cpu/interactive/stop_joypad*` (STOP), Mooneye
`halt_ime1_timing2-GS` (HALT), Blargg `mem_timing-2`, and the local
commercial ROMs Zelda: Link's Awakening, Pokémon Gold (RTC), Pocket Family
GB (HuC3) and Pokémon Card GB (HuC1), round trip in `gb-romtest`, skipped
in CI.

**Recommendation:** these lists.

## Decisions taken on the open questions

### D17. Three calls and one status (Q1)

`gb_state_size()`, `gb_save_state()` and `gb_load_state()` in
`include/gb/gb.h`, named after `gb_save_battery()` and
`gb_load_battery()`, and a new status, `GB_ERR_BAD_STATE`. The size
depends on the loaded cartridge (D10); saving writes exactly that many
bytes, loading refuses any other length. The core checks its magic,
version, model, length and ranges; the envelope in the persistence codecs
checks the ROM (maintainer's decision, 2026-12-10).

### D18. The ROM's SHA-256 in the envelope (Q2)

The envelope carries the SHA-256 of the whole ROM as the frontend loaded
it, and the codecs refuse a state whose digest differs from the loaded
ROM's. The codecs get a SHA-256 of their own (FIPS 180-4), about 100 of
their 300 lines, since `src/persist` may not depend on `tools/`; the
frontend computes the digest once per ROM load. Title and checksum
(BESS's `INFO`) do not tell test ROMs or hacks apart, and FNV-1a is a
hash for speed (maintainer's decision, 2026-12-10).

### D19. The mixer values and the motor line by inspection (Q3)

Two read-only calls in the inspection section of `include/gb/gb.h`, side
effect free like the others: the seven mixer values as the core last
reported them (`apu->reported[]`) and the motor line (`gb_cart_motor()`).
After a load from a file the frontend feeds the output module each value
that differs from the module's copy, on its own timeline, as after a
rewind (phase 9, D18), and sets its rumble from the line. One source of
truth: the core already holds both in its state. The rewind may later use
them and drop its own shadow, a frontend change outside this phase's gate
(maintainer's decision, 2026-12-10).

### D20. A state with the boot ROM mapped needs a boot ROM (Q4)

A state whose `boot_rom_mapped` is set is refused with
`GB_ERR_BAD_STATE` when the core has no boot ROM loaded; with one loaded
it loads. The boot ROM's bytes are never in a state, so without them the
machine cannot go on as it was. The core cannot tell which boot ROM is
loaded; with the DMG-B's alone there is one. Phase 12, which adds boot
ROMs, may put the boot ROM's SHA-256 in the envelope (maintainer's
decision, 2026-12-10).

### D21. Out-of-range values are refused before any write (Q5)

The load's first pass (M4) checks every field used as an index, a count
or a table step against the range the hardware can reach (M5) and
refuses the state with `GB_ERR_BAD_STATE`, leaving the core untouched;
nothing is clamped after the load, unlike SameBoy's `sanitize_state()`.
A unit test flips each byte of a state, and truncates it at every
length, under ASan and UBSan, and expects either `GB_OK` or a refusal,
never a fault (maintainer's decision, 2026-12-10).

### D22. Chained cuts into a scrambled core (Q6)

- `gb-romtest --state-every <n>` saves after every n-th instruction (n
  prime, 7,919 by default), loads the state into the same core after
  scrambling it, and runs on; the run's frame and audio hashes must equal
  the uncut run's. One run per ROM.
- The scrambling is a private helper in `tests/harness/` (it includes
  `core.h`, as the unit tests do) linked into `gb-romtest`: it fills every
  byte of the core with a pattern, $A5 on one run and $5A on another, and
  puts back only what M2 lists as lent or not emulated.
- `gb-headless --save-state-at <frame> <file>` on one run and `--state
  <file>` on a second process must print the same hashes from that frame
  on: the file, the envelope and a fresh core, with no garbage, which a
  separate process cannot pour in through the public API.
- Phase 11's first gate criterion is amended to say so (maintainer's
  decision, 2026-12-10).
- Amended when the code started (maintainer's decision, 2026-12-10, on
  the independent review of PR #158, S1): one cut run instead of two,
  scrambling with $A5, $00, $5A and $FF at successive cuts. $A5 and $5A
  flip every bit both ways but are both non-zero, so a forgotten flag that
  is set at every cut stays true; the reviewer measured a forgotten
  `apu.enabled` passing both on `cpu_instrs` and caught only by $00, and a
  forgotten `cpu.ime` passing $00 and caught by the others. The four
  together cover both, in one run less per ROM. The cuts seldom land
  inside an OAM DMA, a HALT or a STOP (none inside a DMA on any gate ROM,
  same review, S2), so the second step adds unit tests that cut at every
  M-cycle of one OAM DMA, of a HALT and its wake, and of a STOP and its
  wake.

### D23. The ROM lists and the held-out tests (Q7)

As proposed in Q7: the gate's round trip and cross-target hashes run on
dmg-acid2, Blargg `cpu_instrs`, `oam_bug/oam_bug.gb` and `dmg_sound`
combined, little-things-gb `tellinglys` with its input script, Mooneye
`intr_2_mode0_timing_sprites`, `oam_dma_restart`,
`mbc1/multicart_rom_8Mb` and one `mbc5` ROM, CasualPokePlayer
`latch-rtc-test`, one docboy `mbc/huc3` ROM and c-sp `mbc3-tester`, with
unit tests for the MBC2, MMM01, M161 and HuC1 states. Held out: docboy
`cpu/interactive/stop_joypad*`, Mooneye `halt_ime1_timing2-GS`, Blargg
`mem_timing-2`, and the local Zelda: Link's Awakening, Pokémon Gold,
Pocket Family GB and Pokémon Card GB, round trip in `gb-romtest`,
skipped in CI (maintainer's decision, 2026-12-10).

### D24. The frontend's indicative figure becomes 6,500

The SDL3 frontend had 5,045 lines when phase 9 closed, over the 5,000 set
then. Its indicative figure becomes 6,500, room for this phase's ten
slots, hotkeys, menu entries and `gb-headless --state`; it stays
indicative (`AGENTS.md`). Phase 9's dossier, the roadmap and `AGENTS.md`
are corrected to say so (maintainer's decision, 2026-12-10).

## Held-out run

D23's ten round trips, run once at closing with `GB_RUN_HELD_OUT=ON`
(`tests/roms/state.cmake`), 2026-12-11, on `main` at `6a63ec3`: each
state saved after every 7,919th instruction and loaded into the core
filled with $A5, $00, $5A and $FF at successive cuts, against the run that
is never cut.

| Test | Where | Result |
|---|---|---|
| docboy `stop_joypad0_interrupt0`, `_1`, `stop_joypad1_interrupt0`, `_1` | cloud and the maintainer's Mac | pass |
| Mooneye `halt_ime1_timing2-GS` | cloud and Mac | pass |
| Blargg `mem_timing-2` | cloud and Mac | pass |
| Zelda: Link's Awakening, 6,500 frames | Mac (local ROM) | pass |
| Pokémon Gold, 10,000 frames, with its script | Mac | pass |
| Pocket Family GB, 3,500 frames | Mac | pass |
| Pokémon Card GB, 6,000 frames | Mac | pass |

Ten of ten pass on the first run: STOP and its wake by a held button,
HALT's timing and the MBC3 and HuC1 and HuC3 boards in play survive a
state at every cut. None was debugged before.

## Closing review

Every mechanism and decision of this dossier against the code,
2026-12-11:

| Item | Where | State |
|---|---|---|
| M1, what a state holds | `src/core/state.c`, one walk per unit (D7) | every emulated field; `test_state` checks that each is stored by a load and written back by a save (S1 of PR #159) |
| M2, what it leaves out | `state.c`; `tests/harness/scramble.c` | ROM, framebuffer, callbacks, debug masks and boot ROM bytes left out; `test_boot_rom` |
| M3, encoding | `state.c` writer and reader | little-endian byte by byte; `STATE_SHA256` of twelve ROMs equal on all seven CI targets |
| M4, validation before any write | `state.c`, two passes of one reader | a refused load leaves the core untouched (`test_refuses_*`, `test_flipped_and_truncated`) |
| M5, ranges (D21) | `state.c` | indices, counts and the PPU's relations refused out of range; owed counts must be 0 |
| M6, the clock on load (D5) | `state.c` | `test_rtc_restored_as_saved`; the `.sav` keeps phase 7's elapsed time |
| M7, the frontend's side (D19) | `gbf_loop_load_state()`, `src/frontends/sdl3/loop/loop.c` | the rewind's protocol, `gb_mixer_value()`, `gb_motor_line()`; `test_frontend_loop` |
| M8, the envelope (D18) | `src/persist/codec.c`, `sha256.c` | `GBSF`, version 1, ROM SHA-256, length; `test_persist_state` |
| D6, the frontend | `src/frontends/sdl3/sdl/slots.c`, `config.c`, `menu.c`; `headless.c` | ten slots, twenty remappable actions, two menu pages; `gb-headless --save-state-at`/`--state` |
| D20, boot ROM mapped | `state.c` | refused without a boot ROM (`test_boot_rom`) |
| D22, round trip | `cmake/GbStateTest.cmake`, `tests/cmake/compare_state.cmake` | twelve gate ROMs in `gb-romtest`, five across two headless processes |

Open questions: Q1–Q7 are decided (D17–D23). None is deferred. Sizes:
`state.c` 571 of 600, the persistence codecs 220 of 300, the persistence
files 266 of 300; the SDL3 frontend 5,446 lines against its indicative
6,500. The fourth gate criterion, the slots checked on the maintainer's
machine, passed every line of the checklist on 2026-12-11, the `.sav`
following a loaded state and the RTC restored as saved among them.

## Proposed amendments to the roadmap

- Phase 11's first gate criterion: "loading into a core filled with a
  garbage pattern" applies to `gb-romtest`; the headless mode loads its
  state file into a fresh process (D22, applied by this change).
- Phase 9's closing table: the frontend measured 5,045 lines when phase 9
  closed (PR #144), not 4,674, which was its size at PR #128. Applied
  after this dossier, with the new figure of D24.

## Decision log

| # | Decision | Taken |
|---|---|---|
| D1–D6 | From the pre-research notes | Maintainer, 2026-12-10 (PR #133) |
| D7–D16 | Proposed by this dossier | Maintainer, 2026-12-10, one at a time, as written |
| D17 | Q1: three calls and `GB_ERR_BAD_STATE` | Maintainer, 2026-12-10 |
| D18 | Q2: the ROM's SHA-256 in the envelope | Maintainer, 2026-12-10 |
| D19 | Q3: mixer values and motor line by inspection | Maintainer, 2026-12-10 |
| D20 | Q4: boot ROM mapped needs a boot ROM | Maintainer, 2026-12-10 |
| D21 | Q5: out-of-range values refused before any write | Maintainer, 2026-12-10 |
| D22 | Q6: chained cuts into a scrambled core; four patterns in one run | Maintainer, 2026-12-10 (amended the same day, PR #158 review) |
| D23 | Q7: the ROM lists and the held-out tests | Maintainer, 2026-12-10 |
| D24 | The frontend's indicative figure becomes 6,500 | Maintainer, 2026-12-10 |
| — | Phase 11 closed: every gate criterion met, the slots checked on the maintainer's machine; phase 12 active; the ten held-out tests carry the gate label | Maintainer, 2026-12-11 |
