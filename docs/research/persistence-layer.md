# Persistence layer — saves between the core and the frontends

**This is a design note, not a dossier decision.** The maintainer took the
decisions below on 2026-12-07, during phase 7, as research for phase 9
(SDL3 frontend). No code is written before phase 9; its dossier confirms
them when that phase starts.

Sources read: gb-cycle `fca4fb1f` (lessons only, `AGENTS.md`):
`crates/gb-persistence`, `crates/gb-desktop/src/save_session.rs`,
`crates/gb-desktop/src/frontend/runtime.rs`,
`crates/gb-cli/src/run/save_session.rs`, `crates/gb-core/src/cartridge.rs`.
SameBoy, mGBA, Gambatte and the libretro API from what their public APIs
are known to do (not re-read line by line for this note).

## What went wrong in gb-cycle

| Symptom | Where | Root cause |
|---|---|---|
| The persistence manager (`HardwarePersistenceManager`: flush policy, dirty flag, close) is used only by its own tests; the desktop and the CLI each built their own save session. | `hardware/persistence.rs` | The layer tried to own the save life cycle, which belongs to each frontend's loop and clock. |
| The code that advances the RTC by the time elapsed off-session exists three times (persistence, desktop, CLI). | same | Follows from the above. |
| Time has three owners: the core's RTC; the desktop's `HostRtcSync`, which feeds wall-clock ticks into the running core at 32,768 Hz; the storage backend's `current_unix_seconds()`, used to advance the RTC on load. | `runtime.rs`, `backend/contract.rs` | Nobody owned the time source. |
| The boundary is a Rust type, not bytes: the layer takes `&mut CartridgeSlot` and a 14-variant `PersistentCartState` enum (HuC3's carries its MCU's internal state), with `serde` inside the core. | `cartridge.rs` | Each mapper's layout is known on both sides. It cannot cross a C API, which is what hurt when the core was given one. |
| The layer mutates the core's state: it advances the RTC on the DTO, outside the core. | `apply_elapsed_seconds` | RTC rules (day carry, halt) live in two places. |
| The desktop clones and compares the whole persistent state every frame to know whether to save. | `flush_if_changed` | Cloning a rich type per frame, not the comparison itself, is the cost. |
| Own formats (`.gbsav` in CBOR as a fallback, `.sav` as primary, legacy files not auto-loaded, MBC2 exported packed as mGBA does). | `filesystem_store.rs`, `external_save/` | An own format before one was needed. |

About 3,180 lines without tests.

## How other emulators split it

| | `.sav` layout | Files | Time | Save states |
|---|---|---|---|---|
| SameBoy | Core (`GB_save_battery_to_buffer()`) | Frontends, with buffers | Core: host `time()` in sync mode, emulated clocks in `GB_RTC_MODE_ACCURATE` | Core, to a buffer |
| mGBA | Core | Core, through `VFile`, a virtual file the frontend supplies | `mRTCSource`, an interface the frontend supplies | Core, through `VFile` |
| Gambatte | Core | Core (opens files in its save directory) | Core (`time()`) | Core, to a file |
| libretro | Core exposes live memory: `RETRO_MEMORY_SAVE_RAM`, `RETRO_MEMORY_RTC` | Frontend (RetroArch), on close and on an autosave interval | Usually the core | `retro_serialize()`, to a buffer |

The common pattern: **the core knows the bytes; the frontend knows when and
where they are written.** None has an intermediate layer that owns the core.

## Where gb-c already stands

Phase 7 avoided three of gb-cycle's failures: the core alone knows the
`.sav` layout (`docs/research/phase-7.md`, D1) and advances the RTC by the
elapsed time itself (D3); the time enters as a `unix_time` parameter, so
there is one time source and the core reads no clock (`AGENTS.md`, rule 7);
the boundary is bytes (`gb_save_battery()`, `gb_load_battery()`).

## What is decided

1. **A library of its own from phase 9**, outside `src/core` and outside
   any frontend, in two levels:
   - *Codecs*: pure buffer-to-buffer functions in portable C17, with no
     I/O, no clock and no `malloc` (the caller supplies the memory):
     foreign save layouts such as mGBA's packed MBC2 RAM (ROADMAP, phase 9;
     maintainer's decision of 2026-12-07), and later the save-state
     envelope (header, version, ROM fingerprint) for phase 14. Tested in CI
     without SDL; usable by every frontend and by the tools.
   - *Files*: save names, reading, atomic writing (temporary file, then
     rename). Only for frontends with a file system (SDL3, homebrew).

   The layer never takes a `gb_core_t *` to change it: it handles bytes.
   It reads no clock: the time is passed in. When to save is the
   frontend's policy, since the frontend owns the loop and the clock.
2. **The frontend knows when to save by comparing copies.** It asks the
   core for the `.sav` now and then (about once a second) and compares it
   with the last one written: at most 128 KiB, a negligible cost. The core
   gets no change counter, as SameBoy has none; RetroArch's autosave works
   the same way.
3. **libretro's access to the live cartridge RAM waits for phase 21.**
   libretro wants a pointer to the live RAM, not a copy, and its RTC region
   has no standard layout; since the core reads no clock, the libretro core
   will keep its own RTC region and ask for the time. Adding the pointer
   later is additive and breaks nothing in phase 9.
4. **Two budget rows in `AGENTS.md`:** 300 lines for the codecs and 300 for
   the files, so neither files nor policy creep into the codecs, which is
   where gb-cycle's boundary broke.
