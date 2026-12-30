# Phase 18 research dossier — Game Boy Printer

This is the phase 18 dossier required by the phase cycle in `AGENTS.md`.
It is written before any phase 18 code and reviewed by the maintainer
first. It describes the printer's protocol and timing, how other emulators
model it, and the steps, gate and questions proposed.

**Status: Q1 to Q6 were put to the maintainer one at a time on 2026-12-28
and are decided** ("Questions for the maintainer", "Decision log"). D1 to
D9 are proposals where a question did not settle them, and are confirmed
when the step that needs them starts.

Metaphor: the printer is a print shop with a clerk at a small window. He
answers "yes?" after every slip of paper you pass him, but he fills in his
answer before he has added up the slip, so he complains about a mistake
one slip late. While the press runs he only takes questions. And if you
say nothing for an eighth of a second, he throws your order away.

Every claim says how it is known: **read** (in a source at its pinned
commit), **measured** (run or decoded here), **inferred** (concluded from
those, not checked).

## The short version

1. **The printer's firmware can be read.** Its ROM was dumped and its
   program disassembled in 2026, next to 19 print sessions of real games
   and five runs of a test program, all recorded with a logic analyser on
   real printers. None of the emulators read uses them.
2. **Nintendo's own manual agrees with it** on the points checked, among
   them several that Pan Docs has wrong or does not have (M2 to M6).
3. **A 150-line model of those rules answers 99.82% of the 565,425 bytes**
   of the 19 sessions as the real printers did. The rest is one analogue
   glitch and a few polls at an edge in time ("The model against
   the captures").
4. **SameBoy cannot be the oracle here.** Its printer calls itself "VERY
   basic". On the same bytes, 2,271 of the 14,947 replies differ from the
   real printer's, against the model's 344 (Q1).
5. **The core needs no change.** The printer stands on the far side of the
   link port, as the Four Player Adapter does (D2).

## Sources (pinned)

| Source | Pin | Used for |
|---|---|---|
| Raphael-Boichot, `Game-Boy-Printer-disassembly` | `b8fb26cc1e136ff65711e23b43893af1c437b400` (2026-12-22, GPLv3) | The firmware's listing (`TMP87C840_printer_rom.asm`), its description (`Printer_protocol.md`), 19 captures of games (`real_datalogs/`) and five of a tester (`hardware_tests/`) |
| Nintendo, *Game Boy Programming Manual*, chapter 9 and appendix 1, section 5 | The copy in `mofosyne/arduino-gameboy-printer-emulator` at `43aa5ca5` | The protocol as games were told to use it |
| Pan Docs, "Game Boy Printer" | `728441a` | The protocol as emulators know it |
| Shonumi, article 2, "In Depth: The Game Boy Printer" | `490595c` | The same. Dan Docs has no chapter on the printer, only two mentions |
| mofosyne, `GameboyPrinterSniffer` | `3659bd522d9f3d7429382f35592c0e1aec066d2e` (GPLv3) | 21 more recordings of a real printer, without times. Named here and not opened: held-out (D7) |
| mmuszkow, `gbprinter` | `8309ce701628d679bdaf53734171c8cb942a53c7` | A homebrew ROM that prints, reported to work on real hardware |
| SameBoy | `ea667ad` | `Core/printer.c`, `Core/printer.h` |
| GBE+ | `4db249f` | `src/dmg/sio.cpp`, `printer_process()` |
| gb-cycle | `0755166` | `docs/hardware/PRINTER.md` and its printer; read, not copied |
| coffee-gb, DoubleCherryGB | `4b54f80`, `6be19af` | Their printers: a port of SameBoy's and one of GBE+'s |
| docboy, Gearboy | `1d710e8`, `9d3a621` | Neither has a printer |

**How far to trust the first one.** Its author says the analysis was made
with an AI assistant, so it was not taken on faith. The receiver, the
commands, the start and end of a job, the idle reset and the image decoder
were read in the listing itself for this dossier, and the rules below are
the listing's. Then they were run against the captures, which are plain
recordings and do not depend on anybody's reading. The points that rest on
the listing alone say so.

The firmware itself is Nintendo's property. It is not needed, not fetched
and not stored. The repository's files and the emulators under the GPL are
read and never copied.

## Where gb-c stands

- **The far side of the port exists.** For a transfer on the internal
  clock, `serial_bit_start` hands out each bit the console sends and
  `serial_bit_end` asks for the one it receives (phase 14, D4). The
  printer never drives the clock, so these two are all it needs.
- **Time is there too.** `gb_clock_count()` gives the clocks since the last
  reset, in units of `GB_CLOCK_HZ`.
- **Two libraries to follow.** `src/link/` and `src/dmg07/` stand outside
  the core, with their public header, no allocation and a row of their own.
- **The persistence envelope is nearly full:** its codecs and its files
  have one line left each. The printer's state needs a place in it (D8).
- **The player saves PNG files already** (`SDL_SavePNG()`, `sdl/video.c`).
  Its row, indicative, has 8,433 lines of 9,000.

## The mechanisms

### M1. A slave that answers at the end

The Game Boy drives the clock. A packet is `88 33`, a command, a
compression flag, the length and the checksum with their low byte first,
and the payload between them. Two more bytes read the answer, `81` and the
status. During the packet the printer sends `00` (read: manual, 3.1 and
3.2; Pan Docs; listing B373–B9C1; measured in the captures).

The checksum is the 16-bit sum of everything between the sync bytes and
itself.

**The status is built one byte too early.** The firmware copies it when the
checksum's *low* byte arrives, and compares the sum when the high byte
does. A checksum error therefore shows in the answer to the *next* packet.
The packet is still refused on the spot: only the news is late (read:
listing B62F–B691; the tester's test 1 to 3, on a real printer).

### M2. Three clocks of silence

| Silence | What happens | How it is known |
|---|---|---|
| 5.12 ms between two bytes of a packet | The packet is dropped, its data undone, and the next byte must be `88` | Read: timer TC4, 20 × 256 µs. Real printer: 4 ms accepted, 7 ms refused. The manual allows "270 µs to 5 ms" |
| 13 ticks of 10.24 ms, 123 to 133 ms, while not busy | The same as an Init: the image and the flags are forgotten | Read: listing 82DC–8319. Real printer: 124 to 125 ms. The manual asks for a packet "every 100 msec" and gives "no data for 120 ms" |
| About 1.75 s after switching on | Until its first turn of the motor ends, the printer answers `FF` to everything | Read; the figure is derived, not captured |

Pan Docs has one timeout of 100 ms and an "undocumented" one between bytes.

**Losing the thread.** A first byte that is not `88`, or a second that is
not `33`, makes the printer answer `FF` until the 5.12 ms pass. If it was
not printing it also forgets the image. If it was busy, it answers `FF` to
every packet until the job ends (read: listing B3BF).

**The answer has a deadline too.** The timer restarts at the checksum's
last byte and not between the two answer bytes, so both must be read
within 5.12 ms or the command is never carried out (inferred from the
listing; no capture shows it: O1).

### M3. The commands

| Command | Accepted when | Effect |
|---|---|---|
| `01` Init | Not busy. While busy it is ignored and sets `08` | Forgets the image and clears `04`, `08`, `10` |
| `02` Print | The empty data packet has come and there are 4 arguments; otherwise `10`. Ignored while printing | Starts the job |
| `04` Data, with a payload | Not busy, before the empty packet, length below `$400`; otherwise ignored if busy, `10` if not | Adds to the image |
| `04` Data, empty | The first one since the image began; a second gives `10` | Ends the image: sets `04` |
| `08` Break | Always | Stops a print after the band in progress. Data then gets `10` until an Init or the idle reset |
| `0F` Status | Always | Not harmless: when no print runs it clears `08` *before* answering |
| Any other | — | Answered as usual and ignored |

(Read: listing 8564–8659 and B4E3–B760; the manual's section 5 has the
same table of what is refused when; the tester's tests 4 to 6, 11, 12, 18
and 21 to 25 on a real printer.)

- **After a print** the next data packet starts a new image without an
  Init. If `08` is still set, that packet is answered `FF` and lost: real
  printers did this to Asteroids twice.
- **An Init that arrives before busy rises** and ends after it waits for
  the end of the job.
- Pan Docs lacks Break and calls `0F` a command "used only to read".

### M4. The status byte

| Bit | Name | Set | Cleared |
|---|---|---|---|
| `01` | Checksum error | At the comparison, so it shows one packet late | The next good checksum |
| `02` | Busy | 25 to 26 ms after a Print, for the whole job, feeds included | The job's end |
| `04` | End of image ("Full") | By the empty data packet, not by a full memory | Init, the idle reset, new data after a print, a bad checksum on a packet other than Print or Break |
| `08` | Unprocessed data | After a data packet is stored; by an Init refused | A Print accepted, a status poll, Init, Break, the idle reset |
| `10` | Packet error | By the packet being answered | The next packet that is not a status poll |
| `20`, `40`, `80` | Paper jam, other error, low battery | By the hardware | Only by switching off |

The answer to the empty data packet hides `04`, and so do the ones after it
until a status poll. So a game that sends data, the empty packet and Print
reads `00`, `08`, `08`; and one that polls after its data reads `00`, not
the `08` of Pan Docs' example. In the recordings of real printers, 224
polls right after a data packet all read `00` (read: `Printer_protocol.md`,
17.1, row 8).

### M5. The image

- **Nine bands of 640 bytes, 160 × 144 pixels**, not Pan Docs' 160 × 200.
  A tenth band is answered as usual and lost (read; a real printer printed
  nine of ten. The manual: "Nine of these packets represent 1 printed
  sheet").
- **A packet may hold up to `$3FF` bytes** and runs on into the next band.
  A short one is not padded.
- **A job prints whole bands.** The memory is never cleared, so a band half
  filled ends with what was there before.
- **Compression:** a control byte below `$80` copies the next *n* + 1
  bytes; from `$80` on, it repeats the next byte (*n* & `$7F`) + 2 times.
  The end of a compressed packet is padded with zeros to a whole band, and
  a run that crosses the end of a band is cut (read: listing A2ED–A57D; the
  first two rules are also the manual's section 9).
- **A packet too soon after a compressed one damages both**, since the runs
  are expanded slowly and the receive buffer has 32 bytes. 27 ms was too
  soon on a real printer and 107 ms enough.

In the 19 sessions only Pokémon Trading Card Game and Tales of Phantasia
send compressed data.

### M6. The job

The four arguments of a Print:

| Byte | Meaning |
|---|---|
| Sheets | How many copies. 0 feeds paper and prints nothing |
| Margins | High nibble: feeds before, on the first copy only. Low nibble: feeds after. One feed is 2.64 mm, 16 rows of dots: the height of a band |
| Palette | As `BGP`. `$00` is taken as `$E4` |
| Exposure | `$00` to `$7F`, from 25% lighter to 25% darker. Above `$7F` it is `$40` |

Without image, or with 0 sheets, only the low nibble counts, once per
sheet. The manual's example, 5 sheets with margins `$13`, feeds 15 lines,
and the listing does the same (B22C–B2A5).

**Everything takes turns of one cam.** A band and a feed are each one turn,
so a job lasts 0.039 s plus one turn for each. Between two copies there is
a pause of about 123 ms. A turn is 288 pulses of the motor's encoder. The
length of a pulse differs from printer to printer and from day to day: from
1.087 s to 1.144 s a turn over the 14 sessions where it can be measured,
and 1.129 s on the printer of the listing's owner. A full page with the
usual margins `$13` takes 14.7 s.

The manual's "approximately 1.1 lines/sec" is a little faster than any of
them: at 1.129 s, the figure is 0.89.

### M7. A glitch while it prints

The timer that heats the head interrupts the firmware, and may delay its
answer by some tens of microseconds. A game that reads within about 130 µs
of the checksum then gets a shifted answer, `01 06`, `40 83` or `C0 83` for
`81 06`. The same delay leaves stray bytes inside a packet and, now and
then, spoils one received well. It never happens while the printer is idle
(read: `Printer_protocol.md`, 16.1, "the Hamster Club effect"; measured
here in the same captures). The games poll again and go on.

### The model against the captures

A throwaway model of M1 to M6, 150 lines written from the listing, answered
the bytes of the 19 sessions at the times they were sent. Each session was
given its own printer's turn, or 1.129 s where none could be measured
(measured here; the programs are outside the repository).

| | Bytes that differ, of 565,425 | Packets, of 14,947 |
|---|---|---|
| The model, each session with its own turn | 1,029 | 344 |
| The firmware run in its author's emulator (read) | 1,028 | 343 |
| The model, every turn 1.129 s | 6,361 | 707 |
| SameBoy's `Core/printer.c`, compiled as it is | 3,599 | 2,271 |

Six sessions have no difference at all: Alice in Wonderland, Densha de Go!
2, Hello Kitty no Magical Museum, Love Hina Pocket, Mary-Kate and Ashley
Pocket Planner and Pokémon Picross. The model's 344 packets are:

- **315 are M7's glitch:** 296 in Hamster Club, 10 in Super Mario Bros.
  Deluxe, 8 in Link's Awakening DX and one in 1942. In 146 of Hamster Club's
  the answer is broken, in 33 there is a stray byte inside the packet, and
  114 lack `04`, all of them after a single packet the printer read wrong.
- **24 are polls at an edge in time**, nearly all the end of a job: the real
  printer was a few milliseconds before or after the model. In Asteroids
  one of them costs 640 bytes, since a data packet reached the real printer
  just after a job and the model just before.
- **5 are single bytes:** the first of a session in four of them, and one
  inside a data packet of Nakayoshi Cooking Series 5, not explained.

With one turn for all, the extra differences are the same edge, moved: a
recorded game cannot wait for a slower printer. A game that is running
does.

**The tester's runs** (3,932 packets sent to provoke errors) differ in 783
answers, 1,959 with SameBoy's printer. Most are the same glitch, since the
tester reads after 85 µs. One is a rule the model does not have: a data
packet 12 to 27 ms after a compressed one reads `00` and not `08`, because
the runs are still being expanded (M5). About ten were not classified and
are the replay's first task in step 1.

**What this does not prove:**

- The recordings hold what 18 games do and what one tester tried, on the
  printers its author had. Refusals nobody provoked rest on the listing.
- They hold answers, not paper. The picture's rules (M5, M6) rest on the
  listing, on the manual and on photographs of the tester's prints.
- The printer had no fault in any of them: `20`, `40` and `80` rest on the
  listing and the manual.
- They use 8,192 and 16,384 Hz only (O2).

## How the others do it

| | SameBoy | GBE+ | gb-cycle | The real printer |
|---|---|---|---|---|
| Checksum error shows | In the same answer | In the same answer | In the same answer | In the next |
| `08` in a status poll after data | Yes | Yes | Yes | Never |
| Init's answer | Always `00` | The status after it | The status after it | The status before it |
| `04` when the image ends | No | No | No | From the first poll |
| Time to print a band | 2 s; margins and copies take none | None: done at once | One poll | 1.09 to 1.14 s, margins and copies too |
| Image forgotten in silence | No | No | Only in the middle of a packet, after 100 ms | 123 to 133 ms |
| Largest image | 160 × 200 | Grows | 160 × 200 | 160 × 144 |
| Data other than 640 bytes | Ignored | Read as 640 | Accepted up to 640 | Up to `$3FF` |
| Break | Ignored | Not answered | `10` | Stops the print |
| Print without the empty packet | Prints | Prints | Refused | Refused |

SameBoy's comment asks for this: "Incorrect usage is not correctly
emulated, as it's not well documented, nor do I have my own GB Printer".
Its two largest groups of wrong answers are 776 polls that say "printing"
after the real job ended, since it takes nearly twice as long, and 679
answers with an `08` the printer does not show.

GBE+ accepts `10 33` for `88 33`, because "Pokemon Pinball sometimes sends"
it, and asks for a check on hardware. The capture of that game has 315
packets and all start with `88 33`. It does not settle the matter: the
capture holds two prints (O3).

## Pitfalls

- **Games pass without most of this.** SameBoy's printer serves the known
  games, so a game that prints proves little. The captures are the test.
- **`04` does not mean the memory is full**, whatever its name says.
- **Sixteen zeros are not a reset.** Pan Docs says they clear the receive
  buffer. A `00` where `88` belongs is a loss of sync (M2), which has that
  effect only by accident.
- **The clock restarts.** `gb_clock_count()` goes back to 0 at a reset, and
  a real printer stays on when the console is switched off.
- **Rewind.** Paper that came out does not go back in. The host decides
  what to do with it (D6, D8).
- **A long picture is many jobs.** Banners are pages with margins of 0, so
  the paper must be one strip and not a file for each Print.

## Decisions proposed

### D1. Scope

The printer as its protocol and its paper show it: M1 to M6, on every model
with a link port. **Not** the firmware on an emulated TMP87C840: it needs a
second CPU and a ROM that is Nintendo's, for a peripheral whose rules fit
in a few hundred lines.

The Game Boy Camera prints more than any other game, but its cartridge is
phase 19. Its captures are replayed here; the game itself waits.

### D2. A library of its own

`src/printer/` with `include/gb/gb_printer.h`, in portable C17, with no
allocation and no global state, as `src/dmg07/`. The core does not change.

The host connects the core's two callbacks to it. A strict row of **500
lines** for the library and one of **200** for its state in a file of its
own. The estimate comes from the model, 150 dense lines without the
picture, and from the adapter, which needed 492 and 160 (Q3). The library
needed more, and its row is 750 (Q7).

### D3. Lazy time

The printer keeps its own clock, fed with the difference of
`gb_clock_count()` at every bit and whenever the host asks. It then works
out what fell due in between: a timeout, a tick, a band. Nothing is called
for each instruction, so a console without a printer pays nothing, and one
with it almost nothing.

A reset of the console does not reset the printer: the host tells it that
the count starts again.

The idle reset counts 13 ticks of 10.24 ms on that clock (M2), so its
length moves between 123 and 133 ms as the firmware's does. No figure in
the middle is chosen.

### D4. Whose word counts

Real recordings first, then the listing, then the manual, then Pan Docs.
SameBoy stays the default everywhere else, and here its differences are
listed and not followed (Q1).

### D5. What is left out

Each is a mechanism that is understood, so leaving it out is a choice, and
it is written in the header:

| Left out | Why |
|---|---|
| The glitch while it prints (M7) | It depends on microseconds of the head's heating. Its author says an emulator need not have it, and a game only sees a poll fail |
| The damage of a packet sent too soon after a compressed one | It needs the speed of the firmware's main loop. Both the time and the loss would be invented |
| `20`, `40`, `80` | Nothing breaks. They could be a switch of the host's later |
| The 1.75 s after switching on | The printer is taken as switched on before the console |
| The heat of the head in the picture | The exposure is given to the host, which may darken the paper with it |

### D6. The paper comes out band by band

SameBoy hands the host a whole page when Print is accepted. Here the
library hands over the paper as it leaves the printer: 16 rows of 160 dots
of four shades, already through the palette, or 16 blank rows for a feed,
once each turn.

A Break in the middle, copies, margins and banners of many jobs then need
no rule of their own: they are more or less paper. The host keeps the roll
and decides where to cut it, how to show it and how to save it (Q4).

### D7. Tests

1. **The captures as the hardware's word.** The 19 sessions and the 5 of
   the tester, fetched by commit and SHA-256 and never stored, `skipped`
   when missing, as the adapter's are. The replay sends each byte at its
   time and compares every answer. The differences allowed are counted by
   session and by class, so a new one fails. The turn is a value of the
   library, so each session has its printer's.
2. **Unit tests** for each rule of M1 to M6, each citing its source and red
   without it.
3. **A synthetic ROM** through the real core, that prints known patterns
   and writes down the answers. The paper is compared dot by dot, on a DMG
   and on a CGB in double speed.
4. **`gbprinter`**, whose ROM is published in its repository, with input
   that types and prints.
5. **Commercial games**, local, by eye and then by digest.
6. **SameBoy's printer is not compared**: every known difference is a place
   where it departs from the hardware.

**Held-out:** the 21 recordings of `GameboyPrinterSniffer`, which this
project has not opened. They have no times, so only the order of the answers
can be compared. They hold seven games the other set does not: Disney's
Tarzan, Hello Kitty Pocket Camera, Nakayoshi Cooking Series 1 and 2, Rescue
Heroes, Roadsters Trophy and Tsuri Sensei 2, the only one known to use
Break. What was read is the summary of their run in the firmware's emulator:
5,219 of 5,222 answers equal, and the other three are the glitch. Three
games are held-out too (Q5).

### D8. State and rewind

A block of its own, about 5.9 KB, nearly all of it the image. No console's
format or digest changes. The roll of paper is the host's and is not in it:
rewinding makes the printer print again, not the paper disappear (changed in
the player by C3).

Where the block goes in the envelope was settled in step 4: at the end of the
block that follows the core's state, which needs no line of the envelope's
code ("Step 4 as built").

### D9. Order of the work

1. The library, its unit tests and the captures' replay.
2. The picture: decoder, palette, bands and feeds, against the synthetic
   ROM.
3. `gbprinter` and the headless mode, which writes the paper to a file.
4. The state.
5. The commercial games.
6. The player, after an addendum with its own questions.
7. The closing.

Each step is a thread of its own.

## The gate

- [ ] The 19 sessions replayed: every answer equal but the ones of the
      glitch, of an edge in time and of the five single bytes, counted by
      session, and no more than the 344 packets of this dossier.
- [ ] The tester's five runs replayed, with every difference classified.
- [ ] A unit test for each rule of M1 to M6 that turns red without it.
- [ ] The synthetic ROM prints its patterns dot by dot on a DMG and on a
      CGB in double speed, with compression, copies, margins and a Break.
- [ ] `gbprinter` prints its text and its test pattern.
- [ ] Pokémon Yellow, Pokémon Trading Card Game, Super Mario Bros. Deluxe
      and Link's Awakening DX print (local, `skipped` in CI, checked on the
      maintainer's machine).
- [ ] The state's round trip, cut in a byte and in a job, with the same
      SHA-256 on every CI target. No earlier digest changes.
- [ ] Every test registered before this phase keeps its verdict.
- [ ] The player's checklist passes on the maintainer's machine.
- [ ] The dossier review is done, with O1 to O4 resolved or deferred.
- [ ] **Held-out** tests run at the end: the recordings of
      `GameboyPrinterSniffer`, and Donkey Kong Country, Perfect Dark and
      Pokémon Pinball print.
- [ ] Every row of `tools/checks/line_budgets.toml` within its figure.

## Step 1 as built

The library is `src/printer/printer.c` with `include/gb/gb_printer.h`, in
709 lines of its 750 (Q7). It holds the whole of M1 to M6, the picture
included, since the unit tests of M5 and M6 look at the paper. Step 2
keeps the synthetic ROM, through the real core.

**The host's side.** Two calls for the core's two callbacks, one to let
the time pass and one to say that the console's count starts again. The
paper comes out through a callback, 16 rows at a time (D6). The turn is a
value of the library.

### The recordings

`tests/printer/replay.c` reads the 24 archives, gives the library each
byte at its time and counts the packets that differ, by session and by
reason. The counts are exact, so a change that moves one fails.

| | Bytes | Packets | Differ | By reason |
|---|---|---|---|---|
| The 19 sessions | 565,425 | 14,947 | 344 | late 205, misread 107, edge 28, start 3, other 1 |
| The tester's 5 | 100,202 | 3,932 | 1,095 | late 508, start 409, misread 162, edge 13, unread 3 |

- **Late** and **misread** are M7: an answer or a byte that came late while
  it printed, and what a packet spoiled that way leaves behind.
- **Edge:** a job began or ended, or the thirteenth tick of a silence came,
  within 200 ms of the packet, which is about what a data packet lasts.
  The six of the tester's third run are the second kind: silences of 125 to
  129 ms, inside the 123 to 133 of M2.
- **Start:** the printer's `FF` before its first answer. The tester's runs
  begin before the printer has warmed up (D5): 409 of their 1,095. The
  dossier's 783 took those answers as known; the 686 left compare with it,
  and are fewer because the runs now have their printer's turn.
- **Unread:** the answer without `08` after a compressed packet (M5, D5).
- **Other:** Nakayoshi's byte, still not explained.

These classes are the replay's, drawn by a rule and not by hand, so they
divide the 344 a little differently from "The model against the captures".
None of the tester's is left without a class.

**The turns.** The tester's printer was measured by the fit: 1.114 to 1.116
s leave the fewest differences, and 1.116 is used. Five sessions never ask
while a job ends, and keep the 1.129 s of the listing's owner. With 1.09 to
1.11 s Asteroids would have no difference at all, instead of two. That is
one edge and not a measure, so its turn stays.

### What the step found

- **The feeds before the image are the first copy's alone** (8D5E clears
  them after the first). M6 now says so.
- **Busy rises 25 ms after a Print**, the lower end of M4's 25 to 26. The
  sessions decide it: from 23 to 25.5 ms they give the 344, and from 25.7
  on six more. A job takes 39 ms more than its turns, 14 of them after the
  last.
- **The ninth band is not like the others.** The packet that fills the
  memory does not set `08`, and a wrong checksum no longer undoes it (A3FC,
  A375).
- **A refused packet goes back to the last whole band** it ended, not always
  to where it began (A3AD).
- **A run may cross two packets.** One that is open when a compressed
  packet ends exactly on a band goes on in the next compressed one: only
  the first packet of an image starts with no run (A304 to A313, A39B).
- **At power-on the memory holds the count of the self-test** (DD85), so a
  first print of half a band ends with stripes and not white.

### Where it is simpler than the firmware

None shows in the recordings. Each is read in the listing and was not
checked on a printer:

| Case | The firmware | Here |
|---|---|---|
| An Init just after a Print, before busy | The job may find an image of no bytes | The job prints what the Print found |
| An Init that waits for the end of a job with copies | May print one copy more | The copy in progress is the last |
| A Print in the pause between two copies | Changes the arguments of the next | Ignored |
| A Break in the first pulses of a band | That band may come out blank | It comes out printed |
| A Break in a job with copies left, and a Print within some 123 ms of its stop | The Print waits for the rest of the pause between copies (8644) | Busy rises 25 ms after it, as always |
| Loose bits between two packets | The port is reset after 123 to 246 ms with no packet (831F to 8349) | They stay, and spoil the next packet |
| The 10.24 ms tick after an idle reset | The printer sleeps, and the first byte starts the tick again (8125 to 8154) | The tick runs on. Starting it again moved no count of the recordings |

**O1** stays open: the rule is in and has its unit test, and no recording
shows it.

## Step 2 as built

`tests/printer/printer_rom.c` writes the synthetic ROM of D7.3, and
`test_printer_core.c` runs it on a real core with the library at its port.
The library did not change: its picture was built in step 1.

**The ROM.** A program of 176 bytes reads a list of steps: send a packet,
wait some VBlanks, or poll once a frame until some bits of the status have a
value. The packets lie whole in the ROM and every answer goes to a log in
work RAM. A switch in the ROM makes it a CGB's that goes to double speed
before its first packet.

**The bench** calls the library as a host does: from the two serial callbacks
and once a frame. Each job runs on a DMG-B and on a CGB-E in double speed,
where a bit lasts 256 clocks and not 512. The paper is compared dot by dot,
and the log answer by answer, with what M3, M4 and M6 say:

| Job | What it prints |
|---|---|
| A page | Nine bands with margins `$13`: a feed, the picture and three feeds |
| Compressed data | Two bands with runs and copies and one without, through palette `$39`, which sends each colour to the next |
| Copies and margins | Three copies with margins `$21`: the two feeds before are the first copy's alone, and up to 162 ms pass between two copies besides the turn. Then an image with no Init |
| A Break | In the second of three bands of a job of two copies: that band is the last. The next data get `$14`, which is `$10` with the image's `$04`; after an Init it prints again |

The picture is rings whose centre is the page's corner, so no two bands of it
are the same. The time between two bands is the same at both speeds. The
Break's job has the real turn of 1.129 s; the others have one of 200 ms, so
that the test takes less where it runs under QEMU.

**What it is worth.** Of 30 faults put into the library and the ROM, 28 turn
the test red. The other two are rules this ROM does not reach, a Break that
clears `08` and the 5.12 ms after which a packet is dropped; `test_printer.c`
has both. The test also checks that the compressed bands are smaller than
plain ones, since the paper would be right without a single run.

## Step 3 as built

`gb-headless --printer FILE` plugs a printer into the console and writes
the paper to FILE. The ROM `gbprinter` prints through it (D7.4). The library
did not change.

**The loop.** `src/frontends/sdl3/loop/printer.c` joins a loop's two serial
callbacks to the library and lets the printer's time pass once a frame, so
the paper comes out while the port is silent. Its clock is the loop's
timeline, which goes on through a reset and through the frames an SGB2 holds
its CPU, so the host has no new count to tell the printer (D3). The player
will use the same file in step 6. The headless mode refuses `--printer` with
a second console, and until step 4 with a rewind or a state. An SGB on the NTSC or PAL clock has no port
and is refused too.

**The file** is the whole run's paper as one strip (D6): a binary PGM of 160
dots a row, with the greys 255, 170, 85 and 0 from white to black. The feeds
are in it as white rows. The exposure is not: D5 leaves the heat of the head
out of the picture. PGM needs no library and any image program reads it; the
player saves PNG as it does today. When the budget ends with a
job running the run says "still printing". It does not tell a picture of
many jobs cut between two of them. A run with no paper leaves no file, not
even an earlier run's.

**`gbprinter`** (`8309ce7`, MIT) is fetched by its commit and SHA-256. The
test types on the ROM's own keyboard and presses Start:

| Test | What it prints | Models |
|---|---|---|
| `gbprinter-pattern` | `PAT`: the ROM's test pattern, seven bands | DMG-B, SGB2, CGB-E, AGB-A |
| `gbprinter-text` | A page of text in three bands, from both keyboards, with a line as wide as the page | DMG-B, CGB-E |
| `gbprinter-endings` | A budget that ends in the job, no paper, a file that cannot be written, and an SGB | DMG-B, SGB |

Each strip is a feed, the bands and three feeds, the ROM's margins of `$13`,
and every dot is compared. `tests/printer/gbprinter.c` draws what is
expected without the library: the page from the letters in the ROM file, and
the pattern from its description in the ROM's source. The pattern is also
the one of the picture its author publishes, by eye.

The ROM runs in single speed and never compresses, copies or breaks: that is
the synthetic ROM's part (step 2).

**For step 6**, since the headless mode does not reach it: a loop with a
printer that loads a ROM as an SGB with no port keeps the printer joined,
and nothing unplugs it yet.

## Step 4 as built

**The state** (`src/printer/state.c`, `GB_PRINTER_STATE_SIZE`, 5,825 bytes):
a version, 64 bytes of values and the image. Three things are the host's and
not in it: its callback, the turn of the motor, which is its choice of speed
(Q2), and the console's clock. A printer that takes a state goes on from the
clock it had, so the host lets its time pass before it saves.

A load refuses what the printer never holds, value by value and between
them: a packet in progress whose silence does not count, a job whose turns
are not its feeds and bands, busy with no job, a pause that does not end with
a tick. Two are worth a note:

- *A turn of any length is taken*, since the host sets it.
- *A job may have nothing left to wait for:* when a data packet came in as it
  ended, busy lasts until that packet does (M4).

**In a file** the printer's block is the last part of the one that follows
the core's state: alone, or after an SGB2's library. The envelope does not
change, neither its version nor its code. What a model's core and library
take is known, so the rest is the printer's or nothing. A file with a
printer is refused by a console without one, and the other way round.

**The loop** holds the printer in every snapshot, so it rewinds, and
lets its time pass where each frame ends, which is where a snapshot is taken.
Plugging a printer in empties the history, whose frames have none. The paper
that came out stays out, and comes out again once the time is run again (D8).

**The headless mode** takes `--printer` with `--rewind-at`,
`--save-state-at` and `--state`. FILE has the paper of its own run: after a
rewind, what was printed again twice, and from a state, what came out after
it.

| Test | What it shows |
|---|---|
| `test_printer_cut` | Every rule of `test_printer`, on a printer replaced by another that takes its state, at each of the sixteen moments of a byte in turn and every 11 ms of a wait |
| `test_printer_state` | The layout byte by byte; every bound of a load, with the last value taken and the first refused; a console that sends anything; a state with one or two bytes changed, which is refused or goes on only through states a load takes; and the gate's round trip |
| The round trip, in it | The synthetic ROM on a DMG-B and on a CGB-E in double speed, carried to a new console and a new printer in the middle of a byte of data and again in the second band of the job. It ends with the bytes and the paper of the print never cut. The SHA-256 of the printer's state at both cuts and at the end is committed |
| `test_frontend_printer` | The rewind, called and by its key; the block of a DMG-B and of an SGB2 with its refusals |
| `gbprinter-state` | `gbprinter` on a DMG-B, an SGB2 and a CGB-E, saved by one process of the headless mode in a byte of the data and in the job, and ended by another: the same frames and audio, and the rest of the paper. And a rewind in the job |

148 mutants of `state.c` were run against the first two, and each one turns
them red. A longer search, 40,000 runs of the console that sends anything,
and 4,000 with a load tried in the middle of the bits, found no state of
the printer's own that a load refuses.

**What this does not prove.** The digests guard against changes and check that
every target agrees. What is evidence is that the cut print and the whole
one end the same.

**For step 6:**

- While the rewind key is held, each frame shown is run again, and a sheet
  that comes out of it had come out before. The player must not add it to
  its roll.
- A slot saved before the printer was plugged in is refused with it. The
  player may prefer to load it and leave the printer as it is.
- `sdl/slots.c` writes the SGB library's block by itself.
  `gbf_loop_save_host_state()` writes it with the printer's.

## Step 5 as built

The four games of the gate print, and three of them print what a real console
sent to a real printer.

**The bench** (`tests/printer/game.c`, `printer-game`) runs a game with a
printer at its port from a plan (`tests/printer/games/`): what the player
presses, as the Four Player Adapter's games have it, and the battery RAM the
game starts from. There is no boot ROM, and the printer turns at its real
speed. The result is the number of bands and feeds and a digest of the paper,
with the exposure of each band (`tests/printer/paper.h`). `--show` writes the
screens and the strip for a person to look at.

**The battery RAM** is made by hand, a few lines in hexadecimal, and the rest
is zero. No game prints much from a new game, and a save of a person's is not
for the repository. Yellow's, the card game's and Link's were written with the
names their disassemblies give the RAM (`pret/pokeyellow`, `pret/poketcg`,
`zladx/LADX-Disassembly`). Mario's was cut down from a save until no byte could
go, so what each of its bytes means was not looked for.

| Game | Model | What it prints | Paper | Compared with |
|---|---|---|---|---|
| Pokémon Yellow | DMG-B | The list of a box of the PC, in four prints that join | 36 bands, 4 feeds | A person's eye |
| Pokémon Trading Card Game | CGB-E | The card Surfing Pikachu, in three prints, all its data compressed | 13 bands, 4 feeds | The recording `pokemon-tcg` |
| Super Mario Bros. Deluxe | CGB-E, double speed | The banner GAME BOY, in four prints | 29 bands, 4 feeds | The recording `super-mario-bros-deluxe` |
| Link's Awakening DX | CGB-E, double speed | The photograph of the cliff | 9 bands, 4 feeds | The recording `links-awakening-dx` |

**What is evidence.** The recordings of step 1 hold those three prints, made by
the same games on a real console. `printer-replay` now takes `paper=`, the place
of a print among the sheets of its recording, and the digest of that print. It
is the digest the game's own test wants, so CI checks it on the recording's
side and the maintainer's machine on the game's. The two papers are equal in
every dot, margin and exposure. It is not evidence of the times, nor of the
paper itself, which both sides take from the same library: what it shows is
that gb-c's console makes the pictures a real one made and sends them whole.

- *Pokémon Yellow has no recording.* A person looked at its list, whose names
  are the plan's, and the digest guards it.
- *The card is chosen for the ROM.* The recorded console seems to have had
  another version of the card game (inferred). Pikachu LV12, the first card of the recording, prints a
  mark (※) beside an attack in the maintainer's version (Europe, Rev 1) and
  none in the recording. The other bytes of its data are equal, and Surfing
  Pikachu, which has no such mark, is equal in all.
- *The exposure is the player's choice* in the card game, so the plan sets the
  darkest of its five, which the recorded console had.

None of the four needs a hack: the papers are the same without `GB_HACKS`.

| Test | What it shows |
|---|---|
| `printer-game-<game>` | The four above; `skipped` without the ROM, so in CI |
| `printer-game-bench` | The bench, on a synthetic ROM that prints once it finds its battery RAM and A is pressed: the paper, whose digest was also worked out apart from the library; no paper; a job cut by the end; a bad plan; and what `--show` writes |
| `printer-replay-<recording>` | The three prints are in their recordings |
| `printer-replay-refusals` | The replay turns red with another digest, a print that is not there, or an argument it does not know |

## Addendum: the printer in the SDL3 player

The plan of step 6 (D9). C1, C2 and C3 are the maintainer's decisions (Q8 to
Q10). The rest was settled here and is the maintainer's to change.

### C1. The paper has a window of its own (Q8)

**Decided** on a mock-up beside a panel in the game's window.

- It opens by itself, beside the game's window and without taking the
  keyboard from it, when a picture begins. Closing it only hides it: the next
  picture, or the menu, brings it back.
- The newest row is at the bottom, where the paper comes out. The wheel goes
  back over a long strip, which then stays still while more is printed.
- A finished picture stays there until the next one begins.
- It never covers a fullscreen game. The game's window says "Printing", and
  the paper is shown when the game leaves fullscreen.

### C2. One file for each picture, with no button (Q9)

**Decided:** the player knows when a picture is over and writes it as one PNG,
however many jobs the game printed it in, as gb-cycle does. There is no
manual cut and there are no pages to join by hand.

**The printer does not know it.** Its busy bit ends with each job (M4), and
nothing in the protocol says that more pages come. The game does, by the feeds
it asks for after the image (M6): none while the picture goes on, and three
when it is over, which bring it out of the printer. The disassembly of Pokémon
Gold (`pret/pokegold`, `engine/printer/printer.asm`) shows it: a Pokédex entry
is margins `$10` and `$03`, and a box of the PC `$10`, `$00`, `$00` and `$03`.

**The rule** (`loop/paper.h`). A picture is over when the printer stops:

1. with three feeds or more since the last band; or
2. after a Break, which is the player's cancel; or
3. for 30 s of the console's time with no job and no data.

It is also written where it is when the printer is unplugged, another ROM is
started, the player quits or the strip is full (2,048 sheets, some 157 pages).
A strip with nothing printed is not written.

**Against the 19 recordings** (`printer-replay`, `pictures=`):

| | Recordings |
|---|---|
| Three feeds end every picture, and no picture has them inside | 18 |
| No feed at all: 39 jobs with margins `$00`, in three lists | 1, Mary-Kate and Ashley |

- *gb-cycle's rule is stricter* and splits four of them. It ends a picture at
  any feed after it, and joins a page only if it asks for none before. Nakayoshi
  Cooking 5 and McDonald's Monogatari feed once after the first page, and
  Hello Kitty, Tales of Phantasia and Nakayoshi feed once before the last.
- *The 30 seconds* are for Mary-Kate and Ashley, and for Gold's Unown stamp,
  whose margins are `$00` too. The longest wait inside a recorded picture is
  23.5 s, from the end of a job to the next Init (Dejiko no Mahjong).
- *Where it fails.* Mary-Kate's three lists, 5 and 13 s apart, come out as one
  file, as they come out of a real printer with nothing between them. A game
  outside the recordings that fed three times inside a picture would have it
  split.

**The file** goes beside the `.sav`: `<ROM>-printer-<date>-<time>.png`, a pixel
a dot, in the four greys of step 3. The exposure is not in it (D5). When it
cannot be written the player says so and keeps the paper. It tries again, with
a new name in the folder of then, before the next sheet and when the paper is
about to be lost. What the game prints until one of them works is lost.

### C3. Going back takes the paper in

**Decided** (Q10). This changes D8, by which a rewind left the paper out. A
snapshot of the rewind keeps how long the strip was, in ten bytes, and going
back takes in what came out since. The printer then prints it again, so no band is there twice.

- A picture that had ended and is gone back into goes on, and is written to
  the file it had, unless it ends shorter: then it has a file of its own, since
  a finished one is never cut. Nothing is written when nothing came out since.
- Once a picture is wholly taken in, what is printed next is another one, with
  its own file. The first file stays. So does the end of an earlier picture,
  when the rewind goes back past the start of the next one and into it.
- Nothing ends while the rewind key is held, since those frames are run again.
- A slot holds no paper: loading one leaves the strip as it is.

### C4. Plugging it in

- A "Printer" page in the menu: "Plugged", "Paper window" and "Speed".
  `gb-c ROM --printer` starts with it plugged in.
- The link cable, the Four Player Adapter and the printer share the port: with
  one plugged in the others are refused with a message.
- An SGB on the NTSC or the PAL clock has no port, and refuses it.
- A reset or another ROM leaves it plugged in and switched on (D3).

### C5. Speed (Q2)

"Real", the default, is 1.129 s a turn. "Fast" is a sixteenth of it, 295,960
clocks, so the paper of a page takes a second. The game still sends its data
at its own pace. It is not less, so that a game that asks a few times a second
sees the printer busy. The four games of the gate must print the same paper
with it (`printer-game-<game>-fast`).

### C6. Slots

A slot holds the printer when there is one. It loads with or without one on
the port, whichever it was saved with: the console goes on as if the printer
had been plugged in, or pulled out, at that moment.

## Step 6 as built

The strip, the rule and when to write are in `loop/paper.c` and the port in `loop/printer.c`,
both without SDL and with unit tests. The window, the PNG and the menu are in
`sdl/printer.c`, which no test reaches. The library does not change.

| Test | What it shows |
|---|---|
| `test_frontend_paper` | Each of the three ends and what does not end a picture, a blank and a full strip, the way back into a picture and past it, when a file is written, over which one and what happens when it cannot be, and what the window shows |
| `test_frontend_printer` | Over a loop: the roll goes back with the game and prints the same again, unplugging, another ROM, and slots with and without a printer |
| `printer-replay-<recording>` | How many pictures the rule finds in the paper of each recording, looking once a frame as the player does |
| `printer-game-<game>-fast` | The four games with fast printing; `skipped` without the ROM |

The checklist on the maintainer's machine is still to be run.

## Open in the hardware

- **O1.** Whether an answer read too slowly cancels its command (M2). Only
  the listing says so.
- **O2.** The CGB's fast clocks, 262,144 and 524,288 Hz. A byte would take
  30 or 15 µs, and the firmware needs about 70 for the longest path. No
  capture has one and no game is known to use it. The model would answer as
  at any speed.
- **O3.** Whether Pokémon Pinball ever sends `10 33`, and what the printer
  answers. By the listing, `FF` and a new try.
- **O4.** The time from switching on to the first answer (D5).

A real printer and a flash cartridge would settle the four.

## Questions for the maintainer

Each went to the maintainer on its own, with a recommendation.

- **Q1. The oracle.** Follow the real printers' recordings and the
  firmware where SameBoy differs (D4)? **Decided: yes.** It is a scoped
  exception to "align with SameBoy", as the adapter's was, and
  `AGENTS.md`'s table says so.
- **Q2. Speed of the paper.** The real 1.129 s a band, 14.7 s for a page,
  or faster? **Decided: the real one** in the library's default and in
  the tests, and a "fast printing" option in the player, settled in its
  addendum, since the turn is one value.
- **Q3. Place and budget.** `src/printer/` with strict rows of 500 and 200
  (D2)? **Decided: yes.**
- **Q4. The paper** as a strip that comes out band by band (D6), or a page
  at each Print as SameBoy gives it? **Decided: the strip.**
- **Q5. Games and held-out** as the gate has them? **Decided: yes.** The
  four of the gate are the ones that differ most: compressed data (Trading
  Card Game), double speed (the two on a CGB), banners of many pages
  (Deluxe) and a DMG game (Yellow). Pokémon Pinball's recorded session
  is replayed from step 1; the game itself is what stays held-out.
- **Q6. What is left out** as D5 has it? **Decided: yes.**
- **Q7. The library's row**, asked in step 1: 750 lines, strict, instead
  of 500 (D2)? **Decided: yes.** The rules of M1 to M6 take 520 lines of
  code without a comment or a blank line. The estimate had come from a
  model that prints no paper and leaves out what no recording shows.
- **Q8. Where the paper is shown** in the player (C1): a window of its own, a
  panel in the game's, or only the file? **Decided: a window of its own.**
- **Q9. When the paper is cut and saved** (C2)? **Decided:** by itself, one
  file for each picture whatever its pages, as gb-cycle does, with no manual
  cut.
- **Q10. Going back** in the player (C3): the paper goes back with the game, or
  stays out as D8 had it? **Decided: it goes back.**

### The games, by SHA-256

All are in the maintainer's folder. The names are the files'.

| Game | Role | SHA-256 |
|---|---|---|
| Pokémon Edición Amarilla (Spain) | Gate | `55d56d6f73225886bfdc0db1ddb754d2f4dfc6ef5ae74ddfa079c23b6ec80039` |
| Pokémon Trading Card Game (Europe) (En,Es,It) (Rev 1) | Gate | `f9bbd9ab87ea5711b7d463ed6f01a2a984fa387a9fbdc332b5da883ca7167ea8` |
| Super Mario Bros. Deluxe (Europe) (Rev 2) | Gate | `c06af1a1c2a804e4169fd9bfd6eee7073545d88c97febc96c345dd10efd77547` |
| Link's Awakening DX (USA, Europe) (Rev 2) | Gate | `5dee5816ed9b46cfc4a2d94f275e555dd3c5080eca00ded975a41a881a6d4c06` |
| Donkey Kong Country (USA, Europe) | Held-out | `e22324dfd7884a593d265bc3776af6d06c9cf049a060ac7d05613c5303672fca` |
| Perfect Dark (USA, Europe) (Rumble Version) | Held-out | `f07ac278ae1dab9ce5478192701949f07de866101cd1c73bb0cf6eaa9e648ca3` |
| Pokémon Pinball (Europe) (Rumble Version) | Held-out | `6c98bfb838beb284be3665b3bc60db33fdce8fbd60544f6ee203ef0ba06d571e` |

## Decision log

- **2026-12-28.** Draft written.
- **2026-12-28.** Q1: the real printers' recordings and the firmware come
  before SameBoy, for the printer alone (maintainer's decision).
- **2026-12-28.** Q2: the paper comes out at the real speed, with a fast
  option in the player (maintainer's decision).
- **2026-12-28.** Q3: `src/printer/`, 500 lines and 200 for its state, both
  strict (maintainer's decision).
- **2026-12-28.** Q4: the paper is a strip that comes out band by band
  (maintainer's decision).
- **2026-12-28.** Q5: four games in the gate and three held-out, with the 21
  recordings nobody here has opened (maintainer's decision).
- **2026-12-28.** Q6: the five behaviours of D5 are left out (maintainer's
  decision).
- **2026-12-28.** Q7: the library's row is 750 lines and strict, instead of
  500 (maintainer's decision, in step 1).
- **2026-12-28.** Step 4: the printer's state goes at the end of the block that
  follows the core's, so neither the envelope nor its budget changes.
- **2026-12-28.** Step 5: a game's print is compared with the recording of a
  real console wherever one holds it, and each game starts from a battery RAM
  made by hand.
- **2026-12-29.** Q8: in the player the paper has a window of its own
  (maintainer's decision).
- **2026-12-29.** Q9: a picture is one file, written when it ends, with no
  manual cut, as gb-cycle does (maintainer's decision). The rule is three feeds
  and not gb-cycle's, which splits four of the 19 recordings.
- **2026-12-29.** Q10: going back in the player takes the paper in, which
  changes D8 (maintainer's decision).
- **2026-12-30.** The SDL3 player's row, indicative, goes from 9,000 to 10,000
  lines (maintainer's decision). It has 9,387, and step 6 added 823 of them.
