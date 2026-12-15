# The Super Game Boy's start: animation and jingle

Status: **reviewed by the maintainer** (Q1–Q6 decided, 2026-12-14); no
code yet. A task of its own beside phase 14,
with the maintainer's permission (2026-12-14). It reverses D20 of
`docs/research/phase-13.md`, which kept SameBoy's timing of the start and
none of its artwork: once decided, D20 and difference 9 of that dossier
are amended when the code lands.

SameBoy is read at its pinned commit, `ea667ad7`.

## What a console does, and what SameBoy does

A Super Game Boy shows its own logo and plays a jingle while it starts;
both are the Super NES program's, Nintendo's work, and neither can be
shipped. SameBoy's HLE plays an imitation of its own: for the 210 frames
of the start (`intro_animation` from -10 to 200, `Core/gb.c:1755`) it
draws a logo of its author's on the 160×144 screen and synthesises a
jingle. gb-c shows a black screen inside the border and plays silence
(D20, D38).

### The animation (`render_boot_animation()`, `Core/sgb.c:523-582`)

- The data, `Core/graphics/sgb_animation_logo.inc`: 160×56 bytes (8,960),
  each a value from 0 to 15, drawn in the middle 56 rows of the screen.
  Measured: 0 is the background (6,206 pixels); 1 and 2 are the word
  "SAMEBOY" in two shades (2,108); 3 to 15 are the word "Super" in script,
  numbered in the order a pen would write it (646).
- Each frame builds six colours. Values 1 and 2 are RGB555 `$14A5` and
  `$54E0`, less a fade that is 32 until frame 48 and falls to 0 by frame
  80, so the word rises out of black. A value `v` from 3 on is compared
  with `n = intro_animation / 2`: `v == n - 3` draws `$0009`,
  `v == n - 4` draws `$0011`, `v < n - 4` draws `$0019` and a later value
  draws black, so the script is written from dark red to red, two frames
  a step. In the last 32 frames everything fades to black.
- No state but the frame count, which the library already has
  (`gb_sgb_t.start`). The frames before 0 (count < 0) draw the frame-0
  picture: black.

### The jingle (`render_jingle()`, `Core/sgb.c:823-945`)

- Each frame it pushes `sample_rate / frame_rate` samples straight to the
  host's sample callback; the APU renders nothing until the start ends
  (`Core/apu.c:384`).
- Two parts. A chord: seven notes (B♭4 to G6), one more every three
  frames from frame 64, each a four-operator FM voice, the whole chord
  fading with the cube of the frames left after frame 100. A sweep, until
  frame 120: an FM tone plus noise from `GB_random32()`, through a
  one-pole low-pass whose cutoff and pitch double every 20 and 40 frames.
- It is written in `double`, with `sin()`, `pow()`, `floor()` and a
  lazily built static sine table (global state). Its state, nine doubles,
  lives outside SameBoy's saved state (`Core/gb.h:818-820`), so a state
  loaded during the start plays a jingle that restarts its phases.
- Its `fm_sin()` (`Core/sgb.c:822-847`) is not a sine past its first
  quarter: it mirrors the phase, counted in turns, and calls itself, and
  the call divides by 2π again. With p in turns, the second quarter is
  the sine of (1/2 − p) radians and the second half minus the sine of
  (1 − p) radians, so the wave steps at a quarter and at half a turn.
  Those steps are part of how SameBoy's jingle sounds, and gb-c keeps
  them (maintainer's decision, 2026-12-14, on the review of PR #233).
- It depends on the host's sample rate, and it halves its own rate when a
  frame holds more than 2,048 samples.

## What it touches in gb-c

- `src/sgb/sgb.c` with its header has 882 of 900 strict lines. The
  animation's code is about 45 lines and its data 8,960 bytes; the jingle
  about 100 lines in SameBoy.
- The library has no sample rate and no audio. The loop
  (`src/frontends/sdl3/loop/loop.c`) holds the CPU while
  `gb_sgb_holds_cpu()` and writes silence until `gb_sgb_shows()`.
- `tools/sameboy-compare picture` blacks the screen out of both pictures
  for the first 209 frames (`hide_screen()`), and compares only the
  border there.
- The headless tests' frame and audio hashes of the SGB models cover the
  start, so they change. The state digests change only if the jingle's
  state enters the library's state.
- Rule 1 to 6 of the portability rules bind the library as they bind the
  core: integer arithmetic, no global state, no `double`.

## Decisions and proposals (a proposal waits for its question)

**D1. The logo (Q1, decided 2026-12-14).** SameBoy's "Super", pixel for
pixel (the values 3 to 15 of its data, with their writing order), over
the word "GB-C" in capitals, drawn for gb-c in the two shades SameBoy
gives "SAMEBOY" (values 1 and 2), in the same rows. The maintainer chose
SameBoy's script because it is the closest to the console's. It is
SameBoy's artwork, under its Expat licence, with the notice in the
file's header. The script resembles Nintendo's lettering, which a
copyright licence does not cover; no "Game Boy" lettering goes under it,
and the maintainer takes that likeness as SameBoy does.

**D2. Files and budget (Q2, decided 2026-12-14).** Two files, each with
a strict row of its own in `AGENTS.md`, as the default border has (D37
of phase 13): `src/sgb/start.c` with `start.h`, the animation's and the
jingle's code, 300 lines; and `src/sgb/start_logo.c`, the logo's data
and nothing else, 250 lines, run-length packed (a byte holds a value and
a run of 1 to 16; SameBoy's logo packs into 1,575 bytes, about 160
lines). `sgb.c` only calls `start.c` where it blacks the screen today,
and its row of 900 does not move.

**D3. The jingle's arithmetic (Q3, decided 2026-12-14).** SameBoy's
formulas term by term, the same notes, envelopes and sweep, rewritten in
fixed-point integers:
a constant quarter-sine table, the `pow()` terms as repeated products and
shifts, and a noise source held in the library's own state. It cannot be
SameBoy's sample for sample: SameBoy's own output depends on `double`
rounding and on the state of its global random source. Kind **(a)**: an
artefact of how SameBoy computes its imitation; neither is the console's
jingle.

**D4. Where the sound lives (Q4, decided 2026-12-14).** In the library,
in `start.c`, as SameBoy has it in its `sgb.c`: one call fills a
buffer of the frame's samples at the rate the caller gives, and the loop
writes them where it writes silence today. The output module
(`src/audio/`) is not touched: the jingle is not the Game Boy's sound.

**D5. How it is compared (Q5, decided 2026-12-14).** The picture, pixel
for pixel: the bench links SameBoy's logo in place of gb-c's (`start_logo.c` defines one
function and nothing else, and the tool defines it over the data of the
fetched tree, never committed),
so `hide_screen()` goes and all 210 frames of the start are compared.
gb-c's own logo is data, checked by a unit test of its size, its range
and its committed hash, with the colours of a few frames of the
animation drawn on it. The jingle: unit tests of its
envelope (silent before frame 0 and after 200, a new note every three
frames from 64, the sweep gone at 120), and a measure against SameBoy's
WAV with no threshold, as phase 8 did for the PCM.

**D6. Save states (Q6, decided 2026-12-14).** The jingle's phases, its
filter's last sample and its noise source are members of `gb_sgb_t` and
go into the library's state, so a state loaded or a rewind taken during
the start goes on with the jingle where it was, and the round trip of
phase 11 holds there. The library's state version becomes 2 and the
three committed digests of the SGB models change. SameBoy keeps them
outside its saved state and restarts the phases; kind **(a)**, its
bookkeeping.

## Steps

Each is a pull request with its independent review, test first.

1. **The picture.** `start_logo.c` (the data and a unit test of its size
   and range), `start.c`'s animation behind `gb_sgb_frame()`, the two
   budget rows in `AGENTS.md`, the bench's build with SameBoy's logo and
   `hide_screen()` removed, so `sameboy_picture` compares the 210 frames
   and is red before the code. A committed hash of a few frames of gb-c's
   own logo. The headless frame hashes of the SGB models move.
2. **The jingle.** `start.c`'s synthesis in integers, its state in
   `gb_sgb_t` and in `state.c` (version 2, new digests), the call the
   loop and the headless mode use in place of silence, unit tests of the
   envelope and of the round trip cut during the start, and the measure
   against SameBoy's WAV recorded here.
3. **Closing.** D20 and difference 9 of `docs/research/phase-13.md` and
   the ROADMAP's phase 13 text amended; the start seen and heard on the
   maintainer's machine on the three SGB models, with and without the
   border.

## As built

**The picture (PR #228).** `start_logo.c` packs the logo in runs, 1,004
bytes (a byte is a value and a run of 1 to 16); its FNV-1a hash is
committed in `test_sgb_start`. `gb_sgb_frame()` calls
`gb_sgb_start_picture()` while the start lasts, with no new state, so
no digest moved. The bench's tool defines `gb_sgb_start_logo()` over
SameBoy's data as a source of its own, so the linker never takes
`start_logo.o` from the library. On the maintainer's machine the eleven
commercial `sameboy_picture` comparisons pass with the 210 frames
compared. A note for phase 24: `gb_sgb_start_picture()` unpacks the
logo's 8,960 bytes on the stack each frame, which a console with a small
stack may not have.

**The jingle (PR #233).** `gb_sgb_jingle()` gives one sample at the rate
the caller names; the loop calls it where it wrote silence. Levels are
Q15, angles 2^-32 of a turn, the sine a quarter table of 65 entries, the
sweep's octaves 2^-24ths and the noise a 32-bit linear congruential
generator in the library's state. Two amendments to the decisions above:

- D5's measure was taken against `render_jingle()`'s formulas copied
  as they are, in `double`, at 48 kHz and with the noise off on both
  sides, not against a WAV, since SameBoy's noise comes from a global
  source no bench can replay. Over the 168,000 samples of the start the
  difference's RMS is 5.7 on a signal of 892; 1,267 samples differ by
  more than 16 and the largest by 675, where a step of `fm_sin()` lands
  a sample apart on the two sides. The first measure, 9 at most, was
  wrong: `sine()` was a clean sine and the reference had the same
  mistake, which the review of PR #233 found; a committed hash of every
  sample now pins the timbre.
- D6 says three digests: four moved, the three models' and
  `sgb-ext-test`'s.

Differences from SameBoy, all of kind **(a)**, its own arithmetic: its
noise source; its render at a lower rate with samples repeated above 48
kHz, which is not copied; and `fm_sin()`'s `fabs()` on a negative
phase, which no phase reaches here. The maintainer heard it on his
machine and approved it (2026-12-14).

Budgets as built: `start.c` with its header 299 of 300, `start_logo.c`
143 of 250, `sgb.c` with `gb_sgb.h` 891 of 900 and the library's
`state.c` 150 of 150: the start and the state have no line to spare.

## Licence

SameBoy is under the Expat licence (`LICENSE`, © 2015-2026 Lior
Halphon). Code rewritten from it and the "Super" of its logo carry that
notice in the file's header, as the licence asks of "substantial
portions". The word "SAMEBOY" of its logo is used only in the bench's
build.
