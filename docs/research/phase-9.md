# Phase 9 research dossier — SDL3 frontend

This is the phase 9 dossier required by the phase cycle in `AGENTS.md`. It is
written before any phase 9 code and reviewed by the maintainer first. It
lists the parts in scope, how SameBoy builds each of them and where gb-c
must differ, the pitfalls gb-cycle hit, what was measured on the current
core, the test lists, and the decisions proposed to the maintainer
(D-numbers, decision log at the end). It absorbs and replaces the
pre-research notes `docs/research/phase-9-notes.md` (2026-12-07), which this
change deletes; every note was checked against its source and is either
confirmed below or corrected. Their decisions 1–13 keep their numbers as
D1–D13.

**Status: reviewed, 2026-12-09; closing review and held-out run done
2026-12-09, the maintainer's checklist passed 2026-12-10. Phase 9 closed
by the maintainer, 2026-12-10.** D1–D13 were taken by the maintainer
while the roadmap was refined (PRs #100, #106, #107). D14–D27 were accepted
at the review, one by one; D13 and D22 were amended there (no hotkey saves
the `.sav`). Q1–Q5 were put to the maintainer one at a time and are decided
(D28–D32). Development can start with D27's first step.

**Closing, 2026-12-09.** D27's eight building steps are merged (PRs #119
to #127). The closing review, the held-out run and the maintainer's
checklist are recorded at the end ("Closing review", "Held-out run",
"The maintainer's checklist").

Phase 9 is the first phase with no hardware mechanism to model. Its subject
is the host side: a player for day-to-day use that drives the core, the
debug switches that hide layers and mute channels, and the first library of
the persistence layer. The anti-hack rules still bind the two places where
phase 9 touches emulation: a debug switch must change no emulated state and
no timing (D2, D10), and the frontend must never feed host time into the
running core (`AGENTS.md`, rule 7; `docs/research/phase-7.md`, D3).

Metaphor: the core is a sealed music box. It plays exactly the same tune
every time it is wound, and it has no idea what time it is. The frontend is
the person holding it: it winds it (runs frames), listens to it through a
speaker (the audio device, which also sets the pace), looks at its little
window through a magnifying glass (integer scaling, palettes, blending), and
can take a photograph of the whole box at any moment (the rewind snapshot)
to put it back exactly as it was. The debug switches are coloured filters
on the glass and a mute on the speaker: they change what you see and hear,
never what the box does inside.

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `SDL/main.c` (vblank `:725-786`, rumble `:788-795`, audio callback `:820-848`, main loop `:1265-1300`), `SDL/audio/sdl.c`, `SDL/configuration.c`, `SDL/font.c`, `SDL/gui.c` (menu, skimmed), `Shaders/MasterShader.fsh` (frame blending `:40-80`), `Core/rewind.c` (all), `Core/gb.c` (`GB_run()` `:1210-1225`), `Core/display.c` (palettes `:8-40`, LCD-off colour `:221-247`, `:1720-1732`, layer flags `:680`, `:725-758`), `Core/apu.c` (`update_sample()` `:205-265`, `GB_set_channel_muted()` `:2705`), `Core/rumble.c`, `Core/timing.c:540` |
| SDL | 3.4.22, tag `release-3.4.22`, commit `4efb4a0d95e8187a77f2574d197e6843e483c5bf` (2026-11-30), the newest 3.x release on 2026-12-09 | `include/SDL3/SDL_audio.h` (audio streams, `SDL_GetAudioStreamQueued()`), `SDL_render.h` (`SDL_SetRenderLogicalPresentation()`, integer scaling, `SDL_RenderDebugText()`), `SDL_gamepad.h` (`SDL_RumbleGamepad()`), `SDL_dialog.h` (`SDL_ShowOpenFileDialog()`), `SDL_surface.h` (`SDL_SavePNG()`), `SDL_filesystem.h` (`SDL_GetPrefPath()`), `SDL_time.h` (`SDL_GetCurrentTime()`), `src/render/SDL_render_debug_font.h`, `LICENSE.txt` (zlib) |
| gb-cycle | `fca4fb1f` | `crates/gb-desktop` (`frontend/runtime.rs`, `frontend/timing.rs`, `menu.rs`, `config.rs`, `save_session.rs`), `crates/gb-core/src/rewind.rs`, PRs #52, #89, #91, #120, #139 (lessons only, `AGENTS.md`; read for the notes on 2026-12-07, not re-read) |
| gb-c | `a3cb2e8` (main, phase 8 closed) | `include/gb/gb.h`, `include/gb/gb_audio.h`, `src/core/core.h`, `src/core/ppu.c` (`output_pixel()`, `end_frame()`), `src/core/apu.c` (`report()`), `src/audio/audio.c`, `tools/gb-romtest/` (`main.c`, `script.h`), `docs/research/debug-layers.md`, `docs/research/persistence-layer.md` |

Measurements were taken on the cloud container at `a3cb2e8`; nothing in
this dossier needs a commercial ROM.

## Where gb-c stands

- **No frontend.** `src/frontends/` does not exist. The test benches
  (`gb-romtest`, `tools/sameboy-compare`) are the only programs that run the
  core.
- **The core never paces itself.** The frontend drives emulated time with
  `gb_run_frame()` or `gb_step()`, which return the clocks they ran
  (`include/gb/gb.h`). SameBoy's core paces itself (`GB_timing_sync()`,
  turbo and rewind inside `GB_run()`), so its SDL loop is a model for what a
  player does, not for how it keeps time.
- **The API already has what a player needs:** the framebuffer of raw
  2-bit shades (`gb_set_framebuffer()`), the joypad (`gb_set_joypad()`), the
  `vblank`, `audio` and `rumble` callbacks, the `.sav` with the Unix time
  passed in (`gb_save_battery()`, `gb_load_battery()`), and the boot ROM
  (`gb_load_boot_rom()`; without one the core starts in the post-boot state,
  `docs/research/phase-3.md`, D6).
- **`gb_core_t` is 148,552 bytes on x86-64** (measured with `gb_core_size()`
  at `a3cb2e8`; the notes' 148,400 was taken at `f33a0b6`), 128 KiB of it
  cartridge RAM. It holds exactly three things that point outside it: the
  ROM the frontend lends (`core.h:74`), the framebuffer (`core.h:558`) and
  the callbacks with their `user` pointer. Nothing in it points into
  itself, so a byte copy of it is a complete snapshot as long as those three
  are lent again after a restore (D18).
- **The audio stream is relative to the core's own copies.** The core
  reports a mixer value only when it differs from the copy it keeps
  (`apu->reported[]`, `src/core/apu.c:123-131`), and that copy lives in
  `gb_core_t`, so it is saved and restored with a snapshot. The output
  module keeps its own copies and a clock that only moves forward: a change
  or an advance to a clock before the last one counts as that one
  (`include/gb/gb_audio.h`). A restore moves the core's clock back, so the
  frontend must keep the output module on a timeline of its own (D18).
- **No hashes in the bench.** `gb-romtest` judges with its detectors; it
  prints no hash of frames or audio, which the gate's first two criteria
  compare (D20).
- **No debug switches.** `src/core/ppu.c` writes the framebuffer in
  `output_pixel()` (`:829-841`) with no layer mask; the window fetcher keeps
  the property the window flag needs (`docs/research/debug-layers.md`,
  point 3). The four channel levels reach the mix in the output module,
  `src/audio/audio.c`, not in the core (`gb_audio_change()`).
- **Line budgets:** SDL3 frontend 3,000, persistence codecs 300, persistence
  files 300 (`AGENTS.md`). The PPU is at 1,569 of 4,000 and the output module
  at 347 of 600 (phase 8 closing count).

## Parts in scope

### P1. The loop with no SDL

The frontend's heart is a loop that knows nothing about SDL (D12): it owns
the core, the output module, the rewind buffer and the input script, and
talks to the host through a small interface (an audio queue it can measure
and fill, a picture sink, a clock for the `.sav`). The SDL3 layer is one
implementation of that interface; the headless mode is another, with a
queue that is never full and a sink that hashes.

SameBoy has no such split: `SDL/main.c` calls SDL directly from its vblank
callback, and the core's `GB_run()` paces itself. gb-cycle's desktop crate
mixed its runtime with `winit` and `cpal` and needed a separate CLI session
for headless runs, with its own copy of the save logic (lessons only,
`docs/research/persistence-layer.md`).

### P2. Pacing by the audio device (D6)

The loop runs whole frames while the audio queue holds less than its target
and presents the last complete frame. SameBoy's numbers: it opens the device
at 96 kHz (48 kHz on Windows' WASAPI and some Linux drivers) with a
512-sample buffer (`SDL/audio/sdl.c:5-97`), and drops samples once the
queue holds more than one eighth of a second (`SDL/main.c:838`, "Maximum lag
of 0.125s").

SDL3 replaces SDL2's queue functions with audio streams:
`SDL_OpenAudioDeviceStream()` opens a device with a stream bound to it,
`SDL_PutAudioStreamData()` appends samples and
`SDL_GetAudioStreamQueued()` reports how many bytes wait. The stream also
converts the rate when the device runs at another one, so the output module
can resample to a fixed rate (D19).

Fast forward (D6): SameBoy runs its core in turbo mode and thins the audio
by playing chunks at normal pitch and dropping the rest: of every
eighth-second block of samples it keeps the first `1 / speed` share (with a
cap) or the first half (uncapped), and still drops anything past the
eighth-second queue (`SDL/main.c:820-845`). The loop does the same with its
own counter, so fast forward sounds like the game played in short bursts,
not like a chipmunk.

### P3. Rewind (D5)

SameBoy builds rewind in the core on its save states (`Core/rewind.c`). Read
line by line for this dossier, it differs from the notes in one point:

- **A frame is stored as a difference from its key frame, not from the
  previous frame.** `GB_rewind_push()` saves a full state as the key, then,
  for each following frame of the sequence, saves the state and stores
  `state_compress(key_state, save_state)`: a run-length code of the bytes
  equal to the key (a 16-bit count) alternating with runs of bytes that
  differ (a 16-bit count and the bytes). A sequence holds the key and up to
  `GB_REWIND_FRAMES_PER_KEY` (255, `Core/gb.h:49`) differences; the buffer
  is a ring of `ceil(seconds × frames per second / 255)` sequences
  (`GB_set_rewind_length()`). So any frame is rebuilt from its key in one
  step, never by replaying a chain; the cost is that a difference grows as
  the game drifts from its key, which on a Game Boy (VRAM, WRAM, OAM and a
  mostly idle cartridge RAM) stays small. The notes and the roadmap say
  "differences from the previous one": that wording is corrected in Q4.
- **When:** one push per frame, at VBlank, inside `GB_run()`
  (`Core/gb.c:1217-1222`), and one at reset (`:1799`).
- **How fast it goes back:** the SDL loop pops two states and runs one
  frame for each frame it shows (three pops with fast forward held), so
  rewinding plays the game backwards at normal speed, with picture and
  sound of each frame played forwards (`SDL/main.c:1276-1290`). When the
  buffer is empty it pauses.
- **Length:** 120 seconds by default (`SDL/configuration.c:45`).
- The compressor relies on GNU C and on unaligned 16-bit stores
  (`__attribute__((packed))`, `typeof`), and on `malloc`/`realloc`: it is
  read and rewritten in portable C, with the counts written byte by byte in
  little-endian order and memory from a pool the frontend allocates once
  (`AGENTS.md`, rules 1, 4; D18).

gb-cycle (lessons only) stored full snapshots under a memory cap and added
subframe captures and speed multipliers in the PR that finished its save
states (#89); the difference encoding is what keeps gb-c's buffer small.

### P4. The picture (D11)

- **Palettes.** SameBoy's four DMG palettes (`Core/display.c:8-11`) have
  **five** colours each, not four: entries 0–3 are the shades from darkest
  to lightest, and entry 4 is the colour of an LCD that is turned off,
  slightly lighter than shade 0 on the green palettes (`GB_PALETTE_DMG`:
  `C6DE8C` for white, `D2E6A6` for off; `GB_PALETTE_GREY` repeats `FFFFFF`).
  SameBoy fills the screen with entry 4 while the LCD is off or on its
  first frame after turning on, and with shade 0 (entry 3 of the table,
  BGP's white) while the PPU is stopped with the LCD on (`:221-247`). Its
  mode 3 abort (`display9`, `:1717-1732`) would pad a line with entry 4,
  but a DMG line reaches it with every column drawn: the jump at `:2126`
  comes after the desync loop (`:2061-2073`) has filled the line (amended
  at the review of the second step of D27).
  gb-c's `gb_pixel` carries only the shade, 0–3, and its blank frames are
  shade 0 (`end_frame()`, `src/core/ppu.c:1020`), so a frontend cannot pick
  entry 4. Whether the core should say so is Q2.
- **Integer scaling with no filter:** SDL3's renderer does it with
  `SDL_SetRenderLogicalPresentation(..., SDL_LOGICAL_PRESENTATION_INTEGER_SCALE)`
  and `SDL_SCALEMODE_NEAREST` on a 160×144 streaming texture, with no
  shader.
- **Frame blending, simple mode:** SameBoy's shader mixes the current and
  the previous frame half and half **in linear light** (`pow(colour, 2.2)`,
  mix with ratio 0.5, then `pow(..., 1 / 2.2)`; `Shaders/MasterShader.fsh`,
  `GAMMA`, `SIMPLE`). With five colours per palette there are only 25 pairs
  (previous, current), so the blend is a 25-entry table of colours
  computed when the palette is chosen, and per pixel a table lookup: exact
  to SameBoy's formula, integer in the per-frame path (D25).
- **Screenshot:** SDL 3.4 writes PNG itself (`SDL_SavePNG()`), so the
  frontend needs no encoder of its own. The screenshot is the 160×144
  picture as shown (palette and blending applied), not the scaled window.

### P5. Input

- Keyboard and gamepad, both remappable (D13). SDL3's gamepad API
  (`SDL_Gamepad`) maps controllers to a standard layout; directions from
  the D-pad, the left stick or both (D13). Opposite directions pressed
  together are passed to the core as they are: the DMG's matrix reads them,
  and phase 6 models it (`docs/research/phase-6.md`); a "no opposite
  directions" filter would be a frontend option, not core behaviour, and is
  not in D13's list.
- The input reaches the core once per frame, before the frame runs, with
  `gb_set_joypad()`; the input script lands at instruction boundaries, as
  in `gb-romtest` (D20).

### P6. Rumble

The core reports each change of the motor line with its clock
(`gb_callbacks.rumble`; `docs/research/phase-7.md`, D9, D16). SameBoy
averages the line inside its core: it counts clocks on and off
(`Core/timing.c:540`) and, at each VBlank, reports the share of clocks on
as an amplitude from 0 to 1 (`GB_handle_rumble()`, `Core/rumble.c`); its
SDL frontend plays it with `SDL_HapticRumblePlay(amp, 250)` after a
strength curve (`SDL/main.c:788-795`). gb-c does the same average in the
frontend (the core reports edges, D16) and plays it with SDL3's
`SDL_RumbleGamepad()` (D24). SameBoy's "rumble for all games", which
guesses a strength from CH1's sweep and CH4, is not taken: it reads APU
internals, and D13 lists only off, weak and strong.

### P7. The `.sav` and the RTC across sessions

The policy of the persistence note (decision 2, D3 here): the frontend asks
the core for the `.sav` about once a second and writes it when it differs
from the last one written. SameBoy checks every 15 frames, and writes when
the core's dirty flag was set at the previous check and is clear now, so a
burst of writes is saved once it ends (`SDL/main.c:773-783`). gb-c has no
dirty flag (persistence note, decision 2), so a copy comparison stands for
it. The Unix time passed to `gb_save_battery()` and `gb_load_battery()`
comes from `SDL_GetCurrentTime()` (nanoseconds since 1970, divided down),
read only at those calls; the running core never sees it (D23).

### P8. The menu, on-screen text and settings (D7, D13)

SameBoy draws its menu in software into the frame (`SDL/gui.c`, 3,061
lines) with a 6×8 bitmap font of its own (`SDL/font.c`, 1,176 lines of
glyph data; Expat licence). SDL 3.2 and later have a built-in 8×8 font,
`SDL_RenderDebugText()`, drawn by the renderer at any scale: its glyphs are
IBM's public-domain VGA font as packaged by Marcel Sondaar
(`src/render/SDL_render_debug_font.h`), shipped under SDL's zlib licence,
ASCII only. It settles the font's origin and licence with no glyph table
in the repository (Q3).

The settings file is plain `key = value` lines in SDL's per-user folder
(`SDL_GetPrefPath()`), read at start and written when an option changes;
unknown keys are kept, so a newer build's options survive an older one
(gb-cycle needed settings migrations, lessons only).

### P9. The debug switches (D2, D10)

- **Layers, in the core.** `docs/research/debug-layers.md` holds the model,
  confirmed here against SameBoy: the flags are read when a pixel is popped
  (`Core/display.c:680` for objects, `:725-729` for the background, which
  feeds an empty FIFO item and then applies `BGP`), and the ICD pixel is
  taken after the mask (`:755-758`), so a hidden layer also disappears from
  the SGB's picture. gb-c's point is `output_pixel()`: the BG colour is
  ANDed with the mask of the layer its FIFO load came from (BG or window,
  through the debug-only window flag), and the object pixel with the object
  mask, before the existing priority test. With all layers shown the masks
  are 3 and the result is bit for bit today's.
- **Channels, in the output module.** SameBoy's mute lives in its output
  stage, not in the APU: `GB_set_channel_muted()` sets
  `gb->apu_output.channel_muted[]`, read only in `update_sample()`, which
  zeroes the channel's stereo sample on its way to the band-limited mixer
  (`Core/apu.c:222-224`, `:258-260`); the APU's own state, including the
  stored `gb->apu.samples`, is untouched. gb-c split that output stage out
  in phase 8 (`docs/research/phase-8.md`, D20, D28): the core reports the
  channel levels and the output module mixes them. So the faithful place
  for gb-c's mute is the output module, where the core does not even know
  it exists (Q1).

## How SameBoy's SDL frontend is built

`SDL/main.c` (1,647 lines) holds the main loop, events, hotkeys, the vblank
callback (blending, on-screen text, screenshot, battery saving), rumble and
the audio callback; `SDL/gui.c` (3,061) the menu and its options;
`SDL/console.c` (1,082) the debugger console; `SDL/shader.c` (206) and
`Shaders/` the OpenGL path; `SDL/audio/` three drivers (SDL, OpenAL,
XAudio2); `SDL/font.c` the glyphs. Without the menu, the console and the
shaders it is about 1,650 lines, which is where D9's 2,000 for everything
but the menu came from. It is written for SDL2; nothing in it maps
one-to-one onto SDL3's audio streams, gamepad API or file dialog.

## Pitfalls gb-cycle hit (lessons only)

From the notes and the persistence note, confirmed by their sources where
gb-c's code now stands:

1. **Host time inside the core:** its `HostRtcSync` fed wall-clock ticks to
   the cartridge RTC while running (#139). Phase 7 forbids it; D23 reads the
   host clock only at the two `.sav` calls.
2. **A pacer of its own:** it slept to frame deadlines and corrected from
   the audio queue (#52), then needed fixes (#120). D6 lets the audio queue
   be the only clock.
3. **Fast-forward shortcuts** shipped and were removed in the same PR (#91).
   D19 runs the same core at full speed and only thins the audio.
4. **A persistence manager nobody used**, with the elapsed-time logic copied
   three times (persistence note). D3 and D23: bytes in a library, policy in
   the frontend, the RTC advanced only by the core.
5. **Size:** 52,357 lines in its desktop crate, about thirty PRs of
   frontend fixes. D9's budget and D27's order keep gb-c's small.
6. **Debug layers recorded as five full-screen buffers inside the core**
   (debug-layers note). D16 keeps one bit of state and a mask.

## Decisions

### D1–D13. Taken while refining the roadmap

Maintainer's decisions, 2026-12-03 to 2026-12-07, as recorded in the notes
(their numbers kept):

1. The SDL3 frontend is for day-to-day use, with rewind and fast forward.
2. The debug switches land in phase 9, core and UI together: BG, window and
   object layers, masked as a pixel leaves the FIFO, with a debug-only
   window flag per FIFO load; and a mute switch per audio channel at the
   mix, as SameBoy's `GB_set_channel_muted()`. Neither changes emulated
   state or timing.
3. The persistence layer is a library of its own, outside the core and the
   frontends, in two levels (codecs, files), 300 lines each; the frontend
   decides when to save by comparing copies of the `.sav`; foreign layouts
   such as mGBA's packed MBC2 RAM are converted there, never in the core.
4. Audio reaches the frontend through phase 8's output module.
5. Rewind on an in-process snapshot the frontend owns, stored as
   differences as SameBoy's `Core/rewind.c` does, valid only in the same
   running binary and never written to disk; portable save states stay in
   phase 11.
6. The audio device paces the loop; fast forward runs unthrottled and thins
   the audio, as SameBoy does. Vsync with dynamic rate control may come
   later.
7. A simple menu drawn over the picture, driven by keyboard or gamepad;
   SDL3's native file dialog; hotkeys with brief on-screen text; a plain
   settings file. No Dear ImGui.
8. The gate: a headless mode run in CI whose frame and audio hashes match
   `gb-romtest`; a rewind test that gives the same hashes; unit tests for
   the codecs and the debug switches; a written checklist on the
   maintainer's machine.
9. Budget: 3,000 lines without tests, about 1,000 of them for the menu.
10. The switches are always compiled in and applied as masks with no
    branch in the hot loop; one mask of hidden layers and one of muted
    channels.
11. Picture: integer scaling, SameBoy's four DMG palettes, simple frame
    blending; no shaders.
12. The frontend in two parts: a loop with no SDL on all seven CI targets,
    and a thin SDL3 layer on the native Linux, macOS and Windows jobs
    against a pinned SDL3.
13. The basic options (hotkeys, picture, sound, input, rumble, fast-forward
    cap, rewind length and memory cap, boot ROM, saves folder, recent ROMs)
    and what is left out (performance HUD, audio recording, vsync, linear
    filter). Amended 2026-12-09 at the review of D22: the hotkey that saves
    the `.sav` now is dropped, since D22's policy saves it on its own.

### D14. The pins: SameBoy `ea667ad7` and SDL 3.4.22

SameBoy is read at the commit `tools/sameboy-compare` already pins, so the
debug-switch comparison of D21 runs against the code this dossier read. SDL
is pinned to `release-3.4.22`, commit `4efb4a0d95e8187a77f2574d197e6843e483c5bf`,
the newest 3.x release on 2026-12-09: it has every function P1–P8 need
(audio streams, integer logical presentation, `SDL_RumbleGamepad()`,
`SDL_ShowOpenFileDialog()`, `SDL_SavePNG()`, `SDL_RenderDebugText()`). The
build fetches it by commit and builds it from source into the asset cache,
as SameBoy is fetched (`cmake/GbSameBoy.cmake`), checked by the commit
hash; a source archive with a SHA-256 is the alternative if `git fetch`
proves slow in CI. A local build may use a system SDL3 instead
(`-DGB_SDL3_SYSTEM=ON`, the maintainer's Homebrew one), with a warning when
its version is not the pinned one; CI always uses the pin.

### D15. Where the code lives

- `src/frontends/sdl3/loop/`: the loop with no SDL (P1, P2, P3, the `.sav`
  policy, rumble averaging, palettes and blending tables), C17 under the
  core's rules but for `malloc`, which a frontend may use once at start-up
  for the rewind pool.
- `src/frontends/sdl3/sdl/`: the SDL3 layer (window, renderer, audio
  stream, events, gamepad, dialog, settings file, menu, on-screen text).
- `src/frontends/sdl3/headless.c`: the headless executable, built from the
  loop alone, so it runs on every CI target (D12).
- `src/persist/` with `include/gb/gb_persist.h`: the persistence library,
  codecs (`codec.c`, 300 lines) and files (`file.c`, 300 lines), a library
  of its own as `src/audio/` is (D3).
- `tools/common/`: `script.c` and `sha256.c`, moved from `tools/gb-romtest/`
  so that `gb-romtest`, `tools/sameboy-compare` and the headless mode use
  one copy (D20). They stay bench code: the SDL3 player does not link them.

### D16. The layer switches in the core

- API (`include/gb/gb.h`):
  `void gb_set_hidden_layers(gb_core_t *gb, uint8_t layers);` with
  `GB_LAYER_BG 0x01u`, `GB_LAYER_WINDOW 0x02u`, `GB_LAYER_OBJ 0x04u`; a bit
  set hides the layer, 0 (the state after `gb_init()`) shows them all.
  `gb_reset()` keeps the mask, as SameBoy's flags survive `GB_reset()`.
- State: the mask, stored as three 2-bit AND masks, and the debug-only
  window flag of the current BG FIFO load, set where the FIFO is loaded and
  read only in `output_pixel()`, marked as debug state where declared
  (debug-layers note, point 3).
- `output_pixel()` (`src/core/ppu.c:829`): `colour &= bg_mask[window_flag]`
  and `obj &= obj_mask` before the existing tests; no new branch, no change
  to the fetcher, the FIFOs, mode 3's length or `STAT`.
- The ICD pixel output (phase 13) will take the masked pixel, as SameBoy's
  does (`Core/display.c:755-758`); nothing is built for it now. This settles
  the debug-layers note's last open point.
- A snapshot restore (D18) brings back the mask saved with it, so the
  frontend sets the mask again after a restore, as it lends the framebuffer
  and callbacks again.

### D17. The channel mutes in the output module (Q1, D28)

- API (`include/gb/gb_audio.h`):
  `void gb_audio_set_muted(gb_audio_t *a, uint8_t channels);` bit 0 CH1 to
  bit 3 CH4; a set bit removes that channel's contribution from both sides
  of the mix, as SameBoy's `update_sample()` zeroes its stereo sample. The
  DAC fade, the high-pass filter and the other channels run as before.
- The core gets nothing: no state, no API, so "a muted channel changes no
  emulated state" holds by construction, and the gate's unit test checks it
  on the output: muting a channel leaves the core's change stream and every
  other channel's share of the samples identical.
- Applied as a mask on the NR51 routing where the mix is computed
  (`channel_out()`, `src/audio/audio.c`): a muted channel is routed to
  neither side, the same as SameBoy zeroing its stereo sample, with no
  branch of its own on the per-sample path. It takes effect at once, from
  the last clock the module reached, where SameBoy's flag waits for the
  channel's next `update_sample()` (its next level change or NR50/NR51
  write); the frontend advances the module to the core's clock before
  muting (step 5).

### D18. Rewind

- **Snapshot:** `gb_core_size()` bytes copied from the core, plus the
  frontend's shadow of what the core has reported and does not hold for the
  frontend: the seven mixer values as last reported, the rumble line, and
  the input script's state in the headless mode. After a restore the
  frontend lends the framebuffer and callbacks again and sets the layer
  mask and the joypad (D16).
- **The audio timeline:** the output module is fed a clock of the
  frontend's own that only moves forward: the core's clock plus an offset
  that grows by the clocks a restore went back. After a restore the
  frontend passes the output module each shadowed mixer value that differs
  from the module's copy, at the current timeline clock, so the mix stays
  continuous and the next changes the core reports are relative to the
  restored copies, which are the shadow's.
- **Encoding:** SameBoy's, rewritten: a key every 255 frames, each other
  frame stored as alternating runs of bytes equal to the key and bytes that
  differ, each run with a 16-bit count written low byte first. Rebuilding
  a frame reads its key and its difference only.
- **When:** one snapshot per frame, at the frame boundary the loop already
  stops at (after `gb_run_frame()` returns), so a snapshot never splits an
  instruction.
- **Speed:** as SameBoy's SDL loop: restore two frames back and run one per
  shown frame (three back with fast forward held); pause when the buffer
  is empty.
- **Memory:** a ring of sequences in one pool allocated at start-up; length
  120 s by default (SameBoy's), a memory cap of 256 MB by default (D13's
  options), whichever is reached first drops the oldest sequence. The cap
  counts decimal megabytes of 1,000,000 bytes, as the menu shows them
  (64 MB, 128 MB, 256 MB, 512 MB, 1 GB; maintainer's decision,
  2026-12-10).

### D19. Pacing numbers

- The output module runs at 48,000 Hz, stereo, signed 16-bit; SDL3's
  stream converts if the device runs at another rate.
- Target queue: 2,048 frames of samples (about 43 ms), refilled one emulated
  frame at a time; samples past 6,000 queued (125 ms, SameBoy's cap) are
  dropped. Both numbers are settings in the file, not menu options, and the
  checklist (D26) confirms them on the maintainer's machine.
- Fast forward: SameBoy's thinning (P2) with D13's caps x2, x4 or none.
- Pause, the menu and an empty rewind buffer stop the loop; the audio
  queue drains to silence.

### D20. The headless mode and the hashes

- `gb-romtest` gains `--hashes`: it prints the SHA-256 of every complete
  frame in order (each pixel as two bytes, low byte first) and of the audio
  change stream (each change as its clock in 8 bytes, low byte first, then
  `what` and `value`), over the run it already does.
- The headless executable runs the same ROM, boot ROM, budget and input
  script through the loop with no SDL (pacing against a queue that never
  fills, the `.sav` policy off) and prints the same two lines. A CTest
  test per ROM compares them (label `phase9`).
- The input script is `gb-romtest`'s (`tools/common/script.h`,
  `docs/research/phase-6.md`, D12), shared through `tools/common/` (D15).
  When a script is active the loop steps by instruction (`gb_step()`) so
  an input lands at the same boundary as in `gb-romtest`; otherwise it runs
  frames.

### D21. The ROMs of the gate

Already fetched for earlier gates, so CI needs nothing new; each with the
budget of its existing `gb-romtest` entry:

| ROM | Covers |
|---|---|
| `dmg-acid2` | background, window and objects (picture hash; the layer comparison below) |
| Blargg `dmg_sound.gb` (combined) | every channel, long audio stream |
| little-things-gb `tellinglys` | the input script, eight presses in a frame |
| CasualPokePlayer `latch-rtc-test` | MBC3 RTC counting emulated clocks only |
| Mooneye `acceptance/ppu/intr_2_mode0_timing_sprites` | objects and mode 3 length |

The rewind test (D8) runs each for its budget, rewinds 120 frames from
two thirds of the way, replays, and compares with the straight run.

The layer switches are compared with SameBoy on `dmg-acid2`: `tools/
sameboy-compare frames` gains `--hide-layers`, which sets gb-c's mask and
SameBoy's two flags (gb-c's BG + window against SameBoy's background), and
must find no differing frame (gate, third criterion). It runs where
SameBoy builds, as the other comparisons.

### D22. The `.sav` policy

- Loaded right after `gb_load_rom()` and `gb_reset()`, with
  `gb_load_battery()` and the current Unix time.
- Compared every 60 frames with the last copy written; written atomically
  (temporary file, then rename; `src/persist/file.c`) when it differs.
- Written also on exit, before another ROM is opened and before a reset,
  with the time of that moment. No hotkey saves it: with this policy it is
  not needed (maintainer's decision, 2026-12-09, amending D13).
- Folder: beside the ROM by default (SameBoy's), or the saves folder of the
  settings (D13); the name is the ROM's with `.sav`.
- A `.sav` of mGBA's packed MBC2 layout (256 bytes for a 512-cell RAM) is
  recognised by its size against `gb_battery_size()` and unpacked by the
  codec before loading; saves are always written in the core's layout
  (persistence note).

### D23. Host time

`SDL_GetCurrentTime()` is read only for the two `.sav` calls of D22. No
other path passes host time to the core.

### D24. Rumble

The loop averages the motor line per frame: the share of the frame's clocks
with the line on, from the rumble callback's clocks (SameBoy's
`GB_handle_rumble()`, done outside the core). The SDL layer plays it with
`SDL_RumbleGamepad(pad, a, a, 100)` each frame, `a` the share scaled by the
strength (off 0, weak half, strong full), so it stops by itself 100 ms
after the last frame that drove it (pause, menu, exit). The keyboard has
no rumble.

### D25. Picture tables

Palettes are SameBoy's four tables with their five colours each. Blending
is a 25-entry table per palette, built with SameBoy's formula (gamma 2.2,
ratio 0.5) when the palette changes, so the per-frame path is integer.
Both live in the loop with no SDL and are unit-tested against values
computed from the shader's formula.

### D26. The maintainer's checklist

Written into this dossier's closing section before the gate is judged, and
run on the maintainer's Mac against the pinned SDL3: open a ROM from the
dialog and from the recent list; keyboard and gamepad, remapped; sound with
no break over ten minutes; rewind and fast forward with both caps; the four
palettes and blending (a game that flickers sprites); every menu option
and hotkey; the three layer and four channel switches; rumble on Pokémon
Pinball; a `.sav` with the RTC across two sessions (Pokémon Gold, the clock
advanced by the time the program was closed); a gb-cycle MBC2 save (F-1
Race) loaded through the codec.

### D27. Order of the work

1. Bench: `tools/common/`, `gb-romtest --hashes` (no behaviour change).
2. Layer switches in the core, with their unit tests and the SameBoy
   comparison (D16, D21), and the LCD-off pixel value (D29).
3. Channel mutes in the output module (D17).
4. Persistence library: the MBC2 codec and atomic files (D3, D22).
5. The loop with no SDL and the headless mode: pacing, rewind, hashes;
   gate criteria 1 and 2 (D18–D20).
6. The SDL3 layer: window, picture, audio, input, rumble, dialog,
   settings, `.sav` policy, hotkeys and on-screen text; the SDL3 fetch.
7. The menu.
8. CI: the SDL3 layer on the native jobs, once the CI thread on the Linux
   Clang job has landed.
9. Closing: the checklist on the Mac, dossier review, the held-out run
   (D32), budgets.

Steps 2–4 are independent and small; 5 needs 1; 6 needs 5; 7 needs 6.

## Open questions (one at a time)

- **Q1. Where the channel mutes live. Decided: D28.** The notes say "at the mix, as
  SameBoy's `GB_set_channel_muted()`", and memory says "core and UI". In
  SameBoy the mute is in the output stage, which gb-c moved out of the core
  in phase 8; the mix is now `src/audio/`. Recommended: the output module
  (D17), with no core change. Alternative: a mask in the core on the levels
  it reports, which would change the audio change stream the bench hashes.
- **Q2. The LCD-off colour. Decided: D29.** SameBoy shows palette entry 4 while the LCD
  is off; gb-c's blank frames are shade 0, indistinguishable from a white
  screen. Recommended: a fifth `gb_pixel` value for DMG, 4 = "LCD not
  driving this pixel", written by `end_frame()` for a blank frame and by
  the padding of an unfinished line, with STOP keeping shade 0 as now
  (`docs/research/phase-6.md`, D9). It changes the core's output, so the
  framebuffer detector and `sameboy-compare frames` map 4 to SameBoy's
  entry 4. Alternative: keep 0–3 and show white; the green palettes then
  show the LCD off a little darker than SameBoy.
- **Q3. The on-screen font. Decided: D30.** Recommended: SDL3's built-in
  `SDL_RenderDebugText()` (public-domain VGA glyphs under SDL's zlib
  licence), no glyph table in the repository. Alternative: a 6×8 font of
  our own drawn after SameBoy's, about 200 lines of data counted in the
  budget.
- **Q4. The roadmap's rewind wording. Decided: D31.** It says frames are stored "as
  differences from the previous one as SameBoy's `Core/rewind.c` does";
  SameBoy stores them as differences from their key frame (P3).
  Recommended: follow SameBoy and correct the roadmap's sentence.
- **Q5. Held-out tests. Decided: D32.** The phase cycle asks for held-out tests in every
  phase; phase 9's gate names none, since it models no hardware.
  Recommended: hold out two ROMs of the hash comparison, run only at
  closing: docboy `joypad/interactive_visual/joypad_buttons_dpad`
  (presses through the input script) and Blargg `oam_bug/oam_bug.gb`. Alternative: record that phase 9 has no
  held-out list.

### D28. The mutes live in the output module (Q1)

Maintainer's decision, 2026-12-09: the four channel mutes are
`gb_audio_set_muted()` in `src/audio/` (D17), where SameBoy keeps them in
its output stage (`apu_output.channel_muted`, `update_sample()`). The core
gets no mute state and no API, and the audio change stream the bench
hashes does not depend on them. The roadmap's "core and UI together" holds
for the layer switches; for the mutes it reads "output module and UI".

### D29. A fifth DMG pixel value for an LCD that is off (Q2)

Maintainer's decision, 2026-12-09: `gb_pixel` gains, on DMG, the value 4,
`GB_PIXEL_LCD_OFF`: no pixel driven. The core writes it where SameBoy
uses its palette's entry 4 (`Core/display.c:221-247`): the blank frames
handed over while the LCD is off and on its first frame after turning on.
The columns of a line the ROM keeps from finishing, first listed here, are
left out: SameBoy's padding of them (`:1717-1732`) never runs with a line
left to pad, and gb-c's mode 3 always ends within its line (amended at the
review of the second step of D27, PR #122). A
blank frame with the PPU stopped and the LCD on stays shade 0, as now
(`docs/research/phase-6.md`, D9). The frontend maps 4 to entry 4 of the
palette (P4, D25). `gb-romtest`'s framebuffer detector and
`tools/sameboy-compare frames` map 4 to SameBoy's entry 4; a reference
picture never shows it unless a test judges a blank frame. It is a core
change, test first: a unit test of each case turns red before it.

### D30. The on-screen font is SDL3's (Q3)

Maintainer's decision, 2026-12-09: the menu and the on-screen text are
drawn with `SDL_RenderDebugText()`, SDL3's built-in 8×8 font (IBM's
public-domain VGA glyphs packaged by Marcel Sondaar, shipped under SDL's
zlib licence; `src/render/SDL_render_debug_font.h` at the pinned SDL). No
glyph table enters the repository; text is ASCII only. The headless mode
draws no text.

### D31. Rewind differences are taken against the key frame (Q4)

Maintainer's decision, 2026-12-09: as SameBoy's `Core/rewind.c` does
(`state_compress(key_state, save_state)` in `GB_rewind_push()`), each frame
between two keys is stored as a difference from its key frame, not from
the previous frame (D18). The roadmap's phase 9 deliverable is corrected
to say so when this dossier is accepted.

### D32. Two held-out ROMs for the hash comparisons (Q5)

Maintainer's decision, 2026-12-09: docboy
`joypad/interactive_visual/joypad_buttons_dpad` (presses through the input
script) and Blargg `oam_bug/oam_bug.gb` (a long run) are held out of the
phase 9 hash and rewind comparisons (D20, D21). They are registered with
the label `held-out`, are not run while the phase is developed, and run at
closing; a failure is analysed, not patched (`AGENTS.md`, rule 5). Both are
already gate tests of their own phases under `gb-romtest`; what is held
out is only their run through the headless loop. The roadmap's phase 9
gate gains the held-out line when this dossier is accepted.

## ROM test lists

Nothing new is fetched. The phase 9 lists are the five ROMs of D21 (hash
and rewind comparisons, label `phase9`), the two held-out ROMs of D32, and `dmg-acid2` in
`sameboy-compare frames --hide-layers`.

## Amendments to the roadmap (made with this dossier)

- Phase 9, the mute switch: in the output module (D28).
- Phase 9, basic options: drop the hotkey that saves the `.sav` now (D22).
- Phase 9's gate: a held-out line for D32's two ROMs.
- Phase 9, rewind: "differences from their key frame" (D31).
- Phase 9's references to the notes point to this dossier (done with this
  change, since it deletes the notes).

## Line budget

The SDL3 frontend's 3,000 (D9) counts `src/frontends/sdl3/` without tests;
`tools/common/` counts as bench code, as `tools/` always has. The layer
switches count in the PPU (about 30 lines), the mutes in the output module
(about 10), the persistence library in its two rows.

## The loop with no SDL, as built (fifth step of D27)

What the fifth step settled while building D18–D20, none of it changing
a decision:

- **Where the code is:** `src/frontends/sdl3/loop/` (`loop.c`, the pacing,
  rewind and rumble; `rewind.c`, the buffer; `picture.c`, D25's tables) and
  `src/frontends/sdl3/headless.c`, the executable `gb-headless`. The loop
  reaches its host through a small table of hooks (`gbf_host`): the queue
  it measures and fills, the frame and audio-change observers, an
  instruction-boundary hook, rumble, and the host's own bytes in each
  snapshot.
- **Same run as `gb-romtest`:** the callbacks are lent after the ROM is
  loaded and before `gb_reset()`, as `gb-romtest` does, so both see the
  values the reset reports; the budget is counted in clocks from the reset
  and checked where a frame ends; pixels the core never writes keep
  `$FFFF`, as `gb-romtest`'s buffers (the picture shows them as an LCD
  that is off). Frames run with `gb_run_frame()`; with an input script the
  loop steps by instruction and asks the host at each boundary (D20). The
  five ROMs of D21 give the same digests as `gb-romtest`, and the same
  again after a rewind.
- **The rewind test checks where it lands:** a deterministic core replays
  to the same digests from any state it once went through, so a restore
  that came back to the wrong frame (the key, for instance) would still
  pass on the digests alone. `gb-headless` keeps the core's clock and the
  frames hashed after each frame and fails unless the rewind lands on the
  frame asked for. `latch-rtc-test`'s budget of 30 frames rewinds from
  frame 20 by 19, all the buffer holds: the first snapshot is taken after
  the first frame (SameBoy, too, stores none at the reset).
- **SameBoy's rewind cadence:** its loop pops the present and the frame
  before it and runs one frame, which stores the present again
  (`SDL/main.c:1276-1290`, `GB_rewind_pop()`), so the frame gone back to
  leaves the buffer: the first step shows the present again and each later
  one the frame before the last shown. The loop does the same.
- **Two bounds SameBoy does not need:** a frame whose difference from its
  key would be no smaller than the whole state starts a new sequence, so
  one frame never takes more than a state; and the buffer holds at most a
  frame count (120 s by default) besides its memory cap, dropping whole
  sequences, oldest first.
- **Budget:** 1,410 lines of C at this step (`loop/` 1,080 with headers,
  `headless.c` 330), against 3,000 for the whole frontend (D9), the menu's
  1,000 among them.

## The SDL3 layer, as built (sixth step of D27)

What the sixth step settled while building the SDL3 layer; one point
departs from D15 and is marked:

- **Where the code is:** `src/frontends/sdl3/sdl/` (`main.c` the main loop
  and the loop's host, `video.c`, `audio.c`, `input.c`, `config.c`), the
  executable `gb-c`. Built only with `-DGB_SDL3=ON`, so the CI jobs that do
  not build SDL yet are unchanged until the eighth step.
- **The pin (D14):** `cmake/GbSdl3.cmake` fetches `release-3.4.22` by its
  full commit hash with `gb_fetch_git_commit()`, so git checks every object
  against it, then configures, builds and installs SDL as a static library
  into the asset cache, once per compiler and build type, with SDL's own
  flags. `-DGB_SDL3_SYSTEM=ON` takes an installed SDL3 and warns when it is
  not 3.4.22. SDL's package marks its headers as not system ones; the build
  marks them system again, so gb-c's warnings and clang-tidy leave them
  alone. On Linux, SDL's configure needs the X11, Wayland and audio
  development packages of its README-linux; the eighth step installs them
  in CI.
- **Policy without SDL, tested on every target:** the settings file's lines
  (`loop/settings.c`) and the `.sav` policy (`loop/battery.c`) live in the
  loop with no SDL, with unit tests (`tests/frontend/`); so do the audio
  queue's target and cap, settings of the file as D19 asks
  (`gbf_loop_set_audio_queue()`).
- **The `.sav` comparison (D22):** only the cartridge RAM is compared, not
  the RTC footer, which changes every second while the clock runs: compared
  whole, an MBC3 with RTC would be written, and flushed to the disk, every
  60 frames. This departs from SameBoy on purpose, since gb-c's core has no
  dirty flag: SameBoy's is set by RAM writes and by the RTC latch
  (`Core/memory.c:867-868`), not by RTC register writes (`:1284-1296`), and
  its SDL frontend saves once the flag has stayed clear for a 15-frame
  check, after a burst of writes (`SDL/main.c:773-783`); gb-c writes every
  60 frames while the RAM keeps changing, and a latch or an RTC write alone
  waits for the next flush. The footer is written with every write, and on
  exit, before another ROM, before a reset and on pausing (as SameBoy,
  `SDL/main.c:590-595`) with the time of that moment. RAM sizes are powers
  of two (`$0149`, MBC2's 512 cells), so a `.sav` size that is not one
  carries the 48-byte footer. A `.sav` that cannot be read whole is neither
  loaded nor ever overwritten, and so is a settings file that cannot be
  kept whole (too large, or with lines the reader drops).
- **The audio queue (D19):** a cap less than a chunk (2,048 sample frames,
  more than two frames' worth) above the target is raised to that: past
  the cap samples are dropped, so with no room for a frame's samples the
  queue never reaches the target and the loop runs unthrottled. A unit
  test plays a device draining 48 frames a millisecond and counts about
  60 frames a second for every cap. A rewind pool too small for the frames
  asked holds fewer, halved until it fits, or the player runs with no
  rewind and says so.
- **The settings file:** `settings.txt` in `SDL_GetPrefPath("",
  "gb-c")` (with no organisation, so the folder is `gb-c` alone; the sixth
  step's `("gb-c", "gb-c")` gave `gb-c/gb-c/`, corrected in the seventh). Every known key the file lacks is added with its default at
  start and the file written back, so the options can be edited by hand
  before the menu (seventh step). Keys are listed at the top of
  `sdl/config.c`; bindings are SDL scancode names after `Mod+` (Cmd on
  macOS, Ctrl elsewhere, SameBoy's `MODIFIER`), `Alt+` and `Shift+`, and
  SDL's gamepad button names.
- **Defaults are SameBoy's** where it has one (`SDL/configuration.c`,
  `SDL/main.c`): arrows, X, Z, Backspace and Return for the buttons; Space
  fast forward and Tab rewind, held; Mod+P pause, Mod+R reset, Mod+O open,
  Mod+F fullscreen, F12 (Cmd+S on macOS) screenshot, Mod+M mute
  (Cmd+Shift+M on macOS, where Cmd+M minimises), Alt+1 to Alt+4 the
  channels; a window scale of 2, the DMG palette, 120 s of rewind. SameBoy
  has no layer switches: Alt+B, Alt+W and Alt+O hide the background, the
  window and the objects. Mod+Q quits. Gamepads: A south, B east, Back,
  Start, the D-pad and the left stick (SameBoy's thresholds, `0x4000` on
  and `0x3000` off). SameBoy's gamepad has no rewind button by default
  (`JOYPAD_BUTTON_REWIND` is -1, `SDL/configuration.c`), and its indices
  are not SDL3's gamepad buttons: the right shoulder for fast forward and
  the left one for rewind are gb-c's choice.
- **No audio device:** the queue is simulated, draining at 48,000 frames a
  second of SDL's monotonic clock, so the player still runs at speed,
  silent. That clock paces the loop only; the core never sees it (D23).
- **On-screen text (D30):** drawn in the picture's own 160x144 logical
  space, so it scales with it: 20 characters a line, white on a black box
  only as wide as each line, in the corner the HUD option names (bottom
  left by default, bottom right, top left, top right) or nowhere (Off),
  so that it covers as little of the game as it can. Off still shows a
  failure, such as a `.sav` that could not be written, at the bottom
  left, and the hint with no ROM loaded: gb-c's frontend saves on its
  own (D22), so a lost save must not pass unseen, where SameBoy's
  disabled on-screen display hides everything (`SDL/main.c`). A
  message over the menu keeps a band across the picture, so it never
  cuts a menu row.
- **Fast forward's mode:** Turbo mode on the Emulation page (settings key
  `fast_forward_mode`): Hold, the default and SameBoy's only mode
  (`turbo_down`, `SDL/main.c`), or Toggle, where a press turns fast
  forward on and the next turns it off, and it stays on across the menu,
  a pause and a reset. Rewind is always held; with fast forward on it
  steps back two frames at a time, as SameBoy's with both held
  (`GB_set_turbo_mode()`, `SDL/main.c`) (maintainer's choice,
  2026-12-10, from the checklist). Pause reads "PAUSE", rewind "<<REW" and fast
  forward "FF>>", a VCR's marks (maintainer's choice, 2026-12-10, from
  the checklist).
- **Recent ROMs:** twenty, newest first (`GBF_SETTINGS_RECENT`), more
  than a menu page shows, so the page scrolls (maintainer's choice,
  2026-12-10, from the checklist).
- **Screenshot:** the picture as shown, 160x144, a PNG beside the `.sav`
  (or in the saves folder) named after the ROM with the date and time to
  the millisecond.
- **Departure from D15:** D15 keeps `tools/common/` out of the player. The
  boot ROM check of D13 needs SHA-256, so `sha256.c` became a library of
  its own (`gb_sha256`), which the bench links through `bench_common` and
  the player links alone; the input script and the hashes stay bench code.
- **Checked in the cloud** under Xvfb with SDL's dummy audio: the boot ROM
  then `dmg-acid2`, its screenshots with layers hidden, a battery ROM whose
  `.sav` is written within a second of its RAM write, before a reset and on
  exit, rewind, fast forward and pause; SDL's dummy driver paces it at
  about 60 frames a second.

## The menu, as built (seventh step of D27)

What the seventh step settled while building the menu (D7, D13, D30):

- **Two parts, as the rest of the frontend:** `loop/menu.c` moves through
  pages of items with six inputs (up, down, left, right, Enter, back) and
  a seventh that clears, with no SDL and unit tests on every target
  (`tests/frontend/test_menu.c`); `sdl/menu.c` holds the pages, turns
  keys and gamepad buttons into those inputs, does what only the host can
  (open a ROM, a folder dialog, wait for a key) and draws it.
- **The settings file is the menu's only state for options:** an item
  names its key, cycling writes the new value into the file's lines, and
  `gbs_config_changed()` reads the options back, applies what changed and
  writes the file. What the menu shows is what the file holds, and a hand
  edit and a menu change go through the same reader. The debug switches
  and fullscreen are the player's own state, shown through a value the
  host supplies; they are not saved, as in SameBoy.
- **SameBoy's model (`SDL/gui.c`, `run_gui()`):** up and down stop at the
  ends, where a press in gb-c's wraps to the other end, skipping hidden
  items and scrolling with them, and a held key's repeat stops there as
  SameBoy's (maintainer's choice, 2026-12-10, from the
  checklist); left and right cycle a value and wrap around, as its `cycle_*()`
  handlers; a number (volume, scale) stops at its ends, as its volume;
  Escape goes back a page and closes the menu from the first one. The keys
  bound to the Game Boy's D-pad move, A and Start enter, B goes back, as
  SameBoy maps them; on a gamepad the D-pad and the left stick (SameBoy's
  `0x4000` threshold) move, the button bound to A enters and those bound
  to B and to the menu go back, whatever their position, as SameBoy's
  (`SDL/gui.c:2531-2539`; the first menu read the south and east buttons
  first, so a Nintendo layout with A and B swapped could not go back,
  found on the maintainer's checklist and fixed in PRs #130 and #131).
  A gamepad with A unbound, or with B and the menu unbound, cannot enter
  or go back, as in SameBoy; the keyboard's Return and Escape always
  can. Opening the menu pauses the loop, lets go of every key held and
  writes the `.sav`, as a pause does (`SDL/main.c:590-595`). Every reset,
  from the keyboard's or the gamepad's hotkey or from the menu, and so
  opening a ROM, lifts the player's pause, as SameBoy's keyboard Mod+R
  does (`SDL/main.c:569-573`); SameBoy's gamepad reset (`main.c:445-447`)
  and the resets its menu sends keep the pause, and its Resume keeps it
  too, where gb-c's lifts it. Back and Escape only close the menu. The
  pause lives only in the loop (`gbf_loop_paused()`), so the "PAUSE"
  text follows it (maintainer's choice, 2026-12-10, from the
  checklist).
- **Pages:** the paused menu after SameBoy's Resume, Open ROM, Options
  and Quit (`SDL/gui.c:928-939`), as Resume, Open ROM, Recent ROMs,
  Options, Debug, Reset, Quit. Recent ROMs, Debug and Reset are gb-c's:
  SameBoy's menu has no Reset item and resets only with its Mod+R hotkey
  (`SDL/gui.c:89`). Reset stands beside Quit, apart from what is chosen
  often, so it is not pressed by mistake (the maintainer's choice on the
  checklist). Options split into Video (scale,
  palette with SameBoy's names shortened, blending, fullscreen), Sound
  (volume by 5 %, as SameBoy's, and the mute), Emulation (boot ROM on or
  off, its folder, the saves folder, rewind length with SameBoy's seven
  lengths, rewind memory, the fast-forward cap), Keyboard and Gamepad (one
  binding per action; the gamepad page also holds the directions and the
  rumble strength); Debug holds the three layers and the four channels
  (D2). The audio queue's numbers stay in the file only (D19).
- **Long names:** a line holds 20 columns, so a recent ROM's file name or
  a folder is cut. On the selected line it scrolls through as a marquee:
  it holds 1 s at its start, moves one column every 150 ms, holds 1 s at
  its end and starts again; any input takes it back to its start
  (`loop/menu.h`). gb-c's
  own choice, from the maintainer's checklist: SameBoy's menu lists no
  ROMs.
- **Opening it:** Escape always opens it and goes back in it, whatever is
  bound, as SameBoy's (`SDL/main.c:559`), so no binding can lose the menu;
  in the menu the keys bound to the Game Boy's buttons never stand in for
  the arrows, Return or Escape, and only with no modifier held
  (`SDL/gui.c:2434-2455`). A new action, `menu`, adds a key and a gamepad
  button of the player's choice: Escape and `guide` by default (SameBoy's
  menu button has no standard index; gb-c's choice). Escape also cancels
  the wait for a binding, so it cannot itself be bound to another action;
  Backspace and Delete clear a binding or a folder. The open dialog keeps
  the menu open, so the game stays paused until a ROM is chosen.
- **What applies later:** the rewind pool is taken once at start-up (D15),
  so a new rewind length or memory cap applies at the next start, and the
  boot ROM settings to the next ROM opened; the menu says so. Since
  phase 12 they apply at the next reset (`phase-12.md`, "Step 7 as
  built").
- **Text (D30):** 20 columns and 18 lines of SDL's 8x8 font in the
  picture's logical space, over the picture darkened; a value too long for
  its line keeps its end after `...`. Labels are short to leave room for
  the bindings.
- **Budget:** the menu is 1,092 lines (`sdl/menu.c` 538, `loop/menu.c`
  396 and its header 158), against the 1,000 D9 planned for it; the
  frontend stands at 4,618 lines of 3,000, which the maintainer evaluates
  at the phase's close (maintainer's decision, 2026-12-09).

## The CI, as built (eighth step of D27)

- **Where the player is built:** every preset of the five native jobs,
  Linux GCC and Clang, macOS, Windows MSVC and MinGW-w64
  (`matrix.sdl3` in `.github/workflows/ci.yml`), so it is compiled with
  `-Werror` in C17 and C11, in Debug and Release, and under each job's
  sanitizers. The clang-tidy job configures it too, so `sdl/` is analysed
  with the rest. The cross jobs keep the loop with no SDL and the headless
  mode only (D12).
- **The pin (D14):** unchanged, the full commit hash of `release-3.4.22`
  fetched with `gb_fetch_git_commit()`. The roadmap asked for "commit and
  SHA-256"; the maintainer kept the commit alone, as SameBoy is pinned,
  and the roadmap was amended (2026-12-09). The source is now fetched only when
  a build for the compiler and build type is missing, and SDL's build tree
  is removed once installed (105 of its 140 MB on Linux GCC Debug).
- **The cost:** with no cache, the first fetch and build of a job took
  1.5 to 2.6 minutes and the second 35 to 90 s, 2 to 4 minutes a job
  (run 48382544016), and SDL's Ubuntu packages, as its
  `docs/README-linux.md` lists them, 15 to 40 s more
  (`.github/scripts/install-sdl3-deps.sh`). Each job caches its SDL builds
  apart from the test assets, keyed by the compiler's version,
  `cmake/GbSdl3.cmake` and the runner image; on a hit it neither fetches
  the source nor installs the packages, since the static library links
  only `libm`. The marker of a build records a hash of the commit and of
  SDL's configure arguments, so a local build made with other ones is
  made again.
- **No silent pass:** a failed fetch or build only warns at configure
  time (sixth step), so the build records `GB_SDL3_STATUS` (`OFF`, `OK` or
  `MISSING`) and each job fails when it is not `OK`, as the SameBoy
  comparisons do with `GB_SAMEBOY_STATUS`. Without SDL's packages, Linux
  configures to `MISSING` (SDL's X11 check), which is the failure this
  catches.
- **No player tests:** the player is the thin layer over the loop, whose
  tests run on every target; running it needs a window and an audio
  device, and it is checked by hand on the maintainer's Mac (gate,
  day-to-day use).

## Closing review

Every part and decision of this dossier was checked against main at
`9bf8f10` (2026-12-09). None models hardware, so the review asks whether
each was built as decided, and where it was not, whether the departure is
recorded.

| Decision | As built | Where |
|---|---|---|
| D1, D6, D19 | The audio queue paces the loop: target 2,048 sample frames, cap 6,000, both settings of the file; fast forward thins the audio with caps x2, x4 or none | `loop/loop.h`, `loop/loop.c`, `sdl/audio.c`, `sdl/config.c` |
| D2, D10, D16 | `gb_set_hidden_layers()`, three AND masks in `output_pixel()` and the debug-only window flag; kept by `gb_reset()` and set again after a restore | `src/core/ppu.c`, `tests/unit/test_ppu.c` (`test_layers_*`), `tests/frontend/test_loop.c` |
| D3, D15 | `src/persist/` with `include/gb/gb_persist.h`, codecs and files apart | PR #120 |
| D4, D17, D28 | `gb_audio_set_muted()`, a mask on the `NR51` routing in `src/audio/`; the core gets nothing | `tests/unit/test_audio.c` (`test_mute_*`) |
| D5, D18, D31 | One snapshot per frame, a key every 255 frames (`GBF_REWIND_PER_KEY`), differences against the key; SameBoy's cadence; 120 s and 256 MB (decimal) by default | `loop/rewind.c`, `tests/frontend/test_rewind.c` |
| D7, D30 | The menu over the picture, SDL3's file dialog, hotkeys with on-screen text, `settings.txt`; text drawn with `SDL_RenderDebugText()` | `loop/menu.c`, `sdl/menu.c`, "The menu, as built" |
| D8, D20, D21 | `gb-romtest --hashes` and `gb-headless`, one test per ROM of D21 with three runs (bench, loop, loop rewound) | `tests/roms/frontend.cmake`, `cmake/GbHeadlessTest.cmake` |
| D9 | Over budget: see "Line budget at closing" below | `AGENTS.md` |
| D11, D25 | Integer scaling, SameBoy's four palettes of five colours, the 25-entry blending table per palette | `loop/picture.c`, `tests/frontend/test_picture.c` |
| D12 | The loop and `gb-headless` on all seven targets; the player on the five native jobs | `.github/workflows/ci.yml`, "The CI, as built" |
| D13 | Every basic option of D13 is a key of `settings.txt` and an item of the menu; no hotkey saves the `.sav` (D22) | `sdl/config.c` |
| D14 | SDL `release-3.4.22` by its full commit hash; SameBoy `ea667ad7` | `cmake/GbSdl3.cmake` |
| D22 | Loaded after the reset, compared every 60 frames (`GBF_BATTERY_PERIOD`), RAM only (departure recorded in "The SDL3 layer, as built"), written atomically, on exit, before another ROM, before a reset and on pause; mGBA's packed MBC2 unpacked on load | `loop/battery.c`, `tests/frontend/test_battery_policy.c` |
| D23 | The core receives host time only through the two `.sav` calls. `SDL_GetCurrentTime()` is also read for the screenshot's file name (`sdl/video.c`), which never reaches the core; the decision's "read only for" is read as "passed to the core only for" | `sdl/main.c`, `sdl/video.c` |
| D24 | The motor's share of each frame, played with `SDL_RumbleGamepad(pad, a, a, 100)` | `loop/loop.c`, `sdl/input.c` |
| D26 | The checklist below | — |
| D29 | `GB_PIXEL_LCD_OFF` on the blank frames and the first frame after turning on; mapped to entry 4 by the detector, `sameboy-compare frames` and the picture | `src/core/ppu.c`, PR #122 |
| D32 | Run at closing: both pass | "Held-out run" |

Departures already recorded where they were made: `gb_sha256` as a library
of its own (D15, sixth step), the `.sav` compared on the RAM only (D22,
sixth step), the SDL pin by commit alone (D14, eighth step).

**Open questions:** none. Q1–Q5 were decided before development (D28–D32).
Left for later, as D6 and D13 already say: vsync with dynamic rate control,
a performance display, audio recording and a linear filter. Nothing in this
phase is deferred to a numbered phase.

### Line budget at closing

Counted with `wc -l` over the `.c` and `.h` files, without tests:

| Part | Lines | Budget |
|---|---|---|
| `src/frontends/sdl3/` | 4,674 at PR #128; 5,045 at closing (PR #144) | 3,000 planned, 5,000 set at closing (indicative), 6,500 from phase 11 |
| of which the menu (`loop/menu.c`, `loop/menu.h`, `sdl/menu.c`) | 1,132 at PR #128; 1,337 at closing | about 1,000 (D9) |
| `src/persist/codec.c` | 53 | 300 |
| `src/persist/file.c` | 246 | 300 |
| `src/audio/` (mutes added, D17) | 255 | 600 |

The frontend passed D9's 3,000 at the sixth and seventh steps; the
maintainer chose to keep building and to judge it at the close
(2026-12-09). At the close the maintainer made the frontend's row
indicative only, since the strict budgets are for the core, and its figure
5,000 (`AGENTS.md`, rule 7).

Amended 2026-12-10: the table was measured at PR #128, before the polish
the checklist asked for (PRs #129–#131, #137, #142, #143); when phase 9
closed (PR #144) the frontend had 5,045 lines, over the 5,000 set. The
maintainer set the figure to 6,500 when phase 11 started
(`docs/research/phase-11.md`).

## Held-out run

Run once, at closing (D32; `GB_RUN_HELD_OUT=ON`, preset `asan-ubsan`
with SameBoy, on the cloud container at `9bf8f10`, where the whole suite,
1,943 tests, passed). Both pass on their first run: in each, `gb-romtest`, the loop and the loop rewound print the same
digests.

| Test | Frames | Audio changes | Rewind | Result |
|---|---|---|---|---|
| `headless-docboy-joypad-buttons-dpad` | 61, `16d8ff43…` | 3, `77d7d029…` | 40 frames back from frame 40 | pass |
| `headless-blargg-oam-bug` | 1,574, `7741d0b2…` | 1,256, `d62eb04b…` | 120 frames back from frame 1,000 | pass |

`oam_bug.gb`'s budget of 1,500 frames is counted in clocks; it hands over
1,574 frames because it turns the LCD off and on many times, and a frame
restarted by turning the LCD on is shorter. Both programs count the same.

## The maintainer's checklist

D26's checklist, run by the maintainer on the Mac against the pinned SDL3
(`cmake --preset dev -DGB_SDL3=ON`). Each line is checked by hand; a
failure is recorded with the ROM and what was seen.

1. **Opening ROMs:** from the native dialog (Mod+O) and from the recent
   list; with the boot ROM (its folder set and its SHA-256 checked) and
   with it skipped.
2. **Input:** the eight buttons from the keyboard and from a gamepad
   (D-pad, left stick), each remapped from the menu and kept across a
   restart; the gamepad's direction option; the menu driven by the
   gamepad.
3. **Sound:** ten minutes with no break; volume and mute.
4. **Rewind and fast forward:** rewind held and released; its length and
   memory cap changed (applied at the next start); fast forward at x2, x4
   and with no cap.
5. **Picture:** the four palettes; blending on a game that flickers
   objects; window scales and fullscreen; the LCD-off colour; a
   screenshot.
6. **Menu:** every option of every page changes what it names and is
   kept in `settings.txt`; pause and reset with their on-screen text;
   clearing a binding and cancelling a wait for a key.
7. **Debug switches:** the three layers and the four channels, from their
   hotkeys and from the Debug page.
8. **Rumble:** Pokémon Pinball on a gamepad, with each strength; it stops
   on pause and in the menu.
9. **The `.sav` and the RTC:** Pokémon Gold saved, the program closed for
   some minutes and opened again: the game's clock advanced by that time;
   the `.sav` written soon after saving in the game; a gb-cycle F-1 Race
   save in mGBA's packed layout loaded through the codec and written back
   in the core's 512 bytes.

Result: every line passed on the maintainer's Mac, 2026-12-10. The run
asked for polish, made before closing: the pause with the file dialog
(PR #129); the gamepad in the menu (PRs #130, #131); long names scrolled
as a marquee, the Video page, On/Off debug switches, Reset beside Quit and
the rewind memory in decimal megabytes (PR #137); a reset and the menu's
Resume lifting the pause (PR #142); the on-screen text in any corner or
off, the VCR marks, fast forward held or toggled, the menu's selection
wrapping and twenty recent ROMs (PR #143).

## Decision log

| # | Decision | Date | By |
|---|---|---|---|
| D1–D13 | Taken while refining the roadmap (see above) | 2026-12-03 to 2026-12-07 | Maintainer |
| D14–D27 | Accepted at the review, one by one; D22 amended (no `.sav` hotkey, also amending D13) | 2026-12-09 | Maintainer |
| D28 | The channel mutes live in the output module (Q1) | 2026-12-09 | Maintainer |
| D29 | A fifth DMG pixel value, 4, for an LCD that is off (Q2) | 2026-12-09 | Maintainer |
| D30 | The on-screen font is SDL3's `SDL_RenderDebugText()` (Q3) | 2026-12-09 | Maintainer |
| D31 | Rewind differences against the key frame, as SameBoy (Q4) | 2026-12-09 | Maintainer |
| D32 | Two held-out ROMs for the hash comparisons (Q5) | 2026-12-09 | Maintainer |
| — | The SDL3 frontend's budget made indicative and set to 5,000 lines at closing (`AGENTS.md`) | 2026-12-09 | Maintainer |
| Closing | Phase 9 closed by the maintainer: every gate criterion met, the checklist last (2026-12-10); phase 10 active. The two held-out ROMs now run as gate tests | 2026-12-10 | Maintainer |
