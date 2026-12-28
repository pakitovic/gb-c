# Phase 17 research dossier — Four Player Adapter (DMG-07)

This is the phase 17 dossier required by the phase cycle in `AGENTS.md`.
It is written before any phase 17 code and reviewed by the maintainer
first. It describes the adapter's protocol and timing, how other emulators
model it, what four cores cost, and the steps, gate and questions proposed.

**Status: Q1 to Q7 were put to the maintainer one at a time on 2026-12-26,
and Q8 on 2026-12-27, and are decided; the addendum for the player was
decided on 2026-12-27** ("Questions for the maintainer", "Decision log").
D1 to D9 are proposals where a question did not settle them, and are
confirmed when the step that needs them starts. What each step built is in
"Step 1 as built" and the sections after it.

Metaphor: the Game Link is two people talking on a telephone. The adapter
is a postman with four letterboxes and a watch of his own. He walks his
round at his own pace, takes one letter from each box, photocopies them
all, and on the next round leaves every box the same bundle. Nobody can
hurry him by ringing; they can only leave a note asking for a slower round.

Every claim says how it is known: **read** (in a source at its pinned
commit), **measured** (run or decoded here), **inferred** (concluded from
those, not checked).

## The short version

1. **Speed does not block the phase; the bar was misread.** The note's 10×
   is a target for *one* core. The bench's four-core rows are already the
   speed of the whole four-player session, which needs 1×. On the
   maintainer's machine it is 4.3× to 5.7× (M1, Q1).
2. **One core did get slower since phase 14**, by about a quarter in the
   cloud and a fifth on the maintainer's machine. The
   likely cause is cheap to undo (M2, Q1).
3. **There is hardware evidence nobody seems to have used.** The author of
   Pan Docs' chapter published four logic-analyser captures of a real
   adapter. Decoded here, their 339,000 bytes give one timing rule for both
   phases of the protocol, explain a term Pan Docs calls "not yet
   understood", and contradict Dan Docs' formula (M4 to M7, Q2).
4. **A 50-line model reproduces every byte of the captures**, but for the
   noise of the empty fourth port ("The model against the captures").
5. **The cores need not meet at every instruction.** The adapter owns the
   clock and knows when its next pulse is, so each core can run up to it
   (D3, Q3).
6. **SameBoy cannot be the oracle**: it has no adapter. The captures take
   its place for the protocol, which leaves the four-console games checked
   by eye (D7, Q6).

## Sources (pinned)

| Source | Pin | Used for |
|---|---|---|
| Pan Docs, "4-Player Adapter" | `728441a` | The protocol. The chapter is by bbbbbr (pull request 608, merged 2025-08-13) |
| bbbbbr, `gbdk-gb-4-player` | `44296d1fcd76b7d991189a5cdee3cdc3512e8c03` (2025-10-30; source in the public domain, graphics CC BY-NC-ND) | Four Saleae captures of a real adapter, the hardware notes, and the homebrew game Den of Snakes |
| Shonumi, Dan Docs and article 9 | `490595c` | The protocol as first described; the list of games |
| GBE+ | `4db249f` | Its adapter, and why its author calls it not playable |
| gb-cycle | `4670844` | Its adapter, `docs/hardware/LINK.md`, four synthetic ROMs; read, not copied |
| DoubleCherryGB (`TimOelrichs/doublecherryGB-libretro`) | `6be19af` | The settings each game sends; compatibility reports (its issue 43) |
| coffee-gb | `4b54f80` | Its adapter and its notes on three games |
| SameBoy, docboy | `ea667ad`, `63fba7b` | Neither has an adapter |

GBE+ and DoubleCherryGB are GPL: they are read and never copied. The
captures' decoder and the model were throwaway programs, kept outside the
repository.

## Where gb-c stands

- **The far side of the port exists.** `gb_serial_out()` reads the bit a
  console has on its line, and `gb_serial_clock()` gives it one pulse with
  a bit. A pulse with `SC` bit 7 clear is dropped (phase 14, M3, Q2). The
  adapter needs nothing more from the core.
- **The link library joins two consoles** (`src/link/link.c`,
  `GB_LINK_CONSOLES` is 2). Its cable is passive and its session runs the
  core that is behind. Neither describes the adapter, which is an active
  device with a clock and memory. Its budget row holds 341 lines of 400.
- **The core's state has no room and needs none.** `state.c` has 596 lines
  of 600. The adapter's state is outside the cores, as the cable's is
  (phase 14, D9), so that row does not move.
- **The player links two consoles** in two windows and already has a
  controls setting for players 1 to 4 (phase 14, addendum, A7).

## Measurements

### M1. What four cores need

`link-performance-notes.md` sets, for the adapter, "minimum 4×, comfortable
~10×". Those are figures for **one core running alone**: a core at 4× has
time for four consoles. `gb-link-bench` prints, on its four-core rows, how
many times real time *each* of the four runs while the other three share
the thread. That is the session's own speed, and it is playable above 1×.

Phases 14 and 15 and the roadmap compared the second figure with the first
target. Read as they should be, on the maintainer's Apple M4 (mains power,
the `release` flags, `gb-link-bench ROM 6000 - 1500 dmg-b` at `30377a8`,
2026-12-26, the lowest of three runs, at most 3% apart, times real time):

| | Tetris | Dr. Mario | F-1 Race | Wave Race | Bar |
|---|---|---|---|---|---|
| One core, a frame a call | 27.1× | 20.4× | 21.5× | 25.1× | 10× |
| One core, an instruction a call | 22.8× | 17.2× | 19.2× | 21.8× | |
| Four cores that never meet, each | 6.8× | 5.1× | 5.5× | 6.3× | |
| Four, an instruction in turn, each | 5.7× | 4.3× | 5.0× | 5.6× | 1× |

Two of them are four-player games, though with no adapter and no input they
run their title and demo. Four CGBs ran at 2.9× each on Super Mario Bros.
Deluxe (phase 15, "Speed"), also above the session's bar.

### M2. One DMG core is slower since phase 15

Measured in the cloud (Xeon at 2.1 GHz, GCC, `-O3`), one core, a frame a
call, the range of three runs, times real time:

| Core | dmg-acid2 | cpu_instrs |
|---|---|---|
| End of phase 14 (`25fffe1`) | 19.4–21.1 | 27.5–27.7 |
| End of phase 15 (`c12a326`) | 14.0–14.8 | 18.1–20.5 |
| Now (`30377a8`) | 15.2–15.7 | 20.2–21.1 |
| Now, with `-flto` | 18.2–18.5 | 25.3–27.9 |

On the maintainer's machine the loss is smaller, a fifth: against phase 14's
closing (`docs/research/phase-14.md`, "Speed"; other runs, other day), one
core went from 34.5× to 27.1× on Tetris and from 24.9× to 20.4× on Dr.
Mario.

Clang loses about as much and recovers most of it. Link-time optimisation
changes no source and gets most of the loss back, so the cost is mostly in calls
between files that the compiler cannot inline. The model predicates of
`model.c` (`gb_is_cgb()` alone is 3.3–3.6% of the profile) are the first
suspects. Step 1 tried them: in the cloud they were between a fifth and a
quarter of the loss ("Step 1 as built").

On the maintainer's machine, `sample` puts the predicates (`gb_is_cgb()`,
`gb_is_cgb_d_up()` and `gb_is_agb()`) at 7.6% of one core's time on Dr.
Mario, called from another file. That is a large part of the loss but not
all of it, so step 1 measures each change and does not stop at them.

The profile of one core now, in the cloud, in instructions counted
(callgrind):

| Function | dmg-acid2 | cpu_instrs |
|---|---|---|
| `gb_ppu_advance` | 24.3% | 24.6% |
| `run_owed` | 17.8% | 14.3% |
| `mode3_dot` | 15.5% | 1.3% |
| `gb_cpu_cycle_read` | 0.7% | 11.1% |
| `gb_cpu_cycle_halted` | 4.7% | — |
| `fetcher_step` | 4.3% | — |
| `gb_timer_set_counter` | 4.2% | 5.6% |
| `gb_cpu_run` | 3.7% | 3.4% |
| `mix_pixel` | 3.4% | 4.6% |
| `gb_is_cgb` | 3.3% | 3.6% |

### M3. What the synchronisation costs

A throwaway program ran four DMG cores three ways for 700 frames, two runs
each. "To the next pulse" is D3's rule with the pulses of a 16-byte packet
at the fastest rate, the densest the adapter makes:

| | dmg-acid2 | cpu_instrs | Meetings a frame |
|---|---|---|---|
| A frame in turn, never meeting | 3.5–3.8× | 4.6–4.8× | 0 |
| To the next pulse | 3.0–3.1× | 4.2–4.6× | 126 |
| An instruction in turn | 2.8–2.9× | 3.9–4.1× | 31,500–69,100 |

The rule is worth 7–13% over phase 14's. It is not the reason speed is
enough. Its value is that it is simpler to state and to test: the cores
stop where the hardware makes them meet.

The bench calls `gb_step()` in both of the last two rows, whose cost per
call is probably what is left between the first and the second (inferred).

## The mechanisms

### M4. An adapter with its own clock

The adapter drives the clock of all four ports and every console waits on
the external clock (read: Pan Docs, "Clock Control"). It draws its power
from port 1, so with no console there it does nothing, and it restarts when
that console is switched off and on (read: Pan Docs, "Power"; the hardware
notes).

Measured on the captures, sampled at 25 MHz and written here in clocks of
4,194,304 Hz:

| | Time | Clocks |
|---|---|---|
| One bit | 15.96 µs, low 8.64 and high 7.32 | 67 |
| One byte, most significant bit first | about 128 µs | 535 |

Its oscillator is its own, so nothing keeps it in step with any console.

### M5. The two phases

The bytes travel in packets, and a console's reply to a byte travels with
the **next** one, since it is loaded after the byte arrives. Every console
gets the same bytes, but for the number of its own port.

**Ping.** Four bytes: `$FE`, then three status bytes with the port's number
in bits 0–2 and who is connected in bits 4–7. The replies are `$88`, `$88`,
the rate and the size (read: Pan Docs). Measured on port 1:

- Both `$88` connect the port, and the third status byte of that same
  packet already shows it: `FE 01 01 11`.
- The rate arrives with the third status byte and rules from the next
  packet. `$00` leaves it as it was. A return to the ping keeps it.
- The size arrives with the next packet's `$FE`.

**The change to transmission.** Three `$AA` in one ping packet are enough;
the next packet is `CC CC CC CC`, during whose first byte the fourth `$AA`
arrives (measured). Any connected console can ask, once port 1 is
connected (read: the hardware notes; Dan Docs says only the first can).

**Transmission.** A packet has 4 × SIZE bytes: port 1's block, then ports
2, 3 and 4's, each with what that console sent in the packet before. A
console's bytes are taken at positions 1 to SIZE of the packet, one behind,
for the reason above (measured). What it sends in the rest is ignored but
for the `$FF` count below.

**The first data packet** is not garbage. It carries the four-byte receive
buffer the ping used: for port 1, `AA AA AA` and the size, cut to SIZE
bytes. With a size of 4 it is `AA AA AA 04` (measured).

**The return to the ping.** Three `$FF` in a row from a console. The
indicator is a whole packet of `$FF`, 4 × SIZE bytes, not four (measured;
the hardware notes agree). The connected bits then start clear. With a size
of 1 or 2 the indicator is the very next packet; with 3 or 4 one more data
packet goes out first (measured). O1 has the mechanism proposed.

### M6. One rule for the packets' period

Fitted on 256 rates at each of the four sizes. RATE's low half sets a floor
for the packet; its high half, the space between bytes:

```
floor     = 16.992 ms + (RATE & 15) × 0.9975 ms
byte step = 1.002 ms + (RATE >> 4) × 0.10507 ms

ping:         period = floor;  its bytes are 1.549 ms apart
transmission: period = max(floor, 4 × SIZE × byte step + 0.384 ms)
```

A step runs from a byte's first edge to the next byte's. What this changes
against the documents:

- **Pan Docs' "between 0.36 and 2.15 ms, not yet understood"** is a fixed
  0.384 ms. It looked variable because it was added to rounded steps, whose
  error grows with 16 bytes (inferred).
- Pan Docs gives "12.20 to 27.21 ms" as the ping's whole packet. That is
  the pause after it; the packet lasts 17.0 to 32.0 ms. Its transfer time
  per byte, "0.128 microseconds", is in milliseconds.
- **Dan Docs' `4194304 / ((6 × RATE) + 512)`** matches neither phase. At
  `$FF` it asks for 3.9 ms a byte; the captures show 2.6.

These are worth sending to Pan Docs once this dossier is reviewed. That is
the maintainer's to decide and to sign.

### M7. An empty or switched-off port

Pan Docs and Dan Docs say an absent console's block reads zero. In the
captures ports 2 and 3 do, and **port 4 reads noise**, now and then `$FF`.
In 132 places a run of that noise is followed by a return to the ping that
port 1 had not asked for (measured). The hardware notes say the same of
consoles left plugged in and switched off, and Den of Snakes' README of a
GBA SP in that state with a cartridge in it.

Whether port 4 had nothing in it or a cable is not written down. An input
that floats is an electrical accident of one bench, not a behaviour to
emulate: D5 reads an empty port as zero.

### The model against the captures

M4 to M6 were written as a small state machine, given only port 1's replies
and run against each capture:

| Capture, bytes per console | Bytes compared | Wrong | Resynchronised by port 4's noise | Error in the time of a byte, median and 99th percentile, in clocks |
|---|---|---|---|---|
| 1 | 91,355 | 0 | 46 | 2, 273 |
| 2 | 67,821 | 0 | 5 | 3, 276 |
| 3 | 46,007 | 0 | 0 | 5, 340 |
| 4 | 133,707 | 0 | 81 | 5, 290 |

Port 4's block is left out of the count in transmission, since the model
has no noise. The drift over a whole capture is at most 0.026%. The larger
errors, 400 to 800 clocks, are all at the first data packets and the
indicator, less than one byte step. One case was ten times worse, until O2
explained it ("Step 2 as built").

**What this does not prove.** The model was fitted to these same captures,
so the match shows that the rule is complete, not that it predicts. Capture
3 needed no constant of its own, which is the nearest thing to a held-out
check here. Only port 1 ever had a console, so nothing about two or more
consoles is measured.

## How the others do it

| | Joins | Synchronisation | Timing | Worth knowing |
|---|---|---|---|---|
| GBE+ | Processes over the network | One blocking message per byte, always | Its own | See below |
| gb-cycle | Four machines in one process | Every cycle | Pan Docs' | Indicator of four bytes at any size; only player 1 starts or restarts |
| DoubleCherryGB | Up to 16 consoles in one process | Its own | A table of timings by game | The widest list of games that work |
| coffee-gb | Sessions of one process or network | Its own | Pan Docs' | Shows a connection a packet late; one game has a case of its own |
| SameBoy, docboy | — | — | — | No adapter |

**Why GBE+'s is "not playable".** The maintainer recalled this and asked
for the reason (`link-performance-notes.md`). Shonumi's article says it:
"due to the amount of synchronization going on, the game runs at an
incredibly low 6FPS". The synchronisation is over the network: every byte
waits for a round trip to three other processes, some 125 to 940 times a
second (read in its code; not run). It is not the cost of the cores, so it
does not carry over to gb-c, which has the four in one process.

**Not to follow.** DoubleCherryGB's timings by game and coffee-gb's case
for Jantaku Boy choose behaviour by the ROM, which rule 3 forbids. Their
existence is still useful: they point at the games where the common
timing was wrong. With M6's rule a table should not be needed (inferred;
the gate tests it).

**The settings games send** (read: DoubleCherryGB's table; not checked in
the ROMs). They cover the rule well, from the fastest to the slowest:

| Rate, size | Games |
|---|---|
| `$00`, 4 | F1 Pole Position, World Circuit Series |
| `$28`, 4 | F-1 Race |
| `$60`, 1 | Uno |
| `$85`, 3 | Top Rank Tennis |
| `$F3`, 1 | Yoshi's Cookie |
| `$F4`, 1 | Super R.C. Pro-Am |
| `$FF`, 1 | Wave Race, Faceball 2000, Trax |
| `$FF`, 4 | F-1 Hero '91 |

## Pitfalls

- **Four `$FF` as the indicator.** gb-cycle sends four at any size. A game
  that waits for a whole packet never sees the change.
- **The reply is one byte behind.** Taking a console's data at positions 0
  to SIZE − 1 shifts every block by one.
- **A rate of `$AA` is also a request.** The third status byte can carry
  either. The model of this dossier first dropped it, and a sweep of the
  rates showed it: `$AA` is a rate unless it is the third in its packet.
- **Zero before the first ping.** GBE+ starts its buffer at zero. The first
  data packet then differs from the hardware's.
- **Four consoles started alike do the same.** Four copies of one ROM with
  no input run in lockstep by accident, and a fault that depends on their
  order stays hidden. The tests start them apart.

## Decisions proposed

### D1. Scope

The adapter with one to four consoles, ping and transmission, in both
directions, at any rate and sizes 1 to 4; a bench for four consoles; a
state; the headless mode; then the player. Out: Faceball 2000's
16 players, which used a cable of its own that was never sold (read:
Shonumi's article 9, from an interview with its developer), and play over a
network.

### D2. A library of its own, beside the link's

`src/dmg07/` with `include/gb/gb_dmg07.h`, in the core's C17 with no
allocation, and a strict row of 450 lines in
`tools/checks/line_budgets.toml` (inferred from the link library's 341 and
the model's size). The cable's library stays as it is. They share no code
because the hardware shares none: one crosses two wires, the other is a
microcontroller.

### D3. The session: run to the next pulse

Every console waits on the external clock and only the adapter pulses it,
at times it already knows. So the session runs each core until it reaches
the next pulse, in a fixed order, then reads the four outputs and pulses
the four ports. Between two pulses no console can affect another, so
nothing is lost by not meeting (inferred from M4).

A pulse lands at the first instruction boundary at or after its time, at
most one instruction late. That is phase 14's precision (D7 there). This is
not the lockstep `AGENTS.md` forbids: the cores meet about 126 times a
frame at the most, against 70,224 clocks.

A console that sets its own clock while plugged in sends bits nobody reads.
Pan Docs calls the result garbage; D5 gives the port no reply.

### D4. The timing is the captures'

M6's rule in whole clocks, with the adapter at exactly the consoles' speed,
since a real adapter's drift differs from one unit to the next. Where Pan
Docs and the captures differ, the captures win: they are the hardware.

### D5. What the captures do not show

Each is the simplest reading of the documents, marked in the code as
unmeasured, and changes with new evidence:

- An empty port sends zero and never connects.
- A connected console that stops answering `$88` loses its bit at the end
  of that ping packet (Pan Docs says only that the bits are unset).
- A size outside 1 to 4 is ignored and the last one stays.
- Any connected console can ask for either change, once port 1 is
  connected. The captures do say something of it, and it is mixed ("Step 2
  as built", "Who may ask").
- `$AA` and `$FF` are counted for each port on its own, never across two.

### D6. Which consoles, and switching them off

Every model with a link port on every port, as phase 14 (D8 there): the
adapter is wired, not aware of models, and a later console needs only a
different plug (Pan Docs). An SGB on the NTSC or PAL clock has no port and
is refused. Resetting the console on port 1 restarts the adapter, which it
powers; resetting another leaves the adapter running.

### D7. Tests without SameBoy

1. **The captures as the hardware's word.** A committed table made from
   them would be long; a download pinned by commit and SHA-256 is the
   project's usual way. A small tool outside the core decodes them, feeds
   port 1's replies to the library and compares every byte and its time.
   `skipped` when the file is not there.
2. **Unit tests** for each rule of M5, M6 and D5, each citing its source
   and each red without its mechanism.
3. **A synthetic ROM**, run on one to four consoles started apart, that
   connects, exchanges, returns to the ping and writes what it saw.
4. **Den of Snakes**, a homebrew game by the captures' author, written
   and played on a real adapter. All its input goes through the adapter and
   each console runs the same game from it (read: its README), so the four
   must agree on the game at every moment: a check that needs no oracle.
   Its ROM is on itch.io, which a script cannot fetch by a pinned address,
   so it is a local file or is built from its pinned source.
5. **Commercial games**, local, by eye, since there is no second emulator
   to trust: each must start and play a four-console game. A digest then
   guards the result against changes, and is not evidence that it is right.

### D8. State and rewind

A block of its own in the envelope, as the cable's (phase 14, D9), with the
four cores' states beside it. No console's format or digest changes.

### D9. Order of the work

1. The speed M2 lost (Q1).
2. The library, its unit tests and the captures' replay.
3. The bench for four consoles, the synthetic ROM and Den of Snakes.
4. The state and the headless mode.
5. The commercial games.
6. The player, after an addendum with its own questions, as phase 14 did.
7. The closing.

Each step is a thread of its own. Steps 1 and 2 touch different files.

## The gate, as proposed

- [ ] The four captures replayed: every byte equal but port 4's block, and
  each byte's time within one byte step.
- [ ] A unit test for each rule of M5, M6 and D5 that turns red without it.
- [ ] The synthetic ROM on one, two, three and four consoles, and with a
  console that leaves and one that comes back.
- [ ] Den of Snakes plays a four-console game in which the four agree.
- [ ] F-1 Race, Wave Race, Top Rank Tennis and F1 Pole Position play a
  four-console game (local, `skipped` in CI, checked on the maintainer's
  machine).
- [ ] The state round trip of a four-console session, cut while a byte is
  in flight, with the same SHA-256 on every CI target. No earlier digest
  changes.
- [ ] Speed on the maintainer's machine: four DMGs in a game above 3× real
  time each, three times what play needs.
- [ ] Every test registered before this phase keeps its verdict.
- [ ] The player's checklist passes on the maintainer's machine.
- [ ] The dossier review is done, with O1 to O4 resolved or deferred.
- [ ] **Held-out** tests run at the end: Faceball 2000, Yoshi's Cookie and
  Super R.C. Pro-Am play a four-console game (local, `skipped` in CI).
- [ ] Every row of `tools/checks/line_budgets.toml` within its figure.

## Open in the hardware

- **O1.** Why the indicator waits one more packet with sizes 3 and 4. A
  mechanism that gives every measured case was found in step 2 (inferred):
  a request completed by a data byte is seen only when the packet that
  carries that byte has gone out ("Step 2 as built"). A capture with the
  `$FF` placed elsewhere in the packet would confirm or refute it.
- **O2.** In capture 1, nine ping packets just after a return with a rate
  of `$00` lasted 32 ms, the period of `$0F`, though the previous session's
  rate should have ruled. Explained in step 2: they ran at rate `$FF`, which
  the request's own `$FF` had left in the buffer ("Step 2 as built").
- **O3.** What D5 lists.
- **O4.** Jantaku Boy's bulk transfer, for which coffee-gb has a case. It
  is a third phase of the adapter that no hardware source describes, and
  the game stops without it ("Step 5 as built"). **Deferred** by the
  maintainer: a capture of a real adapter with the game would settle it.

The adapter's microcontroller, an M68HC05, has not been dumped, so none of
these can be settled by reading its program.

## Questions for the maintainer

Each goes to the maintainer on its own, with the recommendation first.

- **Q1. Speed.** Take M1's reading and correct the notes and the roadmap,
  and win back what M2 shows as step 1, on its own and with no change of
  behaviour? **Decided: both.** The second helps every phase, not only
  this one.
- **Q2. Timing.** Follow the captures where Pan Docs differs (D4)?
  **Decided: yes.**
- **Q3. Session.** Run to the next pulse (D3), or phase 14's instruction in
  turn? **Decided: to the next pulse.**
- **Q4. Place and budget.** A library of its own with a strict row of 450
  lines (D2)? **Decided: yes.**
- **Q5. The unmeasured cases** as D5 has them, models as D6?
  **Decided: yes.**
- **Q6. Games.** **Decided:**
  - Gate: F-1 Race, Wave Race, Top Rank Tennis and F1 Pole Position, four
    settings from the fastest rate to the slowest, with sizes 1, 3 and 4.
  - Held-out: Faceball 2000, Yoshi's Cookie and Super R.C. Pro-Am.
  - Studied apart, neither gate nor held-out: Jantaku Boy (O4).
- **Q7. The player.** One window with four pictures, or four windows?
  Phase 14 left this to phase 17 (its D12). **Decided: it is settled in step
  6's addendum**, with the library running and something to look at. There:
  one window, as a grid ("Addendum: the SDL3 player with the adapter", B1).
- **Q8. The state's lines** (step 4). The library needs 492 lines and the
  state 160. A file and a strict row of its own for the state, of 200, and
  520 for the library? **Decided: yes**, as the Super Game Boy's
  library has it.

### The games, by SHA-256

| Game | Role | SHA-256 |
|---|---|---|
| F-1 Race (World) (Rev 1) | Gate | `32ff6a1b3e5a53584dfe9e90ce5311b5afac48c9e0d2c0a3ac81fc39d333a961` |
| Wave Race (USA, Europe) | Gate | `5c11041f10b7ee96d433ef167dcb331acbf92deece796cdc10eb30ab7da1efee` |
| Top Rank Tennis (USA) | Gate | `b6d848f3311331f2a73e1705ee08017ba49c22d70746dc3c7979998682a27982` |
| F1 Pole Position (USA, Europe) | Gate | `333d1f46efb1582ea444950d6e820543fea445e907e597e921ccfd3e4e9304f8` |
| Faceball 2000 (USA) | Held-out | `7689773cb3f483aa7bfcef61aa965041b3d11cd88642083992d50c0856dc9ddd` |
| Yoshi's Cookie (USA, Europe) | Held-out | `fb29a19cae1b04bf0f3e20e9f9853d62a5b3bf536c8aece32943442d5bb0a049` |
| Super R.C. Pro-Am (USA, Europe) | Held-out | `e1517cc2d44bbcde58ea547cc4a777b475b1ddd0770fe231e2c3c5331cf0d19e` |
| Jantaku Boy (Japan) | Studied apart | `f27499879d49f68cdb4abe74bd992355b87523b89cb33d113d336c4d4996a9d6` |

## Step 1 as built

One DMG core's speed, recovered with no change of behaviour, of state or of
compiler flags (`-flto` stays a measurement, M2). Phase 15 had added
questions that the hot paths ask on every dot or M-cycle, most of them a
call to another file. One change a commit:

1. **The model predicates are inline** in `model_family.h`, which `core.h`
   includes after `struct gb_core`; `model.c` is gone, and its row counts
   the header alone.
2. **The timer** asks for bit 2 of the counter, the CGB's fast serial
   clock, only in CGB mode: on every model it was a call to `serial.c`
   every other M-cycle. It calls the APU's put-off envelope step only with
   one pending.
3. **The bus** makes the first test of the OAM DMA, the joypad and the
   APU's address itself, and a sync with nothing owed returns at once.
4. **A batched line** reads each tile's row once, not once a pixel, and
   `gb_ppu_advance()` no longer asks on every stretch what only a CGB or
   double speed needs.

Millions of instructions for 60 frames in the cloud (callgrind, `-O3`), each
row with the changes above it:

| | dmg-acid2, GCC | cpu_instrs, GCC | dmg-acid2, Clang | cpu_instrs, Clang |
|---|---|---|---|---|
| End of phase 14 (`25fffe1`) | 659 | 490 | 638 | 461 |
| Before (`55a3165`) | 931 | 719 | 924 | 722 |
| 1. Predicates | 872 | 671 | 867 | 663 |
| 2. Timer | 849 | 648 | 845 | 640 |
| 3. Bus | 774 | 574 | 785 | 586 |
| 4. PPU | 748 | 534 | 746 | 522 |

The speed of one core, a frame a call, times real time (the best of three
runs, the range of two series):

| | dmg-acid2, GCC | cpu_instrs, GCC | dmg-acid2, Clang | cpu_instrs, Clang |
|---|---|---|---|---|
| End of phase 14 | 23.6–24.9 | 34.5–35.3 | 21.9–23.1 | 31.5–33.3 |
| Before | 17.4–17.5 | 23.2–23.4 | 15.2 | 20.7–21.5 |
| After | 22.5–24.2 | 32.7–34.1 | 20.6–21.4 | 29.2–30.5 |

What the profile still shows over phase 14 is time counted in ticks of 8
MiHz and the CGB's questions about each access and each stretch.

On the maintainer's Apple M4 (`release`, `gb-link-bench ROM 6000 - 1500
dmg-b`, `55a3165` against `b71dbb1`, 2026-12-26, the lowest of three
alternated runs, times real time; the last column is Super Mario Bros.
Deluxe on `cgb-e`, one run of each):

| | Tetris | Dr. Mario | F-1 Race | Wave Race | SMB Deluxe |
|---|---|---|---|---|---|
| One core, a frame a call | 27.6 → 36.4 | 20.7 → 26.0 | 21.9 → 26.4 | 25.4 → 31.7 | 15.3 → 19.0 |
| One core, an instruction a call | 22.9 → 28.8 | 17.5 → 21.0 | 19.4 → 23.0 | 22.1 → 27.1 | 12.1 → 14.4 |
| Four cores that never meet, each | 6.9 → 9.2 | 5.1 → 6.5 | 5.5 → 6.7 | 6.3 → 7.9 | 3.8 → 4.8 |
| Four, an instruction in turn, each | 5.7 → 7.3 | 4.3 → 5.2 | 5.0 → 6.0 | 5.6 → 6.9 | 3.0 → 3.5 |

Dr. Mario there, one core, a frame a call, each row with the changes above
it (seconds of CPU for 100 s of play, the lowest of three runs):

| | Seconds | Against the row above |
|---|---|---|
| End of phase 14 (`25fffe1`) | 3.78 | |
| Before (`55a3165`) | 4.82 | +27.5% |
| 1. Predicates | 4.61 | −4.4% |
| 2. Timer | 4.49 | −2.6% |
| 3. Bus | 3.96 | −11.8% |
| 4. PPU | 3.82 | −3.5% |

So one core is back at phase 14's speed on that game, within 1%, and the
slowest four-DMG row is 5.2×, before the adapter exists. The machine was not
idle (another program held about a fifth of one core); the runs of a row
were at most 4% apart. The whole `release` suite passes there with the
commercial ROMs and the SameBoy comparisons: 15,174 tests, none skipped.

## Step 2 as built

The library is `src/dmg07/dmg07.c` with `include/gb/gb_dmg07.h`, 449 lines
of its 450. It holds the adapter (M4 to M6) and the session (D3), and uses
the core only through its public link-port calls.

**The captures, replayed through the library** (`tests/dmg07/replay.c`,
D7.1), the four at the pinned commit. Every byte is compared, and every
byte's time:

| Capture | Bytes | Wrong | Returns port 1 did not ask for | Worst error in a byte's time, in clocks |
|---|---|---|---|---|
| 1 | 91,356 | 0 | 46 | 649 |
| 2 | 67,822 | 0 | 5 | 712 |
| 3 | 46,008 | 0 | 0 | 713 |
| 4 | 133,708 | 0 | 81 | 807 |

Port 4's block is in the count, which the gate leaves out: what the adapter
read on that floating line in one packet is its block in the next, so a
second console sends it. The test allows 1,000 clocks; the shortest byte
step is 4,203. The replay causes the returns port 1 did not ask for itself,
since the library takes no request from an unconnected port, and each
capture's count of them is fixed.

**O2, explained.** The rate has its place in port 1's four-byte receive
buffer, the third, and both phases fill that buffer. The `$FF $FF $FF` that
ask for the return leave `$FF` there, and a ping rate of `$00` is not taken,
so the pings run at rate `$FF`: 16.992 + 15 × 0.9975 = 31.955 ms. The worst
error of capture 1 fell from 62,994 clocks to 649 with it. The hardware
notes saw the same: going back to the ping "seems to always result in a
larger gap between bytes". It rests on one return, capture 1's; the other
two with a rate of `$00`, in captures 3 and 4, fit it.

**O1, a mechanism that fits (inferred).** Replies 1 to SIZE of a packet are
data, which the next packet carries. A request is complete at the third
`$FF` of a run, and at no later one. If that one is data, it sits in the
buffer with the rest and is seen when the packet that carries it has gone
out. If it is no data, it is seen as its own packet ends. The captures'
console sends four `$FF` from reply 1 on, so the third is reply 3: data with
sizes 3 and 4, and not with 1 and 2. That gives all of port 1's returns in
the four captures, about 1,700, with no constant for any size.

"At no later one" is a premise, not a detail: with size 3 the fourth `$FF`
is no data, and replies 2 to 4 are three in a row as well, yet the 272
returns of capture 3 all wait. Each port's request is seen by itself, so one
that waits does not put off another port's.

What it does not prove: every request measured starts at reply 1, so a rule
such as "sizes 3 and 4 wait" would fit the captures as well. The unit test
covers every place, and its comment says which are measured. The hardware
notes warn that four `$FF` not aligned with the start of a packet "can
result in a state where the adapter sends garbled data and an altered
speed". The altered speed may be O2's `$FF` in the rate's place (inferred);
the garbled data is not modelled, and a clean return from those places is
the simplest reading, not what that source saw.

**Who may ask.** The library takes requests from connected ports only (D5).
Port 4 is never connected in the captures, and they point both ways:

- For the rule: its block has three `$FF` in a row in 931 packets of capture
  4 and in 7 of capture 3 with no return after. A library that
  took them would be wrong in both captures; the replay shows it.
- Against it: M7 lays 132 returns on that same port. All of them come after
  2, 4 or 6 data packets, never an odd number (sizes 1 and 2: 51 after two;
  size 4: 62, 18 and 1). With size 4 the line tends to read
  `FF FF FF FF` in just those even packets, so the return follows at once a
  packet in which it was high. If a long run of that noise is the cause, it
  acts sooner than O1 predicts for one that starts in the data (inferred;
  the replies past the data are not in the captures).

So the rule fits most of the evidence and not all of it. It stays, since the
returns come from an input that floats, which D5 does not emulate.

**Seen in the captures and not modelled**, all within the test's 1,000
clocks: the last packet before an indicator is about 155 µs short (67 µs at
size 4 with slow rates), and the indicator's steps are about 20 µs long.

**Unmeasured, beyond D5's list**, each the simplest reading and marked in
the code:

- The first ping comes one floor after the power, with rate `$00` and
  size 1.
- Rate and size count only from port 1, once it is connected.

**A console on its own clock** sends zeros to the adapter. The core's port
answers ones for it, the cable's rule, and three `$FF` would then read as a
request.

**Tests.** `tests/dmg07/test_dmg07.c` has 31 cases over fake consoles, for
the rules of M5, M6, D3, D5 and D6; `test_dmg07_core.c`, 4 over real cores.
85 mutants of the library were run against the first: 84 turn it red. The
one left stores reply 0 in the buffer, which nothing can read before it is
written over.

**For step 4.** The row has 1 line left and the state of a session needs
its own; the link library's took about 80. The figure, or a file and row of
its own for the state, is a decision to put to the maintainer then. An SGB2
whose host holds its CPU has no call to hold it in this session either.

## Step 3 as built

The bench runs real cores through whole sessions, where step 2 had only
the ping. The library passed as it was: nothing under `src/` changes.

**The synthetic ROM** (`tests/dmg07/adapter_rom.c`,
`test_dmg07_session.c`, D7.3) is a program of ours that answers the ping,
sends data that names its port, its packet and its place, goes back and
starts again. It logs every byte it receives. The expected log is written in
the test from M5, not taken from the library, and compared byte by byte:

- one, two, three and four consoles, plugged in apart, two rounds each, with
  four pairs of rate and size that cover every size. The first console asks
  for one change and the last for the other, in turn. Two packets of each
  transmission must also take the time M6 gives for the rate, within 500
  clocks;
- four models on one adapter: MGB, SGB2, CGB-E and AGB-A (D6);
- a console that leaves in the transmission, at every size: its block reads
  zero from the next packet, the next ping does not show it, and after it is
  plugged in again the third round has the four;
- a console that leaves the ping and comes back to it.

**Den of Snakes** (`tests/dmg07/snakes.c`, D7.4). The ROM is built from the
source pinned under "Sources", with GBDK-2020 4.5.0, itself pinned by
SHA-256, and the ROM's own SHA-256 is checked. GBDK is fetched for Linux on
x86-64, cross builds included, and for macOS on arm64; elsewhere the three
tests report `skipped`. Each console has a simple player that sees only what
its own console holds. At every tick the whole game (snakes, board
and seed, 383 bytes) must be the same on every console, up to the end, the
same winner, and the way back to the ping:

| Test | Ticks | Winner |
|---|---|---|
| Four DMG-B | 401 | 1 |
| MGB, SGB2, CGB-E, AGB-A | 593 | 1 |
| Four DMG-B, the third unplugged at tick 100 | 401 | 1 |

The SHA-256 of all the ticks is a guard against changes, as in D7.5, and no
evidence of its own. What is evidence is that the consoles agree. The game
depends on when the first buttons fall, so a change of timing, right or
wrong, moves the digest.

**What each one sees.** Mutants of the library were run against both. The
session test turns red on every one of the protocol's (the reply's delay,
the blocks' order, the indicator's length, O1's wait, a second console that
may not ask, the connected bits, the first data packet, an empty port) and
of the rate in the transmission. Den of Snakes is blind to the rate, and uses a
size of 1 only, so it misses those of the other sizes, but its long games
catch one wrong bit that reaches one console, now and then, which the short
sessions miss. Neither sees a console that is run too late after its pulse,
nor a request taken from a port that is not connected; `test_dmg07.c` sees
both.

**What this does not prove.**

- No capture has more than one console. The expected bytes with two or more
  are the documents' protocol, not a measurement.
- In the first data packet, port 1's block is measured; the others' are
  inferred from it: the four replies each one gave in the last ping packet.
- What a console plugged in in the middle of a transmission sends is not
  compared, since it cannot know where the packet starts.
- Den of Snakes was played on a real adapter, so its working here is
  evidence for the protocol it uses, with a size of 1. It is none for the
  rate: with another one the consoles still agree.

## Step 4 as built

**The state** (`src/dmg07/state.c`, `GB_DMG07_STATE_SIZE`, 83 bytes): a
version, which ports have a console, every value of the adapter, and each
console's clocks to the next pulse and held clocks. An empty port's are
zeros. It is taken between any two turns, so a cut may fall inside a byte
and with the consoles up to a whole wait apart, since each one runs alone to
the next pulse (D3). The cores already save their side of the port.

A load refuses what the adapter never holds. Two of its bounds are not
obvious:

- *A pulse at most a second away.* The adapter's longest wait is 0.03 s, but
  a host that plugs port 1 in again before the others have had their turn
  puts theirs further off each time. No exact figure bounds that.
- *At least one console short of the pulse.* A state with all of them past
  it would leave a session with nobody to run.

**A held SGB2** (`gb_dmg07_hold()`), as in phase 14's step 4b: its host
holds its CPU for 106 frames, which pass 114 clocks a turn, and the
adapter's pulses reach its port all the while, unanswered.

**A session's file** is phase 14's, with another version: magic `GBSL`,
version 2, the length of the adapter's block and of four state files, 0 for
an empty port; then the block and the files. `gb_persist_session_header()`
and `gb_persist_session_open()` now take the number of consoles, 2 or 4.
Version 1 keeps its bytes, and neither kind's reader takes the other's file.

**The headless mode** takes `--adapter`, with `--rom`, `--rom2`, `--rom3`
and `--rom4` for the four ports, each with its options after it; a port with
no ROM is empty. The loops are joined by `loop/hub.c`, as `loop/pair.c`
joins two; what both do in a turn moved to `loop.c`.

**Tests**

| Test | What it shows |
|---|---|
| `test_dmg07`, four new cases | The layout byte by byte; a session of fake consoles cut before every turn, in the four phases and with every size; every bound of a load; a held console |
| `dmg07-state-four`, `-four-models`, `-empty-port` | Real cores and the synthetic ROM: whole, cut every 997 instructions with the cores and the adapter scrambled, through the headless mode, and across two processes of it, saved with a byte in flight. All end in one state, whose SHA-256 is committed |
| `dmg07-state-sgb2` | The same through the headless mode alone, saved inside the SGB2's hold, with buttons pressed on consoles 3 and 4; its SHA-256 is without the host's block |
| `dmg07-headless-refusals` | What the headless mode refuses in a session, from its arguments alone |
| `dmg07-snakes-four-cut` | A whole game of Den of Snakes cut every 9,973 instructions: the digest of the game that is never cut |
| `test_frontend_loop`, two new cases | A hub refuses an SGB; an SGB2's 106 frames, and a state saved inside them |
| `test_persist_state`, one new case | The file's layout and refusals |

63 mutants of the state and of the held turn were run against `test_dmg07`,
and each one turns it red. The review found eleven more, in the loops, the
file and the headless mode, that nothing caught; each has its test now.

**What this does not prove.** The digests guard against changes and check
that every target agrees. What is evidence is that the cut session and the
whole one end the same.

**For step 6.** The player needs `gbf_hub`'s pause, pace, restart and
unplugging, which the headless mode does not use and are not written. The
SDL3 frontend's row, indicative, has 94 lines left with `loop/hub.c` in it.

## Step 5 as built

The four games of the gate (Q6) each play a four-console game, on the
library as it was: nothing under `src/` changes.

**The bench** (`tests/dmg07/game.c`, D7.5) runs four DMG-Bs with a local ROM,
checked by its SHA-256, and presses what a plan says
(`tests/dmg07/games/`). It fails by itself if the four are not together in
one transmission to the end, or if one of them has not listened to the
adapter in its last 60 frames, with its port waiting for the external clock
in the middle of a byte. The second is a check of the bench's own: the
adapter keeps a console that hangs connected (M5), as it only asks who is
there in the ping. A game that listens and does no more, as Jantaku Boy
below, passes both. `dmg07-game-bench` checks the bench in CI, on synthetic
ROMs: a session that stays, one that returns to the ping, and one with a
console that hangs. What is left is judged by eye, on the sheets
of pictures its `--show` writes, and then kept as a result: the settings,
the packets and a digest of every frame of the four consoles.

| Game | Rate, size | Packets | What the pictures show |
|---|---|---|---|
| F-1 Race | `$28`, 4 | 5,160 | Each console names its own car, 1 to 4. The four show the same grid and ranks that are always 1 to 4 with none twice, as the order changes, up to the leader's second lap |
| Wave Race | `$FF`, 1 | 2,799 | A whole race: riders near one another are in each other's pictures. Nobody finishes in time, and the four show the same table |
| Top Rank Tennis | `$85`, 3 | 7,348 | A whole game of doubles, seen from both ends of the court, with the same score at every point and the same scoreboard at the end |
| F1 Pole Position | `$00`, 4 | 5,712 | The four and the game's own two cars, each console with a place of its own among the six, for the first 35 seconds |

The settings are those "How the others do it" lists from DoubleCherryGB,
now seen from the games.

**The rate matters to a game.** Mutants of the library were run. With the
rate's high half ignored, or its low half, Wave Race does not stay in the
transmission: the first evidence for M6 that is not a capture. What the game
needs is not known to be the exact rule, only more time than those leave.
F1 Pole Position's rate is `$00`, so neither mutant changes it. The reply
taken a byte early and the four blocks in reverse order change all four
results. One bit flipped for one console within 100,000 clocks
changes two of the four, so these tests are no substitute for the replay.

**Two games need H2** (`docs/HACKS.md`). Without it F-1 Race, known for it,
keeps the session and shows other pictures, at which nobody looked. F1 Pole
Position stops before the race: from frame 2,200 on, consoles 1, 2 and 4 are
blank and console 3 shows a track half drawn, and console 1 no longer listens
to the adapter, which goes on sending the same packets. Only the bench's
check of who listens shows it. Why the game stops was not looked into. The
build without hacks keeps a result of its own for each.

**Speed** on the maintainer's machine (Apple M4, on mains power, `release`,
each test alone, the lowest of three), as times real time for each of the
four consoles:

| Game | Frames | Seconds | Speed |
|---|---|---|---|
| F-1 Race | 8,500 | 29.99 | 4.75× |
| Wave Race | 5,600 | 20.35 | 4.61× |
| Top Rank Tennis | 10,200 | 37.99 | 4.50× |
| F1 Pole Position | 6,500 | 22.93 | 4.75× |

All are above the gate's 3×, with the digest of every frame included.

**What this does not prove.** The model was fitted to these same captures,
so the match shows that the rule is complete, not that it predicts. Capture
3 needed no constant of its own, which is the nearest thing to a held-out
check here. Only port 1 ever had a console, so nothing about two or more
consoles is measured.

## How the others do it

| | Joins | Synchronisation | Timing | Worth knowing |
|---|---|---|---|---|
| GBE+ | Processes over the network | One blocking message per byte, always | Its own | See below |
| gb-cycle | Four machines in one process | Every cycle | Pan Docs' | Indicator of four bytes at any size; only player 1 starts or restarts |
| DoubleCherryGB | Up to 16 consoles in one process | Its own | A table of timings by game | The widest list of games that work |
| coffee-gb | Sessions of one process or network | Its own | Pan Docs' | Shows a connection a packet late; one game has a case of its own |
| SameBoy, docboy | — | — | — | No adapter |

**Why GBE+'s is "not playable".** The maintainer recalled this and asked
for the reason (`link-performance-notes.md`). Shonumi's article says it:
"due to the amount of synchronization going on, the game runs at an
incredibly low 6FPS". The synchronisation is over the network: every byte
waits for a round trip to three other processes, some 125 to 940 times a
second (read in its code; not run). It is not the cost of the cores, so it
does not carry over to gb-c, which has the four in one process.

**Not to follow.** DoubleCherryGB's timings by game and coffee-gb's case
for Jantaku Boy choose behaviour by the ROM, which rule 3 forbids. Their
existence is still useful: they point at the games where the common
timing was wrong. With M6's rule a table should not be needed (inferred;
the gate tests it).

**The settings games send** (read: DoubleCherryGB's table; not checked in
the ROMs). They cover the rule well, from the fastest to the slowest:

| Rate, size | Games |
|---|---|
| `$00`, 4 | F1 Pole Position, World Circuit Series |
| `$28`, 4 | F-1 Race |
| `$60`, 1 | Uno |
| `$85`, 3 | Top Rank Tennis |
| `$F3`, 1 | Yoshi's Cookie |
| `$F4`, 1 | Super R.C. Pro-Am |
| `$FF`, 1 | Wave Race, Faceball 2000, Trax |
| `$FF`, 4 | F-1 Hero '91 |

## Pitfalls

- **Four `$FF` as the indicator.** gb-cycle sends four at any size. A game
  that waits for a whole packet never sees the change.
- **The reply is one byte behind.** Taking a console's data at positions 0
  to SIZE − 1 shifts every block by one.
- **A rate of `$AA` is also a request.** The third status byte can carry
  either. The model of this dossier first dropped it, and a sweep of the
  rates showed it: `$AA` is a rate unless it is the third in its packet.
- **Zero before the first ping.** GBE+ starts its buffer at zero. The first
  data packet then differs from the hardware's.
- **Four consoles started alike do the same.** Four copies of one ROM with
  no input run in lockstep by accident, and a fault that depends on their
  order stays hidden. The tests start them apart.

## Decisions proposed

### D1. Scope

The adapter with one to four consoles, ping and transmission, in both
directions, at any rate and sizes 1 to 4; a bench for four consoles; a
state; the headless mode; then the player. Out: Faceball 2000's
16 players, which used a cable of its own that was never sold (read:
Shonumi's article 9, from an interview with its developer), and play over a
network.

### D2. A library of its own, beside the link's

`src/dmg07/` with `include/gb/gb_dmg07.h`, in the core's C17 with no
allocation, and a strict row of 450 lines in
`tools/checks/line_budgets.toml` (inferred from the link library's 341 and
the model's size). The cable's library stays as it is. They share no code
because the hardware shares none: one crosses two wires, the other is a
microcontroller.

### D3. The session: run to the next pulse

Every console waits on the external clock and only the adapter pulses it,
at times it already knows. So the session runs each core until it reaches
the next pulse, in a fixed order, then reads the four outputs and pulses
the four ports. Between two pulses no console can affect another, so
nothing is lost by not meeting (inferred from M4).

A pulse lands at the first instruction boundary at or after its time, at
most one instruction late. That is phase 14's precision (D7 there). This is
not the lockstep `AGENTS.md` forbids: the cores meet about 126 times a
frame at the most, against 70,224 clocks.

A console that sets its own clock while plugged in sends bits nobody reads.
Pan Docs calls the result garbage; D5 gives the port no reply.

### D4. The timing is the captures'

M6's rule in whole clocks, with the adapter at exactly the consoles' speed,
since a real adapter's drift differs from one unit to the next. Where Pan
Docs and the captures differ, the captures win: they are the hardware.

### D5. What the captures do not show

Each is the simplest reading of the documents, marked in the code as
unmeasured, and changes with new evidence:

- An empty port sends zero and never connects.
- A connected console that stops answering `$88` loses its bit at the end
  of that ping packet (Pan Docs says only that the bits are unset).
- A size outside 1 to 4 is ignored and the last one stays.
- Any connected console can ask for either change, once port 1 is
  connected. The captures do say something of it, and it is mixed ("Step 2
  as built", "Who may ask").
- `$AA` and `$FF` are counted for each port on its own, never across two.

### D6. Which consoles, and switching them off

Every model with a link port on every port, as phase 14 (D8 there): the
adapter is wired, not aware of models, and a later console needs only a
different plug (Pan Docs). An SGB on the NTSC or PAL clock has no port and
is refused. Resetting the console on port 1 restarts the adapter, which it
powers; resetting another leaves the adapter running.

### D7. Tests without SameBoy

1. **The captures as the hardware's word.** A committed table made from
   them would be long; a download pinned by commit and SHA-256 is the
   project's usual way. A small tool outside the core decodes them, feeds
   port 1's replies to the library and compares every byte and its time.
   `skipped` when the file is not there.
2. **Unit tests** for each rule of M5, M6 and D5, each citing its source
   and each red without its mechanism.
3. **A synthetic ROM**, run on one to four consoles started apart, that
   connects, exchanges, returns to the ping and writes what it saw.
4. **Den of Snakes**, a homebrew game by the captures' author, written
   and played on a real adapter. All its input goes through the adapter and
   each console runs the same game from it (read: its README), so the four
   must agree on the game at every moment: a check that needs no oracle.
   Its ROM is on itch.io, which a script cannot fetch by a pinned address,
   so it is a local file or is built from its pinned source.
5. **Commercial games**, local, by eye, since there is no second emulator
   to trust: each must start and play a four-console game. A digest then
   guards the result against changes, and is not evidence that it is right.

### D8. State and rewind

A block of its own in the envelope, as the cable's (phase 14, D9), with the
four cores' states beside it. No console's format or digest changes.

### D9. Order of the work

1. The speed M2 lost (Q1).
2. The library, its unit tests and the captures' replay.
3. The bench for four consoles, the synthetic ROM and Den of Snakes.
4. The state and the headless mode.
5. The commercial games.
6. The player, after an addendum with its own questions, as phase 14 did.
7. The closing.

Each step is a thread of its own. Steps 1 and 2 touch different files.

## The gate, as proposed

- [ ] The four captures replayed: every byte equal but port 4's block, and
  each byte's time within one byte step.
- [ ] A unit test for each rule of M5, M6 and D5 that turns red without it.
- [ ] The synthetic ROM on one, two, three and four consoles, and with a
  console that leaves and one that comes back.
- [ ] Den of Snakes plays a four-console game in which the four agree.
- [ ] F-1 Race, Wave Race, Top Rank Tennis and F1 Pole Position play a
  four-console game (local, `skipped` in CI, checked on the maintainer's
  machine).
- [ ] The state round trip of a four-console session, cut while a byte is
  in flight, with the same SHA-256 on every CI target. No earlier digest
  changes.
- [ ] Speed on the maintainer's machine: four DMGs in a game above 3× real
  time each, three times what play needs.
- [ ] Every test registered before this phase keeps its verdict.
- [ ] The player's checklist passes on the maintainer's machine.
- [ ] The dossier review is done, with O1 to O4 resolved or deferred.
- [ ] **Held-out** tests run at the end: Faceball 2000, Yoshi's Cookie and
  Super R.C. Pro-Am play a four-console game (local, `skipped` in CI).
- [ ] Every row of `tools/checks/line_budgets.toml` within its figure.

## Open in the hardware

- **O1.** Why the indicator waits one more packet with sizes 3 and 4. A
  mechanism that gives every measured case was found in step 2 (inferred):
  a request completed by a data byte is seen only when the packet that
  carries that byte has gone out ("Step 2 as built"). A capture with the
  `$FF` placed elsewhere in the packet would confirm or refute it.
- **O2.** In capture 1, nine ping packets just after a return with a rate
  of `$00` lasted 32 ms, the period of `$0F`, though the previous session's
  rate should have ruled. Explained in step 2: they ran at rate `$FF`, which
  the request's own `$FF` had left in the buffer ("Step 2 as built").
- **O3.** What D5 lists.
- **O4.** Jantaku Boy's bulk transfer, for which coffee-gb has a case. It
  is a third phase of the adapter that no hardware source describes, and
  the game stops without it ("Step 5 as built"). **Deferred** by the
  maintainer: a capture of a real adapter with the game would settle it.

The adapter's microcontroller, an M68HC05, has not been dumped, so none of
these can be settled by reading its program.

## Questions for the maintainer

Each goes to the maintainer on its own, with the recommendation first.

- **Q1. Speed.** Take M1's reading and correct the notes and the roadmap,
  and win back what M2 shows as step 1, on its own and with no change of
  behaviour? **Decided: both.** The second helps every phase, not only
  this one.
- **Q2. Timing.** Follow the captures where Pan Docs differs (D4)?
  **Decided: yes.**
- **Q3. Session.** Run to the next pulse (D3), or phase 14's instruction in
  turn? **Decided: to the next pulse.**
- **Q4. Place and budget.** A library of its own with a strict row of 450
  lines (D2)? **Decided: yes.**
- **Q5. The unmeasured cases** as D5 has them, models as D6?
  **Decided: yes.**
- **Q6. Games.** **Decided:**
  - Gate: F-1 Race, Wave Race, Top Rank Tennis and F1 Pole Position, four
    settings from the fastest rate to the slowest, with sizes 1, 3 and 4.
  - Held-out: Faceball 2000, Yoshi's Cookie and Super R.C. Pro-Am.
  - Studied apart, neither gate nor held-out: Jantaku Boy (O4).
- **Q7. The player.** One window with four pictures, or four windows?
  Phase 14 left this to phase 17 (its D12). **Decided: it is settled in step
  6's addendum**, with the library running and something to look at. There:
  one window, as a grid ("Addendum: the SDL3 player with the adapter", B1).
- **Q8. The state's lines** (step 4). The library needs 492 lines and the
  state 160. A file and a strict row of its own for the state, of 200, and
  520 for the library? **Decided: yes**, as the Super Game Boy's
  library has it.

### The games, by SHA-256

| Game | Role | SHA-256 |
|---|---|---|
| F-1 Race (World) (Rev 1) | Gate | `32ff6a1b3e5a53584dfe9e90ce5311b5afac48c9e0d2c0a3ac81fc39d333a961` |
| Wave Race (USA, Europe) | Gate | `5c11041f10b7ee96d433ef167dcb331acbf92deece796cdc10eb30ab7da1efee` |
| Top Rank Tennis (USA) | Gate | `b6d848f3311331f2a73e1705ee08017ba49c22d70746dc3c7979998682a27982` |
| F1 Pole Position (USA, Europe) | Gate | `333d1f46efb1582ea444950d6e820543fea445e907e597e921ccfd3e4e9304f8` |
| Faceball 2000 (USA) | Held-out | `7689773cb3f483aa7bfcef61aa965041b3d11cd88642083992d50c0856dc9ddd` |
| Yoshi's Cookie (USA, Europe) | Held-out | `fb29a19cae1b04bf0f3e20e9f9853d62a5b3bf536c8aece32943442d5bb0a049` |
| Super R.C. Pro-Am (USA, Europe) | Held-out | `e1517cc2d44bbcde58ea547cc4a777b475b1ddd0770fe231e2c3c5331cf0d19e` |
| Jantaku Boy (Japan) | Studied apart | `f27499879d49f68cdb4abe74bd992355b87523b89cb33d113d336c4d4996a9d6` |

## Step 1 as built

One DMG core's speed, recovered with no change of behaviour, of state or of
compiler flags (`-flto` stays a measurement, M2). Phase 15 had added
questions that the hot paths ask on every dot or M-cycle, most of them a
call to another file. One change a commit:

1. **The model predicates are inline** in `model_family.h`, which `core.h`
   includes after `struct gb_core`; `model.c` is gone, and its row counts
   the header alone.
2. **The timer** asks for bit 2 of the counter, the CGB's fast serial
   clock, only in CGB mode: on every model it was a call to `serial.c`
   every other M-cycle. It calls the APU's put-off envelope step only with
   one pending.
3. **The bus** makes the first test of the OAM DMA, the joypad and the
   APU's address itself, and a sync with nothing owed returns at once.
4. **A batched line** reads each tile's row once, not once a pixel, and
   `gb_ppu_advance()` no longer asks on every stretch what only a CGB or
   double speed needs.

Millions of instructions for 60 frames in the cloud (callgrind, `-O3`), each
row with the changes above it:

| | dmg-acid2, GCC | cpu_instrs, GCC | dmg-acid2, Clang | cpu_instrs, Clang |
|---|---|---|---|---|
| End of phase 14 (`25fffe1`) | 659 | 490 | 638 | 461 |
| Before (`55a3165`) | 931 | 719 | 924 | 722 |
| 1. Predicates | 872 | 671 | 867 | 663 |
| 2. Timer | 849 | 648 | 845 | 640 |
| 3. Bus | 774 | 574 | 785 | 586 |
| 4. PPU | 748 | 534 | 746 | 522 |

The speed of one core, a frame a call, times real time (the best of three
runs, the range of two series):

| | dmg-acid2, GCC | cpu_instrs, GCC | dmg-acid2, Clang | cpu_instrs, Clang |
|---|---|---|---|---|
| End of phase 14 | 23.6–24.9 | 34.5–35.3 | 21.9–23.1 | 31.5–33.3 |
| Before | 17.4–17.5 | 23.2–23.4 | 15.2 | 20.7–21.5 |
| After | 22.5–24.2 | 32.7–34.1 | 20.6–21.4 | 29.2–30.5 |

What the profile still shows over phase 14 is time counted in ticks of 8
MiHz and the CGB's questions about each access and each stretch.

On the maintainer's Apple M4 (`release`, `gb-link-bench ROM 6000 - 1500
dmg-b`, `55a3165` against `b71dbb1`, 2026-12-26, the lowest of three
alternated runs, times real time; the last column is Super Mario Bros.
Deluxe on `cgb-e`, one run of each):

| | Tetris | Dr. Mario | F-1 Race | Wave Race | SMB Deluxe |
|---|---|---|---|---|---|
| One core, a frame a call | 27.6 → 36.4 | 20.7 → 26.0 | 21.9 → 26.4 | 25.4 → 31.7 | 15.3 → 19.0 |
| One core, an instruction a call | 22.9 → 28.8 | 17.5 → 21.0 | 19.4 → 23.0 | 22.1 → 27.1 | 12.1 → 14.4 |
| Four cores that never meet, each | 6.9 → 9.2 | 5.1 → 6.5 | 5.5 → 6.7 | 6.3 → 7.9 | 3.8 → 4.8 |
| Four, an instruction in turn, each | 5.7 → 7.3 | 4.3 → 5.2 | 5.0 → 6.0 | 5.6 → 6.9 | 3.0 → 3.5 |

Dr. Mario there, one core, a frame a call, each row with the changes above
it (seconds of CPU for 100 s of play, the lowest of three runs):

| | Seconds | Against the row above |
|---|---|---|
| End of phase 14 (`25fffe1`) | 3.78 | |
| Before (`55a3165`) | 4.82 | +27.5% |
| 1. Predicates | 4.61 | −4.4% |
| 2. Timer | 4.49 | −2.6% |
| 3. Bus | 3.96 | −11.8% |
| 4. PPU | 3.82 | −3.5% |

So one core is back at phase 14's speed on that game, within 1%, and the
slowest four-DMG row is 5.2×, before the adapter exists. The machine was not
idle (another program held about a fifth of one core); the runs of a row
were at most 4% apart. The whole `release` suite passes there with the
commercial ROMs and the SameBoy comparisons: 15,174 tests, none skipped.

## Step 2 as built

The library is `src/dmg07/dmg07.c` with `include/gb/gb_dmg07.h`, 449 lines
of its 450. It holds the adapter (M4 to M6) and the session (D3), and uses
the core only through its public link-port calls.

**The captures, replayed through the library** (`tests/dmg07/replay.c`,
D7.1), the four at the pinned commit. Every byte is compared, and every
byte's time:

| Capture | Bytes | Wrong | Returns port 1 did not ask for | Worst error in a byte's time, in clocks |
|---|---|---|---|---|
| 1 | 91,356 | 0 | 46 | 649 |
| 2 | 67,822 | 0 | 5 | 712 |
| 3 | 46,008 | 0 | 0 | 713 |
| 4 | 133,708 | 0 | 81 | 807 |

Port 4's block is in the count, which the gate leaves out: what the adapter
read on that floating line in one packet is its block in the next, so a
second console sends it. The test allows 1,000 clocks; the shortest byte
step is 4,203. The replay causes the returns port 1 did not ask for itself,
since the library takes no request from an unconnected port, and each
capture's count of them is fixed.

**O2, explained.** The rate has its place in port 1's four-byte receive
buffer, the third, and both phases fill that buffer. The `$FF $FF $FF` that
ask for the return leave `$FF` there, and a ping rate of `$00` is not taken,
so the pings run at rate `$FF`: 16.992 + 15 × 0.9975 = 31.955 ms. The worst
error of capture 1 fell from 62,994 clocks to 649 with it. The hardware
notes saw the same: going back to the ping "seems to always result in a
larger gap between bytes". It rests on one return, capture 1's; the other
two with a rate of `$00`, in captures 3 and 4, fit it.

**O1, a mechanism that fits (inferred).** Replies 1 to SIZE of a packet are
data, which the next packet carries. A request is complete at the third
`$FF` of a run, and at no later one. If that one is data, it sits in the
buffer with the rest and is seen when the packet that carries it has gone
out. If it is no data, it is seen as its own packet ends. The captures'
console sends four `$FF` from reply 1 on, so the third is reply 3: data with
sizes 3 and 4, and not with 1 and 2. That gives all of port 1's returns in
the four captures, about 1,700, with no constant for any size.

"At no later one" is a premise, not a detail: with size 3 the fourth `$FF`
is no data, and replies 2 to 4 are three in a row as well, yet the 272
returns of capture 3 all wait. Each port's request is seen by itself, so one
that waits does not put off another port's.

What it does not prove: every request measured starts at reply 1, so a rule
such as "sizes 3 and 4 wait" would fit the captures as well. The unit test
covers every place, and its comment says which are measured. The hardware
notes warn that four `$FF` not aligned with the start of a packet "can
result in a state where the adapter sends garbled data and an altered
speed". The altered speed may be O2's `$FF` in the rate's place (inferred);
the garbled data is not modelled, and a clean return from those places is
the simplest reading, not what that source saw.

**Who may ask.** The library takes requests from connected ports only (D5).
Port 4 is never connected in the captures, and they point both ways:

- For the rule: its block has three `$FF` in a row in 931 packets of capture
  4 and in 7 of capture 3 with no return after. A library that
  took them would be wrong in both captures; the replay shows it.
- Against it: M7 lays 132 returns on that same port. All of them come after
  2, 4 or 6 data packets, never an odd number (sizes 1 and 2: 51 after two;
  size 4: 62, 18 and 1). With size 4 the line tends to read
  `FF FF FF FF` in just those even packets, so the return follows at once a
  packet in which it was high. If a long run of that noise is the cause, it
  acts sooner than O1 predicts for one that starts in the data (inferred;
  the replies past the data are not in the captures).

So the rule fits most of the evidence and not all of it. It stays, since the
returns come from an input that floats, which D5 does not emulate.

**Seen in the captures and not modelled**, all within the test's 1,000
clocks: the last packet before an indicator is about 155 µs short (67 µs at
size 4 with slow rates), and the indicator's steps are about 20 µs long.

**Unmeasured, beyond D5's list**, each the simplest reading and marked in
the code:

- The first ping comes one floor after the power, with rate `$00` and
  size 1.
- Rate and size count only from port 1, once it is connected.

**A console on its own clock** sends zeros to the adapter. The core's port
answers ones for it, the cable's rule, and three `$FF` would then read as a
request.

**Tests.** `tests/dmg07/test_dmg07.c` has 31 cases over fake consoles, for
the rules of M5, M6, D3, D5 and D6; `test_dmg07_core.c`, 4 over real cores.
85 mutants of the library were run against the first: 84 turn it red. The
one left stores reply 0 in the buffer, which nothing can read before it is
written over.

**For step 4.** The row has 1 line left and the state of a session needs
its own; the link library's took about 80. The figure, or a file and row of
its own for the state, is a decision to put to the maintainer then. An SGB2
whose host holds its CPU has no call to hold it in this session either.

## Step 3 as built

The bench runs real cores through whole sessions, where step 2 had only
the ping. The library passed as it was: nothing under `src/` changes.

**The synthetic ROM** (`tests/dmg07/adapter_rom.c`,
`test_dmg07_session.c`, D7.3) is a program of ours that answers the ping,
sends data that names its port, its packet and its place, goes back and
starts again. It logs every byte it receives. The expected log is written in
the test from M5, not taken from the library, and compared byte by byte:

- one, two, three and four consoles, plugged in apart, two rounds each, with
  four pairs of rate and size that cover every size. The first console asks
  for one change and the last for the other, in turn. Two packets of each
  transmission must also take the time M6 gives for the rate, within 500
  clocks;
- four models on one adapter: MGB, SGB2, CGB-E and AGB-A (D6);
- a console that leaves in the transmission, at every size: its block reads
  zero from the next packet, the next ping does not show it, and after it is
  plugged in again the third round has the four;
- a console that leaves the ping and comes back to it.

**Den of Snakes** (`tests/dmg07/snakes.c`, D7.4). The ROM is built from the
source pinned under "Sources", with GBDK-2020 4.5.0, itself pinned by
SHA-256, and the ROM's own SHA-256 is checked. GBDK is fetched for Linux on
x86-64, cross builds included, and for macOS on arm64; elsewhere the three
tests report `skipped`. Each console has a simple player that sees only what
its own console holds. At every tick the whole game (snakes, board
and seed, 383 bytes) must be the same on every console, up to the end, the
same winner, and the way back to the ping:

| Test | Ticks | Winner |
|---|---|---|
| Four DMG-B | 401 | 1 |
| MGB, SGB2, CGB-E, AGB-A | 593 | 1 |
| Four DMG-B, the third unplugged at tick 100 | 401 | 1 |

The SHA-256 of all the ticks is a guard against changes, as in D7.5, and no
evidence of its own. What is evidence is that the consoles agree. The game
depends on when the first buttons fall, so a change of timing, right or
wrong, moves the digest.

**What each one sees.** Mutants of the library were run against both. The
session test turns red on every one of the protocol's (the reply's delay,
the blocks' order, the indicator's length, O1's wait, a second console that
may not ask, the connected bits, the first data packet, an empty port) and
of the rate in the transmission. Den of Snakes is blind to the rate, and uses a
size of 1 only, so it misses those of the other sizes, but its long games
catch one wrong bit that reaches one console, now and then, which the short
sessions miss. Neither sees a console that is run too late after its pulse,
nor a request taken from a port that is not connected; `test_dmg07.c` sees
both.

**What this does not prove.**

- No capture has more than one console. The expected bytes with two or more
  are the documents' protocol, not a measurement.
- In the first data packet, port 1's block is measured; the others' are
  inferred from it: the four replies each one gave in the last ping packet.
- What a console plugged in in the middle of a transmission sends is not
  compared, since it cannot know where the packet starts.
- Den of Snakes was played on a real adapter, so its working here is
  evidence for the protocol it uses, with a size of 1. It is none for the
  rate: with another one the consoles still agree.

## Step 4 as built

**The state** (`src/dmg07/state.c`, `GB_DMG07_STATE_SIZE`, 83 bytes): a
version, which ports have a console, every value of the adapter, and each
console's clocks to the next pulse and held clocks. An empty port's are
zeros. It is taken between any two turns, so a cut may fall inside a byte
and with the consoles up to a whole wait apart, since each one runs alone to
the next pulse (D3). The cores already save their side of the port.

A load refuses what the adapter never holds. Two of its bounds are not
obvious:

- *A pulse at most a second away.* The adapter's longest wait is 0.03 s, but
  a host that plugs port 1 in again before the others have had their turn
  puts theirs further off each time. No exact figure bounds that.
- *At least one console short of the pulse.* A state with all of them past
  it would leave a session with nobody to run.

**A held SGB2** (`gb_dmg07_hold()`), as in phase 14's step 4b: its host
holds its CPU for 106 frames, which pass 114 clocks a turn, and the
adapter's pulses reach its port all the while, unanswered.

**A session's file** is phase 14's, with another version: magic `GBSL`,
version 2, the length of the adapter's block and of four state files, 0 for
an empty port; then the block and the files. `gb_persist_session_header()`
and `gb_persist_session_open()` now take the number of consoles, 2 or 4.
Version 1 keeps its bytes, and neither kind's reader takes the other's file.

**The headless mode** takes `--adapter`, with `--rom`, `--rom2`, `--rom3`
and `--rom4` for the four ports, each with its options after it; a port with
no ROM is empty. The loops are joined by `loop/hub.c`, as `loop/pair.c`
joins two; what both do in a turn moved to `loop.c`.

**Tests**

| Test | What it shows |
|---|---|
| `test_dmg07`, four new cases | The layout byte by byte; a session of fake consoles cut before every turn, in the four phases and with every size; every bound of a load; a held console |
| `dmg07-state-four`, `-four-models`, `-empty-port` | Real cores and the synthetic ROM: whole, cut every 997 instructions with the cores and the adapter scrambled, through the headless mode, and across two processes of it, saved with a byte in flight. All end in one state, whose SHA-256 is committed |
| `dmg07-state-sgb2` | The same through the headless mode alone, saved inside the SGB2's hold, with buttons pressed on consoles 3 and 4; its SHA-256 is without the host's block |
| `dmg07-headless-refusals` | What the headless mode refuses in a session, from its arguments alone |
| `dmg07-snakes-four-cut` | A whole game of Den of Snakes cut every 9,973 instructions: the digest of the game that is never cut |
| `test_frontend_loop`, two new cases | A hub refuses an SGB; an SGB2's 106 frames, and a state saved inside them |
| `test_persist_state`, one new case | The file's layout and refusals |

63 mutants of the state and of the held turn were run against `test_dmg07`,
and each one turns it red. The review found eleven more, in the loops, the
file and the headless mode, that nothing caught; each has its test now.

**What this does not prove.** The digests guard against changes and check
that every target agrees. What is evidence is that the cut session and the
whole one end the same.

**For step 6.** The player needs `gbf_hub`'s pause, pace, restart and
unplugging, which the headless mode does not use and are not written. The
SDL3 frontend's row, indicative, has 94 lines left with `loop/hub.c` in it.

## Step 5 as built

The four games of the gate (Q6) each play a four-console game, on the
library as it was: nothing under `src/` changes.

**The bench** (`tests/dmg07/game.c`, D7.5) runs four DMG-Bs with a local ROM,
checked by its SHA-256, and presses what a plan says
(`tests/dmg07/games/`). It fails by itself if the four are not together in
one transmission to the end, or if one of them has not listened to the
adapter in its last 60 frames, with its port waiting for the external clock
in the middle of a byte. The second is a check of the bench's own: the
adapter keeps a console that hangs connected (M5), as it only asks who is
there in the ping. A game that listens and does no more, as Jantaku Boy
below, passes both. `dmg07-game-bench` checks the bench in CI, on synthetic
ROMs: a session that stays, one that returns to the ping, and one with a
console that hangs. What is left is judged by eye, on the sheets
of pictures its `--show` writes, and then kept as a result: the settings,
the packets and a digest of every frame of the four consoles.

| Game | Rate, size | Packets | What the pictures show |
|---|---|---|---|
| F-1 Race | `$28`, 4 | 5,160 | Each console names its own car, 1 to 4. The four show the same grid and ranks that are always 1 to 4 with none twice, as the order changes, up to the leader's second lap |
| Wave Race | `$FF`, 1 | 2,799 | A whole race: riders near one another are in each other's pictures. Nobody finishes in time, and the four show the same table |
| Top Rank Tennis | `$85`, 3 | 7,348 | A whole game of doubles, seen from both ends of the court, with the same score at every point and the same scoreboard at the end |
| F1 Pole Position | `$00`, 4 | 5,712 | The four and the game's own two cars, each console with a place of its own among the six, for the first 35 seconds |

The settings are those "How the others do it" lists from DoubleCherryGB,
now seen from the games.

**The rate matters to a game.** Mutants of the library were run. With the
rate's high half ignored, or its low half, Wave Race does not stay in the
transmission: the first evidence for M6 that is not a capture. What the game
needs is not known to be the exact rule, only more time than those leave.
F1 Pole Position's rate is `$00`, so neither mutant changes it. The reply
taken a byte early and the four blocks in reverse order change all four
results. One bit flipped for one console within 100,000 clocks
changes two of the four, so these tests are no substitute for the replay.

**Two results need H2** (`docs/HACKS.md`): F-1 Race, known for it, and F1
Pole Position. Only their pictures change without it, not the session, and
the build without hacks has a digest of its own for each. Nobody looked at
the pictures behind those two.

**What this does not prove.** No digest is evidence: a wrong session that
looks right to a person would pass. No picture was compared with a real
console's.

**Jantaku Boy (O4)** connects the four and stops, all of them blank, as its
game starts. The reason was read in its code (the ROM of "The games, by
SHA-256", bank 0):

- To send a block, a console puts its length, `$FF`, `$FF` and `$00` in its
  next four replies (`$03D0`), with a size of 1. The length goes out as
  data. Two `$FF` are not a request to return.
- Every console then waits, at `$03ED`, for a packet that reads
  `FD FF FF FF` (`$0395`). Nothing the library sends has it, since the four
  bytes of a packet are the consoles' own.
- After it, the first byte is a length, and the console reads that many
  bytes in a row and goes back to packets of four (`$0345`).

So the game expects a third phase of the adapter, in which one console sends
a block to all. No hardware source used here has it: neither Pan Docs, Dan
Docs, the hardware notes nor the captures. coffee-gb emulates it from the
game's code, only when it finds that ROM (`FourPlayerAdapter.java`), which
rule 3 forbids. What starts it, its timing and what the other games' data
would do to it are unknown. M6's timing is not the cause.

## Addendum: the SDL3 player with the adapter

The plan of step 6 (D9), written when step 5 was merged and decided by the
maintainer one question at a time (B1, B3, B5, B7 and B8; decision log).
What is not marked as the maintainer's decision was settled here, in line
with phase 14's addendum, and is the maintainer's to change.

SameBoy has no adapter, so there is no default to follow. Where a rule of
the link cable (`docs/research/phase-14.md`, "Addendum of D12", A1 to A8)
fits, it is kept, and each place where it does not says why.

### B1. One window with a grid (Q7)

**Decided** on a mock-up with two, three and four players in one window
and in several. The cable has two windows because its two games are often
different ones. On the adapter every console has the same game, and all
the players look at one screen.

- **The layout.** Ports 1 and 2 alone stand side by side. With a console on
  port 3 or 4 the window has the four cells, and an empty one says so
  ("Port 4 empty"). A console keeps its cell: nobody moves when another
  comes or goes.
- **The gap** between two pictures is 4 pixels of the Game Boy's, with 2
  around the grid: without one, the white of two games runs together. The
  active console's gap is lit, which covers nothing of its picture. The
  whole is 328x148 or 328x296.
- **The active console** has the keyboard, the sound, and what the hotkeys
  and the menu do to one console (layers, channels). A click on a picture
  makes its console active, and so does a hotkey that goes to the next.
- **One picture enlarged.** A hotkey shows the active console alone at the
  largest whole scale the window holds, and the same one goes back. With
  four cells that is twice the size, in the same window.
- **The window's size** is the "Scale" setting's, or the largest whole scale
  below it that fits the display: a grid at 4x is taller than most laptops'.
- **Borders** are not drawn, an SGB2's or a borrowed one: a cell is the Game
  Boy's 160x144.
- **Text.** Each cell has its player's number ("P1") in a corner, which the
  HUD setting's "Off" hides; the messages go over the active console's
  picture. The menu is drawn over the whole window, dimmed. A screenshot
  is the window's picture as shown.

### B2. Who is plugged in

- A page "4 players" in the menu has an entry for each of ports 2, 3 and 4,
  "On" or "Off". The first "On" plugs the running console into port 1 and
  the new one beside it; the last "Off" unplugs the adapter, and the first
  console runs on alone, with its rewind back. `gb-c ROM --players N`
  starts with N, 2 to 4.
- **Every port has the ROM of port 1**, with no dialog, in the same buffer.
  Another ROM opened is the session's: all the consoles start with it. Two
  different games on one adapter stay the headless mode's.
- Every console is the model of the "Model" setting, with its boot ROM. One
  with no link port (D6) refuses the adapter with a message.
- The adapter and the link cable are the same port: with one plugged in the
  other is refused with a message.
- A console plugged in is switched on at that moment, and one unplugged is
  switched off, as D6 has it. Whether a game lets a late one in is its own
  affair.

### B3. Controls

**Decided:** with "Auto", gamepad N always plays player N, whichever console
is active, and the keyboard plays the active one. On the cable (A7) the
first gamepad follows the focus, since one person plays both sides of a
trade; here four people sit together, and nobody may lose their car because
another touched the window. A person alone moves from console to console
with the keyboard.

- The "Player N" settings name a device for a player as before, and a named
  device plays that player and no other.
- A gamepad whose port is empty plays nothing. Devices that play the same
  player have their buttons combined.
- The hotkeys, from any device, act on the active console or on the session.
- A cartridge's motor shakes the gamepads that play its console.

### B4. Sound, pace, pause and rewind

- **Only the active console sounds.** Four at once are noise, and two were
  already tiring (phase 14, A3). The player has one stream and hears one
  console through it; the others' samples are dropped. The mute hotkey
  silences the session.
- **The active console's queue paces the session**, since it is the stream
  the device plays (`gbf_hub_pace()`). Changing it empties the queue, which
  the next frames fill.
- Pause, fast forward and the menu's pause are the session's, and nothing
  rewinds, as A4 and A5.

### B5. Reset

**Decided: a reset is the whole session's.** Every console starts again, and
the adapter with them, as port 1's plug feeds it (D6). On the cable it is
the focused console's alone (A4). Here the usual reason is to begin the game
again together, and a reset then reaches the same thing a slot does (B7).
One console of ports 2 to 4 is switched off and on by its entry in the menu
(B2). A changed "Model" setting takes effect on all of them.

### B6. Saves

A8's rule for four: the console on port 1 keeps the ROM's `.sav`, and those
on ports 2, 3 and 4 the `.sa2`, `.sa3` and `.sa4`, mGBA's names
(`updatePlayerSave()`). The port says whose a file is, whenever its console
was plugged in. `gb_persist_second_sav_path()` becomes a call with the
player's number, inside the 15 lines the persistence row has left.

### B7. Save-state slots

**Decided: a slot is the whole session's.** The four consoles of one game
move together, so one of them taken to another moment breaks the game,
where on the cable (A6) a trade can be started again.

A slot holds step 4's file, version 2 of the session's, beside the `.sav`
as `.4p.s0` to `.4p.s9`, so it never takes the place of a console's own
slot. It loads only with consoles on the ports it was saved with, and says
so otherwise. A load that fails half way must leave the session as it was,
so the player keeps the running session's state to go back to
(`gbf_hub_load_state()`). Each `.sav` is copied to its `.bak` first, as with
one console.

### B8. Budget

**Decided: a row of its own for the session**, as A1 gave the linked pair.
`loop/hub.c` with `hub.h`, 137 lines when this was written, leaves the SDL3
frontend's row for "Four Player Adapter session", 400 lines, indicative.
The player keeps its 7,500, of which it then has 7,269. The rest of this
step is estimated at some 400 lines, so it is expected to end past its
figure, near 7,700; the maintainer sees that when the phase closes, as the
rule for an indicative row says (`AGENTS.md`, anti-hack rule 7).

### Order of the work in step 6

Each is a pull request of its own, test first, reviewed by a thread that did
not write it.

- **6a.** This addendum.
- **6b.** What needs no SDL, with its unit tests: the hub's pace, pause,
  fast forward, restart, plugging and unplugging; the players' rule of B3;
  the names of B6 and B7; the grid's geometry (cells, the cell under a
  click, the scale that fits).
- **6c.** The SDL layer: the grid, the active console, the menu's page,
  `--players`, sound, files.
- **6d.** The maintainer's checklist, on his machine: the gate's criterion
  for the player.

### Step 6b as built

What needs no SDL. The player calls none of it yet but the renamed saves.

- **The session** (`loop/hub.c`, "Four Player Adapter session" row, 272 of
  400 lines). `gbf_hub_pace()` runs the consoles while the active one's queue
  is below its target. `gbf_hub_set_paused()` and
  `gbf_hub_set_fast_forward()` set them all, and a console that comes late
  takes the player's pause and the speed from the session. The menu's and the
  dialog's pause stay on the loop that opened them, as in a pair, and hold
  every console from there. `gbf_hub_plug()` fills or empties a port of a
  running session. `gbf_hub_restart()` follows a reset of every console and
  is the same call as the start, so the adapter's state after it is, byte for
  byte, that of one just switched on. `gbf_hub_end()` empties every port, and
  each console rewinds again.
- **The players** (`loop/menu.c`). `gbf_player_of()` and the two calls on
  seats take what joins the consoles, nothing, the cable or the adapter, in
  place of a yes or no.
- **The names** (`src/persist/file.c`, 299 of 300 lines).
  `gb_persist_player_sav_path()` takes the player's number and replaces
  `gb_persist_second_sav_path()`, and `gb_persist_session_state_path()` names
  the session's slots. `gbf_battery_open_player()` replaces
  `gbf_battery_open_second()`.
- **The grid** (`loop/grid.c`): the size, a port's cell and picture, the
  console under a click, the next one, and the scale that fits.

Left for 6c, since it needs the consoles the SDL layer holds: that a gamepad
of an empty port plays nothing, and the state kept to go back to when a slot
fails half way (B7).

### Step 6c as built

The SDL layer, and the slots' file, which needs none of it.

- **The session's slots** (`loop/hub_file.c`, with unit tests).
  `gbf_hub_file_save()` writes the whole session as version 2 of the
  session's file. `gbf_hub_file_load()` keeps the running session first and
  goes back to it when a console refuses its state after others took theirs.
  A file of another ROM, of other ports or damaged is told apart. B8's row
  names `hub.c` and `hub.h`, so this one counts in the player's.
- **The consoles** (`sdl/four.c`). The console on port 1 is the first one,
  with everything SDL has: the window, the stream, the menu, the settings, the
  gamepads. Ports 2 to 4 have a loop, a core and a `.sav` each and read the
  ROM from the first's buffer. Every event is the first's; the layers, the
  channels, the keyboard and the sound are the active one's.
- **A console plugged in** starts as the model the others run as. A "Model"
  changed since waits for the session's reset, which changes them all, or
  none when one of them has a `.sav` that cannot be written.
- **The window** (`sdl/video.c`). The pictures are copied into one, which is
  the texture and the screenshot. Enlarging a console leaves the window's size
  alone. The scale is held to the display's usable part less the title bar.
- **Which save** a console has is `gbf_battery_player()`'s to say. One that
  took the `.sa2` on the cable and stayed when it was unplugged is refused by
  the adapter until its ROM is opened again, since port 2 has that file.
- **Hotkeys**: "Next pl", Cmd+N (Ctrl+N elsewhere), and "Enlarge", Cmd+E.
  Both can be bound to a gamepad and have no button by default. The player's
  tag stands in the corner above or below the HUD's.
- **A gamepad of an empty port** plays nothing: its seat is no console's.

It was run with SDL's dummy video and audio drivers, under ASan and UBSan,
with scripted keys, clicks and virtual gamepads, and its pictures looked at:
Den of Snakes with two, three and four consoles, plugged from the menu and
from `--players`; the active console, enlarged, fullscreen; a slot saved,
loaded, and refused with other ports; a reset, with another model too;
another ROM dropped; an SGB and a linked session refused; and a cartridge
with a clock, whose four saves went to their four files. Not seen there: real
sound, rumble, a display's scale and the feel of it, which are 6d's.

### Step 6d as run

The maintainer's checklist passed on his machine on 2026-12-28, with the
`release` player of `07bd1b2`, the code that PR #366 merged: the window on a
real display, a four-player game, the active console, sound, gamepads, a
console enlarged, the menu's page, the session's slots, reset, pause and fast
forward, and the cable refused with the adapter plugged.

**A two-player game hangs on the adapter.** The maintainer put Tetris, Dr.
Mario and Tennis on it with two consoles, and none could be played. The games
hang, not the player: with a game stopped and its LCD off, the menu, the
active console and the reset answered (the scripted run of step 6c). Each of
the three was run on two gb-c consoles, the bits port 1 got were recorded
with their clocks, and SameBoy alone was given the same bits at the same
clocks. Each ends in the same loop on both, with the same PC and registers:

- **Tetris** skips its reading of the buttons in every frame in which a byte
  came. The adapter sends at least one a frame, so Start is never read.
- **Dr. Mario** does the same, and starts its title again at each byte, with
  its sound: a tone that does not end. Its sound routine runs; it is asked for the
  same effect at every frame.
- **Tennis** takes the status byte `$01` for another player's answer, turns
  the LCD off to begin the match and waits for an `$F0` that never comes.

The adapter sent them nothing but the ping, `$FE` and three `$01`, since no
game answers it. Unplugged, the first two go on by themselves, and Tennis needs a reset. The
bytes are gb-c's own, from the captures (M5, M6), so this shows how the
games take them, not that a real adapter was tried with them. Dan Docs has a
like case seen on hardware: Micro Machines, booted with a DMG-07 plugged in,
may ignore player 1's buttons on its title screen until the adapter is
unplugged. Nothing is changed for these games: they need the cable, and
nothing in the core or the player tells one game from another (`AGENTS.md`,
anti-hack rule 3).

## Decision log

| Date | Decision |
|---|---|
| 2026-12-26 | The maintainer approves the thread for this dossier, with no code before its review |
| 2026-12-26 | Q1: M1's reading stands, and the notes and the roadmap are corrected; recovering what M2 shows is step 1, a change of its own with no change of behaviour |
| 2026-12-26 | Q2: the timing is the captures' where Pan Docs differs (D4) |
| 2026-12-26 | Q3: each console runs to the adapter's next pulse (D3) |
| 2026-12-26 | Q4: a library of its own, `src/dmg07/`, with a strict row of 450 lines (D2); the row enters the table with the library's first file |
| 2026-12-26 | Q5: what the captures do not show takes the simplest reading of the documents, marked in the code as unmeasured (D5), and every model with a link port can be on any port (D6) |
| 2026-12-26 | Q7: one window or several is settled in step 6's addendum |
| 2026-12-26 | Q6: the games of the gate, the held-out ones and Jantaku Boy apart; all eight are on the maintainer's machine, five of them copied from the maintainer's own set that day |
| 2026-12-27 | Q8: the state of the adapter is a file of its own, `src/dmg07/state.c`, with a strict row of 200 lines, and the library's row goes from 450 to 520 |
| 2026-12-27 | O4: Jantaku Boy is deferred and documented; its mode of the adapter is not emulated, since no hardware source describes it and one game's code would be the only guide |
| 2026-12-27 | Q7, on a mock-up: the player shows the adapter's consoles in one window, as a grid (B1) |
| 2026-12-27 | B7: with the adapter plugged, a save-state slot saves and loads the whole session |
| 2026-12-27 | B3: with "Auto", each gamepad plays the player of its number and the keyboard the active console |
| 2026-12-27 | B5: with the adapter plugged, a reset starts every console and the adapter again |
| 2026-12-27 | B8: the adapter's session in the frontend, `loop/hub.c`, has a row of its own of 400 lines, indicative; the player's stays at 7,500 |
| 2026-12-28 | 6d: the maintainer's checklist for the player passes |
