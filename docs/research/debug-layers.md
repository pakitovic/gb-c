# Debug layers — hiding BG, window and objects

**This is a design note, not a dossier decision.** The maintainer took the
decision below on 2026-12-03, outside a dossier review. Phase 4 added no
debug state; its window fetcher only keeps the property point 3 relies on
(`docs/research/phase-4.md`, D11 change 7). On 2026-12-06 the maintainer
placed the whole work in phase 9 (SDL3 frontend), core and UI together: the
three layer switches and a mute switch for each of the four audio channels.
Phase 8 (APU) builds no switch; it only keeps each channel's output a
separate value up to the mix, where the mute masks it (see "Audio channels"
below). The phase 9 dossier confirms both against their sources when that
phase starts.

Sources read: SameBoy `ea667ad7` (`Core/display.h`, `Core/display.c`);
mGBA `134f589` (`src/gb/core.c`, `include/mgba/internal/gb/video.h`,
`src/gb/renderers/software.c`); docboy `63fba7b`; gb-cycle (lessons only,
`AGENTS.md`), read-only report of 2026-12-03 on its `show_background`,
`show_window` and `show_objects` options.

## What is decided

1. **The core masks a pixel as it leaves the FIFO, and nothing else.** A
   hidden layer never changes the fetcher, the FIFOs, the length of mode 3,
   `STAT`, interrupts or any timing: the PPU runs exactly as with every layer
   shown, and only the value mixed into the output changes. This is
   SameBoy's model: `GB_set_background_rendering_disabled()` and
   `GB_set_object_rendering_disabled()` (`Core/display.h:118-119`) set flags
   read in `render_pixel_if_possible()` when the pixel is popped
   (`Core/display.c:680` for objects, `725` for the background), and in
   `render_line()`, its fast path (`display.c:1181`, `1242`).
2. **gb-c has three flags: BG, WIN and OBJ.** SameBoy has two; its
   "background" includes the window.
3. **WIN needs one debug-only flag per FIFO load**, "this row was fetched
   on the window". The hardware has no such flag, so only the output mask
   reads it; no timing decision may depend on it (`AGENTS.md`, anti-hack
   rule 1). It is marked as debug state where it is declared. One flag, not
   a bit per entry (maintainer's decision, 2026-12-03, amending the first
   draft): the BG FIFO is loaded only when empty, a window start empties
   it, and LCDC.5 cleared sends the fetcher back to the background at its
   next map entry, so the eight pixels of a load always come from the same
   fetcher (`docs/research/phase-4.md`, rung 5's second part). The one
   exception, the colour 0 pixel a DMG pushes when WY has matched with
   LCDC.5 clear, is fetched from neither map and counts as background.
4. **What a hidden layer shows is what the PPU fetched, minus that layer:**
   - Hidden WIN: the window's pixels become BG colour 0, not the background
     behind the window, which the PPU never fetched.
   - Hidden BG: background pixels become colour 0 (SameBoy, whose switch
     also takes in the window, feeds an empty FIFO item,
     `display.c:725-729`, then applies `BGP` to it, `display.c:743-748`),
     so an object with the "behind BG" priority bit shows where a BG
     pixel 1–3 used to cover it. The same holds for a hidden window.
   - Hidden OBJ: the object FIFO pixel is ignored, as when `LCDC.1` is clear.
5. **Against SameBoy, BG and WIN are compared as one block**: gb-c's
   BG + WIN switches map onto SameBoy's single background flag.
6. **No per-pixel origin in the core.** None of the three oracles keeps one;
   it stays a possible gb-c extra, never a buffer inside `gb_core_t` (see
   gb-cycle below).
7. **"Show the BG under the window" is not a core feature.** If it is ever
   wanted, it is a phase 9 frontend extra, labelled as a reconstruction from
   VRAM, as mGBA does it.

## How the oracles do it

| | SameBoy | mGBA | gb-cycle | docboy |
|---|---|---|---|---|
| Where | Core, at FIFO pop | Renderer, redraws from VRAM | Switch in frontend, data in core | None |
| Separate window | No | Yes | Yes | — |
| Hidden window shows | — | The BG behind it (reconstructed) | Colour 0 (`BGP`) | — |
| Touches timing | No | No | No | — |
| Extra state | Two booleans | Three booleans | Five 160×144 buffers | — |

- **mGBA** (`src/gb/core.c:30-34` names the layers; flags
  `disableBG/WIN/OBJ` in `include/mgba/internal/gb/video.h:105-107`;
  applied in `src/gb/renderers/software.c:619-648`): its software renderer
  draws each segment of a line from VRAM and the registers, not through a
  fetcher. Hiding the window draws the BG map under it, a picture the PPU
  never fetched, and it is only as faithful as that renderer is with
  mid-line changes. It also has per-layer highlighting and "Adjust layer
  placement", both frontend tools.
- **gb-cycle** (lessons only): records each pixel's origin in five extra
  full-screen buffers inside the core, written in the hot loop, saved in
  savestates, and updated by its retroactive repaints. Not copied: those
  repaints are what `AGENTS.md` forbids, and a debug feature that depends on
  them multiplies them. Because it composes after mixing, hiding the BG does
  not reveal an object that was behind it.
- **docboy** has no layer switches.

## Audio channels

The same rule holds for sound: a muted channel is masked where its output
enters the mix, and nothing else changes. SameBoy's
`GB_set_channel_muted()` (`Core/apu.c:2705-2709`) sets a flag read only in
`update_sample()`, which zeroes the channel's stereo sample just before it
reaches the band-limited mixer (`apu.c:222-224`, `258-260`); the value the
channel produced is still stored (`gb->apu.samples`), and the channel keeps
running, so its length counter, envelope, sweep and `NR52` status bits are
those of an unmuted channel. gb-c has four switches,
one per channel, landing in phase 9 with the layer switches (maintainer's
decision, 2026-12-06). Phase 8 leaves the point: each channel's output stays
a separate value until it is mixed. The API shape is settled with the layer
flags in phase 9.

## Settled and built (phase 9)

The phase 9 dossier settled the points this note left open
(`docs/research/phase-9.md`, D16): the API is
`gb_set_hidden_layers(gb, layers)` with `GB_LAYER_BG`, `GB_LAYER_WINDOW` and
`GB_LAYER_OBJ`; the window flag is always compiled in, applied as a mask
with no branch (D10); the ICD pixel output (phase 17) will take the masked
pixel, as SameBoy's does (`display.c:755-758`).

As built (phase 9, second step of D27):

- The masks live in `gb_core_t` outside the PPU state, so `gb_reset()`
  keeps them; `gb_init()` shows every layer. Background and window each
  have an AND mask on the 2-bit colour (3 or 0), indexed by the FIFO
  load's window flag; the object mask is `$FF` or `$FC`, which clears the
  object pixel's colour and so leaves it transparent while its palette
  and priority bits stay as they were.
- The window flag (`fifo_window`) is set where the BG FIFO is loaded:
  from `wx_triggered` for a fetched row, which changes only as the fetcher
  reads a map entry or with a window start that throws the row away; 0
  for the colour 0 pixel the DMG pushes where WX would start the window,
  and for the junk pixels a line starts with. Batched lines draw no
  window, so the flag stays 0 for them.
- `output_pixel()` applies both masks before LCDC.0, the object priority
  and the palettes, so a hidden window pixel, like a hidden background
  pixel, lets an object behind it show, as SameBoy's background switch
  does.
- `tools/sameboy-compare frames --hide-layers` compares the switches with
  SameBoy on `dmg-acid2` (D21).
