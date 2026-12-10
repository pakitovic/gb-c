# Phase 11 pre-research notes: save states

Notes from the refinement that moved save states ahead of the link-port
phases (2026-12-10). They seed the phase 11 dossier, which absorbs and
replaces this file (`AGENTS.md`, phase cycle). Measured on `main` at
`aece694`; SameBoy read at `ea667ad7`, the commit `tools/sameboy-compare`
pins (`Core/gb.h`, `Core/save_state.c`, `Core/timing.c`, `BESS.md`).

## Why now

Nothing in phases 12 to 23 needs save states, and nothing in them blocks
save states. Placing them early is the cheaper order: every later phase
(Game Link, CGB, SGB...) adds the state it introduces to the serialiser and
proves it in its own gate, instead of one late phase retrofitting a core
that by then holds every model. The new DMG mappers of phase 10 come
first, so their state is in `gb_cart` when the serialiser is written.

## What phase 9 already gives

- `gb_core_t` points nowhere inside itself; it points out to three lent
  things only: the ROM, the framebuffer and the callbacks
  (`docs/research/phase-9.md`, `gb_core_t` paragraph of the starting point).
- The rewind already settled the frontend's side of a restore: lending
  those three again, the output module's own timeline, the shadow of the
  mixer values, the rumble line, the layer mask and the joypad (phase-9.md,
  D18). A state loaded from a file follows the same protocol.
- The persistence codecs reserve the save-state envelope (header, version,
  ROM fingerprint), and the file level already writes atomically
  (`docs/research/persistence-layer.md`).

## Why the rewind's byte copy is not a save state

The rewind copies `gb_core_size()` bytes, valid only in the same running
binary. A file cannot be that copy:

1. Padding and type sizes change between LP64, ILP32 and LLP64, and byte
   order between the little- and big-endian CI targets.
2. Any later fix that adds a field changes the struct's layout.
3. The copy holds what a state must not: the boot ROM's 256 bytes
   (`core.h`, `boot_rom[]`), the debug masks, the lent pointers, and the
   whole 128 KiB of cartridge RAM where the cartridge has 8 KiB.

So the core needs a serialiser written field by field with explicit byte
order: about 230 fields in `core.h`, `cpu.h` and the units' headers today (68 in `gb_ppu`, 24
in `gb_apu`).

## SameBoy

- **Native format:** sections of its struct dumped as they are
  (`GB_SECTION`, `Core/gb.h:349-660`), with a magic number that also
  detects byte order and a version; a state of another version is refused
  (`Core/save_state.c:315`). It is not portable across byte order; gb-c's
  roadmap asks for that, so gb-c departs from SameBoy here on purpose.
- **What it leaves out:** the boot ROM and every pointer, in its `unsaved`
  section.
- **BESS** ("Best Effort Save State", `BESS.md`): a footer of tagged
  blocks (`CORE`, `MBC`, `RTC `, `HUC3`...) holding only what the hardware
  shows (registers, memory), so other versions and other emulators can load
  a state "well enough". Its `RTC ` block carries the Unix time of the
  save.
- **RTC:** in its synchronised mode the clock catches up with the host time
  after a load (`last_rtc_second`, `Core/timing.c:325-390`); in
  `GB_RTC_MODE_ACCURATE`, the mode gb-c follows, it does not.

## Risks and how they are met

| Risk | Answer |
|---|---|
| A new field nobody adds to the serialiser | A round-trip test in every phase's gate from phase 11 on (decision 3) |
| Old states stop loading after a timing fix | Strict version, refused (decision 2) |
| Different bytes on different targets | The same SHA-256 of a state on all seven CI targets |
| Two linked cores (phase 14) | Each core serialises its own; the cable's state, if any, is the frontend's |
| CGB, SGB | New sections; existing ones are not rewritten |
| Line budget | A file of its own with a row of its own (decision 4) |

## Decisions (maintainer, 2026-12-10)

1. **Placement.** Phase 11, right after the DMG mappers of phase 10.
2. **Compatibility.** Strict version: a state written by another version of
   the format is refused, as SameBoy's native format does. SameBoy's BESS
   footer is noted for the integrations phase (22), where libretro's
   `retro_serialize()` and exchange with other emulators matter.
3. **Forgotten fields.** Caught by a round-trip test, not by generating the
   structs from a field list (X-macros): save at a frame, load into a core
   filled with a garbage pattern, run on and compare frame and audio hashes
   with the run that was never cut. From phase 12 on every phase's gate
   includes it for the state it adds.
4. **Budget.** `src/core/state.c`, with a strict row of 600 lines in
   `AGENTS.md`. The envelope lives in the persistence codecs (53 of 300 at
   phase 9's close).
5. **RTC on load.** The clock comes back exactly as it was saved, as in
   SameBoy's accurate mode; loading the same state twice gives the same
   result. The `.sav` keeps advancing by the time elapsed, as phase 7 set.
6. **Frontend.** Ten slots per ROM next to its `.sav`, saved and loaded
   with remappable hotkeys and from the menu; `gb-headless` can start from
   a state file, so a test case can be replayed without playing up to it.
   The SDL3 frontend (4,674 of an indicative 5,000) may pass its figure,
   which is reported when the phase closes.

## Open questions for the dossier

- **The API:** names and contract of the size, save and load calls in
  `gb.h`; a failed load leaves the core untouched.
- **The ROM fingerprint:** BESS's `INFO` (title and global checksum) or a
  SHA-256 of the whole ROM.
- **The mixer shadow after a load from a file:** the frontend has no shadow
  of the values the core last reported (`apu->reported[]`,
  `src/core/apu.c:128-130`). Either the core exposes them, or the envelope
  carries the frontend's shadow.
- **A state saved while the boot ROM is mapped,** loaded into a core with
  no boot ROM loaded: refused, or run from the post-boot path.
- **Cartridge RAM:** saved at its header size, not at `GB_CART_RAM_MAX`.
- **Which ROMs** the round-trip and cross-target hash tests run, and the
  held-out list.
