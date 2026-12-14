# Pre-research notes: phase 15 (CGB) and the CGB revisions

**This is a research note, not a dossier.** Phase 15 is not active and no
code is written from this file. It seeds the phase 15 dossier, which
absorbs and replaces it (`AGENTS.md`, phase cycle). It has two parts: what
SameBoy changes between the CGB revisions, read from its code, and an open
list of topics the dossier must take up, to which anyone may add.

Every claim says how it is known:

- **Read:** read in SameBoy's source at the pinned commit `ea667ad7`
  (`tools/sameboy-compare/sameboy.cmake`). `file:line` is a line of that
  commit.
- **Measured:** counted here, on the bytes of the boot ROMs or the pixels
  of reference pictures.
- **Inferred:** a conclusion drawn from the above; not checked on hardware
  or by running anything.

Nothing here was run on gb-c or on SameBoy. Other sources: Pan Docs at
`728441a`, c-sp's test archive v7.0, the Mooneye Test Suite's README,
docboy at `63fba7b`.

## The question

The maintainer's plan is that phase 15 brings every CGB revision SameBoy
has. Before that, the question is whether the revisions really differ in
SameBoy, or whether some are a name for another, as the DMG-A is for the
DMG-B (`docs/research/dmg-revisions.md`).

**Answer (read):** SameBoy has six CGB models, `GB_MODEL_CGB_0` and
`_CGB_A` to `_CGB_E`, and one AGB, `GB_MODEL_AGB_A`, with a Game Boy
Player variant, `GB_MODEL_GBP_A` (`Core/model.h:25-33`). `GB_MODEL_AGB_0`,
`_AGB_B`, `_AGB_E` and `_GBP_E` are named and commented out. **No two of
the six CGB models are the same in the core:** each is told from its
neighbour by at least one emulated behaviour. But they are far from evenly
spread. They form two families, 0–C and D–E, and inside the first one the
differences are few and narrow:

| Pair | Emulated differences | What they are |
|---|---|---|
| CGB-0 / CGB-A | 2 | the boot ROM (wave RAM left alone), one `PCM12` bit pattern in double speed |
| CGB-A / CGB-B | 1 | a CPU write that collides with an OAM DMA |
| CGB-B / CGB-C | 2 | the extra length clock on `NRx4`, the same DMA collision |
| CGB-C / CGB-D | about 30 sites | the PPU's line 153, `LY`=`LYC`, the fetcher, palette writes, OAM blocking, most of the APU's glitches, `PCM12`/`PCM34`, power-on RAM, `$FEA0`–`$FEFF` |
| CGB-D / CGB-E | about 12 sites | the boot ROM, power-on RAM, `$FEA0`–`$FEFF`, `RP`, VRAM reads, a halted DMA, the HDMA collision, the `NR43` glitch, two D-only cases |
| CGB-E / AGB-A | about 20 sites | the boot ROM, the APU's digital mix, wave RAM access, infrared, frame parity |
| AGB-A / GBP-A | 0 in the core | switch bounce only |

SameBoy's frontends default to the CGB-E (`SDL/configuration.c:51`,
`libretro/libretro.c:66-67`, `Tester/main.c:370`), and its author says the
`NR43` glitch "is currently only 100% accurate in CGB-E mode, where my
specific CGB-E is currently emulated" (`Core/apu.c:1453-1454`).

**A reading aid.** The models are ordered numbers, DMG-B `$002` to AGB-A
`$207`, so a test such as `gb->model <= GB_MODEL_CGB_C` is also true for
the DMG-B, the MGB and the SGBs. Most "C against D" sites below therefore
say "the CGB-D changed it; the CGB 0–C still behave as the DMG does", and
gb-c already has the older behaviour.

## The boot ROMs

**Read.** SameBoy asks for four colour boot ROMs: `GB_BOOT_ROM_CGB_0` for
the CGB-0, `GB_BOOT_ROM_CGB` for A to D, `GB_BOOT_ROM_CGB_E` for the E and
`GB_BOOT_ROM_AGB` for the AGB-A and the GBP-A (`Core/gb.c:1665-1680`). Its
own open boot ROMs are three: `cgb0_boot`, `cgb_boot` and `agb_boot`, all
built from `BootROMs/cgb_boot.asm` with `CGB0` or `AGB` defined; there is
no `cgbE` one, and its SDL frontend falls back to `cgb_boot` when a
`cgbE_boot.bin` is missing (`SDL/main.c:1046-1049`). In the source, `CGB0`
drops the loop that writes `$00`, `$FF`, ... to wave RAM
(`cgb_boot.asm:21-30`), and `AGB` adds `inc b`, makes `F` `$00` instead of
`$80` and changes one colour of the animation (`:217-219`, `:592-596`,
`:913-929`).

**Measured**, on the five official images the maintainer keeps outside the
repository (each 2,304 bytes):

| Image | SHA-256 (first 8) | Against `cgb_boot.bin` |
|---|---|---|
| `cgb0_boot.bin` | `3a307a41` | 602 bytes differ, from `$00A2` to `$0601`: code moved by 11 bytes |
| `cgb_boot.bin` | `b4f2e416` | — |
| `cgbE_boot.bin` | `c56299be` | 2 bytes: `$0409`–`$040A`, `04 01` becomes `80 FF` |
| `cgb_agb0_boot.bin` | `fe2d4540` | 9 bytes, `$00F2`–`$00FB` |
| `cgb_agb_boot.bin` | `fe3cceb7` | the same 9 bytes and the 2 of `cgbE` |

The two bytes are the operand of `LD DE,$0104` at `$0408`, which becomes
`LD DE,$FF80`: the routine that draws the logo reads it from the copy in
HRAM instead of from the cartridge a second time. The check at `$00D0`
already compares HRAM with the boot ROM's own logo in both images. The 9
bytes of the AGB replace `JR +2` and two `NOP`s by a sequence that ends in
`INC B`.

**Inferred.** The CGB-E's boot ROM is the CGB's with the "logo TOCTTOU"
closed, the same fix Pan Docs describes between `AGB0` and `AGB` ("Power
Up Sequence", "Bypass"). Pan Docs lists nine official boot ROMs and no
CGB-E one; the image exists, and SameBoy and the SHA-256 above agree on
it, so Pan Docs is incomplete here. The change moves no timing (the same
instruction, the same length) and leaves the same registers, which fits
Mooneye having one `boot_div-cgbABCDE`. It can only be seen by a cartridge
that answers the two logo reads differently, which no test ROM does. The
CGB-0's boot ROM is shorter, so its `DIV` at `$0100` differs: Mooneye has
`boot_div-cgb0` beside `boot_div-cgbABCDE`.

## Differences by revision, as SameBoy has them

"≤ C" means the CGB-0, A, B and C, and with them the pre-CGB models where
the note says "as the DMG".

### CGB-0 only

- **Boot ROM** (above): wave RAM is not written. SameBoy's comment says
  "Initialized by CGB-A and newer, 0s in CGB-0", and its `reset_ram()`
  sets nothing for any CGB (`Core/gb.c:1583-1593`).
- **`PCM12` in double speed:** when channel 2's envelope ticks, the mask
  kept for the `PCM12` read glitch is `$1F` instead of `$3F` if the volume
  is 1 and the envelope goes up. "CGB-0 behavior is instance specific and
  non-deterministic. Emulated behavior follows my CGB-0"
  (`Core/apu.c:583-597`).
- Not emulation: the colour of the borrowed border's shell
  (`Core/display.c:261-263`, also `:264-266` for the CGB-A).

### CGB-0, A and B (≤ B)

- **Extra length clock:** enabling the length counter on `NR14`, `NR24`
  or `NR34` while the frame sequencer's next step does not clock length
  ticks it once. On the CGB-0, A and B the tick happens whatever bit 6 of
  the written value is (`Core/apu.c:2025`, `:2138`). SameSuite names it:
  `channel_1_`, `channel_2_` and `channel_4_extra_length_clocking-cgb0B`,
  and for channel 3 one ROM for the `cgb0` and another for the `cgbB`.
  **SameBoy has no such case on `NR44`** (`Core/apu.c:2262`), though
  SameSuite has the channel 4 ROM: see the topics.

### CGB-B alone, and CGB-0 and A alone

- **A CPU write while an OAM DMA uses the bus** (`Core/memory.c:1857-1867`):
  the OAM byte the DMA is writing becomes its old value ANDed with the
  CPU's on the CGB-B, as on the pre-CGB models; it becomes the CPU's value
  on the CGB-0, the CGB-A and the AGB, unless the CPU wrote to OAM; and it
  is left alone on the CGB-C, D and E. On the CGB-E and the AGB the write
  then goes on to memory at the DMA's source address when that is below
  `$A000`. A comment next to it says "This is cart specific! Everdrive 7X
  on a CGB-A or 0 behaves differently" (`:1841`). This is the only thing
  that tells the CGB-A from the CGB-B.

### CGB-0 to C (≤ C) against D and later

PPU and memory:

- **Line 153:** `LY` reads 153 for 4 counts and `LY`=`LYC` then compares
  with nothing; from the CGB-D, 2 counts, and the comparison keeps 153.
  In single speed, ≤ C also shows `LY` = 0 earlier
  (`Core/display.c:2222-2232`).
- **`STAT` bit 2 while no line is compared:** cleared on ≤ C in single
  speed, kept from the CGB-D and in double speed (`Core/display.c:532`).
- **The fetcher's Y:** ≤ C read `SCY` again for each bit plane, as the
  DMG; the CGB-D and later use the one taken with the tile
  (`Core/display.c:945-948`, `:974`, `:1023`). Pan Docs says the same
  ("Scrolling": "All models before the CGB-D read the Y coordinate once
  for each bitplane ... CGB-D and later use the same Y coordinate").
- **Palette writes in mode 3** (`BGP`, `OBP0`, `OBP1` on a CGB, single
  speed): they land one clock earlier from the CGB-D
  (`Core/sm83_cpu.c:37-39`, `:205-216`).
- **OAM reads at the edges of mode 2 and mode 0:** in double speed, ≤ C
  do not block reads at the start of mode 2; in single speed, the CGB-D
  and later keep reads blocked one count into mode 0
  (`Core/display.c:1775`, `:2093`).
- **VRAM reads at the end of mode 3** (single speed, tile data address
  with bit 12 set, the fetcher's without): ≤ C read `$00`
  (`Core/memory.c:318-320`).
- **`PCM12` and `PCM34`:** ≤ C AND the read with a glitch mask; from the
  CGB-D the read is clean (`Core/memory.c:641`, `:646`; `Core/apu.h:152`).

APU, where ≤ C keep the DMG's behaviour unless said:

- **`NRx2` written while the channel plays** ("zombie mode"): ≤ C apply
  the write as two, through `$FF` (`Core/apu.c:562-568`).
- **`NR10`:** the write glitches of `nr10_write_glitch()` are all ≤ C
  (`Core/apu.c:1226-`), one with a table its author calls "instance
  specific", listing six units that disagree (`:1229-1237`); the negate
  flag is taken as always used (`:1859-1861`); the sweep's reload timer on
  a trigger is longer by one in some phases (`:2003`); and in double speed
  a write of shift 0 holds the sweep for a clock (`Core/sm83_cpu.c:310`).
- **Channels 1 and 2:** the delay to the first sample after a trigger
  depends on the speed only on ≤ C (`Core/apu.c:1954`).
- **`NR30` cleared while channel 3 plays:** the sample byte is replaced
  on ≤ C when the wave form was just read (`Core/apu.c:2054`).
- **Channel 4:** the counter's reload on a trigger and on an `NR43` write
  has different offsets, most of them only in double speed
  (`Core/apu.c:1321`, `:1350`, `:1380-1395`, `:1421`, `:2200-2207`); the
  `NR43` write goes through `$FF` and sees the counter ORed with its
  neighbour (`:1470`, `:1749-1770`, `:2209-`). Its comment: "Restarting a
  channel in double speed mode under CGB-C and older is not accurate if
  the divisor is 0 or 1" (`:1304`).

Power-on RAM: the CGB-0 to C share one WRAM pattern (zero where address
bits 3 and 11 differ, mostly ones elsewhere); the CGB-D has its own (a
random byte, ORed or ANDed with another by bit 11); the CGB-E, the AGB and
the MGB have plain random bytes (`Core/gb.c:1456-1513`). HRAM is plain
random on every CGB, and OAM is left to the boot ROM (`:1517-1560`).

`$FEA0`–`$FEFF`: on ≤ C a RAM of its own, with address bits 3 and 4
ignored; on the CGB-D the same RAM with another mask (`$FEC0` and above
all map to `$FEFx`); on the CGB-E and the AGB no RAM: a read gives the
address's high nibble twice (`Core/memory.c:502-535`, `:1330-1363`). Pan
Docs agrees in outline ("Memory Map", "FEA0–FEFF range": "revisions 0-D
... masked with a revision-specific value"; "revision E, AGB, AGS, and
GBP, it returns the high nibble ... twice").

### CGB-D alone

- **The `LCDC.4` glitch:** when bit 4 changes during the fetch, the CGB-D
  reads tile data `$00` and other models take the tile index as data
  (`Core/display.c:874-895`, after Mealybug's PPU document).
- **The `NR43` glitch** has a table of its own (`Core/apu.c:1487-1493`,
  `:1578-`); "My CGB-D, under rare cases, samples a second intermediate
  value, and this is not currently emulated" (`:1454-1455`).
- **Channel 1's restart hold** is the DMG's, two clocks shorter than on
  every other CGB (`Core/apu.c:2019`).

### CGB-D and E together

- **Double speed:** the envelope tick of the frame sequencer is put off
  to the next pass of the `DIV` loop (`Core/apu.c:736-738`;
  `Core/timing.c:319-321`).
- **Channels 1 and 2:** a phantom duty step on a trigger and when the
  period's high bits change (`Core/apu.c:1922`, `:1947-1964`;
  `Core/apu.h:106` calls its `delay` field a "hack for CGB D/E phantom
  step"). SameSuite: `channel_1_freq_change_timing-cgbDE` against
  `-cgb0BC`.

### CGB-E alone, or E and later

- **Boot ROM** (above).
- **`RP` bit 4** reads 0 on the CGB-E and 1 on every other model
  (`Core/memory.c:725-727`).
- **A halted OAM DMA:** the CGB-0 to D (and the pre-CGB models) find no
  objects in mode 2 while a DMA is frozen by `HALT` or `STOP`; the CGB-E
  and the AGB scan normally (`Core/display.c:621-629`).
- **VRAM reads at the end of mode 3:** the CGB-E and the AGB return the
  last value of the CPU's VRAM bus and then latch the new one
  (`Core/memory.c:324-328`).
- **HDMA against the PPU's fetch:** in single speed only the CGB-E writes
  the byte to a corrupted address; "They happen only on my CGB-E"
  (`Core/memory.c:1956-1968`).
- **The `NR43` glitch:** the CGB-E and the AGB share its two tables
  (`Core/apu.c:1532`, `:1668`).

### AGB-A (and GBP-A) against every CGB

- **Boot ROM:** B is one more and F is `$00` at `$0100` (above; Pan Docs,
  "Power Up Sequence"; Mooneye `boot_regs-A`, `boot_div-A`).
- **APU mix:** digital, with no per-channel DAC, so a channel with its
  DAC off still counts; channel 3 is inverted; `NR51` works differently
  (`Core/apu.c:150-155`, `:196-216`, `:465-467`).
- **Wave RAM while channel 3 plays:** reads give `$FF` and writes are
  ignored (`Core/apu.c:1214-1216`, `:1792`; Pan Docs, "Audio Registers",
  citing SameSuite `channel_3_wave_ram_locked_write`); none of the CGB's
  wave glitches (`:897`, `:1081`, `:2051`); a case of its own when the
  length counter stops the channel (`:766-`).
- **`NR43`:** "AGB behavior is very glitchy and incosistent ... This is a
  *very* rough approximation" (`Core/apu.c:1495-1522`).
- **Infrared:** no receiver (`Core/timing.c:145`; `Core/memory.c:728`).
- **Frame parity and repeat:** `is_odd_frame` starts set and is counted
  in time, not in frames; turning the LCD off does not flip it; the
  repeated frame comes after another delay (`Core/gb.c:1770`;
  `Core/display.c:1517-1526`, `:2206`; `Core/memory.c:1544-1547`).
- **The OAM DMA collision:** as the CGB-0 and A (above).
- Not emulation of the chip: the colour curve (`Core/display.c:372`),
  the interference noise (`Core/apu.c:287-308`), the border and the
  bounce of the buttons (`Core/gb.c:127`; `Core/joypad.c:8-15`). The
  GBP-A differs from the AGB-A only in having no bounce.

### What SameBoy itself calls uncertain

- "Unverified": the AGB's power-on WRAM (`Core/gb.c:1459`).
- Instance specific, by its own comments: the CGB-0's `PCM12` mask
  (`apu.c:583`), the `NR10` corruption table (`apu.c:1229`), every `NR43`
  glitch (`apu.c:1444-1446`), the single-speed HDMA collision
  (`memory.c:1958`), the DMA collision (`memory.c:1841`), and a block on
  HDMA and the data bus that is compiled out as depending on "my specific
  GB-Live32" (`memory.c:1922-1928`).
- "TODO: Tested: 0, B and C" for one channel 1 and 2 case
  (`apu.c:1920`): the CGB-A's place in the ≤ C family is assumed there,
  not measured.

## What the tests can tell apart

| Suite | Devices | Names that split CGB revisions |
|---|---|---|
| Mooneye | one unit each of CPU CGB, A, B, C, D and E, and AGB 0, A, B (README, "Hardware testing") | only `boot_div-cgb0` against `boot_div-cgbABCDE`; `-C` is every CGB, AGB and AGS, `-A` the AGB and AGS |
| AGE | CGB-B, CGB-C and CGB-E (c-sp v7.0 how-to); **no CGB-D** | `-cgbBC` against `-cgbE` (and `-ncmBC`/`-ncmE` in DMG mode) for `ly`, `lcd-align-ly`, `oam-read`, `stat-mode`, `spsw-interrupts`, `spsw-tima`; `-cgbBCE` for the rest |
| Mealybug Tearoom | references `_cgb_c` (27) and `_cgb_d` (20) | 7 of the 20 shared tests differ (measured): `m3_bgp_change` 864 pixels, `m3_bgp_change_sprites` 716, `m3_lcdc_obj_en_change_variant` 144, `m3_obp0_change` 42, `m3_scy_change` 6,217, `m3_window_timing` 138, `m3_window_timing_wx_0` 144; seven `*2` tests have a CGB-C picture only |
| SameSuite | not stated per test; c-sp: "some apu tests only work on CPU CGB E" | `-cgb0`, `-cgbB`, `-cgb0B`, `-cgb0BC`, `-cgbDE` (above) |
| Gambatte | `cgb04c`: a `CGB-CPU-04` board, "CPU CGB C" per c-sp | none: 3,154 results on that one device |
| Blargg (c-sp pictures) | CGB-B and CGB-E | `cgb_sound` fails its test 3 on a CGB-B and passes on C and E |
| docboy | one CGB, revision not published | none; its list runs SameSuite ROMs it names `-cgbE` and `-cgbDE`, so its unit is probably an E (inferred). 6,974 ROMs, 4,247 of them `double_speed` |

**Inferred from the names** (measured in the next section). The suites agree with SameBoy's two families: AGE's
`cgbBC`/`cgbE` split falls on line 153 and OAM blocking, Mealybug's C/D
split on palette writes and `SCY`, SameSuite's on the APU cases named
above. What they do not cover is the rest: **nothing but one boot test
tells the CGB-0 from the CGB-A, and no test found names the CGB-A alone.**
The CGB-A to B and D to E differences in SameBoy rest on its author's
units and on no public ROM found here, AGE's `cgbE` tests aside, which
cannot tell a D from an E.

## The tests run on SameBoy at every revision

**Measured** (2026-12-14) with a throwaway harness outside the repository:
SameBoy's core at the pinned commit, the official boot ROM of each model,
and the 176 ROMs of c-sp v7.0's AGE, SameSuite, Mooneye `misc/` (both
copies) and Mealybug `ppu/` and `dma/` folders, each run on the CGB-0, A,
B, C, D and E and on the AGB-A. A ROM is judged by its registers at
`LD B,B`, or by the frame two VBlanks later against every CGB picture it
has. The archive is the one in the maintainer's `emu/roms/test` (same
SHA-256 on the files compared). This measures SameBoy's model of each
revision, not the hardware.

Verdicts in the order 0, A, B, C, D, E:

| Pattern | ROMs | Which |
|---|---|---|
| same on all six | 60 pass, 24 fail, 9 time out, 20 pictures | the time-outs are wilbertpol's `misc/`, which do not end in `LD B,B` |
| fail ≤ C, pass D and E | 38 | 34 SameSuite `apu/` ROMs with no revision in their name (c-sp: "only work on CPU CGB E"), `channel_1_freq_change_timing-cgbDE`, `channel_4_freq_change`, AGE `ly-ncmE` and `oam-read-ncmE` |
| pass ≤ C, fail D and E | 5 | AGE `ly-dmgC-cgbBC`, `ly-ncmBC`, `oam-read-dmgC-cgbBC`, `oam-read-ncmBC`; SameSuite `channel_1_freq_change_timing-cgb0BC` |
| picture of the C on ≤ C, of the D on D and E | 8 | Mealybug's seven C/D pairs above, each matched with 0 pixels on its side, `m3_scy_change2` (C picture only: 0 pixels on ≤ C, 280 on D and E), and AGE `m3-bg-bgp` (`ncmBC` on ≤ C, `ncmE` on D and E) |
| pass 0, A and B only | 3 | SameSuite `channel_1_` and `channel_2_extra_length_clocking-cgb0B`, `channel_3_extra_length_clocking-cgb0` |
| pass 0 only, or all but 0 | 2 | Mooneye `boot_div-cgb0`, `boot_div-cgbABCDE` |
| fail D only | 1 | SameSuite `channel_1_sweep_restart_2` |
| D alone further from the picture | 6 | Mealybug `m3_lcdc_tile_sel_change`, `_win_change` and their `2` versions; AGE `m3-bg-lcdc`, `m3-bg-lcdc-nocgb` |

So the two families are what the tests see: **51 of the 176 ROMs give one
answer on the CGB-0 to C and another on the D and E**, SameSuite among
them. Inside the families: three ROMs tell B from C, two tell the 0 from
the A, one tells the D from the E, and **none tells the A from the B**.

What the run also shows:

- **The CGB-D's `LCDC.4` case disagrees with the CGB-D's own picture.**
  On `m3_lcdc_tile_sel_change`, every model but the D is 8 pixels from
  both Mealybug pictures (which are the same); SameBoy's D is 520. On
  `_win_change` 8 against 260. The case SameBoy gives the D alone
  (`Core/display.c:884-895`) moves it away from Mealybug's CGB-D
  reference.
- **`channel_4_extra_length_clocking-cgb0B` fails on all six,** as
  `NR44` having no ≤ B case predicted; and
  `channel_3_extra_length_clocking-cgbB` fails on all six, the B
  included, while the `-cgb0` one passes on the 0, A and B.
- **AGE separates B and C from E where SameBoy does not.** SameBoy fails
  `stat-mode-dmgC-cgbBC`, `stat-mode-ncmBC` and `spsw-interrupts-cgbBC`
  on every revision and passes their `cgbE` twins on every revision; it
  fails both `lcd-align-ly` and both `spsw-tima` ROMs and
  `spsw-ch2-lc-delay-cgbBCE` everywhere. On some of them it logs "ROM
  triggered a PPU odd mode, which is currently not supported". For those
  behaviours SameBoy's CGB-B and C answer as its E does, so they are not
  an oracle of the B and C there.
- The AGB-A differs from the CGB-E on ten ROMs: it passes Mooneye's
  `boot_regs-A` and `boot_div-A` and SameSuite's
  `channel_1_freq_change_timing-A`, and fails `boot_regs-cgb`,
  `boot_div-cgbABCDE`, `channel_1_freq_change_timing-cgbDE`,
  `channel_4_freq_change` and three channel 3 ROMs
  (`channel_3_restart_during_delay`, `_wave_ram_locked_write`,
  `_wave_ram_sync`).

## Topics for the phase 15 dossier

Open list. Add to it; the dossier answers or defers each one.

1. **Which revisions enter, and behind what.** `AGENTS.md` lets a
   behaviour into a model other than the DMG-B only with a hardware
   reference of that model. For the CGB, does SameBoy stand as the oracle
   of all six, its instance-specific cases included, as it does for the
   SGB (`docs/research/phase-13.md`, D19)? The choices: all six as
   SameBoy; one reference revision first (the CGB-E, SameBoy's default and
   best-measured, with the most tests) and the others as later steps; or
   the two families only (C and E), with 0, A, B and D added when a test
   asks for them. The CGB-0, A and B add four narrow cases to the CGB-C,
   three of them in the APU.
   **The maintainer's choice (2026-12-14), which the dossier records as
   its decision:** the
   models follow what a test can tell apart, and the boot ROM is not a
   reason for a model, since it is paired with one by SHA-256 and the
   CGB-E's changes nothing a ROM can see. The CGB-E first and whole, as
   the reference. The CGB-D as the E with its differences, each behind a
   Mealybug `_cgb_d` picture or `channel_1_sweep_restart_2`, and without
   its `LCDC.4` case until topic 7 is settled. The CGB-C as the early
   family, behind AGE, Mealybug `_cgb_c` and Gambatte. The CGB-B as the C
   with the extra length clock, behind SameSuite's `cgb0B` ROMs. The
   CGB-A as a name for the CGB-B, as the DMG-A is for the DMG-B: no test
   tells them apart, and SameBoy's one difference is marked cart
   specific. The CGB-0 as the CGB-B with `cgb0_boot.bin`, behind
   `boot_div-cgb0`, its instance-specific `PCM12` mask left out. Merging
   A, B and C into one model would lose the three `extra_length_clocking`
   ROMs or the CGB-C's own behaviour.
2. **The reference revision for the test lists.** `MODELS` names the
   models a reference was verified on. Proposed mapping to check: AGE
   `cgbBC` to B and C, `cgbE` to E, `cgbBCE` to B, C and E (and D only if
   SameBoy passes it there); Mealybug `_cgb_c` and `_cgb_d`; Gambatte
   `cgb04c` to C; docboy to E, compared with SameBoy first, as the DMG-C's
   references are.
3. **The board is not the chip.** c-sp calls Gambatte's `CGB-CPU-04` a
   "CPU CGB C"; Mooneye's README lists a `CGB-CPU-04` with a CPU CGB D and
   a `CGB-CPU-03` with a CPU CGB C. Check gbhwdb before a list says which
   revision Gambatte's results belong to.
4. **Boot ROMs:** four images (`cgb0`, `cgb`, `cgbE`, `cgb_agb`), each
   paired with its models by SHA-256, as phase 12 did. Is `cgbE_boot.bin`
   on the pinned source (gbdev) with the hash above? If it is not, the
   CGB-E runs `cgb_boot.bin`, as SameBoy's frontend does, and the
   difference is recorded. Post-boot states: one per boot ROM, or one per
   model because of power-on RAM?
5. **Power-on RAM by revision** (three WRAM patterns) changes the state
   digests and every comparison that reads RAM before writing it. Which
   revision do the committed digests use?
6. **`NR44` and the extra length clock:** SameBoy has the ≤ B case on
   `NR14`, `NR24` and `NR34` and not on `NR44`, and it fails SameSuite's
   `channel_4_extra_length_clocking-cgb0B` on every revision (measured
   above), as it fails `channel_3_extra_length_clocking-cgbB` on its B.
   Read both ROMs' sources before deciding which side is wrong.
7. **The CGB-D's `LCDC.4` glitch:** SameBoy's D-only case is 520 pixels
   from Mealybug's CGB-D picture of `m3_lcdc_tile_sel_change`, where its
   other models are 8 (measured above). Either the picture is not a
   CGB-D's or the case is wrong; until that is known the case is a
   candidate to leave out. The 8 pixels every model misses are a
   question of their own.
8. **Cases with no mechanism.** Rule 2 forbids tables of observed
   results. SameBoy's `NR10` corruption table, its `NR43` glitch maps (one
   per family) and the HDMA collision are that. Phase 8 took the DMG's
   `NR43` and `NRx2` variants as SameBoy's fixed model (maintainer's
   decision, 2026-12-07); the CGB ones are larger and differ by revision.
   Decide before the APU step whether they enter, as what, and with which
   test turning red.
9. **The ≤ C family is mostly the DMG.** Where SameBoy writes
   `model <= GB_MODEL_CGB_C`, gb-c already has the behaviour. The dossier
   should list those sites as "kept from the DMG" and the CGB-D's changes
   as the new mechanism, so the model test sits where the mechanism lives
   and no table of parameters per model appears (`phase-12.md`, D7, D8).
10. **Double speed multiplies the cases.** Many revision checks only
    matter in double speed. The dossier's steps should bring a revision's
    single-speed behaviour first and its double-speed cases with the
    double-speed step.
11. **The AGB is phase 16,** but SameBoy's checks are written as
    `> GB_MODEL_CGB_E` beside the CGB's. Phase 15 should leave those
    places able to take a third answer without moving code.
12. **What stays outside the core:** the colour curves, the interference
    noise, the DAC's decay, the border's colour and the bounce of the
    buttons belong to the output module and the player (phase 15's colour
    correction setting, `docs/ROADMAP.md`), not to `gb_model` cases in the
    core.
13. **Save states and BESS:** SameBoy writes the revision in BESS as
    `CC0`, `CCA` to `CCE` and `CAA` (`Core/save_state.c:683-690`). gb-c's
    state already refuses another model; phase 22's BESS needs the same
    names.
14. **docboy's CGB tests** (6,974) are the largest set and their device
    is not stated. Ask or find which unit, and decide how its failures are
    read: against SameBoy's CGB-E first, as with the DMG.
15. **Evidence worth gathering:** a public test that tells the CGB-A
    from the B (none of 176 does on SameBoy); more than one that tells
    the D from the E; the CGB-D on AGE's `cgbBC`/`cgbE` pairs (SameBoy
    puts it with the E, and AGE's author has no D).
16. **AGE's B and C behaviours SameBoy lacks** (`stat-mode`,
    `spsw-interrupts`, `lcd-align-ly`, `spsw-tima`, measured above): if
    the CGB-B and C enter, these are red on SameBoy too, so they need
    their own research or an `EXPECT fail` with the analysis, as the
    DMG-C's did (`phase-12.md`, D18). They weigh on topic 1: the CGB-E is
    the revision SameBoy and the tests cover best.

17. **Reference pictures that live only in a README (MagenTests,
    nitro2k01).** Maintainer's note (2026-12-14): the MagenTests release
    the report list names (0.5.0, `tests/roms/reports/magen.toml`) ships
    no reference pictures, so gb-cycle's fixtures
    (`crates/gb-test-runner/data/magen/fixtures`) were made by hand from
    the pictures in the README; nitro2k01's
    (`crates/gb-test-runner/data/nitro2k01`) the same way. gb-c has no
    nitro2k01 report yet. gb-cycle's fixtures are not hardware truth for
    the CPU or the PPU (`AGENTS.md`, "Oracles and their role"), so gb-c
    does not copy them. **Proposal:** fetch the pictures from the
    author's repository, pinned by commit with a SHA-256 each, as docboy's
    ROMs are fetched; where one cannot be compared as it is, the bench
    converts it by a rule written in the test list (crop, integer scale,
    colour map), and the dossier records the rule.

    What follows was checked on 2026-12-14. **Read** is the README's
    text; **measured** is counted on the downloaded files, and on
    gb-cycle's fixtures on the maintainer's machine, compared by shade
    after the stated conversion; **inferred** is neither.

    *MagenTests* (`alloncm/MagenTests`; tag `0.5.0` is `3f9c090`, also
    the head of `master`). Read: the README links three pictures under
    `images/` and gives two ROMs prose only.

    | Picture | Measured | Used by |
    |---|---|---|
    | `hardware_screenshot.jpg` | JPEG, 960×640: a 640×576 picture (4×) at (160, 32) inside black bars, 185 colours from the compression; green about (0, 215, 0), blue about (0, 15, 255) | `bg_oam_priority`; read: "Screenshot from Original CGB hardware", run by ISSOtm |
    | `oam_internal_priority_expected_sameboy.png` | PNG, 318×295, three colours: white, (0, 213, 0), (255, 0, 0) | `oam_internal_priority`; by its name a SameBoy screenshot, not hardware |
    | `expected_green_screen.png` | PNG, 641×574: (0, 255, 0) over 640×574, and one column of window edge | `hblank_vram_dma`, `ppu_disabled_state`, the three `mbc_oob_sram_*` |

    - Measured: `hardware_screenshot.jpg`, cropped to its 640×576, taken
      one sample per 4×4 block and each channel cut at half, is gb-cycle's
      `bg_oam_priority.png` pixel for pixel. So that fixture is a
      mechanical conversion, and gb-c can repeat it from the author's
      file.
    - Measured: the SameBoy screenshot is exact 2× blocks at every even
      row offset from 0 to 8, since its margins are white, and it is 318
      wide and 295 high, not 320×288. gb-cycle's fixture matches it at
      offset (0, 8), with two columns and one row of white added. The
      picture alone does not say where the screen sits in it: the offset
      has to come from the ROM's source (its objects' coordinates), or
      this row is compared with SameBoy's own CGB output instead, which
      is what the picture is.
    - Read: `key0_lock_after_boot` has no picture, only "The screen
      should be all green!". Inferred: gb-cycle reuses `green.png` for
      it.
    - Measured: `expected_green_screen.png` is not a multiple of 160×144.
      Inferred: an "all green" reference is better stated as what the
      README says (every pixel the one colour) than as a converted
      picture.
    - Measured: the three pictures show three greens, (0, 215, 0),
      (0, 213, 0) and (0, 255, 0), and gb-cycle's fixtures use
      (0, 255, 0). Inferred: each is one CGB colour through a different
      colour curve, so a reference must name the colour as the CGB holds
      it (15-bit) or the curve its picture was taken with, as the suites'
      palettes are declared for the DMG (`docs/research/phase-4.md`, D2).
    - Measured: the eight ROMs are assets of the release (one fetched,
      HTTP 200; gb-cycle's `sources.report.toml` holds a SHA-256 for
      each, which `AGENTS.md` lets gb-c reuse after checking it). Not
      checked here: the list of the release's assets, which the session
      could not read; that it holds no pictures is the maintainer's
      word.

    *nitro2k01*, three tests in two repositories.

    - `whichboot.gb` (`nitro2k01/whichboot.gb`, `main` at `137c95d`; the
      ROM is the only file in the release's `whichboot-v1_1.zip`).
      Read: "Reference values for hardware" has a picture per console,
      `screenshots/whichboot-{dmg0,dmg,gbp,sgb,sgb2,gbc0,gbc,gba}.png`,
      and the registers and timing as text beside each. Measured: all
      eight are 320×288, exact 2×; BGB's green palette on the DMG ones,
      greys on the three CGB and AGB ones. **Measured: none is the
      reference of the released ROM.** Each differs from gb-cycle's
      fixture in the version digit at the top right, `1.0` in the README
      and `1.1` in the fixture (27 pixels), and the SGB and SGB2 pictures
      in one more digit of the timing line, 5 against 8 (37 pixels in
      all). Read: the README says the SGB's timing value moves with the
      header's contents. Inferred: v1.1's header differs from v1.0's at
      least in its global checksum, so the value may move on hardware
      too; and gb-cycle's eight fixtures were redrawn, or taken from an
      emulator running v1.1, so the SGB's digit is that emulator's
      answer. No hardware picture of v1.1 was found in the repository. The choices for gb-c: run the
      v1.0 ROM (tag `v1.0`, if its release still has it) against the
      README's pictures, or judge v1.1 on the README's text (registers,
      `LY`, the `DIV` range) and say that no hardware picture backs the
      SGB rows.
    - `windesync-validate` (`nitro2k01/little-things-gb`, `main` at
      `ce015ca`, the commit of the tags `Win-desync-v1.0` and
      `Double-halt-cancel-v1.0`). Read: its README names
      `windesync-validate/images/windesync-reference-sgb.png` as the
      reference, "digitally captured from my Super Gameboy using a Saleae
      logic analyzer clone"; `images/screenshot.png` is BGB's. Measured:
      the reference is 160×144 in three greys, (255, 255, 255),
      (191, 191, 191), (63, 63, 63), and equals, shade for shade, both
      BGB's screenshot at half size and gb-cycle's fixture. This one is
      a hardware reference, on an SGB, usable as it is once its three
      greys are declared.
    - `double-halt-cancel` (same repository and commit). Read: the
      README shows emulator screenshots only; `images/bgb-dmg.png` and
      `images/bgb-gbc.png` are captioned as the correct result, which
      BGB, SameBoy and Gambatte give. Measured: both are 320×288, exact
      2×, two colours, and equal gb-cycle's `-dmg` and `-cgb` fixtures at
      half size. They are an emulator's output that the author vouches
      for, not a capture; the list should say so.

    Decided on 2026-12-14 for the rows that run on models gb-c has
    (`tests/roms/nitro2k01.cmake`): `windesync-validate` and
    `double-halt-cancel` are judged on the author's pictures, the bench
    reading a picture at a whole multiple of the screen's size;
    `whichboot` runs v1.1 only, judged on gb-cycle's fixtures, an
    emulator's output, by a scoped exception in
    `AGENTS.md` (maintainer's decision). Measured before that: the v1.0
    release is still published and matches the README's pictures on the
    DMG-0, the DMG-B and the MGB; on the SGB and the SGB2 gb-c reads
    `DIV:D8.13`, as SameBoy, against the picture's `D8.15`, inside the
    README's range. Searched the same day: neither
    GBEmulatorShootout nor c-sp's game-boy-test-roms holds these ROMs or
    pictures. docboy (`63fba7b`, `tests/results/`) holds 160×144
    pictures of `whichboot` v1.1 on the DMG and the CGB, of
    `double-halt-cancel` on the DMG and of MagenTests' three, with no
    stated origin: a second source to compare the CGB rows with.

    Questions for the dossier. Only MagenTests and the CGB and AGB rows
    of the others belong to phase 15: `windesync-validate`, the DMG row
    of `double-halt-cancel` and five of `whichboot`'s rows run on models
    gb-c already has, so whether a nitro2k01 report is added, and when,
    is the maintainer's to decide. Each reference's kind (a hardware
    capture, an emulator's screenshot the author vouches for, prose)
    should be written in its test list, since they do not weigh the same
    against SameBoy. And `whichboot` reads the boot ROM's leftovers, so
    its rows need each model's real boot ROM, never the post-boot state.

18. **Local ROMs to check for graphical errors against SameBoy.**
    Maintainer's request (2026-12-14): on the CGB, compare four programs
    with SameBoy and look for errors in the picture: Super Mario Bros.
    Deluxe, Prehistorik Man, the Demotronic trick and GBVideoPlayer.
    Read: SameBoy's README names the last three as what its LCD timing
    was written for, "T-cycle accurate emulation of LCD timing effects,
    supporting the Demotronic trick, Prehistorik Man, GBVideoPlayer and
    other tech demos" (`README.md`, master, read 2026-12-14), so SameBoy
    is a fair oracle for them; it makes no such claim for Super Mario
    Bros. Deluxe, which is there as a common commercial game. They are
    `AGENTS.md`'s first-class tests (anti-hack rule 6), and all are
    local: never committed or downloaded, verified by SHA-256 and
    `skipped` when missing (rule 10).

    Measured on the maintainer's machine (2026-12-14; header bytes
    `$0134`–`$0142`, `$0143`, `$0147`, the size and the SHA-256):

    | Program | File, under the local ROM folder | Title, CGB flag, type | Size | SHA-256 |
    |---|---|---|---|---|
    | Super Mario Bros. Deluxe | `Super Mario Bros. Deluxe (Europe) (Rev 2).gbc` | `MARIO DELUXAHYE`, `$C0`, `$1B` (MBC5, RAM, battery) | 1 MiB | `c06af1a1c2a804e4169fd9bfd6eee7073545d88c97febc96c345dd10efd77547` |
    | Prehistorik Man | `Prehistorik Man (USA, Europe).gb` | `PREHISTORIK MAN`, `$00`, `$01` (MBC1) | 128 KiB | `b81ff42ea4168aed1f8da3b36a61d1c6d6d6a646268aebee0a7c75dc1c26814e` |
    | Demotronic | `test/mb-dtrnc.gbc` | `DEMOTRONIC 100%`, `$C0`, `$1A` (MBC5, RAM) | 512 KiB | `72c96a1a488e29c031cc4e3dd69537fdc29f4d547790da0965b5675b32d9ae30` |
    | GBVideoPlayer | `test/video/video.gbc` | `GBVideo`, `$C0`, `$19` (MBC5) | 7,582,798 bytes | `24c5f7f835074ba86438c265a9cd88d3678d0e40b56888ee73f356da51e9bd27` |
    | GBVideoPlayer2 | `test/mezase.gbc` and five more under `test/video/` (`butterfly`, `gatonovela`, `guren`, `jiyuu`, `zelda`) | `GBVP2`, `$C0`, `$19` (MBC5) | 4 to 8 MiB | `260cb096e102230b607688cf2d25cbe9bb9e06f4de5bce9bff4ec5d5aa34d47d` (`mezase`) |

    The same folder holds seven more ROMs of the same author's players
    (`test/zord.gbc` and `test/music/`, titled `GBvisualize` or with the
    maker code `GBVP`), which were not asked for.

    Questions for the dossier:

    - **Prehistorik Man is a DMG ROM** (CGB flag `$00`). Phase 4 compared
      it with SameBoy on the DMG-B for 3,600 frames and found no
      difference (`phase-4.md`, "Held-out run"). On a CGB it runs in
      compatibility mode, where its palette writes in the middle of mode
      3 meet the CGB's palette path, not the DMG's (the ≤ C against D
      split above), so this is a new check and not a repeat; the dossier
      says on which CGB revisions it runs.
    - **Which GBVideoPlayer.** The README links the first player; the
      folder has one video of it and six of GBVideoPlayer2. Inferred:
      one of each is enough, since the videos share the player's code.
      Their ROMs are not a power of two in size (`video.gbc`) or reach
      8 MiB, the MBC5's largest, which the loader must take.
    - **What "no graphical error" means.** As in the earlier phases:
      `tools/sameboy-compare frames` finds no differing frame from
      power-on, over a frame count fixed after measuring, with an input
      script that reaches play for Super Mario Bros. Deluxe. Inferred:
      the three demos need no input. The maintainer also looks at them
      on the SDL3 player; that is a checklist line, not the criterion.
    - **Gate or held-out.** The phase 4 dossier kept the demos for the
      closing run (D10), so that no one debugs against them. The same
      choice is open here, and the two can be split: the game in the
      gate, the demos held out.
    - **The frames are compared before the colour curve,** on the
      15-bit colours, since the correction is the player's (topic 12).
    - **The videos also play sound** through the APU. The request is
      about the picture; whether `sameboy-compare audio` runs on them
      too is the maintainer's to decide.

## Sources

- SameBoy `ea667ad79aa28409f034b1fd6da7304e1844750d`: `Core/model.h`,
  `gb.c`, `memory.c`, `display.c`, `apu.c`, `sm83_cpu.c`, `timing.c`,
  `joypad.c`, `save_state.c`; `BootROMs/cgb_boot.asm`; `SDL/main.c`.
- Pan Docs `728441a`: "Power Up Sequence", "Memory Map", "Scrolling",
  "Audio Registers".
- c-sp game-boy-test-roms v7.0: the suites' how-to files and the ROM and
  picture names.
- Mooneye Test Suite README: "Test naming", "Hardware testing".
- docboy `63fba7b`: `tests/config/cgb.json`.
- MagenTests `3f9c090f16e5a721db776febb9ba7d773e1c819c` (tag `0.5.0`):
  `README.md` and `images/`. SHA-256: `hardware_screenshot.jpg`
  `77955375…de848b`, `oam_internal_priority_expected_sameboy.png`
  `b3becd39…b0ecaa`, `expected_green_screen.png` `db7696e1…b5ab76`.
- nitro2k01 `whichboot.gb` `137c95da733c68f3aa4f835446f5ef658fe6117c`:
  `README.md` and `screenshots/`; `little-things-gb`
  `ce015ca2949b4db2babd03fe387b8b1999a8f60a`: `README.md`,
  `windesync-validate/` and `double-halt-cancel/` with their `images/`.
- gb-cycle, on the maintainer's machine: `crates/gb-test-runner/data/magen`
  and `data/nitro2k01` (suite lists, sources and fixtures), read for
  their test-source data only.
- SameBoy's `README.md` (`LIJI32/SameBoy`, master, read 2026-12-14):
  "Features", the line on LCD timing effects.
- The maintainer's local ROM folder (topic 18): headers, sizes and
  SHA-256 measured there; nothing copied.
