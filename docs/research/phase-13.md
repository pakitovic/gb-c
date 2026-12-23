# Phase 13 research dossier — Super Game Boy and Super Game Boy 2

This is the phase 13 dossier required by the phase cycle in `AGENTS.md`. It
is written before any phase 13 code and reviewed by the maintainer first.
It describes what a Super Game Boy adds to a Game Boy, which part of it is
Game Boy hardware and which part is the Super NES, how SameBoy models both,
the measurements taken for this dossier, the decisions proposed to the
maintainer (D-numbers, decision log at the end) and the questions put to
the maintainer one at a time (Q-numbers).

**Status: reviewed, 2026-12-12.** D1–D3 come from the roadmap and from the
maintainer's instructions for this dossier. The maintainer decided Q1–Q7
one at a time on 2026-12-12 (D18–D24, "Decisions taken on the open
questions"), and added D25, the borrowed border, the same day. D4–D17
were proposed here and confirmed by the maintainer one at a time on
2026-12-12 (D12 since made exact in two points: the `-S` tests on the
SGB2, and the trace comparisons against SameBoy's `_NO_SFC` models), when the phase 13 code started with the
first step of D17, as phase 11's were.

Metaphor: a Super Game Boy is a Game Boy with no screen and no buttons,
sitting inside a cartridge that speaks to a television set through an
interpreter. The Game Boy plays as it always did. The interpreter (the ICD2
chip and the program the Super NES runs) watches the picture go by, listens
to a wire the game taps messages on, and repaints what the audience sees.
This phase builds the wire and the watching exactly, and a stand-in for the
interpreter that does what SameBoy's does.

## Sources (pinned)

| Source | Pin | Used for |
|---|---|---|
| SameBoy | `ea667ad79aa28409f034b1fd6da7304e1844750d` | `Core/sgb.c` and `Core/sgb.h` read whole; every use of `GB_is_sgb()`, `GB_is_hle_sgb()`, `gb->sgb`, `GB_MODEL_SGB*` and `GB_MODEL_NO_SFC_BIT` in `Core/` |
| Pan Docs | "SGB Functions": "Unlocking and Detecting SGB Functions", "Command Packet Transfers", "VRAM Transfers", "Color Palettes Overview", "Command Summary" and each command's section; "Power Up Sequence"; "Joypad Input" | Prose specification of the packet wire, the commands and the registers at `$0100` |
| c-sp game-boy-test-roms | v7.0 (SHA-256 `b9a9d7a1…3832c`) | Mooneye `boot_*-S`, `boot_regs-sgb`, `boot_regs-sgb2`; SameSuite `sgb/` |
| GBEmulatorShootout | `e7e6d80768bfea8139bfe1fb51e53acb508ab27a` | Its SGB model (`test.py`), `testroms/cpp/sgb-ext-test.gb` and its picture, `testroms/samesuite.py` |
| Mooneye README | "Test naming" | `S` is "SGB and SGB2"; `-sgb` and `-sgb2` name one each |
| bsnes | `sfc/coprocessor/icd/` (read for information, not pinned) | What a low-level host asks of the Game Boy side: pixel, hreset, vreset, P1 writes, P10–P13 |
| gb-cycle | `docs/hardware/SGB.md`, `docs/roadmap/11-sgb.md` on the maintainer's machine | Lessons only (`AGENTS.md`) |
| Boot ROMs | `sgb_boot.bin` SHA-256 `0e4ddff32fc9d1eeaae812a157dd246459b00c9e14f2f61751f661f32361e360`; `sgb2_boot.bin` SHA-256 `fd243c4fb27008986316ce3df29e9cfbcdc0cd52704970555a8bb76edbec3988` | Fetched, never stored (`AGENTS.md`, rule 10); the gbdev URLs are checked when the lists are written |

## Where gb-c stands

Measured on `main` at `b98af79`, preset `dev`.

- **The API reserved the interface in phase 0 and nothing drives it.**
  `gb_callbacks` has `icd_pixel`, `icd_hreset`, `icd_vreset` and
  `joyp_write`, and `gb_icd_set_joyp()` is declared (`include/gb/gb.h`);
  none has an effect. `gb_model` has no SGB value. `GB_CLOCK_HZ` is one
  constant, 4,194,304, and the audio output module and both cartridge
  clocks count a second with it (`GB_AUDIO_CLOCK_RATE`, `RTC_SECOND` in
  `cart/mbc3_rtc.c`, `SECOND` in `cart/huc3.c`).
- **The boot ROM alone carries the registers and the boot timing.** Run on
  today's core as a DMG-B, unchanged, with `sgb_boot.bin`: Mooneye
  `boot_regs-sgb`, `boot_div-S`, `boot_div2-S` and `boot_hwio-S` pass.
  With `sgb2_boot.bin`: `boot_regs-sgb2` and the three `-S` tests pass.
  Each `boot_regs` fails with the other model's boot ROM, as it must.
- **Nothing listens on the wire.** SameSuite `sgb/command_mlt_req` and
  `sgb/command_mlt_req_1_incrementing` fail: they need the player number
  the Super NES side puts on P10–P13.
- **SameBoy passes all of it.** A probe built on SameBoy `ea667ad7`
  outside the repository, with the official boot ROMs: `boot_regs-sgb` on
  the SGB and `boot_regs-sgb2` on the SGB2; `boot_div-S`, `boot_div2-S`
  and `boot_hwio-S` on both; the 65 Mooneye `acceptance/` tests with no
  suffix, `-GS` or `-S` on both, 65 of 65; both SameSuite `sgb/` tests on
  both; and `sgb-ext-test` on the SGB, whose Game Boy picture matches the
  shootout's `sgb-ext-test.png` shade for shade from frame 400 on (it is
  still SameBoy's start animation at frame 200). The DMG and MGB boot
  tests fail on SameBoy's SGB, as they must.
- **Room in the core's files** (at the phase 12 closing, with headers):
  joypad 208 of 250, `state.c` 573 of 600, bus 788 of 1,000, PPU 1,848 of
  4,000. The joypad and `state.c` are the tight ones (D7, D15).

## Mechanisms in scope

### M1. What is Game Boy hardware and what is not

An SGB cartridge holds three things (Pan Docs, "SGB Functions"; bsnes
`icd/`):

1. **The Game Boy itself:** a DMG-family CPU chip (SGB-CPU 01, or CPU SGB2)
   with its own boot ROM, WRAM and VRAM, and the cartridge slot. It has no
   LCD, no buttons and, on the SGB, no link port.
2. **The ICD2 chip**, which bridges it to the Super NES: it captures the
   LCD's pixel stream into a buffer the Super NES reads, shifts in the
   bits the game sends on P14 and P15 into 16-byte packets, drives P10–P13
   with the joypad data the Super NES gives it, counts the player the game
   is asking for, and holds the Game Boy's reset line and clock divider.
3. **The Super NES and the program it runs** (the SGB "BIOS", in a ROM on
   the cartridge): it reads the packets, interprets the commands, repaints
   the 160×144 picture with four colour palettes and draws the border
   around it on a 256×224 screen. It also plays the start animation.

Only (1) is the core's. (2) and (3) are a host: SameBoy offers them in two
forms, high-level emulation inside its core (`Core/sgb.c`, the models
`GB_MODEL_SGB_NTSC`, `_PAL` and `GB_MODEL_SGB2`) and nothing at all (the
`_NO_SFC` models), where bsnes plays the host through the ICD callbacks.

### M2. The models and their clocks

SameBoy has three SGB models (`Core/model.h`): the SGB on an NTSC and on a
PAL Super NES, and the SGB2.

- **Clock.** The SGB takes its clock from the Super NES's master clock
  divided by 5: 21,477,272 / 5 = 4,295,454 Hz on NTSC and 21,281,370 / 5 =
  4,256,274 Hz on PAL, 2.4% and 1.5% faster than a Game Boy. The SGB2 has
  its own crystal and runs at 4,194,304 Hz (`SGB_NTSC_FREQUENCY`,
  `SGB_PAL_FREQUENCY`, `GB_update_clock_rate()`, `Core/gb.h`, `Core/gb.c`).
  Nothing inside the Game Boy changes with the rate: every timer, the PPU
  and the APU count clocks. Two things outside it do: how many clocks a
  second of real time holds, which the frontend paces by and the audio
  output module resamples by, and **the cartridge's real-time clock**,
  which runs on its own 32,768 Hz crystal, so a second of it is 4,295,454
  of an NTSC SGB's clocks (SameBoy `rtc_run()`, `Core/timing.c:425`, with
  `GB_get_unmultiplied_clock_rate()`). The rate is therefore state the
  core needs, not only the frontend.
- **Boot ROM.** One each. They send the cartridge header to the Super NES
  as six packets before the handoff (M4) and leave the SGB with A = `$01`
  and the SGB2 with A = `$FF` (Pan Docs, "Power Up Sequence"; Mooneye
  `boot_regs-sgb`, `boot_regs-sgb2`).
- **Power-on RAM** (`reset_ram()`, `Core/gb.c:1454`): the SGB's WRAM, HRAM,
  OAM and wave RAM are drawn as the DMG-B's, every case marked
  "Unverified"; the SGB2's WRAM is `$55` XOR the AND of three draws, its
  HRAM, OAM and wave RAM as the DMG-B's.

### M3. What SameBoy's SGB CPU does differently from its DMG-B

Every use of `GB_is_sgb()` and of the SGB models in `Core/`, but for the
HLE of M5–M8:

| Case | SameBoy | Note |
|---|---|---|
| a. Palette writes in mode 3 | `sgb_conflict_map` gives `BGP`, `OBP0` and `OBP1` `GB_CONFLICT_READ_NEW` instead of the DMG's `GB_CONFLICT_PALETTE_DMG` (`Core/sm83_cpu.c:71`) | Headed "Todo: Verify on an SGB1" |
| b. `LCDC` writes in mode 3 | `GB_CONFLICT_SGB_LCDC`, "simplified version" of the DMG's: the value is written two clocks early and the old one put back at once, which aborts an object fetch, then written for good a clock later, with no OR of the old bit 0 (`Core/sm83_cpu.c:248`; read again in "Step 3 as built, second part") | Same heading; so hack H1's pixel-0 case is not in it |
| c. `JOYP` selection | No switching delay (`Core/memory.c:1598`) and no bounce (`Core/joypad.c:8`) | |
| d. `JOYP` lines | From the Super NES side: with more than one player and both rows deselected, the low nibble is `$F` minus the current player (`Core/joypad.c:91-99`); on the `_NO_SFC` models the core computes nothing and the host calls `GB_icd_set_joyp()` (`Core/joypad.c:83`, `:146`) | M6 |
| e. The WX "LCD–PPU desync" | Absent: there is no LCD (`Core/display.c:1904`) | The DMG family's lost column |
| f. Turning the LCD on | The first frame is not skipped (`Core/memory.c:1530`) | The ICD2 captures whatever leaves the PPU |
| g. The frame's end | The picture is handed over when LCD line 144 starts (`Core/display.c:2143`), not at the DMG's point; with the LCD off the last picture stays | M7 |
| h. `STOP` | A stopped Game Boy sends shade 0 (`Core/display.c:752`) | |
| i. OAM corruption reads, SGB2 only | Row `$40` uses `bitwise_glitch_quaternary_read_sgb2`, and the rows with `(row & $18) == 0` but `$40` use `bitwise_glitch_tertiary_read_2` (`Core/memory.c:207-230`). The SGB reads as the DMG-B | `oam_bug.c` already names the SGB2's wait (phase 12, D7). A third read is the SGB2's too: SameBoy puts it in the MGB's family (`GB_MODEL_MGB_FAMILY`, `Core/model.h`), so the read at the row `$A0` edge with the address's bits 2–1 clear takes the MGB's formula (`Core/memory.c:583`); found in the third step |
| j. The CH3 retrigger | As the DMG-B on both; SameBoy's comment says most SGB2 units are not deterministic (`Core/apu.c:2093`) | Nothing to add |

Everything else is the DMG-B: the timer, the APU, the OAM DMA, the STAT
write (hack H2 applies), the OAM corruption writes.

### M4. The packet wire

The game sends a bit by pulling P14 (a 0) or P15 (a 1) low and then
releasing both; a packet starts with both low (a reset pulse), carries 128
bits, least significant bit of each byte first, and ends with a 0 bit
(Pan Docs, "Command Packet Transfers"). The first byte is the command
number times 8 plus the number of packets, 1 to 7.

SameBoy's `GB_sgb_write()` (`Core/sgb.c:428`) is a state machine on the
two bits of each `JOYP` write and the two before it: both low arms the
write; a return to both high after one low line commits a bit; a
command is ready when the stop bit comes with exactly the bits its length
asks for; both low in the middle of a packet clears it. It also steps the
player counter (M6). `sgb-ext-test` stresses exactly this machine.

**The header packets.** Before the handoff the boot ROM sends the header's
`$0104–$014F` as six packets whose first byte is `$F1`, `$F3` … `$FB`, each
with a checksum (`command_ready()`, `Core/sgb.c:144`). SameBoy takes them only while the
boot ROM is mapped. A bad checksum, or a header without `$03` at `$0146`
and `$33` at `$014B`, turns every later command off (Pan Docs, "Unlocking
and Detecting SGB Functions"), and for such a game the Super NES program
looks the title up in a table of its own and picks one of its 32 built-in
palettes (`palette_assignments`, `built_in_palettes`, `Core/sgb.c:75-142`;
Q4).

### M5. The commands SameBoy's HLE takes

Of Pan Docs' 31 commands SameBoy acts on 17 (`command_ready()`,
`Core/sgb.c:144-426`):

| Group | Commands | State |
|---|---|---|
| Palettes | `PAL01`, `PAL23`, `PAL03`, `PAL12`, `PAL_SET`, `PAL_TRN` | Four palettes of four RGB555 colours, colour 0 shared; 512 palettes held by the Super NES |
| Attributes | `ATTR_BLK`, `ATTR_LIN`, `ATTR_DIV`, `ATTR_CHR`, `ATTR_SET`, `ATTR_TRN` | A 20×18 map naming one of the four palettes per 8×8 cell; 45 stored maps ("files") |
| Border | `CHR_TRN`, `PCT_TRN` | 256 tiles of 4 bits per pixel, a 32×32 map, three palettes of 16 colours; a pending border and a shown one |
| Picture | `MASK_EN` | Freeze, black or colour 0 instead of the Game Boy's picture |
| Players | `MLT_REQ` | M6 |
| Ignored | `DATA_SND`; `SOUND` when it only mutes | Used by almost every SGB game at start |

The other commands are logged and dropped: `SOUND` with an effect,
`SOU_TRN`, `PAL_PRI`, `ATRC_EN`, `TEST_EN`, `ICON_EN`, `DATA_TRN`, `JUMP`,
`OBJ_TRN`. `SOUND`, `SOU_TRN`, `DATA_TRN` and `JUMP` need a Super NES CPU
and its sound chip; that is the bsnes plugin's (phase 22).

**VRAM transfers.** The four `_TRN` commands carry 4 KiB each, and the
Super NES reads it from the picture: the game draws the data as tiles on
the screen and the ICD2's captured pixels are the bytes (Pan Docs, "VRAM
Transfers"). SameBoy reads its captured picture three frames after the
command (`vram_transfer_countdown = 3`, `GB_sgb_render()`,
`Core/sgb.c:584-640`), tile by tile in screen order, two bits of each
pixel into two bit planes. A new border fades out and in over 64 frames,
starting 105 frames after `PCT_TRN` ("Measured on an SGB2, but might be
off by ±2", `Core/sgb.c:638`).

### M6. Players

`MLT_REQ` sets one, two or four players. From then on each rising edge of
P15 steps the current player, and a read with both rows deselected returns
`$F` minus that player in the low nibble, which is how a game detects an
SGB (Pan Docs, "MLT_REQ", "Unlocking and Detecting SGB Functions").
SameBoy: `Core/sgb.c:383-390` and `:443-448`, with a "weird glitched
increment" for the value 2 (three players), which SameSuite
`command_mlt_req_1_incrementing` checks; the selected rows then read the
current player's buttons (`Core/joypad.c:91-125`).

### M7. The picture

SameBoy keeps the Game Boy's shades in `screen_buffer`, 160×144 values of
0 to 3 after `BGP`, `OBP0` and `OBP1`, and at each frame's end composes
(`GB_sgb_render()`): the shown picture is the captured one unless the
mask freezes it or the frame was incomplete; each pixel takes the palette
its 8×8 cell names; the border's tiles are drawn around and, where a
border pixel inside the Game Boy's window is not transparent, over it.
gb-c's framebuffer already holds the same shades, with a fifth value for
a switched-off LCD (`GB_PIXEL_LCD_OFF`, `docs/research/phase-9.md`, D29).

### M8. The start

SameBoy's HLE holds the CPU still for the first 106 frames after a reset,
running only the PPU ("we just halt the CPU (with hacky code) until the
correct time", `GB_run()`, `Core/gb.c:1197`), then lets the boot ROM run
while it shows an animation of its own drawing for 200 frames and plays a
synthesised jingle; the Game Boy's sound is silenced until the animation
ends (`Core/apu.c:384`). The animation's logo and the default border are
SameBoy's own artwork, not Nintendo's, and the jingle is computed in
floating point with a random source (`render_jingle()`,
`Core/sgb.c:870`), so it is not the same on two runs.

## How SameBoy, bsnes, the shootout and Mooneye handle the SGB

- **SameBoy:** the HLE lives in the core and in `GB_gameboy_t`
  (`GB_sgb_t`, about 70 KiB, allocated with `malloc()`), and its state is
  dumped into the save state. The host sees a finished 256×224 picture in
  its own pixel format.
- **bsnes:** its `ICD` object owns the packet shift register, the player
  counter and the pixel buffer, and calls SameBoy's `_NO_SFC` core only
  through the three ICD callbacks, the `JOYP` write callback and
  `GB_icd_set_joyp()`. The commands are interpreted by the real SGB
  program running on the emulated Super NES.
- **GBEmulatorShootout:** one SGB model. Three tests: SameSuite's two
  `sgb/` ROMs (registers) and `cpp/sgb-ext-test.gb` (picture, black and
  white). It gives SameBoy `sgb_boot.bin` and comments out Mooneye's
  `boot_regs-sgb` and `-sgb2`.
- **Mooneye:** `boot_regs-sgb` and `boot_regs-sgb2` name one model each;
  `boot_div-S`, `boot_div2-S` and `boot_hwio-S` both; the `-GS` and
  unsuffixed tests pass on every pre-CGB model.

### Other emulators, read for Q2 (2026-12-12)

Read for information, at the commits named; none is an oracle here.

| Emulator | SGB | Where the Super NES side lives | SGB-specific CPU or PPU behaviour |
|---|---|---|---|
| docboy `63fba7b` | None: only the header's SGB flag is named | — | — |
| bsnes `11fa5e7` | Low level: the real SGB program on its Super NES | Its `ICD` object owns the packet register and the player counter, which the Super NES sets through a register (`icd/io.cpp:59`) | SameBoy's `_NO_SFC` core, so SameBoy's cases of M3 |
| mGBA `6a2c66e` | HLE inside its core; one rate, 4,295,454 Hz; the model guessed from the header | `gb/video.c`, `renderers/software.c`, with `malloc()` | None in mode 3: its renderer draws by line segments with one behaviour for every model |
| Gambatte (`gambatte-core` `5a41a68`) | HLE inside its core, `mem/sgb.cpp`, 1,048 lines, with an SPC700 for `SOUND` and `SOU_TRN` | Inside | None: its PPU is the DMG's |
| GBE+ `4db249f` | A second copy of its DMG core, `src/sgb/`, 9,274 lines | Inside that copy | None: a scanline renderer; its transfers read VRAM, not the picture |
| gb-cycle | A host shell around the shared core, 7,877 lines | Outside the core | None named |

Two things follow. No emulator but SameBoy gives the SGB's CPU a mode 3
behaviour of its own, so there is no second opinion on cases a and b of
M3: the choice is SameBoy's SGB or SameBoy's DMG-B, neither verified on an
SGB. And the one low-level SGB emulator in wide use, bsnes, runs SameBoy's
core, so SameBoy's SGB CPU is what SGB software is in practice tested
against. The shootout's result pages could not be reached from the
research environment; its SGB-capable emulators are ares, BDM, BGB,
Gambatte, GSE, KiGB, mGBA, no$gmb, SameBoy and VBA-M (`emulators/*.py`).

### The SGB border on another model (read for phase 15, 2026-12-12)

The maintainer asked for the SGB border of an SGB-enhanced game around a
game that runs on a CGB, with The Legend of Zelda: Link's Awakening DX as
the example. No hardware does this: an SGB holds a DMG-type CPU, so on it
such a game runs in DMG mode. Two emulators offer it, in opposite ways.

- **SameBoy** (`GB_borrow_sgb_border()`, `Core/gb.c:276`; called from
  `Core/display.c:251`). With its border mode set to "always" on a model
  that is not an SGB, and only for a ROM whose header byte `$146` is `$03`,
  it builds a second, temporary SGB core on the same ROM, runs it for up to
  600 frames with no input and, as soon as that core has received a
  border, copies its tiles, map and palettes into `borrowed_border` and
  frees the temporary core. The running core stays the model it was and
  sees none of it. Limits: the border is the first one the game sends
  within 600 frames without input and never changes afterwards, and a game
  that sends none in that time gets SameBoy's own drawing of the console.
- **mGBA** (`GB_MODEL_SCGB = GB_MODEL_CGB | GB_MODEL_SGB`,
  `include/mgba/gb/interface.h:22`). A hybrid model inside the core: it
  starts with the CGB's registers (`src/gb/gb.c:766`) while `P1` still
  takes SGB packets (`src/gb/io.c:194`), and the renderer draws the border
  but applies the SGB's palettes only on a plain SGB
  (`src/gb/renderers/software.c:676`). The border then follows the game
  live, but only if the game sends SGB packets after it has seen a CGB,
  and the core emulates a machine that does not exist.

SameBoy's way fits gb-c with no change to the core: several cores may
coexist (`AGENTS.md`, rule 5), the library is outside the core (D18), and
the player already owns both. It asks two things of the library's
interface, to be kept in mind when D8 is confirmed: the border's tiles,
map and palettes can be read out apart from the composed picture, and the
composition accepts a 160×144 picture in colours that are not the SGB's.
Reading `$146` is the player's choice of whether to try, not the core
changing behaviour (rule 3). The maintainer brought it into phase 13 for
the models that exist today (D25); the CGB joins it in phase 15.

## Pitfalls gb-cycle hit (lessons only)

- It built the SGB as a "host shell" around an unchanged core, and that
  held. But the shell grew to 7,877 lines, most of it state and traces for
  commands that do nothing without a Super NES (`OBJ_TRN`, `ICON_EN`
  suppression, packet "busy" windows, diagnostic request records).
- Its two slices for `SOUND`/`SOU_TRN` and `DATA_TRN`/`JUMP` were dropped
  as "inconclusive": they need a whole Super NES.
- A `_TRN` transfer that copied `$8000–$8FFF` instead of reading the
  picture broke Donkey Kong, which uses signed tile addressing; and Space
  Invaders ends a transfer with the LCD off, so the last complete picture
  must be kept.
- It reports that public test ROMs cover the packet wire and `MLT_REQ`
  only; everything else was checked with synthetic tests.

## Decisions

D1–D3 are the maintainer's. D4–D17 were proposed here and confirmed by
the maintainer one at a time when the code started (2026-12-12); D12
was made exact in the first step, as it says.

### D1. Scope (maintainer, roadmap)

The SGB and SGB2 CPU models with their clocks and boot ROMs, command
packets over P1, the ICD interface tested with a fake host, the Super NES
side in HLE as SameBoy does, and the 256×224 picture in the SDL3 player.
The SGB2's link connector waits for phase 14; a low-level Super NES waits
for phase 22.

### D2. SameBoy is the default (maintainer)

Where a choice is open, gb-c follows SameBoy. Q2 asks how far that goes
for the cases SameBoy itself marks unverified.

### D3. The SGB tests run on the SGB (maintainer, 2026-12-11)

A test that names the Super Game Boy (Mooneye's `S`, SameSuite `sgb/`,
`sgb-ext-test`) is registered on the SGB, NTSC, and not on the SGB2 or on
PAL. The SGB2 keeps the one test that names it, `boot_regs-sgb2`, and what
Q5 decides.

### D4. Three models, the rate inside the model

`gb_model` gains `GB_MODEL_SGB_NTSC`, `GB_MODEL_SGB_PAL` and
`GB_MODEL_SGB2`, with `GB_MODEL_SGB` a name for the NTSC one, as SameBoy's.
PAL and NTSC are two models and not a frontend setting because the
cartridge clock's second depends on the rate (M2). A new call,
`gb_clock_rate(model)`, gives the clocks in a second; `GB_CLOCK_HZ` stays
as the Game Boy's. The MBC3's and HuC3's second, the frontend's pacing and
the audio output module's resampling take the model's rate; inside the
core nothing else changes.

### D5. Boot ROMs, power-on RAM and the state at `$0100`

`sgb_boot.bin` and `sgb2_boot.bin` join `tests/roms/bootroms.cmake` with
their SHA-256, fetched and never stored. The core does not check which
boot ROM it is given (phase 12, D9). Power-on RAM follows `reset_ram()`
(M2). The post-boot state of each model is dumped from SameBoy and
committed, as the MGB's was, and regenerated by a test.

### D6. The core's SGB cases, each behind a comparison

Cases a to j of M3 enter where each mechanism lives, read from the model
(phase 12, D8), each with a `sameboy-compare` ROM or a unit test that turns
red without it, as the MGB's cases did (phase 12, D12). Subject to Q2.

### D7. The ICD interface is how the core meets its host, always

On an SGB model the core computes no joypad lines of its own:
`gb_set_joypad()` has no effect, P10–P13 are what the host last gave
`gb_icd_set_joyp()`, a falling line raises the joypad interrupt
(`GB_icd_set_joyp()`, `Core/joypad.c:146`), and every `JOYP` write
reaches `joyp_write`, from inside which the host may call
`gb_icd_set_joyp()`. That is SameBoy's `_NO_SFC` core, and it is the only
SGB core gb-c has: the HLE of D8 is one host and bsnes will be another.

`icd_pixel`, `icd_hreset` and `icd_vreset` are driven too. The core calls
`icd_pixel` 160 times and then `icd_hreset` when a line's mode 3 ends,
from its framebuffer, instead of once per pixel from the FIFO: the order a
host sees is the same, and the hot loop gains no branch (`AGENTS.md`,
"Timing model"). `icd_vreset` comes where SameBoy's does.

A **fake host** in the unit tests records every call and checks them:
160 pixels per line and 144 lines per frame, equal to the framebuffer; a
`joyp_write` per write with its value; the interrupt on a falling line
and none on a rising one; nothing called on a model that is not an SGB.

As built (fourth step), with what D7 did not say: a host that wants
pixels lends a framebuffer, `JOYP`'s bits 5–4 are stored whether or not
the host listens, and the bench's frame on an SGB is the host's ("Step 4
as built").

### D8. The Super NES side is a library outside the core (Q1, decided: D18)

`src/sgb/` with `include/gb/gb_sgb.h`, as `src/audio/` is for sound: the
packet machine, the header packets, the player counter, the 17 commands,
the transfers and the composition of the 256×224 picture, in portable
integer C with no allocation, its state in a struct the frontend holds.
It is fed by `joyp_write` and by the finished framebuffer at each frame's
end, and it answers through `gb_icd_set_joyp()`. Its output is a 256×224
buffer of RGB555 colours, which the frontend converts as it does the
DMG's shades; SameBoy's colour correction curve is the frontend's.

Its pieces follow SameBoy function by function, rewritten in standard C:
`GB_sgb_write()` has GNU `?:`, `command_ready()` reads packets through
packed structs and `*(uint16_t *)`, which rules 1 and 4 forbid.

### D9. The header reaches the library through the wire, or by hand

With a boot ROM the library hears the six header packets (M4). From the
post-boot state there is no boot ROM to send them, so the frontend hands
the library the same header bytes with one call, the 76 of `$0104–$014F`
(the six packets carry fourteen each and the last one six), and the library
treats them as the packets' payload. The core never looks at the header
for this.

### D10. What the library leaves out

`SOUND`, `SOU_TRN`, `DATA_TRN`, `JUMP`, `OBJ_TRN`, `PAL_PRI`, `ATRC_EN`,
`TEST_EN` and `ICON_EN`, as SameBoy; no packet "busy" windows and no
diagnostic records (gb-cycle's lesson). The jingle stays out in every
answer to Q3: it is not deterministic.

### D11. The transfers read the last complete picture

The library keeps its own copy of the last complete 160×144 picture and a
`_TRN` reads that copy three frames after its command, as SameBoy's
`screen_buffer`; a frame with the LCD off (`GB_PIXEL_LCD_OFF`) leaves the
copy as it was (M3 g; gb-cycle's Space Invaders lesson).

### D12. The bench

- `gb_rom_test()` and the three tools take `sgb`, `sgb-pal` and `sgb2` in
  `MODELS` and `--model`; on those models `tools/common` attaches the
  library, with the input script feeding player 1.
- `gb_mooneye_test()` learns the suffixes: no suffix, `-GS` and `-S` add
  `sgb`; `-sgb` is `sgb` alone and `-sgb2` is `sgb2` alone (D3). The three
  `-S` tests run on `sgb2` too, as the gate lists them ("Test lists"): S
  names both SGBs in Mooneye's naming.
- The `framebuffer` detector keeps judging the Game Boy's 160×144 shades,
  which is what `sgb-ext-test.png` shows.
- `tools/sameboy-compare` runs SameBoy's HLE models against gb-c with the
  library: `frames` compares the composed 256×224 picture, RGB555 against
  SameBoy's with its colour correction off. The 106 frames SameBoy holds
  the CPU (M8) are handled as Q3 decides.
- The trace comparisons (`compare`, the post-boot dump, the power-on RAM)
  run against SameBoy's `_NO_SFC` models, the Game Boy side alone, which
  is what gb-c's core is (D7, D18). Amended in the first step, on the
  review of PR #195: SameBoy's HLE holds the CPU before the boot ROM's
  first instruction, 106 × 70,224 = 7,443,744 clocks that a trace from
  `$0000` counts and gb-c's core, never held, does not, and it hands over
  `JOYP` as `$FF` where the `_NO_SFC` models leave `$3F` (measured on
  ea667ad7: `CY` at `$0100` 9,399,656 against 1,955,912, `DIV` the same).
  Until the library lands, `frames` and `audio` refuse the SGB models.
  Amended in the fourth step: `frames` takes them, comparing the picture
  the ICD interface hands over on both cores, and a run with an input
  script drives `JOYP`'s lines as a host with one controller ("Step 4 as
  built"); `audio` still refuses them.

### D13. The gate's own ROMs

Synthetic `sameboy_frames` ROMs, generated by the tool as phase 12's
`LCDC` family was: one per command group of M5, sending real packets and
drawing real transfers, so every command the library takes has a test
that turns red without it; one writing `BGP` and `LCDC` in mode 3 for
cases a and b of M3. Public test ROMs cover only the wire and `MLT_REQ`.

### D14. Hacks

H2 (the `STAT` write) applies to the SGB models, as SameBoy's
`GB_CONFLICT_STAT_DMG` is in `sgb_conflict_map`. H1 does not: SameBoy's
SGB `LCDC` write has no pixel-0 case and aborts the object fetch at once.
The first pixel's rule (phase 12, D19) and the `LCDC.5` clear (D25) stay
with the DMG models: the SGB's oracle is SameBoy, as the MGB's.

### D15. Save states

The core's state gains what D7 adds (the four ICD lines), behind the
model, so a DMG or MGB state keeps its bytes and its committed digest. The
library serialises its own state field by field with explicit byte
order, and the envelope carries it as a second block that only an SGB
state has. The format's version does not change; a state without the
block is refused on an SGB model and a state with it on any other. The
round trip of phase 11 runs on one ROM per SGB model, cut while a packet
and a transfer are in flight.

### D16. Budgets

A row for the library in `AGENTS.md`: `src/sgb/` with its header, 900
lines, strict. SameBoy's `sgb.c` has 947 with its animation and jingle,
about 770 without. The core's rows do not move; if the joypad's 250 does
not hold the ICD lines, the work stops and the maintainer is asked.

### D17. Order of the work

1. Lists and bench: the models in `MODELS` and `--model`, the boot ROM
   sources, the Mooneye suffixes, `sameboy-compare` on the SGB models; every
   new test registered and pending.
2. The models in the core: `gb_model`, `gb_clock_rate()`, the cartridge
   clocks' second, power-on RAM, the post-boot states (D4, D5).
3. The core's SGB cases (D6), one comparison each.
4. The ICD interface and the fake host (D7).
5. The library, first half: the wire, the header packets, the players
   (M4, M6). SameSuite `sgb/` and `sgb-ext-test` pass here.
6. The library, second half: palettes, attributes, transfers, mask, border
   and composition (M5, M7), against D13's ROMs.
7. Save states (D15).
8. The SDL3 player (Q6, D23) and the borrowed border (D25).
9. Closing: the commercial ROMs, the dossier review, the held-out run.

Steps 3 and 4 touch different files and may go in parallel if the
maintainer allows it; so may 5–6 and 8 once 4 is merged.

Amended on 2026-12-12 (D26): step 3 is split around step 4. Its first
part is the SGB2's OAM corruption reads, the one case a trace sees; the
other cases of M3 follow the ICD interface, which the bench needs to
compare them with SameBoy ("Step 3 as built, first part").

### Step 2 as built

`gb_init()` takes the three models, and `gb_clock_rate(model)` gives each
one's clocks in a second (0 for a value that is no model). The cartridge
keeps no rate of its own: `gb_cart_advance()` and `gb_cart_save_battery()`
take the second's length from the core, which reads it from its model, so
the MBC3's and the HuC3's clocks count the model's second
(`test_battery`, on the DMG-B and the three SGB models). The frontend's
pacing and the output module's resampling still take the Game Boy's rate:
they are step 8's (D23).

**Power-on RAM.** The SGB's is the DMG-B's; the SGB2's WRAM is `$55` XOR
the AND of three draws per byte, which also moves every later draw
(`sameboy_power_on_ram@sgb`, `@sgb2`, after the boot ROM on both cores).

**The handoff comes at one of eight times.** The boot ROM builds the six
header packets in WRAM, `$C000–$C05F` (command bytes `$F1`, `$F3` … `$FB`,
each packet's checksum the sum of its header bytes), and leaves them
there. It then sends them over `P14`/`P15`, and its bit loop is 4 clocks
shorter for a 1 than for a 0. After each packet it waits for line 144
four times, reading `LY` every 32 clocks, which takes back every whole 32
clocks the bits gained and keeps the rest. So the handoff's time depends
on the count of 1 bits in the 96 packet bytes modulo 8: the fetch of
`$0100` ends 1,955,904 + 4 × ((4 − ones) mod 8) clocks after power-on.
SameBoy, which runs the same boot ROM, hands over at those times: its two
committed dumps are 8 and 24 clocks late (`post-boot-sgb-checksum-*.txt`,
`DIV_COUNTER` `$D84C` and `$D85C`). `gb_reset()` with no boot ROM
therefore does the boot ROM's arithmetic once, as `boot_rom_flags()`
does for F on the DMG: `sgb_boot_packets()` writes the packets to WRAM
and returns the delay, which runs the counter, the PPU's dot and CH4's
alignment on. The reset so reads the cartridge's header, as it does for
F on the DMG, and the maintainer keeps it (D28). `test_boot_handoff@sgb`, `@sgb-pal` and `@sgb2` hold the
reset to gb-c's own run of the boot ROM for a header at each of the
eight times and for one with nearly every bit set, WRAM included. VRAM
and the stack bytes below `$FFFE` are not reproduced, as on the DMG-B
(phase 4, D9). The packets are not sent to anyone at a
start with no boot ROM: the library gets the header by a call (D9).

**The state at `$0100`**, each unit's in its own reset, from SameBoy's
dumps (`test_post_boot`, regenerated by `sameboy_post_boot_*@sgb`,
`@sgb2`): A = `$01` (the SGB2 `$FF`), F = `$00` whatever the header,
BC = `$0014`, DE = `$0000`, HL = `$C060`, SP = `$FFFE`; the counter at
`$D844` and the PPU in line 153, dot 143, at the earliest handoff; the
serial clock low; `JOYP` with both select lines high, as the boot ROM's
last packet leaves them; `NR52` = `$F0`, since this boot ROM plays no
tone, with `NR14` = `$07` and CH1 never triggered. The SGB PAL is the
SGB NTSC but for its rate: `test_state` runs both and finds their states
equal but for the model, and `sameboy_compare_sgb-pal_boot_rom_*` holds
its boot to SameBoy's PAL model.

**What stays red, by name.** SameSuite's two `sgb/` ROMs and
`sgb-ext-test` wait for the library (step 5; `GB_ROM_PENDING`). The three
OAM corruption comparisons on the SGB2 (`oam-bug-read`, `-read-inc`,
`-read-edge`) differ from SameBoy at entries 3,155, 3,155 and 3,227, the
SGB2's own reads (M3), and are pinned to that first difference until
step 3 lands them. Every other SGB test registered in step 1 passes:
Mooneye's boot tests with the boot ROM and from the post-boot state, the
tests with no suffix or `-GS`, `dmg-acid2`, the boot ROM traces from
`$0000` on both models and `cpu_instrs` from the handoff.

### Step 3 as built, first part: the SGB2's OAM corruption reads

Case i of M3, in `oam_bug.c`, read from the model. On the SGB2 a read in
a row with `(row & $18) == 0` takes `bitwise_glitch_tertiary_read_2` on
rows `$20`, `$60` and `$80`, where the DMG-B has a formula per row, and
`bitwise_glitch_quaternary_read_sgb2` on row `$40`, which also meets
OAM's first word (`Core/memory.c:87`, `:211-230`). Row `$80` still lands
on row `$00`. A third case was not in M3's table, which listed the uses
of `GB_is_sgb()` and of the SGB models by name: SameBoy's SGB2 is in the
MGB's family (`Core/model.h`), and one read is chosen by the family, the
one at the row `$A0` edge with the address's bits 2–1 clear, which takes
`bitwise_glitch_read` as the MGB's does (`Core/memory.c:583`). The only
other use of the family, the window's lost column, excludes the SGBs by
name (case e).

Phase 5's sweeps on the SGB2 hold the three: `oam-bug-read` and
`oam-bug-read-inc` turn red without either row formula, and
`oam-bug-read-edge` without any of the three. The same sweeps on the
SGB hold that it reads as the DMG-B. With its header,
`oam_bug.c` has 274 of its 400 lines.

**The other cases wait for the ICD interface.** SameBoy's `_NO_SFC`
models, which the traces are compared with (D12), give their picture
only through the ICD pixel callback and read no button: `GB_update_joyp()`
returns at once on them, so `JOYP`'s lines move only when the host calls
`GB_icd_set_joyp()`. A trace therefore sees none of cases a, b, e, f, g
and h, which change pixels or where a frame ends, nor c and d, which
need a line pulled low: `joypad-select` on the SGB leaves SameBoy at its
first read with a button held. They enter once the ICD interface (D7) is
live on both sides of the bench, each behind a comparison of the pixel
stream or of `JOYP`. The maintainer set the order on 2026-12-12 (D26):
this first part, then the ICD interface (step 4), then the other cases.

### Step 4 as built: the ICD interface and its fake host

The four callbacks and `gb_icd_set_joyp()` are live on the three SGB
models and do nothing on any other (D7). `tests/unit/test_icd.c` is the
fake host: it records every call and holds the interface to D7, each
case red before the change.

**The joypad** (`joypad.c`, 248 of its 250 lines with its header). An SGB
model has no matrix: the buttons of `gb_set_joypad()` reach neither
`JOYP` nor `IF`, P10–P13 are what the host last gave
`gb_icd_set_joyp()`, read at once, and a line that falls requests the
interrupt (`Core/joypad.c:146-159`). Every `JOYP` write calls
`joyp_write` with the byte written, changed or not, and bits 5–4 switch
with no delay, so cases c and d of M3 are in with this step: an SGB has
no rows for a delay to wire. One difference from SameBoy is kept on
purpose: with a `joyp_write` callback set SameBoy leaves `JOYP`'s bits
5–4 as they were (`Core/memory.c:1593-1596`, the write goes to the
callback and nowhere else), and without one it stores them. gb-c stores
them always, as an output latch reads back (Pan Docs, "Joypad Input") and
as Mooneye's `boot_hwio-S` and the boot ROM's own packets need; the
comparisons run SameBoy without that callback.

**The picture** (`ppu.c`). As a visible line's mode 3 ends the core calls
`icd_pixel` 160 times, from the framebuffer's row; `icd_hreset` comes as
the line ends and `icd_vreset` as line 153 ends, where SameBoy's do
(`Core/display.c:2147`, `:2247`). SameBoy hands each pixel over as it
leaves the FIFO (`:790-794`): the calls and their order are the same, and
so is what a line cut short leaves with the host. When the LCD is turned
off in the middle of mode 3 the core hands over the pixels that had left
and no reset; turned off in HBlank, the line's 160 pixels are with the
host and its reset never comes, so the host's row count stays where
SameBoy's `current_lcd_line` does (`test_icd`, "LCD off inside a line",
the write swept over a line). The first version of this step sent the
reset with the pixels, as D7 worded it; the review of PR #202 showed the
two cuts apart from SameBoy, and the reset moved to SameBoy's point. Two
things follow from reading the framebuffer, and the public header now
says both: a host that wants pixels lends a framebuffer
(`gb_set_framebuffer(NULL)` was documented "for hosts that only use ICD
pixels", written before D7; the maintainer keeps it, D29), and the debug layer masks reach the ICD's
pixels, as SameBoy's switches do. The library's transfers (step 5) will
so read a masked picture, where phase 9 said a mask changes no emulated
state (D16 there): the core's state stays untouched, the library's does
not. The maintainer keeps it as SameBoy has it, a debug switch that the
host sees (D27, 2026-12-12). When the pixels
reach the host inside a line matters to no HLE host; bsnes' LLE of the
ICD2 (phase 22) reads rows as they fill, and is checked then.

**The bench is a host on both cores** (`tools/sameboy-compare`, D12).
On an SGB model `frames` compares the picture the interface hands over:
each side puts a pixel at the column and row the two resets count, and a
frame is whole at the 144th horizontal reset since the vertical one. That
is the host's frame, not the vblank callback's: on SameBoy's SGB the two
part when the LCD is turned off and on again (below). A run with an input
script drives the lines as a host with one controller
(`rt_script_host_lines()`, `tools/common/script.h`): at every instruction
boundary each core gets, through its own `icd_set_joyp`, the lines its
`JOYP` selection reads with the script's buttons held, `$F` with no row
selected. Both cores so see a selection answered one instruction late,
the same way; the real answer, inside the write, is the library's
(step 5) and the unit test's.

Registered on the SGB and the SGB2 (`tests/sameboy-compare/sgb.cmake`):
`joypad-dispatch-select` (the first joypad ROM with both rows selected by
a write of its own, since the SGB's boot ROM leaves none selected),
`joypad-select` and `stop-wake` as traces, and as pictures the 17
synthetic ROMs of earlier phases that already agree (the window's `WX`
and `WY` ROMs, `objects-scy`, `LCDC.2`, `.3`, `.4`, `.6` in mode 3) and
the six of the OAM DMA against the PPU. The interrupt on a falling line,
the lines, the pixels' source and each reset turn one of them or a unit
test red when taken out.

**What still differed was the rest of M3**, each behind a comparison
that can see it: 44 synthetic ROMs on the SGB and the SGB2 alike, and
`icd-lcd-off` (`tools/sameboy-compare/icd_rom.c`), which turns the LCD
off once a frame at every M-cycle of a line. The third step's second
part lands them ("Step 3 as built, second part"). `joypad-dispatch` and
`stop-halt-dma` wait for a button with the selection the boot ROM left
and are not for the SGB; `stop-frames` has no host frame, since a
stopped SGB hands over no line.

**Cases f and g, read again.** SameBoy's SGB hands a frame over when its
`current_lcd_line` reaches 144, a count of the lines drawn that only the
end of line 153 sets back to 0 (`Core/display.c:2143-2150`, `:2245`).
Turning the LCD off and on does not reset it, so the first frame after
the LCD turns on is handed over early, at the line where the count
reaches 144, or not at all if the LCD was turned off in VBlank, the count
already past 144: `palette-bgp-1` shows it, with no vblank callback
between the LCD turning on and the end of the second frame. It is the
count the bench's host keeps, so f and g can be stated as one mechanism,
the SGB's frame ends at the 144th line since the vertical reset.

### Step 3 as built, second part: palette and `LCDC` writes, the window

Cases a, b and e of M3, each read from the model where its mechanism
lives.

**a. Palettes** (`bus.c`, `lands_early()`). `BGP`, `OBP0` and `OBP1` land
whole 1 clock before the M-cycle (`GB_CONFLICT_READ_NEW`), with no clock
of the old value OR the new one.

**b. `LCDC`** (`bus.c`, `land_write()`), as SameBoy writes it
(`GB_CONFLICT_SGB_LCDC`, `Core/sm83_cpu.c:248-259`): the new value 2
clocks before the M-cycle, the old one back at once, and the new one for
good a clock later. M3's table read this as "the value lands two clocks
early"; it does not. The PPU reads the old value for that clock, so every
bit lands 1 clock before the M-cycle, a set bit 0 a clock later than on
the DMG-B. What happens early is what a write does as it lands: an
object fetch is aborted (SameBoy's comment names it, "Hack to force
aborting object fetch"), and the LCD turns off a clock sooner, which
`icd-lcd-off` sees as one pixel fewer. A write that changes `LCDC.7` is
the one place where gb-c does not run SameBoy's three writes as they
are: an LCD turned off would be on again for the clock of the old value,
and SameBoy's PPU does nothing in its first clock after turning on
(`Core/display.c:1660-1662`), where gb-c's evaluates `STAT` as the write
lands. So the LCD turned off is off from the first write, and one turned
on is on from the last; Mooneye `stat_lyc_onoff` on the SGB, which reads
`STAT`'s bit 2 after turning the LCD off, turned red with the three
writes. Two things follow in the PPU:

- The window's insertion glitch is not turned off by a write that
  clears `LCDC.5` while the window is fetched: that step is in the DMG's
  case only (`sm83_cpu.c:241-243`), so the SGB pushes the colour 0 pixel
  (`write_lcdc()`).
- An aborted fetch leaves its object selected, and with `LCDC.1` back for
  a clock an object at X = 0 holds the pixels, as SameBoy's
  `render_pixel_if_possible()` does on every model
  (`Core/display.c:660-665`). Phase 4 left this out, no test seeing it
  (phase 4, D8, amended 2026-12-04); `objects-lcdc1-e14` on the SGB sees
  it at frame 192, so `pop_pixel()` now has it, on the SGB models
  alone. SameBoy's line is every model's, but in gb-c only the SGB's
  write reaches it: the object leaves the selection a dot after the
  abort, so `LCDC.1` must be set again inside that dot, which two
  writes of the CPU cannot do and the SGB's one write does. On the DMG
  models gb-c lands the abort with the whole value, when `LCDC.1` is
  already clear (phase 4, D8; `docs/HACKS.md`, H1), and the `LCDC.1`
  ROMs never meet the condition there (counted on the DMG-B: 0 times
  in 600 frames of each). With no test of another model that could
  turn red, the case stays out of them (review of PR #204).

Hack H1's two cases are not the SGB's: its write has no pixel 0 case, and
the abort comes from the write itself. The first pixel (phase 12, D19)
and the early clear of `LCDC.5` (D25) are the DMG's, on photographs of a
DMG, and stay out of the SGB.

**e. The window** (`ppu.c`, `window_check()`). A window started when `WX`
is 6 more than the pixel about to leave keeps its column on the SGB and
the SGB2, which have no LCD (`Core/display.c:1904`). The condition now
names the two models that lose it, the DMG-0 and the DMG-B.

**Tests.** `tests/sameboy-compare/sgb.cmake` registers the 44 ROMs for
1,700 frames and `icd-lcd-off` for 400 on each model, 90 comparisons.
`test_ppu` has four cases on the three models, three with the DMG-C's
sweeps: a palette that only sets bits is seen a clock later than on the
DMG-B; `LCDC`'s fetcher bits land alike and a set bit 0 a clock later;
the late window keeps its column; and an LCD turned off keeps `STAT`'s
bit 2.

**Cases f, g and h are not in this part.** f and g are one count of
lines (above), and that count is state the core does not hold: it
decides when the core's own frame ends on an SGB model, which no ICD
call carries. It comes in a part of its own, with its field in the
state (third part, below). Case h, shade 0 from a stopped Game Boy, is in SameBoy's HLE
branch alone (`Core/display.c:752`, `gb->sgb`); its `_NO_SFC` models
hand over no pixel while stopped, and neither does gb-c, so nothing
enters the core for it.

### Step 3 as built, third part: the SGB's frame

Cases f and g (D30). `gb_ppu` holds `lcd_line`, SameBoy's
`current_lcd_line`: on an SGB model it counts each visible line as the
line ends, the end of line 153 clears it, and nothing else does, not the
LCD turned off or on. It is 8 bits wide and wraps, as SameBoy's
(`Core/gb.h:619`). The core's frame on an SGB model, the vblank callback
and where `gb_run_frame()` returns, ends when the count reaches 144,
before that line's horizontal reset (`Core/display.c:2142-2150`), and
no longer at line 144's VBlank (`:2189-2199`). The frame after the LCD
is turned on is not hidden (`Core/memory.c:1530-1531`), and no SGB frame
is filled blank (`Core/display.c:225`).

What follows from the count, each with a case in `test_icd`:

| The game | The frame |
|---|---|
| Leaves the LCD on | Ends as line 143 does, 5 dots before the VBlank interrupt |
| Turns it off and on in line 2 | Ends 142 lines later, as line 141 does, with the picture drawn; the next one is whole again |
| Turns it off and on in line 145 | The count stands at 144, passes 255 and wraps to 32 in the 144 lines that follow: no frame ends until the vertical reset and 144 lines more, nearly two LCD frames |

The boot ROM hands over on line 153 with the count at 144, and a reset
with no boot ROM sets it so (`test_boot_handoff` compares it). The
count is in the state of the three SGB models alone, after the PPU's
other fields, so the other models' states keep their bytes and their
committed digests, and the format's version does not change (D15).
`state.c` has 579 of its 600 lines.

**The write that turns the LCD off.** SameBoy's SGB puts `LCDC`'s old
value back between its two writes (case b), so a write that turns the
LCD off turns it on once more on the way, and turning it on ends a
frame when more than 10 lines' clocks have passed since the last one
(`Core/memory.c:1519-1524`). gb-c does not replay that bounce for
`LCDC.7` (second part), so `write_lcdc()` ends that frame itself on an
SGB model. `icd-lcd-off` does not see it, since it turns the LCD on
again two instructions later and that write ends the frame instead (the
review of PR #205 showed it); `icd-lcd-wait` does: it leaves the LCD off
for about ten lines, and its second half, which turns it off in line 2,
turns red without it, as does `test_icd`'s case of the LCD turned off
and left off.

**The clocks since the last frame, by the stretch.** Both cores add a
stretch's clocks to the count of clocks since the last frame before
they run it, and a frame that ends inside the stretch sets the count
to 0 (`Core/display.c:1581`, `:176`; `gb_ppu_advance()`), so the count
is not the clocks since the frame but those of the stretches after the
one it ended in. The write that turns the LCD on compares it with 10
lines' clocks, so the stretches must be SameBoy's. They were not in one
place: SameBoy applies its pending clocks before an IDU cycle
(`cycle_oam_bug()`, `Core/sm83_cpu.c:326-334`), and gb-c did so only
when the IDU's address was in OAM, running that M-cycle and the next in
one stretch otherwise. With line 143 ending in the M-cycle of a `JR`'s
IDU step, SameBoy's count was 4 clocks ahead and one write in the sweep
ended a frame on SameBoy alone (the review's probe: the LCD off at line
144, 150 turns of a loop and 72 `NOP`s, on). `gb_cpu_cycle_idu()` now
catches the PPU up whatever the address. The first half of
`icd-lcd-wait`, which turns the LCD off in line 144, turns red without
it on the SGB models.

SameBoy's stretch is the same on every model, and so is its write that
turns the LCD on, so the DMG models had the same difference, on a frame
they end with the LCD off. It landed on the SGB
models first, since the count is in the state and on every model it
moves 9 of the DMG-B's committed state digests, which the gate asks to
keep; the maintainer then chose every model (D31). Only those nine
digests changed, the only failures of the whole suite before they were
set again: the PPU sees the same clocks in the same order, and every
picture, trace and audio comparison keeps its verdict.

On the DMG models the frame is line 144's VBlank, 5 dots after an SGB's,
so the phase that puts it in a `JR`'s IDU step is another:
`icd-lcd-wait-4`, the same ROM with four `NOP`s after the LCD is turned
on, compared on the DMG-B and the MGB. Without the change the blank
frame SameBoy ends at one write is missing and every later picture is a
frame off (frame 541, measured; the review of PR #206 found the phase).

A known difference stays, in interrupt dispatch. SameBoy applies its
pending clocks at the dispatch's `PC` step and not at its `SP` step,
which only triggers the OAM corruption and adds 4 clocks
(`Core/sm83_cpu.c:1665-1669`), so those two M-cycles are one stretch of
8 clocks; gb-c reports both to the bus as IDU cycles and runs them as 4
and 4. A frame that ends in the first of them leaves SameBoy's count at
0 and gb-c's at 4. No test sees it: it needs an interrupt dispatched as
line 143 or 144 ends and the LCD turned on 10 lines later to the
M-cycle. It is left until a test shows it, since telling the two steps
apart needs a new call between the CPU and the bus.

**The bench.** `sameboy-compare frames` on an SGB model now compares the
vblank callbacks of both cores beside the host's picture. Those called
with `LCDC.7` set are the frames the count ends: their number, and the
clocks at the end of the instructions they ran in, must be the same.
Those called with `LCDC.7` clear only pace a screen that is off, and
are counted. The 136 comparisons of pictures registered on the SGB and
the SGB2 were red on it before the count and pass with it.

**A known difference of 4 clocks, with the LCD off.** With the LCD off
SameBoy ends a frame every 70,224 clocks, and gb-c does too. On an SGB
SameBoy's come 4 clocks sooner: when the LCD goes off it sleeps for a
frame less the clocks since the last one, a figure that already holds
the first block it runs after the write, and then takes that block off
again. The block is 1 clock after the DMG's `LCDC` write, which never
shows on the 4-clock grid, and 5 after the SGB's (`pending_cycles = 5`,
`Core/sm83_cpu.c:258`; `Core/display.c:1581, 1648-1653`). That is
SameBoy's own bookkeeping of its pacing, not something a Game Boy does,
so gb-c does not copy it, and the bench counts those frames without
their clocks. Measured: with 4 clocks taken off gb-c's period on the
SGB every comparison matched to the instruction.

### Step 5 as built: the library's first half

`src/sgb/sgb.c` with `include/gb/gb_sgb.h`, the library `gb::sgb`: 288
lines of the row's 900. It links none of the core's code and its state
is a struct of known size the caller holds. Three pieces, each SameBoy's
function rewritten in standard C (D8):

- **The wire** (`gb_sgb_joyp_write()`; `GB_sgb_write()`,
  `Core/sgb.c:428-502`). The library keeps the two select bits of the
  last write, which SameBoy reads from `JOYP` before it stores the new
  value. After `gb_sgb_reset()` they are low, as the core's reset leaves
  them (`Core/gb.c:1725`), so the boot ROM's first write of `$30` opens a
  packet as it does in SameBoy.
- **The header** (`command_ready()`, `Core/sgb.c:152-185`): the checksum,
  the six parts, and the lock for a header without `$03` at `$0146` and
  `$33` at `$014B`. The table of palettes by title (D21) comes with the
  palettes, in the second half.
- **The players** (`Core/sgb.c:383-390`, `:443-448`;
  `Core/joypad.c:85-134`): `MLT_REQ` with its three-player increment, the
  step on each rise of P15, and the four lines, which
  `gb_sgb_joyp_write()` returns for `gb_icd_set_joyp()` so that the host
  answers inside the write.

**One departure from SameBoy, which a host cannot avoid.** SameBoy takes
the header packets while its boot ROM is mapped (`boot_rom_finished`,
`Core/sgb.c:153`). The ICD interface does not tell its host that, and
nothing on the Super NES side knows it either. The library takes them
until the last one, `$FB`, or until `gb_sgb_set_header()` (D9). With the
SGB's and the SGB2's boot ROMs the two are the same, since `$FB` is the
last packet either sends before it unmaps itself. They would differ for
a boot ROM that sent `$FB` and then another header packet, which is
neither of them. After the header a game's command `$1E` or `$1F`, whose
first byte looks like a header packet, is dropped, as in SameBoy.

**The bench.** `gb-romtest` gives every SGB model the library as its
host: `joyp_write` goes to it and its lines come back, and a script's
buttons are its first controller's. With no boot ROM it hands the header
over by D9's call, the one place where a tool reads the header for the
library, as a frontend will; the three ROMs are registered that way too
(`*-post-boot`), so the call has a test. `tools/sameboy-compare` keeps step 4's
one-controller host on both cores until the second half compares the
composed picture with SameBoy's HLE (D12).

**Tests.** `test_sgb`, eleven cases fed with the `JOYP` writes a game
makes: the reset, `MLT_REQ` for one, two, three and four players, the
wire (no command before the stop bit, no bits without a reset pulse, a
reset pulse in the middle and where the stop bit was due), a command of
two packets, a first byte asking for no packets, the header that unlocks
and the three that lock (no `$03`, a wrong checksum, no `$33`), a part
numbered 6 or 7, the header by hand, and the rows per player. Each of
19 single-line changes to `sgb.c` turns one of them red. The three ROMs
the first step left pending pass and `GB_ROM_PENDING` is empty:
SameSuite `sgb/command_mlt_req` and `command_mlt_req_1_incrementing`,
and `sgb-ext-test`, which matches the shootout's picture from frame 220
on (budget 460; D20's start will add its 106 frames).

**A script's buttons land at once.** `gb-romtest` drives the lines at
the instruction boundary where a script changes a button. SameBoy's HLE
marks the change and moves the lines when its clocks next advance
(`GB_set_key_state()`, `GB_joypad_run()`, `Core/joypad.c:161-170`,
`:212-219`), as gb-c's matrix does on the DMG (phase 6, D2). No test
registered on an SGB model has a script yet, so nothing measures it; the
second half, whose bench compares with SameBoy's HLE under a script,
settles where the host applies them. The library's state, its copy of
the select bits and a packet half heard included, joins the save state
in step 7 (D15), with a round trip cut in the middle of a packet.

**Left for the second half** (step 6): the commands of M5, the picture,
D20's start (the CPU held for 106 frames is the host's to do, since it
is the host that runs the core) and D21's table.

### Step 6 as built, first part: the picture and the start

The second half comes in three parts: the composed picture with the
start (this one), the palettes, attributes and mask, and the transfers
with the border and D21's table.

**The picture.** The host passes the three ICD callbacks on to the
library: `gb_sgb_pixel()`, `gb_sgb_hreset()` and `gb_sgb_vreset()`. The
library keeps the Game Boy's screen as SameBoy's HLE does
(`screen_buffer`, `Core/display.c:752`, `:776`): a pixel is stored at the
column and line it arrives on while the line count is below 144, the
count being the 8-bit one of step 3's third part, and the picture is
whole when the count reaches 144. After the step in which the core's
vblank ran, the host calls `gb_sgb_frame()`, SameBoy's `GB_sgb_render()`
(`Core/sgb.c:584-770`): a whole picture replaces the one shown, a frame
with none keeps it, and the 256x224 picture is composed in 15-bit
colours, the screen at column 48 and row 40 through the palette SameBoy
starts with (`built_in_palettes[0..3]`, `sgb.c:75`, `:816-819`)
and black around it until a border arrives. The call is made after the
step, not inside the vblank callback: the core's vblank comes before the
144th line's horizontal reset, in the same line-end event.

**The start (D20).** The library counts its frames. `gb_sgb_holds_cpu()`
is true for the first 106, during which the host does not run the core
(SameBoy runs only its display with the LCD off, `GB_run()`,
`Core/gb.c:1197`), and the picture is black until the 210th frame:
SameBoy's `intro_animation` starts at -10 (`gb.c:1755`) and the picture
is drawn from 200 on (`sgb.c:667`). So the gate's "from frame 200" is
the 210th frame counted from power-on. `gb-romtest` does not hold the
CPU: its detectors read the core, not the composed picture, and the
budgets of the tests registered on the SGB models stand. The SDL3 player
holds it in step 8, which also hides the sound for those 210 frames. (Since
step 8 `gb-romtest` holds it too where it hosts the library's picture:
"Step 8 as built, first part".)

**The bench.** `sameboy-compare picture` runs SameBoy's HLE model
(`GB_MODEL_SGB_NTSC`, `_PAL`, `_SGB2`) against gb-c's core with the
library as its host, both from power-on, and compares the 256x224
picture of every frame, SameBoy's 8-bit channels cut back to the five
bits they came from (colour correction off). SameBoy's start animation
is not drawn, and its default border was emptied by marking every map
entry unused (`$0300`, `sgb.c:755`), so SameBoy too showed black where no
game had drawn; since D37 SameBoy is handed gb-c's default border
instead ("The default border"). In the first 209 frames only the
border around the screen is compared, since D38: SameBoy draws its
animation on the screen there. Registered on the SGB and the SGB2:
`palette-bgp-1`, `objects-obp0` and `window-lcdc5-1` for 500 frames, and
`icd-lcd-wait`, whose frames with the LCD off end no picture, for 800.
Measured beside them and not registered: the other 65 synthetic ROMs
the SGB models hold, 500 frames each, and `sgb-ext-test` for 600, with
no difference.

**A known difference: the LCD turned off inside a line.** `icd-lcd-off`
differs at frame 214, nine pixels of line 2. SameBoy's HLE stores a
pixel at the PPU's own column (`lcd_x`), which restarts at 0 when the
LCD is turned on again. The ICD interface carries no such event: a line
cut short by turning the LCD off gives no horizontal reset (step 4, as
SameBoy's `_NO_SFC` model, `display.c:2147`), so a host keeps the column
it had, and the first line after the LCD comes back, which has the same
line count, starts where the cut one ended. It is the difference between
SameBoy's two SGB models, not one of the library: the library is fed
only what the interface gives (D7, D18). It stays as it is, the first
difference accepted against SameBoy's HLE: `sameboy_picture_icd-lcd-off`
is registered on both models pinned to that frame, so a change that
moves it or removes it shows, and a commercial ROM that shows it would
reopen it.

**Tests.** `test_sgb` gains four cases (15 in all): the start's two
counts, the picture's place, palette and black surround, a frame with no
whole picture, and the pixel calls (a short line, a long one, an empty
one, a vertical reset inside a line, more than two bits in a pixel,
lines 144 to 255). Each of 12 single-line changes to the new code turns
one red. The library has 400 of its 900 lines.

**For step 7.** The picture's state joins the library's block: the
column and line, the whole-picture mark, the start's count, the palettes
and both screens. Two cuts are the delicate ones for the round trip: one
inside the 106 held frames, and one between the 144th horizontal reset
and `gb_sgb_frame()`, with the mark set.

### Step 6 as built, second part: palettes, attributes and the mask

**The commands.** `PAL01`, `PAL23`, `PAL03` and `PAL12`
(`pal_command()`, `Core/sgb.c:47-60`, `:190-201`) set colour 0, which
the four palettes share, and colours 1 to 3 of two of them. `ATTR_BLK`,
`ATTR_LIN`, `ATTR_DIV` and `ATTR_CHR` (`:202-346`) write the map of 20
by 18 cells that gives each 8x8 block of the screen its palette, and
`gb_sgb_frame()` colours a pixel with its cell's (`:676-680`). `MASK_EN`
(`:416-418`, `:660-712`) keeps the picture shown (1), blanks the screen
in black (2) or in colour 0 (3), or shows the Game Boy again (0); the
palettes and the cells go on changing behind it. A colour is 15 bits
wide: bit 15 is stored and not shown (`convert_rgb15()`, `:656`).
`DATA_SND`, `SOUND` and the other commands of D10 stay with no effect.
`PAL_SET` and `ATTR_SET` read what the transfers bring and come with
them, in the third part.

**`ATTR_LIN` one past each end (D32).** SameBoy takes row 18 and column
20 (`line > 18`, `line > 20`, `Core/sgb.c:314`, `:320`), one more than
the screen has, and writes at its flat index. Column 20 is then column
0 of the rows 1 to 17, inside the map, and the picture shows it; the
library does the same, and `sgb-attributes` sends it (maintainer's
decision, 2026-12-12: SameBoy is followed). What is left out is what
falls past the map's 360 cells, where SameBoy's index reaches the
attribute files that follow the map in its struct: the 20 cells of row
18 and the last cell of column 20 write the first 20 bytes of file 0
there, which `ATTR_SET` could later load. The library writes nothing
past its map, so after such a command and before an `ATTR_TRN`, file 0
is still empty in the library and holds those bytes in SameBoy. The
rows and columns further out (19 to 31, 21 to 31) are skipped by both.

**The bench (D13).** Three synthetic ROMs
(`tools/sameboy-compare/sgb_rom.c`) with the header a Super Game Boy
asks for fill the screen with one tile of two columns of each shade, so
that every cell shows its palette's four colours, wait for the start to
end and send their packets over `P1`, three frames apart:
`sgb-palettes` (the four palette commands, a colour with bit 15 set, and
between them `DATA_SND`, a mute `SOUND`, an unknown command and a first
byte with no packets), `sgb-attributes` (`ATTR_BLK` with every mix of
its control bits, rectangles on the edges, of one cell, inside out and
off the screen, 18 sets and 19; `ATTR_DIV` at rows and columns up to
30; `ATTR_LIN`, with 110 sets and 111; `ATTR_CHR` across, down, over an edge, to the last cell
and past it, from off the screen, and 65,535 cells) and `sgb-mask` (the
four modes while `BGP` changes the picture and the palettes and cells
change behind the mask). `sameboy-compare picture` finds no difference
from SameBoy's HLE on the SGB and the SGB2, for 300, 550 and 470 frames,
the end of each ROM's packets.

**Tests.** `test_sgb` gains six cases (21 in all), one per command
group, read through the composed picture. Each of 41 single-line changes
to the new code turns a unit case red, and 36 of the 37 tried against
the ROMs turn a comparison red too. The library has 594 of its 900
lines.

### Step 6 as built, third part: transfers, the border and the palettes by title

**The transfers (D11).** `PAL_TRN`, `CHR_TRN`, `PCT_TRN` and `ATTR_TRN`
(`Core/sgb.c:372-406`) only note where the data go and count three
frames; the third `gb_sgb_frame()` after the command reads them from
the picture as the ICD last handed it over, whole or not
(`:592-640`): the screen's cells, 20 to a row, each the 16 bytes of the
tile whose pixels it shows, two bit planes a row. 256 cells are
`PAL_TRN`'s 512 palettes, or one half of `CHR_TRN`'s 256 tiles (bit 0 of
its byte picks the half), `$88` cells are `PCT_TRN`'s map and palettes
and `$FE` cells `ATTR_TRN`'s 45 files. A second transfer command before
the first one's read takes its place. `PAL_SET` (`:347-371`) takes four
of the 512 palettes, colour 0 from the first, then an attribute file
when bit 7 of its tenth byte is set and the mask's end when bit 6 is;
`ATTR_SET` (`:407-414`) takes a file and has the same bit 6. A file
number past 44 changes nothing (`load_attribute_file()`, `:62-73`).

**The border.** The tiles and the map wait in a pending border. The
`PCT_TRN` read starts a count of 105 frames (`:638`): from the 41st
frame after it the border shown darkens a step a frame, at the 72nd the
pending one takes its place, black, and it brightens for 32 more
(`:717-741`); the fade subtracts from each 5-bit channel
(`convert_rgb15_with_fade()`). A map entry is a tile (bits 7-0), one of
four palettes of 16 colours (bits 11-10) and two flips (bits 14 and
15); SameBoy does not draw one with bit 8 or 9 set (`:755`), and
neither does the library. A tile's colour 0 shows the Game Boy's screen
inside the screen's rectangle and colour 0 of the Game Boy's palettes
around it; any other colour covers the screen, and the masks blank the
screen under the border, never the border (`:757-781`). Until a game
sends a border the library had none (D20), its map all entries that
are not drawn and the picture around the screen black; since D37 it
shows its own ("The default border").

**The palettes by title (D21).** When the header packets say the
cartridge does not ask for SGB functions, the library looks the 16
bytes of its title up in the Super NES program's table of 26 games and
takes the palette it names among the program's 32 (`Core/sgb.c:75-142`,
`:169-180`); with no match, and for a game that asks for SGB functions,
the first palette stays (`:816-819`). The table is fed only by the
header packets, or by `gb_sgb_set_header()` for a start with no boot
ROM (D9).

**Two known differences from SameBoy's HLE, both of its buffers.**
- *A line drawn in one piece goes to the wrong row.* SameBoy draws a
  line pixel by pixel into the row its count of lines names
  (`current_lcd_line`, `Core/display.c:752`, `:776`), the count step 3
  gave the core (D30), but when the CPU touches nothing during a whole
  mode 3 it draws the line in one piece into the row `LY` names
  (`render_line_sgb()`, `:1386-1388`). The two agree while the LCD's
  frame and the count are in step. A game that turns the LCD off in the
  first frame after turning it on leaves the count 112 lines ahead, and
  from then on SameBoy's picture depends on which lines its batching
  caught: measured on the first version of `sgb-border`, rows 0 to 24 of
  a frame held the new picture's lines 0 to 24 where the count puts
  lines 112 to 136. The library has one rule, the count, which is also
  what the ICD's resets give a host. The ROMs keep the LCD's frame and
  the count in step (a load waits for line 145 after turning the LCD
  on), so no comparison crosses the case.
- *What a border does not draw.* SameBoy never clears its output, so
  where a border draws nothing (an entry with bit 8 or 9 set) it goes on
  showing what an older border drew there, at the brightness of that
  frame. The library starts each frame from black. `sgb-border`'s three
  borders leave the same entries out, so both show black there.

**The bench (D13).** The ROMs' program changed: it numbers the screen's
cells with the tiles 0 to 255 and round again, so that the screen shows
the 4 KiB at `$8000` as a transfer reads them, and runs a table of
packets, bytes for `BGP`, waits and blocks of 4 KiB to copy to `$8000`
with the LCD off. Five ROMs join the three of the second part:
`sgb-transfers` (`PAL_SET` and `ATTR_SET` before and after their
transfers, palette numbers with their ninth bit and the bits past it,
the files 0, 44, 45 and 63, the file and the mask's end that `PAL_SET`
and `ATTR_SET` carry, the screen changed at once, one and two frames
after a transfer's command, and a second transfer command after the
first one's read), `sgb-border` (both halves of the tiles, a border
fading in, a second that takes its place, a third sent in the middle of
the second's fade, entries that are not drawn, colour 0 around the
screen with bit 15 set, and the masks under the border) and
`sgb-title-zelda`, `sgb-title-kirby` and `sgb-title-none` (no SGB
functions in the header; a title of five bytes and one of 16 that the
table has, and one that differs from it in the 16th byte; their
commands are not taken). `sameboy-compare picture` finds no difference
from SameBoy's HLE on the SGB and the SGB2 for 300, 470, 470, 450, 680
and 270 frames, the end of each ROM's table.

**Tests.** `test_sgb` gains five cases (26 in all): `pal_set`,
`attr_set`, `border`, `titles` and `transfer_reads`, the last for two
cases no ROM here takes (review of PR #212, S1, S2): a second transfer
command before the first one's read, which takes its destination and
its three frames, and a transfer under a frozen screen, which reads the
screen and not the picture shown. Of 39 single-line changes to the new
code, 38 turn a unit case or a comparison red (29 both, 8 only a
comparison, 1 only a unit case); the one left is equivalent (a fade of
31 or more leaves every 5-bit channel at 0). The library has 830 of its
900 lines, 31 of them the program's two tables.

### Step 7 as built: save states

**The core** (D15). Nothing to add: the four lines the host drives are
the joypad's `lines`, which every model's state holds, and the SGB's
count of lines joined the SGB models' state with D30. `test_state`'s
`the SGB's models` now also drives the lines, saves, drives others and
loads, on each of the three models.

**The library** (`src/sgb/state.c`). `gb_sgb_state_size()`,
`gb_sgb_save_state()` and `gb_sgb_load_state()`: a version byte, then
every member of `gb_sgb_t` by one walk, a byte each and the 16-bit ones
(the count of bits, the sixteen colours) low byte first, 75,586 bytes on
every target. The buttons held are in it, as the core's are in its own
(phase 11, D12). As the core's serialiser, a load walks twice and the
first pass only refuses, so a refused load leaves the library untouched:
another length, another version, and each value the library never holds
and that would index outside an array (review of PR #210, S2): a cell's
palette or a pixel's shade above 3 in either screen, a fifth player, a
count of players outside 1 to 4, a current player that count less one
does not mask (review of PR #213, S2), a sixth place for a transfer, and
the flags and counts above what the code sets them to. SameBoy clamps
the current player when it loads (`save_state.c:430`) where gb-c refuses
the file: a difference in how a damaged file is treated, internal to
each emulator, not one of hardware.

**The envelope** (`src/persist/codec.c`). An SGB's file is the header,
the core's state and then the library's, up to the end of the file. The
length in the header stays the core's and the envelope's version stays
1. `gb_persist_state_open()` takes two more arguments for that block: a
caller with no host passes none and gets `BAD_STATE` for a file with
bytes after the core's state, as it always did, which is how a DMG
refuses an SGB's file; an SGB's caller gets the block and its length, 0
for a file with none, which the library's load refuses. The player's
slots and the headless mode pass none until step 8 gives them the SGB.

**The bench.** On an SGB model with `--hashes`, `--state-every` or
`--state-sha256`, `gb-romtest`'s host also takes the ICD's picture and
calls `gb_sgb_frame()` after the step in which a frame ended. The frame
it hashes is the core's and then the library's 256x224 picture; a cut
saves the library's state after the core's, fills the library with the
cut's garbage and loads it; and the state's SHA-256 is of the two
together, as the envelope keeps them. `gb-romtest` still does not hold
the CPU for the start's 106 frames (the budgets of the tests registered
on the SGB models count from a running CPU); the library's count of the
start runs all the same, and the hold itself is step 8's, with the
player's loop.

**Tests.** `tests/roms/state.cmake`: `state-dmg-acid2@sgb`, `@sgb-pal`
and `@sgb2` from each boot ROM (881 cuts, some inside the six header
packets and all through the library's start) and
`state-sgb-ext-test@sgb` (491 cuts, `MLT_REQ` and four players), each
with its committed SHA-256; `state-blargg-halt-bug` on the three models
is the held-out round trip (D24). No fetched ROM makes a transfer, and
the synthetic ones are built only where SameBoy is, so D15's cut "while
a transfer is in flight" is `test_sgb_state`'s: a session of every call
a host makes (the header over the wire, the start, four players, each
colour command, the four transfers and what reads them, a frozen screen,
incomplete frames and two borders' fades) played uncut and then cut
after every `JOYP` write, before and after every frame and after every
37th other call, into a library filled with $A5, $00, $5A and $FF in
turn. Leaving any one of the 28 members out of the walk turns it red,
and six of them tried on `state-sgb-ext-test@sgb` turn that red too.
`test_sgb_state` also checks a state saved again after a load holds the
same bytes, and each refusal, a member at a time: its largest value
loads and one more does not. `test_persist_state` gains `open host
block`. The headless pair across two processes comes with step 8. (It came:
"Step 8 as built, first part".)

**Budget (D33).** The serialiser is 136 lines, and with it the library
would have gone from 842 to 974 of its 900. It is a part that stands
apart, as in the core, where `state.c` has a row of its own: the
maintainer gave `src/sgb/state.c` its own strict row of 150 lines
(2026-12-13). The library has 842 of 900 with its header, the state 136
of 150, and the persistence codecs 229 of 300.

### Step 8 as built, first part: the player's loop hosts the SGB

D23's player in three changes: the loop with no SDL and its headless
mode (this part), the SDL3 window, and D25's borrowed border.

**The loop is the host** (`src/frontends/sdl3/loop/loop.c`). On the three
SGB models it lends the core the four ICD callbacks and keeps a
`gb_sgb_t`. A `JOYP` write goes to `gb_sgb_joyp_write()` and its answer
to `gb_icd_set_joyp()` inside the write, as in the benches; the ICD's
pixels and resets go to the library; after the step in which a frame
ended the loop calls `gb_sgb_frame()` into one of two 256x224 pictures
(`gbf_loop_sgb_picture()` and the one before it, for the blending). The
buttons go to the library's controllers: `gbf_loop_set_joypad()` is the
first one, `gbf_loop_set_buttons()` any of the four. A reset resets the
library with the core, and with no boot ROM hands it the cartridge's
header (D9).

**The start (D20).** While `gb_sgb_holds_cpu()` the loop runs no core: a
frame is `GB_CLOCKS_PER_FRAME` clocks of the audio timeline alone, the
host's frame hook is called with pixels the core never wrote, and the
picture is black (SameBoy `GB_run()`, `Core/gb.c:1197-1205`). The
samples are silence until the library shows the Game Boy:
`gb_sgb_shows()`, new, is true once the 210th frame's picture is
composed, and the loop composes it after that frame's samples, since
SameBoy counts its start where it renders the picture, at the frame's
end (`Core/sgb.c:590`), and renders no APU sample before
(`GB_apu_run()`, `Core/apu.c:384`). A known difference from SameBoy and
from the hardware, decided in D20: for those 210 frames SameBoy plays
its own imitation of the Super NES's jingle (`render_jingle()`,
`Core/sgb.c:870`) over its animation, and gb-c plays
silence over black, since D38 a black screen inside the border. It is of the second kind, a departure from both,
not an artefact of SameBoy's bookkeeping.

**The model's rate (D23).** The output module counted 4,194,304 clocks
in a second. `gb_audio_set_clock_rate()` gives it the model's
(`gb_clock_rate()`): an output sample lasts that many of its units, and
the filter's charge per sample follows the clocks in a sample, as
SameBoy's (`pow(0.999958, GB_get_clock_rate(gb) / sample_rate)`,
`Core/apu.c:2302`). The DMG's rate gives the same samples as before,
bit for bit (the committed audio digests stand). The loop sets it where
a model starts, so a frame of an SGB on an NTSC Super NES is 784.7
samples at 48 kHz against the SGB2's 803.6, and the audio device, the
loop's only clock, paces each model at its own rate with no other
change.

**Rewind and save states.** A snapshot holds the library after the
loop's shadow, so going back into the start holds the CPU again. A save
state is the core's and the library's: `gbf_loop_load_state()` takes
the block that follows the core's state in the file and loads the two
as one, the library's first on a copy, so a block it refuses, a missing
one, or one given to a model that is not an SGB changes nothing (review
of PR #213, S3). `gb-headless --save-state-at` writes the block and
`--state` reads it.

**The bench.** `gb-romtest` now holds the CPU too where it hosts the
library's picture (`--hashes`, `--state-every`, `--state-sha256`): 106
frames of the host's before the first instruction, each hashed. Its
detectors still read the core from the reset, so no budget of a test
registered on the SGB models moved, and the committed state digests
stand (the start's counter stops at 210, long before the runs end).
`gb-headless` hashes the core's frame and then the library's picture, as
`gb-romtest` does.

**Tests.** `test_audio`, `clock rate`. `test_sgb`, `start`, for
`gb_sgb_shows()`. `test_frontend_loop`, six cases: the 106 held frames
on the three models and again after a reset; each model's samples per
100 frames; the first controller's button reaching the game, a second
controller's not, and the silence up to and including the 210th frame;
the header handed over with no boot ROM and left to the wire with one;
a rewind into the start; and a state loaded as one, each refusal
leaving core and library as they were. Twelve mutations of the loop's
SGB code each turn one red. `tests/roms/frontend.cmake`:
`headless-dmg-acid2@sgb`, `@sgb-pal`, `@sgb2`, `headless-sgb-ext-test@sgb`
and `headless-sgb-ext-test-post-boot@sgb`, each against `gb-romtest`'s
hashes and again through the rewind buffer. `tests/roms/state.cmake`:
the four SGB state tests gain their headless pair, the file saved at the
60th frame (inside the start), the 150th (the boot ROM's packets on the
wire), the 300th and the 400th.

**The review of PR #214.** No blockers; its suggestions are applied. A
reset starts the console again whole: the frames handed while it holds
the CPU are ones the core never wrote (they were the last frame of the
game before), and the library's pictures are none until it composes
one. The buttons held on the controllers stay held across the reset, as
the core's do and SameBoy's keys (`GB_reset_internal()` leaves its
unsaved section alone, `Core/gb.c:1715`): the library's own reset
clears them, so the loop carries them over. `gb_audio_set_clock_rate()`
refuses a rate above `GB_AUDIO_MAX_CLOCK_RATE`, four times the DMG's,
past which the charge's arithmetic would not fit 64 bits, and a rate
that differs from the current one starts the sample under way and the
DACs' charge again, since both are counted in the old rate's units.
`test_frontend_loop`, `an SGB starts again at a reset`, and the load
with and without a boot ROM in the header's case; `test_audio`, `clock
rate`. Seven mutations of these lines each turn one red; removing the
`gb_icd_set_joyp()` of the reset does not, since the test ROM writes
`P1` before it reads it and the write's answer sets the lines.

**Two differences from SameBoy in the start's sound**, both of the kind
that is internal to SameBoy's working, neither compared by a test (the
audio digests are of the core's changes, not of samples). SameBoy's
`render()` returns before its high-pass filter while the start hides
the sound (`Core/apu.c:384`), so its capacitor is empty at the first
sample it plays after the 210th frame; gb-c runs the filter all along
and silences only its output, so its capacitor has followed the boot
ROM's level by then. What the hardware does there is not verified. And
during the 106 held frames SameBoy's `GB_run()` returns before any APU
code, so it renders no sample at all and leaves the pacing to its
frontend's clock, where gb-c hands over silence at the model's rate:
the listener hears the same.

**Budgets.** The library has 853 of 900 lines with its header
(`gb_sgb_shows()`), the output module 411 of 600, and the SDL3 frontend
6,180 against its indicative 6,500.

**Left for the next parts.** The SDL3 window did not offer the SGB
models at this point: `loop/model.c` listed four. The second part adds
the three models with their boot ROMs, the picture's colours, "Border",
players 2 to 4 and the slots' library block; the third D25. The review
of PR #207's S1 (a script's buttons land at an instruction boundary in
gb-c and where SameBoy's HLE polls them) stays open for the closing
review.

## Step 8 as built, second part: the SDL3 window

The second of step 8's three changes: the window offers the SGB models,
shows their picture, and gives each gamepad its controller.

**The models (D23).** `loop/model.c` lists seven: the four of phase 12 and
`sgb`, `sgb-pal` and `sgb2`, the benches' names, each paired with its boot
ROM by the SHA-256 `tests/roms/bootroms.cmake` pins; the two SGBs share
`sgb_boot.bin` (M2). A row of the menu holds 20 characters with the
option's name, so the labels are "SGB (NTSC)", "SGB (PAL)" and "SGB2",
not D23's full names. `frontend-boot-rom@sgb`, `@sgb-pal` and `@sgb2`
try the digests on the files the build fetched.

**The picture.** `gbf_picture_render_sgb()` (`loop/picture.c`) turns the
library's RGB555 picture into the window's colours: each 5-bit channel
becomes `(x << 3) | (x >> 2)`, SameBoy's `scale_channel()`
(`Core/display.c:334-337`), and frame blending mixes each channel in
linear light as it does the DMG's shades, from a table of the 32 × 32
pairs of levels. No palette of the player touches an SGB's picture.
*A difference from SameBoy's player, of kind (a), its own presentation:*
SameBoy's frontends apply a colour curve to an SGB by default
(`scale_channel_with_curve_sgb()`, behind its colour correction setting);
the player has no such setting and shows the plain levels, which are
SameBoy's own with the setting off.

**"Border" (D23, D34).** A setting of the file (`border`) and an entry
of the "Video" page, with SameBoy's border modes for its values
(`GB_BORDER_NEVER`, `_SGB`, `_ALWAYS`; maintainer's decision,
2026-12-13): `sgb`, "SGB only", the default, and `off`, "Never", in this
part; `always`, the borrowed border of D25, comes with the third. With
`sgb`, an SGB shows the library's 256×224
picture: the texture, the logical presentation and the window take that
size when a ROM starts on an SGB model and go back to 160×144 on any
other (`sdl/video.c`, `layout()`), keeping the window's scale. With
`off`, the
Game Boy's 160×144 is cut from the middle of the composed picture, so
it keeps the SGB's colours, its attributes and `MASK_EN`. The on-screen
text and the menu stay over the Game Boy's screen, in the middle of the
border, with the whole picture dimmed behind the menu; a screenshot is
the picture as shown. Before the library composes its first picture the
window is black, the colour an SGB starts on (D20).

**Players 2 to 4 (D23).** Each gamepad keeps its own buttons and stick,
by the slot it took when it was connected. The keyboard and the first
gamepad are the first controller; the second to fourth gamepads are the
second to fourth controllers while the game has asked for that many
(`gb_sgb_players()`, after `MLT_REQ`), through `gbf_loop_set_buttons()`,
and play as the first otherwise, as every gamepad did before
(`gbf_pad_player()`, `loop/menu.c`). Hotkeys bound to a gamepad's
buttons act from any gamepad.

**The slots.** A save-state slot of an SGB holds the library's block
after the core's (D15) and loads the two as one, through
`gbf_loop_load_state()` (the review of PR #213, S3).

**Tests.** `test_frontend_model` (the seven values, the boot ROM files),
`test_frontend_picture` ("SGB colours and border", "SGB blending") and
`test_frontend_menu` ("gamepads play as the SGB's controllers"). The SDL
layer itself has no automated test, as since phase 9: it is built by the
native CI jobs and checked on the maintainer's machine against the
checklist.

**The review of PR #215.** One blocker, fixed: the window fed every
controller through `gbf_loop_set_buttons()`, which did nothing on a
model that is not an SGB, so no button reached a game on the DMG models
and the MGB; the first controller is now the core's joypad on every
model (`test_frontend_loop`, "the first controller is the joypad on any
model"). Its suggestions are applied too: a gamepad unplugged lets go of
its own buttons only; a window that left fullscreen after the picture
changed size takes the new size; and after a rewind or a slot load the
picture before the one shown, which is of another moment, is not blended
in. One is left for the maintainer's checklist: with a game for two
players the third and fourth gamepads and the keyboard play as the first
controller, so the second player needs a second gamepad (how SameBoy's
SDL frontend deals its joypads was not checked).

**Budget.** The SDL3 frontend has 6,411 lines against its indicative
6,500.

## Step 8 as built, third part: the borrowed border (D25)

No hardware shows a borrowed border, so SameBoy's is its only reference.

**The library.** `gb_sgb_border_picture()` draws the pending border, the
one the game sent last, on a 256×224 picture, whole and with no fade, as
SameBoy draws a borrowed one (`Core/display.c:277-303`): the cells of
the middle 160×144 are left as they were, and every map entry is drawn
by its low byte, the ones with bits 9-8 set included, which the SGB's
own picture does not draw (`Core/sgb.c:755`). So on a ROM with such
entries the borrowed border is not the one the SGB model shows, in
SameBoy and in gb-c alike: on D13's border ROM, 68 cells. Before any
border is sent it draws the library's empty one. `gb_sgb_border_changing()`
says a border is on its way in, SameBoy's `border_animation`, the flag
`GB_borrow_sgb_border()` waits for (`Core/gb.c:276`).

**The loop (`loop/border.c`).** `gbf_border_borrow()` is given spare
memory for a loop and a core, the ROM and, when the player has one, the
SGB boot ROM. A ROM whose header byte `$0146` is not `$03` gets no
border and runs nothing. Otherwise a throwaway SGB (NTSC) loop runs the
ROM with no input, no sound and no rewind for at most 609 frames,
SameBoy's 600 counted from where its own start stands when it borrows,
9 frames into the 106 held, and stops at the first frame a border is
changing; the border is drawn on a picture cleared to 0 and the memory
is the caller's again. The running core is never touched. Measured on
the border ROM: SameBoy sees the border after 270 frames, gb-c with the
boot ROM after 279, the same instant, and with no boot ROM after 251.
With no boot ROM, as the headless mode and a player without
`sgb_boot.bin` run, the game therefore has about 28 frames more than
under SameBoy, which always borrows with the boot ROM: a difference of
the kind that is internal (a time budget), seen only by a game that
sends its border in that window.

**The picture.** `gbf_picture_render_borrowed()` puts the border around
the model's own picture: the border's RGB555 with the SGB's levels, the
middle with the player's palette and blending as on any DMG model.

**The window (D34).** "Border" gains its third value, `always`,
"Always". With it, on a model that is not an SGB, the window looks for
the border once per ROM, the first time a picture is shown, with the SGB
boot ROM of the options' folder if it is there and passes its SHA-256
and the header by hand otherwise, with no message either way; with a
border, the window is 256×224 as an SGB's, and with none it stays
160×144. A reset keeps the border; a new ROM looks again. The search
runs inside the first presentation, as SameBoy's does in its first
frame: under a second for a ROM that declares SGB functions and sends
no border.

**The headless mode.** `gb-headless --border`, on a model that is not an
SGB, prints `border-sha256:`, the digest of the borrowed border's pixels
outside the middle 160×144, or `border: none`. The run itself is the one
with no `--border`.

**Tests.** `sameboy-border` (`tools/sameboy-compare/border_main.c`)
compares the border the loop borrows, with the SGB boot ROM and with
none, with the one SameBoy borrows for its DMG-B, pixel by pixel around
the screen: `sameboy_border_sgb-border@sgb` (no difference),
`sameboy_border_sgb-palettes@sgb` (SGB functions and no border: none on
either) and `sameboy_border_sgb-title-zelda@sgb` (no SGB functions).
`test_sgb`, "border apart" (the border of a `PCT_TRN` as the composed
picture has it around the screen, an entry with bit 8 set drawn by its
low byte, the screen's cells untouched, a second `PCT_TRN` changing
nothing until its transfer is read). `test_frontend_picture`, "borrowed
border". `test_frontend_border`: the border borrowed, a ROM that sends
none, and a ROM with no SGB functions, for which the memory lent is not
touched. `headless-borrowed-border` (`tests/roms/frontend.cmake`,
`tests/cmake/borrowed_border.cmake`), on the border ROM written to a
file by `gbsc-make-rom`: the border borrowed on the DMG-B has the
committed digest, the one `sameboy-border` holds to SameBoy's, on every
CI target, and the DMG-B's frame and audio hashes are those of the run
with no `--border`.

**The review of PR #216.** One blocker, fixed: the border was first
drawn as the SGB's own picture draws it, without the entries with bits
9-8 set, which SameBoy's borrowed drawing does draw: 4,352 pixels of the
border ROM. The library now follows SameBoy there and the comparison
above holds it. Left as noted by the review: no test fails for another
bound than 609 frames from 252 up, nor for a border that is not the
first one, since the bench's ROM sends its border early and only once;
and the window's part has no automated test, so the maintainer's
checklist gains three lines: "Border" set to "Always" in the middle of
a game, a model change with its reset, and a game that declares SGB
functions and sends no border.

**Budgets.** The library has 880 of 900 lines with its header, its
`state.c` 136 of 150, and the SDL3 frontend 6,680 lines, over its
indicative 6,500: reported here for the closing review, where the
maintainer sets the figure again with the count by file (`AGENTS.md`).

## Test lists

**Gate** (Q5 and Q7 decided: D22, D24)

- SGB: Mooneye `boot_regs-sgb`, `boot_div-S`, `boot_div2-S`,
  `boot_hwio-S`, with the boot ROM and from the post-boot state, and the
  Mooneye tests with no suffix or `-GS`; SameSuite `sgb/command_mlt_req`
  and `sgb/command_mlt_req_1_incrementing`; CasualPokePlayer
  `sgb-ext-test` against the shootout's picture; `dmg-acid2`.
- SGB: `tools/sameboy-compare` finds no divergence on the SGB boot ROM
  from `$0000` and on Blargg `cpu_instrs` from the handoff; D13's
  synthetic ROMs show no differing frame of the composed picture; each
  case of M3 has a test that turns red without it.
- SGB2: Mooneye `boot_regs-sgb2` with the boot ROM and from the post-boot
  state, `boot_div-S`, `boot_div2-S` and `boot_hwio-S`; `tools/sameboy-compare`
  finds no divergence on the SGB2 boot ROM from `$0000`; its power-on WRAM
  and its two OAM corruption reads each have a comparison with SameBoy's
  SGB2 that turns red without them (D22).
- SGB PAL: a unit test that it is the SGB but for its rate, and one that a
  cartridge clock's second is the model's rate on each of the three.
- The fake host's unit tests (D7); unit tests for the packet machine, each
  command and the composition, each citing its source.
- Every SGB model: the state round trip, its SHA-256 the same on all seven
  CI targets.
- Local commercial ROMs compared with SameBoy's SGB frame by frame on the
  composed picture, `skipped` in CI: Donkey Kong, Kirby's Dream Land 2,
  Pokémon Azul, Wario Blast and Tetris (D24).
- Every test registered before this phase keeps its verdict, and the
  committed state digests do not change.

**Held-out** (D24): Mario's Picross, Street Fighter II, Killer Instinct,
Mega Man V, Mole Mania and Space Invaders, local, compared with SameBoy's
SGB on the composed picture; the state round trip on a ROM outside the
gate's list; SameSuite's two `sgb/` ROMs on the SGB2 and on the SGB PAL.

## Open questions (put to the maintainer one at a time; all decided)

### Q1. Where the Super NES side lives

- **(a) Recommended:** a library outside the core, `src/sgb/` (D8). The
  core stays a Game Boy; the same ICD interface serves this library now
  and bsnes in phase 22, so it is tested twice; the 70 KiB of state and
  the border's composition stay out of `gb_core_t` and of `state.c`,
  which has 27 lines left. The cost: the save state has two blocks, and
  every tool wires the library on an SGB model.
- (b) Inside the core, as SameBoy: `src/core/sgb.c`, its state in
  `gb_core_t`. One block in the save state and nothing to wire. The core
  then holds a piece of a Super NES, the ICD callbacks are exercised only
  by the fake host until phase 22, and `state.c` needs a new figure.

### Q2. SameBoy's unverified SGB cases

SameBoy marks the SGB's palette and `LCDC` write landing "Todo: Verify on
an SGB1" and its power-on RAM "Unverified" (M2, M3 a and b). `AGENTS.md`
lets a behaviour into a model other than the DMG-B only on a hardware
reference of that model, and named SameBoy the MGB's oracle in phase 12.

- **(a) Recommended:** SameBoy is the oracle of the SGB and the SGB2, as
  of the MGB: every case of M3 enters, each behind a comparison, and the
  dossier records which ones SameBoy calls unverified. `AGENTS.md` gets
  the sentence. Frame comparisons with SameBoy's SGB then hold on any ROM.
- (b) Only the cases with evidence of their own enter (c to i); a and b
  stay as the DMG-B's. A game that writes a palette in mode 3 then differs
  from SameBoy's SGB by a pixel or two per write, and each such ROM needs
  an analysis.

### Q3. What the SGB shows and does before the game

- **(a) Recommended:** SameBoy's timing and none of its artwork. The
  library holds the core for the first 106 frames and hides the Game
  Boy's picture and sound until frame 200, as SameBoy, showing black; no
  jingle; the border is black until the game sends one. Frame for frame
  the same as SameBoy from frame 200 on, with nothing copied and nothing
  that is not deterministic.
- (b) As (a), with SameBoy's default border and logo animation, which are
  its own drawings under its MIT licence, credited. About 10 KiB of
  tables; the picture then matches SameBoy from frame 0.
- (c) No wait at all: the game starts at once on a black border. Simpler,
  but every comparison with SameBoy needs its frames shifted by 106, and
  it is neither SameBoy nor the hardware.

### Q4. The built-in palettes by title

For a game that is not an SGB game the Super NES program picks a palette
by the title in the header packets, from a table of 26 titles and 32
palettes inside the SGB's own ROM (M4). Rule 3 forbids detecting ROMs to
change behaviour; this is the emulated machine's own table, fed by what
the boot ROM sends, and it would live in the library, outside the core.

- **(a) Recommended:** the table enters the library as SameBoy has it,
  cited, with a unit test per row and a note in `AGENTS.md` beside rule 3
  saying why it is not a detection. Tetris, Zelda or Metroid II then look
  on gb-c's SGB as on SameBoy's.
- (b) No table: every such game gets the default palette. Rule 3 stays
  without a note; those games differ from SameBoy's SGB in colour only.

### Q5. How far the SGB2 goes

- **(a) Recommended:** as the MGB in phase 12: its boot ROM, its
  post-boot state, its power-on WRAM, its two OAM corruption reads (M3 i)
  each behind a comparison with SameBoy's SGB2, its rate and its state
  round trip. No other list runs on it (D3).
- (b) The SGB2 is the SGB with its own boot ROM and rate; the OAM reads
  and WRAM wait until something needs them.

### Q6. The SDL3 player

- **(a) Recommended:** the "Model" entry gains "Super Game Boy (NTSC)",
  "Super Game Boy (PAL)" and "Super Game Boy 2", each paired with its
  boot ROM by SHA-256; a "Border" entry, on or off, on being a 256×224
  picture and off the 160×144 window with the SGB's colours; players 2 to
  4 on the second to fourth gamepads, player 1 as today; pacing and
  resampling at the model's rate.
- (b) As (a) without players 2 to 4: `MLT_REQ` is tested in the bench
  only.

### Q7. The commercial ROMs and the held-out tests

From the maintainer's folder, compared with SameBoy's SGB on the composed
picture from power-on, each with an input script that reaches play.

- **(a) Recommended. Gate:** Donkey Kong (border, palettes, attribute
  files, `SOUND` ignored), Kirby's Dream Land 2 (border and palettes),
  Pokémon Azul (`PAL_SET`, `ATTR_SET`, `MASK_EN`), Wario Blast
  (`MLT_REQ`, four players) and Tetris (not an SGB game: the built-in
  palette, if Q4 says so). **Held-out:** Mario's Picross, Street Fighter
  II, Killer Instinct (two players), Mega Man V, Mole Mania and Space
  Invaders (which asks for `JUMP`; SameBoy drops it and the Game Boy game
  must still run), the state round trip on a ROM outside the gate's list,
  and SameSuite's two `sgb/` ROMs on the SGB2 and on PAL.
- (b) Another list, named by the maintainer.

## Decisions taken on the open questions

Each was put to the maintainer with its options and a recommendation, and
answered on 2026-12-12.

### D18. The Super NES side is a library outside the core (Q1)

Option (a): `src/sgb/` with `include/gb/gb_sgb.h`, as D8 describes, under
a strict row of 900 lines (D16). The core's SGB is always what SameBoy
calls a `NO_SFC` model, and it meets the library, the fake host and, in
phase 22, bsnes through the same ICD interface (D7).

### D19. SameBoy is the oracle of the SGB and the SGB2 (Q2)

Option (a): every case of M3 enters, each behind a comparison, the ones
SameBoy marks "Todo: Verify on an SGB1" or "Unverified" included (the
palette and `LCDC` write landing, the SGB's power-on RAM); this dossier
records which they are. Before deciding, the maintainer asked how other
emulators handle the SGB ("Other emulators, read for Q2"): none but
SameBoy gives the SGB CPU a behaviour of its own in mode 3, and bsnes
runs SameBoy's core. `AGENTS.md` gets the sentence beside the MGB's.

### D20. The start keeps SameBoy's timing and none of its artwork (Q3)

Option (a): the CPU is held for the first 106 frames and the Game Boy's
picture and sound are hidden until frame 200, as SameBoy (M8), with a
black picture and border in place of its animation and no jingle. The
border stays black until the game sends one. From frame 200 on gb-c's SGB
is frame for frame SameBoy's.

Amended at closing (D37): the border no longer stays black. The library
shows a border of its own until the game sends one; the animation and
the jingle stay out. Amended again after closing (D38): that border is
shown from the first frame, around a black screen, not from the 210th.
Reversed on 2026-12-14 (`docs/research/sgb-start.md`): the animation and
the jingle came in, rewritten from SameBoy's, with gb-c's logo (PRs #228
and #233). The timing above stands; the black screen and the silence do
not.

### D21. The built-in palettes by title enter the library (Q4)

Option (a): the table of titles and palettes of the SGB's own program
(M4) lives in `src/sgb/` as SameBoy has it, cited, with a unit test per
row. It is fed only by the header packets the boot ROM sends over `P1`
(or by D9's call), never by the core or a tool looking at the ROM, and
`AGENTS.md` says so beside rule 3.

### D22. The SGB2 goes as far as SameBoy's (Q5)

Option (a): as the MGB in phase 12. Its boot ROM, its post-boot state,
its power-on WRAM, its two OAM corruption reads (M3 i), its rate and its
state round trip, each case behind a comparison with SameBoy's SGB2. No
other list runs on it (D3).

### D23. The SDL3 player (Q6)

Option (a): three entries under "Model" ("Super Game Boy (NTSC)", "Super
Game Boy (PAL)", "Super Game Boy 2"), each paired with its boot ROM by
SHA-256; a "Border" entry, on (256×224) or off (160×144 with the SGB's
colours); players 2 to 4 on the second to fourth gamepads, player 1 as
today; pacing and resampling at the model's rate.

### D24. The commercial ROMs and the held-out tests (Q7)

Option (a). Gate: Donkey Kong, Kirby's Dream Land 2, Pokémon Azul, Wario
Blast and Tetris, each with an input script that reaches play and a frame
count fixed after measuring. Held-out: Mario's Picross, Street Fighter
II, Killer Instinct, Mega Man V, Mole Mania and Space Invaders, the state
round trip on a ROM outside the gate's list, and SameSuite's two `sgb/`
ROMs on the SGB2 and on the SGB PAL. All local ROMs are `skipped` in CI
and checked on the maintainer's machine.

### D25. The borrowed border, on the models that are not an SGB

Added by the maintainer on 2026-12-12, after D18–D24. With "Border" on
("Always", once D34 gave the entry SameBoy's three modes)
and the DMG-0, DMG-B, DMG-C or MGB chosen, the SDL3 player shows the SGB
border of an SGB-enhanced game around the model's own 160×144 picture, as
SameBoy's `GB_borrow_sgb_border()` does ("The SGB border on another
model"): the player builds a second, throwaway SGB (NTSC) core with the
library on the same ROM, with the SGB boot ROM when it has one and D9's
call otherwise, runs it for at most 600 frames with no input and no
sound, keeps the first border the game sends and frees that core. The
running core is not touched, holds no new state and saves nothing of it;
the border is found again after a load or a reset. A ROM whose header
byte `$146` is not `$03`, or that sends no border in that time, gets the
plain picture: SameBoy's own drawings of each console are not copied.
The border is the first one and does not follow the game afterwards.

The library therefore gives the border (tiles, map, palettes) apart from
the composed picture and composes it around a picture in colours that are
not the SGB's, which D8's interface takes into account. It is part of
step 8 (D17). The CGB models join in phase 15 with no further design.

## Commercial ROMs

The gate's five (D24), each from power-on on the SGB with an input
script that plays it, the composed 256×224 picture of every frame from
the 210th against SameBoy's HLE SGB (`sameboy_picture_<name>@sgb`,
`tests/sameboy-compare/sgb.cmake`; the scripts and their plans in
`tests/sameboy-compare/scripts/sgb-*.txt`). Measured on the
maintainer's machine on 2026-12-13; no run, with or without input,
showed a differing frame.

| ROM | Frames | The last picture |
|---|---|---|
| Donkey Kong (World) (Rev 1) | 6,000 | the first stage, 25 m, in play, inside its arcade cabinet border |
| Kirby's Dream Land 2 (USA, Europe) | 6,000 | the first stage of Grass Land, in play, its green border |
| Pokemon - Edicion Azul (Spain) | 8,000 | the player's house, walking, its blue border |
| Wario Blast (USA, Europe) | 6,000 | round 1-1, a bomb laid, its border |
| Tetris (W) (V1.1) | 6,000 | an A-type game at level 0, the palette of its title on black |

Pokemon Azul takes 8,000 frames: Prof. Oak's speech runs at the text's
own speed and ends near frame 5,075 of its script. Tetris declares no
SGB functions and sends no border, so it is the gate's case of the
built-in palettes by title (D21) in a commercial ROM. `sameboy-compare
picture --output PREFIX` writes the last frame of both cores as a PPM,
which is how each script was seen to reach play; the tool prints a
digest of that frame (FNV-1a, 64 bits, of gb-c's picture) and each test
holds its own, so a script whose presses come to miss ends on another
picture and turns its test red. A script's clocks count from the
`$0100` handoff, some 125 frames after power-on, while the frames count
from power-on: the last 125 frames or so of each plan in the scripts'
headers lie past the end of the run, and the few inputs there (from
none in three scripts to eleven) are never played. Each script is also
loaded over a synthetic ROM (`sameboy_script_<name>@sgb`), so CI reads
all eleven where the games are missing.

These comparisons are also the measure the review of PR #207 left open
(its S1; "Step 5 as built"): a script's buttons land at an instruction
boundary in gb-c's bench and where SameBoy's HLE next advances its
clocks, and over 32,000 frames of five games under hundreds of presses
no frame differs. The bench stays as it is (maintainer's decision,
2026-12-13).

## The differences from SameBoy, one at a time

At closing the maintainer went through every difference from SameBoy
this dossier notes, one decision each (2026-12-13). Each has a kind
(maintainer's rule, 2026-12-13): **(a)** something internal to how
SameBoy works, a buffer, its bookkeeping or its frontend's
presentation, which no Game Boy does; **(b)** something that takes gb-c
away from both SameBoy and the hardware.

| # | Difference | Kind | Seen by a test | Decision |
|---|---|---|---|---|
| 1 | `JOYP`'s bits 5–4 are always stored; SameBoy, with a `P1` write callback set, does not store them ("Step 4 as built") | (a) its callback's plumbing; gb-c does what Pan Docs says | Mooneye `boot_hwio-S` | kept |
| 2 | An interrupt dispatch's two IDU cycles run as 4 and 4 clocks, SameBoy's as one stretch of 8, so a frame that ends in the first leaves the count of clocks at 4 against 0 ("Step 3 as built, third part") | (a) bookkeeping | none | kept until a test shows it |
| 3 | With the LCD off SameBoy's SGB ends its artificial frame 4 clocks sooner | (a) the bookkeeping of its pacing; with the LCD off a Game Boy gives no frame at all, so neither figure is the hardware's | the bench counts those frames without their clocks | kept |
| 4 | `icd-lcd-off`, frame 214: nine pixels of line 2 after the LCD is turned off inside a line ("Step 6 as built, first part") | (a) the difference between SameBoy's own two SGB models, its HLE and `_NO_SFC`; not verified on hardware | pinned to that frame on the SGB and the SGB2 | kept; a commercial ROM that shows it reopens it |
| 5 | A line SameBoy draws in one piece goes to the row `LY` names (`current_line`, `Core/display.c:1388`), not to the row of its count of lines as its pixel-by-pixel path does (`current_lcd_line`, `:752`) | (a) its batched renderer: the same line lands in one row or the other by whether the batching caught it, which no device can do; the library follows the count, what the ICD's resets give a Super NES | none; the ROMs keep both counts in step | kept |
| 6 | Where a new border draws nothing SameBoy goes on showing the border before it; the library starts each frame from black | (a) its output buffer is never cleared; what a real SGB shows there is not verified | none on the gate's ROMs | kept; Street Fighter II, which changes its border by stage, is run in the held-out past a change of border, and a difference there reopens it. The default border (D37) leaves nothing behind either: SameBoy fades it to black before a game's first border takes its place. One edge is read from the code: while the start hides the screen SameBoy draws the border with no fade (`Core/sgb.c:719`), so a game's border landing before the 210th frame would keep the default border in the entries it does not draw; a game's own border cannot land that soon after the boot ROM, which hands over near the 134th frame, though a quick homebrew can start the fade before the 210th, and a start with no boot ROM frees the CPU at the 107th and reaches the change; also (a). Since D38 the library draws the border with no fade there too (`test_sgb`, "border at the start"), and still starts each frame from black |
| 7 | `ATTR_LIN` past the map: SameBoy's index runs into the attribute files that follow the map in its struct (D32) | (a) an index past an array | none | kept |
| 8 | A damaged state: SameBoy clamps the current player when it loads, gb-c refuses the state ("Step 7 as built") | (a) its loader; no hardware has a state | the refusals' unit tests | kept |
| 9 | The start: SameBoy plays its own jingle over its own animation for 210 frames; gb-c was silent on a black screen (D20) and, since `docs/research/sgb-start.md`, plays the same animation and jingle rewritten in integers, with the word "GB-C" where SameBoy's logo says "SAMEBOY" and a noise source of its own in the sweep, inside the border both show from the first frame (D38). Around a game that sends no border SameBoy shows its author's default border and gb-c the maintainer's (D37) | **(b)** the logo's word, a drawing on both sides, and **(a)** the jingle's noise and rounding, SameBoy's own arithmetic; the border is a drawing on both sides, neither Nintendo's, and a console shows one there too | `test_sgb`, "default border (D37)" | D20 reversed on 2026-12-14: the animation is compared with SameBoy's pixel for pixel with its logo linked in the bench, and the jingle measured against its formulas (`docs/research/sgb-start.md`); the true ones come with the Super NES of phase 22; the border amended by D37 |
| 10 | SameBoy skips its high-pass filter while the start hides the sound; gb-c runs it and silences its output | (a); a capacitor does not stop charging, so gb-c is likely the nearer to the hardware, not measured on an SGB | none | kept |
| 11 | In the 106 frames the CPU is held SameBoy renders no sample; gb-c hands over silence at the model's rate | (a) its split with its frontend; the listener hears the same | none | kept |
| 12 | SameBoy's frontends apply a colour curve to an SGB by default; the player shows the plain levels | (a) its frontend's presentation; the library's colours are the same | none | kept; a colour correction setting is noted for phase 15, whose CGB needs one of its own. Closed by phase 15's step 19: the player applies SameBoy's curve, with any value of "Colour" but "Off" (`phase-15.md`, the addendum of D16, P3) |
| 13 | The borrowed border with no boot ROM: the borrowing game has some 28 frames more than under SameBoy, which always borrows with a boot ROM | (a) | none | kept |
| 14 | The borrowed border: SameBoy draws its own picture of each console around a game that sends no border; the player shows the plain picture (D25) | (a) its frontend's artwork | `headless-borrowed-border`, "border: none" | kept |
| 15 | A script's buttons: an instruction boundary in gb-c's bench, the next advance of the clocks in SameBoy's HLE | the bench's, neither the core's nor the library's | the five commercial ROMs | closed on that measure ("Commercial ROMs") |
| 16 | The ICD's pixels are handed over in one batch of 160 as a line's mode 3 ends; SameBoy hands each over as it leaves the FIFO (`Core/display.c:790-794`; "Step 4 as built"; `icd_pixels()`, `ppu.c`). The pixels, their order and their count are the same, the instant is not | (b) gb-c's own shortcut, not SameBoy's bookkeeping: the LCD's lines carry one pixel per dot to the ICD2. The HLE library reads no clock inside the callback and cannot see it; an LLE host can | none | kept; a task of phase 22, whose bsnes plugin sees it and gives the test that measures it (`docs/ROADMAP.md`) |
| 17 | A write that changes `LCDC.7` on an SGB lands once, not as SameBoy's three writes ("Step 3 as built, second part") | (a) another route to the same result: SameBoy's PPU idles its first clock after turning on, where gb-c's evaluates `STAT` as the write lands, so the three writes would show an LCD on for a clock that SameBoy's never shows | every SGB comparison and Mooneye `stat_lyc_onoff` on the SGB hold the result equal | not a difference in behaviour; noted |
| 18 | The ICD's pixels are read from the lent framebuffer, so a host that lends none gets no pixel; SameBoy's callback needs none | (a) the API's contract, not the console's | none | kept, decided before (D29) |
| 19 | One default border for the three models (D37); SameBoy's carries a "2" on the SGB2 and deletes it on the SGB (`GB_sgb_load_default_data()`, `Core/sgb.c:806-815`), and the two consoles' own borders differ too | (b) artwork only: neither drawing is Nintendo's, and a console's border does tell the SGB from the SGB2 | none | kept: one drawing for the three models; the consoles' own borders come with the Super NES of phase 22 (maintainer's decision, 2026-12-14) |
| 20 | "Border: Always" on a model that is not an SGB, with a game that sends no border: SameBoy's player shows a built-in border of that model (`load_default_border()`, `Core/gb.c:108`); gb-c keeps the plain 160×144 picture (D25, D37) | (a) a choice of SameBoy's player, with no hardware behind it: no DMG has a border | `test_frontend_border` | kept: the plain picture, as D25 and D37 have it (maintainer's decision, 2026-12-14) |
| 21 | A border that changes during the start, with no fade (D38): on the frame of the change SameBoy draws the new border's tiles with the old border's colours, since it reads `border_colors` before it copies `pending_border` (`Core/sgb.c:717-741`); the library changes tiles and colours together. With the fade that frame is black on both sides | (a) the order of two steps in SameBoy's drawing, seen for one frame | `test_sgb`, "border at the start", holds the library's side | kept: tiles and colours change together. Measured in the review of PR #223 with the start stretched to 410 frames on both sides, so that `sgb-border`'s border landed inside it: the frames of the fade matched, which is D38's claim, the frame of the change differed by this row and the ones after by row 6. No ROM of the bench puts a border inside the start, since the comparison would stop on these two rows |

Sixteen went to the maintainer one at a time: the fifteen first, and the
sixteenth when the independent review of this change found it missing
from the list (PR #217, B1). Rows 17 and 18 are that review's too; they
change nothing a host or a game can see beyond what D29 already states.
Rows 19 and 20 came with the default border, from the review of PR
#218, and went to the maintainer one at a time as the others did. Differences of kind (b) that stay: the start's logo (9; D20 was reversed on 2026-12-14), the batch of
pixels (16) and the default border's drawing (9, 19).

## The default border

Found by the maintainer on his checklist (2026-12-13): Tetris, which
sends no border, sat in the middle of a black 256×224 picture. A Super
Game Boy shows a border of its own there, and SameBoy its author's
(`GB_sgb_load_default_data()`, `Core/sgb.c`; `graphics/sgb_border.inc`);
the black was gb-c's alone, from D20.

**D37.** The library shows a border of its own until the game sends
one: the one the maintainer drew for gb-cycle, the front of a Game Boy
with no lettering, on SameBoy's composition and none of its bytes (35
tiles against 134, another palette; gb-cycle's
`crates/gb-core/src/sgb/border.rs` at its commit `fca4fb1f`, MIT or
Apache-2.0, transcribed and checked by the SHA-256 of each table, given
below). It
lives in the library, not in a player, so that every frontend shows the
same picture, in a file of its own that holds only the data,
`src/sgb/default_border.c`, with a row of its own in `AGENTS.md`
(maintainer's decisions, 2026-12-13).

- `gb_sgb_reset()` loads it as the border shown. It is not a border the
  game sent: `gb_sgb_border_changing()` stays 0 and
  `gb_sgb_border_picture()` has nothing to give, so a model that borrows
  a border (D25) still gets none from a game that sends none. The
  game's first border takes its place by the fade of any other.
- The comparisons with SameBoy show the library's border on both sides
  until the game sends one: the two drawings can never match, so the
  bench hands gb-c's to SameBoy in place of its own
  (`gbsc_gbc_border()`, `gbsc_sameboy_new_sgb()`; the two keep a border
  in the same layout, `Core/sgb.h:8-21`). The picture compared is then
  the one a player sees, the default border's fade under a game's first
  border included, and `sameboy_picture_sgb-palettes` pins the digest
  of a last frame that still has the default border. When D37 landed
  the bench took the border away on both sides, which left the library
  compared in a state no player has, a black frame (PR #218's review,
  suggestion 1). The digests of the eleven commercial ROMs, taken that
  way, were measured again on the maintainer's machine: all eleven
  still match SameBoy on every frame, and only Tetris's digest moved,
  since it is the one game of the list that sends no border and so
  ends with the default one; the other ten end on their own border,
  under which the default one leaves nothing.
- The library's state holds the border, so the four committed digests
  of the SGB models' states move (`tests/roms/state.cmake`); the
  format does not.
- The start's black picture, its silence and the 106 held frames stay
  as D20 has them; D38 then put the border around that black.

**D38. The border from the first frame** (maintainer's decision,
2026-12-14, after the phase closed). With D37 the picture was still all
black for the 209 frames of the start and the border appeared at once
with the game's screen, where SameBoy shows its border from the first
frame: `GB_sgb_render()` draws it over its animation on every frame,
with its plain colours whatever the fade's counter says while
`intro_animation` runs (`Core/sgb.c:667`, `719`). The library now does
the same: `gb_sgb_frame()` leaves only the screen's 160×144 black
during the start, where SameBoy has its animation, and draws the border
around it with no fade. `gb_sgb_shows()`, the held CPU and the silence
do not change, and no state is added, so the committed digests stay.
`sameboy-compare picture` compares the border around the screen in
those 209 frames too, and every frame whole from the 210th
(`test_sgb`, "start", "border at the start"). What is left of
difference 9 is the screen and the sound of the start, kind (b).

The transcription is repeated from gb-cycle's three tables, each
written as bytes in the layout the transfers carry: the 16 colours low
byte first (32 bytes), the 28 rows of 32 map entries low byte first
(1,792 bytes) and the 35 tiles (1,120 bytes). The same bytes are
`data[0x800..0x81F]`, `data[0..0x6FF]` and `tiles[0..0x45F]` of the
border `gb_sgb_default_border()` fills.

| Table | SHA-256 |
|---|---|
| Palette | `be8649816b2f718ffb8dbcf595d72adf968d13b70a70a9876f6c05c8903da7cb` |
| Map | `2ff7fa897ea184df151df57cad8b3366aaf97b776fd077a5a5e866e40090300a` |
| Tiles | `513344efa7117842e03694aeacbd72b76702aaf12401079999973888032d1420` |

Left for later, from the independent review of this change (PR #218):
the bench could hand gb-c's default border to SameBoy instead of
taking both away, so the comparisons would run the border a player
shows and its fade. The reviewer tried it and every synthetic
comparison still matched; it moves the eleven commercial digests, which
are measured on the maintainer's machine, so it is not done here.

## Held-out run

Run on 2026-12-13, with the maintainer's go-ahead, after the five
commercial ROMs of the gate and the review of the differences; `main`
at `62618f2` with the bench of this change. Thirteen of thirteen passed
on their first run.

**In the cloud**, preset `dev` with the SameBoy comparisons and
`GB_RUN_HELD_OUT=ON`, seven of seven:

- SameSuite `sgb/command_mlt_req` and `sgb/command_mlt_req_1_incrementing`
  on the SGB2 and on the SGB PAL.
- The state round trip on a ROM outside the gate's list, Blargg's
  `halt_bug` from each model's boot ROM, core and library:
  `state-blargg-halt-bug@sgb`, `@sgb-pal` and `@sgb2`.

**On the maintainer's machine**, the six commercial ROMs on the SGB,
the composed picture against SameBoy's HLE. Each was first run with no
input for 1,500 frames and with phase 10's generic script
(`menu-start-6000.txt`) for 6,000, and no frame differed in any of the
twelve runs. Each then got a script that plays it, registered with the
ROM's SHA-256 (`sameboy_picture_<name>@sgb`, label `held-out`):

| ROM | Frames | What the script crosses |
|---|---|---|
| Mario's Picross (USA, Europe) | 7,500 | problem 1A solved, 1B until its time runs out; the border changes from the title's to the menu's |
| Street Fighter II (USA, Europe) (Rev 1) | 20,000 | two fights, lost and started again with another fighter; three changes of border, the title's, Blanka's stage and Chun-Li's, each with its fade |
| Killer Instinct (USA, Europe) | 6,000 | a fight lost, the continue, another fighter chosen |
| Mega Man V (Europe) | 6,000 | the first stage, lives lost and the stage started again |
| Mole Mania (USA, Europe) | 6,000 | the first level, above and below ground |
| Space Invaders (Europe) | 6,000 | the colour game on the SGB, a change of border from its pause, the game over |

Street Fighter II was given the longest run for the sixth difference
from SameBoy ("The differences from SameBoy, one at a time"): a border
drawn over an older one is where SameBoy's uncleared output would show.
Over three changes of border in it, one in Space Invaders and one in
Mario's Picross, fades included, no frame differs: the difference stays as noted, seen
by no ROM run so far.

A script holds 512 inputs (`RT_SCRIPT_MAX`), 256 presses: Killer
Instinct's uses 506, and Street Fighter II's holds Down through each
round for that reason. Space Invaders has a European and an American
release among the local ROMs; the European one is the held-out.

Nothing failed, so nothing was debugged: the thirteen stay labelled
`held-out` and run as gate tests once the phase is closed.

## Closing review

Every mechanism and decision of this dossier against the code,
2026-12-13, on `main` at `62618f2`:

| Item | Where | State |
|---|---|---|
| M1, what is Game Boy hardware (D7, D18) | `src/core/` against `src/sgb/` | the core's SGB is SameBoy's `_NO_SFC` model and meets its host only through the ICD interface; the library holds the Super NES side and never reads the core |
| M2, the models and their clocks (D4) | `gb_model`, `gb_clock_rate()` (`gb.c`), `src/audio/`, `loop/` | three models, the rate read from the model by the cartridge clocks, the output module and the player; `test_core` ("the clock rate is the model's"), `test_battery` ("a second is the model's rate"), `test_audio` |
| D5, boot ROMs, power-on RAM, post-boot | each unit's reset; `tests/sameboy-compare/post-boot-sgb*-*.txt` | from SameBoy; `sameboy_power_on_ram@sgb`, `@sgb2`, `sameboy_post_boot_*`, `test_boot_handoff@<model>` with the eight handoff instants of the header's packets (D28) |
| M3, the SGB CPU's cases (D6, D26, D30, D31) | `bus.c`, `ppu.c`, `oam_bug.c`, `joypad.c` | a palettes, b `LCDC`, e the window: "Step 3 as built, second part", 90 comparisons; c, d `JOYP`: step 4; f, g the frame: `gb_ppu.lcd_line` (D30), `icd-lcd-wait`; h `STOP`: nothing in the core; i the SGB2's OAM reads: three comparisons. Each read from the model at its mechanism |
| M4, the packet wire (D8) | `src/sgb/sgb.c` | SameBoy's state machine rewritten in standard C; `test_sgb`, SameSuite's two ROMs |
| M5, the commands (D10, D11, D32) | `src/sgb/sgb.c` | palettes, attributes, `MASK_EN`, the transfers three frames later, the border; D13's ROMs, 16 `sameboy_picture_sgb-*` comparisons; `SOUND`, `SOU_TRN`, `DATA_TRN`, `JUMP` left out as SameBoy |
| M6, players (D7, D23) | `gb_icd_set_joyp()`, `gb_sgb_set_buttons()` | `test_icd`, `test_sgb`, `sgb-ext-test`; the player's second to fourth gamepads |
| M7, the picture (D12) | `gb_sgb_picture()` | 256×224, 15-bit colours; compared frame by frame with SameBoy's HLE from the 210th frame |
| M8, the start (D20) | `gb_sgb_shows()`, `loop/loop.c` | SameBoy's timing, 106 frames held and hidden to the 210th, at first on black and silent and, since `docs/research/sgb-start.md`, with the animation and the jingle of `src/sgb/start.c`; the border around it from the first frame (D38) |
| D9, the header by the wire or by a call | `gb_sgb_set_header()`, `sgb_boot_packets()` (`gb.c`) | both paths; `*-post-boot` tests |
| D15, save states (D33) | `state.c`, `src/sgb/state.c`, `gb_persist.h` | the ICD lines and the count of lines in the core's state on SGB models only, the library's block in the envelope; a digest per model, `test_sgb_state` cut at every frame |
| D21, the palettes by title | `src/sgb/sgb.c` | SameBoy's tables, fed by the header packets only; `sgb-title-zelda`, Tetris among the commercial ROMs |
| D23, D34, the player | `src/frontends/sdl3/` | three models, "Border" with three modes, players 2 to 4, the model's rate; `test_frontend_*`, the `headless-*@sgb*` tests |
| D25, the borrowed border | `loop/border.c`, `gb_sgb_border_picture()` | SameBoy's borrowed drawing; `sameboy_border_*@sgb`, `headless-borrowed-border` |
| D14, hacks | `docs/HACKS.md` | none new; H1 does not apply to an SGB (its `LCDC` write is SameBoy's SGB conflict), H2 is the DMG's |

Nothing in the phase is a patch: no new hack, no table of observed
results and no ROM detection entered. The library's palettes by title
are the emulated program's own table (D21; `AGENTS.md`, rule 3). Where
gb-c is not SameBoy's HLE, each case is listed with its kind and the
maintainer's decision ("The differences from SameBoy, one at a time").

Open questions: Q1–Q7 are decided (D18–D24), and D4–D17 were confirmed
one at a time when the code started. Deferred, each written where it
belongs:

- The SGB2's link connector: phase 14.
- The Super NES itself (`SOUND`, `SOU_TRN`, `DATA_TRN`, `JUMP`, the true
  start): phase 22's bsnes plugin, through the same ICD interface.
- The borrowed border on the CGB models, and a colour correction
  setting: phase 15 (D25, D35).
- An interrupt dispatch's two IDU cycles as one stretch (difference 2):
  until a test shows it.

Sizes, with their headers: the library 880 of 900, its default border 219 of 300 and its `state.c` 136
of 150; the joypad 248 of 250, the bus 826 of 1,000, the PPU 1,955 of
4,000, `state.c` 579 of 600, `oam_bug.c` 274 of 400, the output module
411 of 600; the SDL3 frontend 6,680 lines, over the indicative 6,500 it
had, which the maintainer set to 7,000 (D36). By file, the phase's 719
lines: `loop/loop.c` 145, `sdl/video.c` 99, `headless.c` 95,
`loop/loop.h` 57, `loop/picture.c` 53, `loop/border.h` 53, `sdl/input.c`
43, `loop/border.c` 42, `loop/picture.h` 31, `sdl/app.h` 27,
`sdl/config.c` 24, `sdl/slots.c` 13, and 37 in six other files.

The gate's last line was the maintainer's own: the three models, the
border, the borrowed border on a DMG model and players 2 to 4 on his
machine. Every line of the checklist passed on 2026-12-13. Two things
came out of it: a model picked in the menu takes effect at the next
reset or the next ROM, as phase 12 built it (`docs/research/phase-12.md`,
D23), which the checklist's wording had wrong; and Tetris sat in a black
frame, which the default border replaced before closing (D37, PR #218).
Phase 13 closed by the maintainer, 2026-12-14.

## Amendments applied by this change

- `docs/ROADMAP.md`: phase 13 detailed with its scope, deliverables and
  gate, from D1–D24.
- `AGENTS.md`: SameBoy named the oracle of the SGB and the SGB2 (D19); the
  note beside rule 3 on the SGB program's palette table (D21); the budget
  row for `src/sgb/`, 900 lines, strict (D16, D18).

## Decision log

| # | Decision | Taken |
|---|---|---|
| D1 | Scope | Maintainer, roadmap (2026-12-10) |
| D2 | SameBoy is the default | Maintainer, standing |
| D3 | The SGB tests run on the SGB, NTSC, not on the SGB2 | Maintainer, 2026-12-11 |
| D4–D17 | Proposed | Maintainer, 2026-12-12: confirmed one at a time when the code started; D12 made exact in the first step (`-S` on the SGB2 per the gate; traces against SameBoy's `_NO_SFC` models, PR #195's review) |
| D18 | Q1: the Super NES side is a library outside the core, `src/sgb/` | Maintainer, 2026-12-12 |
| D19 | Q2: SameBoy is the oracle of the SGB and the SGB2, its unverified cases included | Maintainer, 2026-12-12 |
| D20 | Q3: SameBoy's start timing, no animation, border or jingle | Maintainer, 2026-12-12 |
| D21 | Q4: the built-in palettes by title, in the library | Maintainer, 2026-12-12 |
| D22 | Q5: the SGB2 as far as SameBoy's, as the MGB | Maintainer, 2026-12-12 |
| D23 | Q6: the SDL3 player: three models, the border, players 2 to 4 | Maintainer, 2026-12-12 |
| D24 | Q7: the commercial ROMs of the gate and the held-out list | Maintainer, 2026-12-12 |
| D25 | The borrowed SGB border on the DMG models and the MGB, as SameBoy; the CGB in phase 15 | Maintainer, 2026-12-12 |
| D26 | The order of steps 3 and 4: the SGB2's OAM reads, then the ICD interface, then M3's other cases | Maintainer, 2026-12-12 |
| D27 | The debug layer masks reach the ICD's pixels, and so the library's transfers, as SameBoy's switches do | Maintainer, 2026-12-12 |
| D28 | A reset with no boot ROM reads the header for the SGB's packets in WRAM and its handoff time, as it does for F on the DMG | Maintainer, 2026-12-12 |
| D29 | A host that wants the ICD's pixels lends a framebuffer | Maintainer, 2026-12-12 |
| D30 | Cases f and g of M3: the core holds the SGB's count of lines, as SameBoy, and its frame on an SGB model ends with the 144th line counted since the vertical reset; the count is a field of the SGB models' state | Maintainer, 2026-12-12 |
| D31 | The PPU is caught up before every IDU cycle on every model, as SameBoy's `cycle_oam_bug()`, so the count of clocks since the last frame is kept by SameBoy's stretches; 9 committed state digests of the DMG-B are set again for it, the one exception to the gate's "the committed state digests do not change" | Maintainer, 2026-12-12 |
| D32 | `ATTR_LIN` with row 18 or column 20 follows SameBoy's flat index inside the map of cells (column 20 is column 0 of the rows 1 to 17); nothing is written past the map | Maintainer, 2026-12-12 |
| D33 | The library's save state, `src/sgb/state.c`, has a budget row of its own, 150 lines, strict, as the core's `state.c` has; `src/sgb/` keeps its 900 without it | Maintainer, 2026-12-13 |
| D34 | The player's "Border" has SameBoy's three modes: around an SGB only (the default), always (D25's borrowed border around the other models) and never; D25's and the roadmap's "Border on" is "always" | Maintainer, 2026-12-13 |
| D35 | Every difference from SameBoy noted in this dossier is kept, each with its kind, (a) internal to SameBoy or (b) away from both SameBoy and the hardware ("The differences from SameBoy, one at a time"); a colour correction setting for the player is noted for phase 15, and the ICD's pixels handed over one at a time for phase 22 | Maintainer, 2026-12-13 |
| D36 | The SDL3 frontend's indicative budget is 7,000 lines: the phase added 719 to the 5,961 of phase 12's closing, spread over 18 files | Maintainer, 2026-12-13 |
| D37 | The library shows a border of its own, the maintainer's, drawn for gb-cycle, until the game sends one, in a file of data with its own row, `src/sgb/default_border.c`, 300 lines; D20's black border is amended, its start is not ("The default border") | Maintainer, 2026-12-13 |
| D38 | The border is shown from the first frame, with no fade, around the start's black screen, as SameBoy draws it (`Core/sgb.c:719`); the animation and the jingle stay out ("The default border") | Maintainer, 2026-12-14 |
| — | Phase 13 closed: every gate criterion met, the three models, the border and players 2 to 4 checked on the maintainer's machine; phase 14 active; the held-out tests run as gate tests | Maintainer, 2026-12-14 |
