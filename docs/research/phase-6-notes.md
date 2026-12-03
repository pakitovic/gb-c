# Phase 6 pre-research notes — Joypad and STOP

**This is not the phase 6 dossier.** These are notes gathered on 2026-12-03,
while refining phase 6 in `docs/ROADMAP.md`, before phase 4 closed. Nothing
here has been reviewed as a decision. When phase 6 starts, its research
dossier `docs/research/phase-6.md` confirms each point against its source,
absorbs what holds, and this file is deleted (git history keeps it).

Sources read: Pan Docs `37e1ddd3` (`Joypad_Input.md`, `Interrupt_Sources.md`
"INT $60", `Reducing_Power_Consumption.md` "Using the STOP Instruction" and
its `stop_diagram`, `Timer_and_Divider_Registers.md`,
`Timer_Obscure_Behaviour.md`, `pixel_fifo.md`); GBCTR `8a7a0128`
(`peripherals/p1.typ`; `cpu/instruction-set.typ`, where `STOP` is `TODO`);
SameBoy `ea667ad7` (`Core/joypad.c`, `Core/memory.c` `JOYP` read and write,
`Core/sm83_cpu.c` `stop()`, `enter_stop_mode()`, `GB_cpu_run()`,
`Core/timing.c` `timers_run()`, `Core/display.c`); docboy `63fba7b0`
(`joypad/joypad.cpp`, `stop/stopcontroller.cpp`, `tests/config/dmg.json`,
`tests/testutils/testutils/runners.h`); docboy-test-suite `e417e4e7`
(sources of the docboy ROMs); gbmicrotest `463eb6b` (`poweron_joy_000.s`);
c-sp v7.0 (`little-things-gb/`); GBEmulatorShootout `e7e6d807`
(`testroms/daid.py`, `daid/stop_instr.asm`); gb-cycle `fca4fb1f`
(`docs/hardware/JOYPAD.md`, `INTERRUPTS.md`, `docs/TODO.md`; lessons only).

## JOYP

- Register (Pan Docs, GBCTR): bits 7–6 unimplemented, read 1; bits 5–4 select
  the buttons and the d-pad (0 = selected), R/W, reset 0; bits 3–0 read-only,
  active low. Both rows selected: a line reads low if either row pulls it low
  (SameBoy `GB_update_joyp()`, `joypad.c:81`, case 0; docboy `read_keys()`).
  Neither selected: `$F`. Post-boot value `$CF` (gbmicrotest `poweron_joy_000`,
  docboy `boot_regs_joypad`, SameBoy `gb.c:1725`).
- Phase 3 left `$FF00` reading `$FF` (`docs/research/phase-3.md`, D5);
  `gb_set_joypad()` already exists in `include/gb/gb.h` and does nothing yet.
- **Selection switch delay (SameBoy, DMG only, not SGB or CGB):** a write that
  changes bits 5–4 takes effect after 24 or 48 T-cycles depending on the
  transition (MGB 16 fewer), and a read in between sees the old lines
  (`memory.c:1592-1626`, `joyp_switching_delay`; read at `memory.c:647`). No
  public test found. Pan Docs only says programs read `JOYP` several times
  "allowing the inputs to stabilize".
- **Opposing directions:** SameBoy masks Left+Right and Up+Down by default
  (`illegal_inputs_allowed`, `joypad.c:109`), a frontend policy against games
  that break, not hardware.

## Joypad interrupt

- Pan Docs: requested when any of bits 3–0 goes high to low. SameBoy compares
  the visible nibble before and after every update, so a selection write that
  exposes a held button also raises it (`joypad.c:136-141`). gb-cycle's notes
  say the same.
- **docboy disagrees:** it raises the interrupt on any change of a selected
  button, press or release, and never on a selection write
  (`joypad.cpp`, `set_key_state()`; commit `75266781`, 2026-05-12). Its
  comment justifies the release case by switch bounce.
- **Switch bounce:** SameBoy emulates it by default on DMG (not SGB, not GBP):
  each change starts a window of up to 4,095 T-cycles (8,191 for Start and
  Select) in which the line can flip by a pseudo-random function of `DIV` and the PPU
  position (`joypad.c:5-78`); `GB_set_emulate_joypad_bouncing()` turns it
  off. Bounce is a property of the mechanical switch, outside the chip.

## STOP (DMG)

- Pan Docs' chart (Lior Halphon), DMG branches, matching SameBoy `stop()`
  (`sm83_cpu.c:385`):

  | Button held and selected | Interrupt pending | Result |
  |---|---|---|
  | no | no | 2 bytes, STOP mode, `DIV` reset |
  | no | yes | 1 byte, STOP mode, `DIV` reset |
  | yes | no | 2 bytes, HALT mode, `DIV` not reset |
  | yes | yes | 1 byte, mode unchanged, `DIV` not reset |

  Phase 2 implemented the first two rows without the `DIV` reset
  (`docs/research/phase-2.md`, D7).
- **Wake-up:** a selected `P10–P13` line going low (Pan Docs). SameBoy checks
  the nibble every 4 T-cycles while stopped and adds 8 T-cycles on leaving
  (`GB_cpu_run()`, `sm83_cpu.c:1606-1619`). docboy checks it every M-cycle.
  Neither needs `IE` or `IME`; gb-cycle's notes mention a "STOP wake glitch"
  dispatch to `$0000` with `IME = 1`, with no source found: to check.
- **`DIV`:** reset on entry and frozen while stopped (Pan Docs, "Timer and
  Divider Registers" and "Timer Obscure Behaviour"; SameBoy `timers_run()`
  returns early, `timing.c:297`). SameBoy also holds the reset 4 T-cycles
  longer with `IME` clear, marked "I don't trust this if"
  (`enter_stop_mode()`, `sm83_cpu.c:357`). docboy tests
  `stop_read_tima_round1/2` and `stop_tima_falling_edge` cover the timer side.
- **OAM DMA** does not advance while stopped in SameBoy ("TODO: Verify",
  `timing.c:556`); docboy has `dma_stop_during_transfer_timing_round1/2`.
- **Serial and RTC:** SameBoy's internal serial clock is an edge of the same
  counter (`GB_serial_master_edge()`, `timing.c:238`), so it stops too; docboy
  keeps the RTC running (phase 7).

## STOP with the LCD on (depends on phase 4)

Pan Docs warns that STOP with the LCD on can damage a DMG and draws a black
line. The oracles disagree on everything else:

- SameBoy: the PPU stops at once and keeps its state; the frame shows
  palette colour 0 (`display.c:221`, `display.c:1593`).
- docboy: the PPU keeps running for 60,852 T-cycles ("both 60852 and 60853
  seem equally valid"), then the LCD is cleared and the PPU resumes from its
  state on wake (`stopcontroller.cpp`, `enter_stop_mode()`). Its tests
  `stop_read_ly*` and `stop_read_stat*` read `LY`/`STAT` after waking.
- daid `stop_instr` expects a white screen (reference made by an emulator,
  GBEmulatorShootout); docboy's `ppu/visual/stop_*` expect its own "LCD
  cleared" colour.
- No hardware capture was found for any of these.

## Tests found

| Source | Tests | Judged by | Note |
|---|---|---|---|
| gbmicrotest | `poweron_joy_000` | `$FF80` result | Post-boot `$CF` |
| docboy | `boot/boot_regs_joypad` | `$FFF0` byte | Post-boot `$CF` |
| docboy | `joypad/interactive/*` (8) | `$FFF0` byte | Two `*_release` tests need an interrupt on release |
| docboy | `joypad/interactive_visual/*` (4) | framebuffer per input step | |
| docboy | `cpu/interactive/stop_joypad{0,1}_interrupt{0,1}`, `cpu/interactive_visual/stop_immediate_exit*` | `$FFF0` byte, framebuffer | The four rows of the chart |
| docboy | `timers/interactive/stop_*` (3) | `$FFF0` byte | `DIV` reset and frozen counter |
| docboy | `interrupts/joypad_interrupt_timing_manual*` (4) | `$FFF0` byte | `IF` set by hand, dispatch timing |
| docboy | `dma/interactive/dma_stop_during_transfer_timing_round1/2` | `$FFF0` byte | OAM DMA in STOP |
| docboy | `ppu/interactive/stop_*` (10), `ppu/visual/stop_*` (5), `ppu/interactive_visual/stop_hello_world` | byte, framebuffer | STOP with the LCD on |
| daid | `stop_instr` | framebuffer | STOP with the LCD on, emulator reference |
| little-things-gb | `tellinglys` | framebuffer `tellinglys-dmg.png` | Eight presses at different points of the frame |

- docboy's ROMs live only in the docboy repository (MIT), committed as
  binaries with sources in docboy-test-suite; they can be fetched file by
  file at a pinned commit with SHA-256 (`gb_rom_source(... FILES ...)`).
  Whether they were checked on hardware is not stated.
- Mooneye, Blargg, wilbertpol, SameSuite and AGE have no DMG joypad or STOP
  test; gambatte's `*stop*` tests are about `TAC`, not `STOP`.
- **Bench gap:** every "interactive" test needs button presses at given
  times. docboy's runner presses at a T-cycle count from `$0100` (it adds the
  boot duration when it runs a boot ROM) or on an opcode. `gb-romtest` has no
  input yet.
- gb-cycle lesson (`docs/TODO.md`, `TELLINGLYS-IRQ-ENTROPY`): `tellinglys`
  fails when the presses land at nearly the same `LY`; the input script must
  spread them over the frame.
