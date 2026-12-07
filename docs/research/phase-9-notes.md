# Phase 9 pre-research notes — SDL3 frontend

**This is not the phase 9 dossier.** These are notes gathered on 2026-12-07,
while refining phase 9 in `docs/ROADMAP.md`, during phase 8. Nothing here
has been reviewed as a decision except the list below. When phase 9 starts,
its research dossier `docs/research/phase-9.md` confirms each point against
its source, absorbs what holds, and this file is deleted (git history keeps
it).

Sources read: SameBoy `f94e607` (`SDL/main.c`, `SDL/audio.c`,
`Core/rewind.c`, `Core/timing.c`); gb-cycle `fca4fb1f` (lessons only,
`AGENTS.md`): `crates/gb-desktop` (`frontend/runtime.rs`,
`frontend/timing.rs`), `crates/gb-core/src/rewind.rs` and the history of
its PRs #52, #89, #91, #120, #139; gb-c's own notes
`docs/research/debug-layers.md`, `docs/research/persistence-layer.md` and
`docs/research/phase-8.md` (D13, D27, D28); the gb-cycle layers report of
2026-12-03.

## Decisions

Maintainer's decisions, 2026-12-03 to 2026-12-07: 1–4 before this
refinement, 5–13 while refining the roadmap (questions Q1–Q8 and the
basic options). The dossier records them in its decision log:

1. The SDL3 frontend is for day-to-day use, with rewind and fast forward
   (ROADMAP, 2026-12-03).
2. The debug switches land in phase 9, core and UI together: BG, window
   and object layers, masked as a pixel leaves the FIFO, with a debug-only
   window flag per FIFO load; and a mute switch per audio channel at the
   mix, as SameBoy's `GB_set_channel_muted()`. Neither changes emulated
   state or timing (`docs/research/debug-layers.md`; 2026-12-03 and
   2026-12-06).
3. The persistence layer is a library of its own from phase 9, outside the
   core and the frontends, in two levels (codecs, files), with 300 lines
   each; the frontend decides when to save by comparing copies of the
   `.sav`; foreign save layouts, such as mGBA's packed MBC2 RAM, are
   converted there, never in the core (`docs/research/persistence-layer.md`;
   2026-12-07).
4. Audio reaches the frontend through phase 8's output module, `src/audio/`
   with `include/gb/gb_audio.h`: high-pass filter, DAC fade and resampling
   in integer arithmetic, outside the emulated state (`docs/research/
   phase-8.md`, D13, D27, D28).
5. Rewind is built in phase 9 on an in-process snapshot: the frontend
   copies `gb_core_t` into memory it owns, storing frames as differences
   from the previous one, as SameBoy's `Core/rewind.c` does. A snapshot is
   valid only in the same running binary with the same ROM, framebuffer and
   callbacks, and is never written to disk; portable save states stay in
   phase 14, which may later rebuild rewind on them (2026-12-07, Q1).
6. The audio device paces the loop: the frontend runs the core until the
   audio queue holds its target latency and presents the last complete
   frame, so sound never breaks and a frame is repeated or skipped about
   every four seconds on a 60 Hz display. Fast forward runs the core
   unthrottled and thins the audio, as SameBoy does. Vsync with dynamic
   rate control (RetroArch's way) may come later as an option
   (2026-12-07, Q2).
7. The user interface is a simple menu drawn over the picture inside the
   SDL3 window, driven by keyboard or gamepad (up, down, confirm, cancel),
   as gb-cycle's desktop frontend has (`crates/gb-desktop/src/menu.rs`,
   lessons only) and SameBoy's SDL frontend (`SDL/gui.c`, with its bitmap
   font in `SDL/font.c`); with SDL3's native file dialog to open a ROM,
   hotkeys with brief on-screen text, and a plain settings file. Not Dear
   ImGui, which would bring C++ into a C project. SameBoy is under the
   Expat licence, but its code is read and rewritten, not copied
   (`AGENTS.md`, oracles); the font's origin and licence are settled in the
   dossier. First decided as hotkeys only, then amended the same evening
   after comparing with gb-cycle's daily use (2026-12-07, Q3 and its
   amendment).
8. The gate is judged by a headless mode of the frontend, run in CI: the
   same loop with no window and no audio device, fed by an input script,
   whose frame and audio hashes match `gb-romtest` on the same ROM; a
   rewind test (run, rewind, replay the same input) that must give the
   same hashes; unit tests for the persistence codecs and for the debug
   switches (a hidden layer or a muted channel changes no timing or
   emulated state). Day-to-day use is checked on the maintainer's machine
   against a written checklist (2026-12-07, Q4).
9. The SDL3 frontend, `src/frontends/sdl3/`, has a budget of 3,000 lines
   without tests, a row of its own in `AGENTS.md`: the loop, keyboard and
   gamepad input, video, audio through `src/audio/`, rewind with
   differences, on-screen text with its font, settings and the headless
   mode in about 2,000 (SameBoy's SDL frontend without its menu, debugger
   console and shaders is about 1,650 lines), and about 1,000 for the menu
   of decision 7, well under gb-cycle's 3,633-line `menu.rs`. The debug
   switches inside the core count in the PPU and APU rows (2026-12-07, Q5,
   raised from 2,000 with decision 7's amendment).
10. The layer and channel switches are always compiled in, applied with no
    branch in the hot loop: a pixel leaving the FIFO is ANDed with its
    layer's mask (3 or 0) and a channel's level with its own (15 or 0), so
    `AGENTS.md`'s rule (precision configurable at compile time, never an
    `if` in the hot loop) holds and every build has them; their cost is
    measured in phase 22. The proposed API, settled in the dossier: one
    mask of hidden layers and one of muted channels (2026-12-07, Q6).
11. Picture: integer scaling with no filter, SameBoy's four DMG palettes
    (`GB_PALETTE_GREY`, `_DMG`, `_MGB`, `_GBL`, `Core/gb.h`) and simple
    frame blending, the average with the previous frame as SameBoy's
    `GB_FRAME_BLENDING_MODE_SIMPLE` (`SDL/shader.h`), which smooths the
    flicker games use for transparency. No LCD shaders (2026-12-07, Q7).
12. The frontend splits in two: a loop with no SDL (pacing against an
    abstract audio queue, rewind, input script, headless mode), built and
    tested on all seven CI targets, big-endian and ILP32 included; and a
    thin SDL3 layer (window, audio device, gamepad, file dialog), built on
    the native Linux, macOS and Windows jobs against an SDL3 release pinned
    by commit and SHA-256 and cached outside the repository, as the
    project's other assets are (2026-12-07, Q8).
13. The basic options, checked against gb-cycle's desktop settings
    (`crates/gb-desktop/src/config.rs`, `menu.rs`; lessons only), leaving
    out what later phases bring (save states, link, printer, camera,
    infrared, other models):
    - Hotkeys: pause, reset, rewind, fast forward, fullscreen, a
      screenshot to PNG, saving the `.sav` now, and the layer and channel
      switches; all remappable.
    - Picture: window scale and fullscreen, beside decision 11.
    - Sound: master volume and mute.
    - Input: keyboard and gamepad bindings remappable in the settings
      file and the menu; directions from the D-pad, the left stick or
      both; rumble off, weak or strong.
    - Fast forward: a speed cap (x2, x4 or none). Rewind: seconds of
      history and a memory cap.
    - Boot ROM: its folder, a SHA-256 check (off, warn or strict), and
      starting through it or in the post-boot state.
    - Saves: their folder (beside the ROM or a chosen one); the policy of
      the persistence note decides when they are written.
    - Recent ROMs, in the menu.

    Left out: the performance HUD (phase 22), audio recording (phase 8's
    bench already writes PCM), vsync (decision 6) and a linear filter
    (integer scaling). Foreign save layouts are imported and exported
    through the persistence codecs (2026-12-07).

## Where gb-c stands

- The core has no frontend and no self-sync: it never paces itself against
  wall-clock time (`AGENTS.md`, rule 7; ROADMAP, phase 0). The frontend
  drives emulated time with `gb_run_frame()` or `gb_step()` and must pace
  itself. SameBoy's core paces itself (`GB_timing_sync_turbo()`,
  `Core/timing.c`), so its SDL loop is not a model for this part.
- The public API already has what a player needs: the framebuffer
  (`gb_set_framebuffer()`, 2-bit shades in `gb_pixel`), the joypad
  (`gb_set_joypad()`), the `vblank`, `audio` and `rumble` callbacks, the
  `.sav` (`gb_save_battery()`, `gb_load_battery()`, with the Unix time
  passed in) and the boot ROM (`gb_load_boot_rom()`; without one the core
  starts in the post-boot state, `docs/research/phase-3.md`, D6).
- `gb_core_t` is one flat block the frontend allocates: 148,400 bytes on
  x86-64 at `f33a0b6`, 128 KiB of it cartridge RAM. Its only pointers are
  the ROM the frontend lends, the framebuffer and the callbacks with their
  `user` pointer.
- There are no save states: they are phase 14 ("the whole core state
  serialised byte by byte, independent of endianness and data model").

## Rewind and fast forward

- **SameBoy** builds rewind inside the core on its save states
  (`Core/rewind.c`): a key state every 255 frames
  (`GB_REWIND_FRAMES_PER_KEY`) and, between keys, each frame as a
  difference from the previous one, run-length compressed; the length is
  set in seconds (`GB_set_rewind_length()`). Fast forward is the core's
  turbo mode, with audio thinned (`SDL/main.c`, `gb_audio_callback()`).
- **gb-cycle** (lessons only) built rewind on its save states too, in the
  same PR that finished them (#89, its "phase 8"), with full snapshots
  bounded by a memory cap (64–512 MiB options), subframe captures and
  speed multipliers. Its fast forward first shipped with optimisation
  paths that were removed in the same PR (#91).
- **The tension in gb-c:** rewind needs the state kept and restored, and
  portable save states are phase 14. Decision 5 settles it with an
  in-process snapshot, valid only in the same running binary and never
  written to disk; moving rewind to phase 14 was the alternative.

## Pacing

- With no self-sync, the frontend owns the clock. gb-cycle's pacer slept to
  a frame deadline and corrected it from the audio queue's length
  (`frontend/timing.rs`, `FramePacer`, PR #52), and needed further fixes
  (#120); it also fed wall-clock ticks into the cartridge RTC
  (`HostRtcSync`, #139), which phase 7 forbids: the RTC counts emulated
  clocks and the time elapsed off-session enters only through the `.sav`
  (`docs/research/phase-7.md`).
- The choice was which clock is the master: the audio device, the
  display's vsync (one frame per refresh, resampling the audio to absorb
  the 59.73 Hz against 60 Hz drift) or a timer. Decision 6 takes the audio
  device.

## Size

gb-cycle's desktop frontend is 52,357 lines of Rust with tests
(`crates/gb-desktop`), with menus, settings migrations, recent files,
profilers and HUDs, link sessions, camera and printer; about thirty of its
PRs are frontend fixes. Hence decision 9's budget.

## To settle in the dossier

- The public API of the debug switches (decision 10): names, the layer and
  channel bit values, and whether the layer mask reaches the ICD pixel
  output (`docs/research/debug-layers.md`).
- The rewind buffer (decision 5): its length in seconds, how often a full
  key frame is stored, the difference encoding (SameBoy's run-length of
  equal bytes), and a memory cap.
- The audio queue's target latency (decision 6) and how fast forward thins
  the audio.
- The input script format shared with `gb-romtest` (phase 6, D12) for the
  headless mode, and which ROMs the gate's hash comparison runs.
- The on-screen font's origin and licence (decision 7).
- The `.sav` policy (persistence note, decision 2): comparison interval,
  saving on exit and on ROM change, and the Unix time passed to
  `gb_load_battery()`.
- Rumble through SDL3's gamepad API: how the motor pulses of
  `gb_callbacks.rumble` become a strength.
- The boot ROM: a path from the settings, or the post-boot start when none
  is given.
- The SDL3 release to pin and how CI fetches it on each native job.
- mGBA's packed MBC2 codec: its tests, with the gb-cycle saves on the
  maintainer's machine as local fixtures (`docs/research/persistence-
  layer.md`).
