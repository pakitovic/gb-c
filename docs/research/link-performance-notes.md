# Pre-research notes: performance of linked cores

Notes from a conversation with the maintainer (2026-12-10) about running
several emulated consoles at full speed. They seed the dossiers of phase 14
(Game Link), phase 15 (CGB), phase 17 (Four Player Adapter) and phase 20
(Infrared), which absorb what concerns them (`AGENTS.md`, phase cycle).
Nothing here has been measured yet: the figures are working targets, and
every claim marked *unverified* must be checked before a dossier relies on
it.

**Phase 14 checked its part** (`docs/research/phase-14.md`,
"Measurements", "How the others link two consoles"): one core and several
were measured; gb-cycle's lockstep between consoles is confirmed by
reading its code; and SameBoy does not align its cores at serial events,
it runs one instruction of the core that is behind, which costs about a
fifth. Phase 14 adopts that rule. Phases 14 and 15 compared the four-core
rows of `gb-link-bench` with the table below, which is about one core
running alone: read as it should be, both targets are met
(`docs/research/phase-17.md`, M1).

## The problem seen in gb-cycle

In gb-cycle, two linked Game Boys never ran at full speed: performance
dropped sharply, even for a Pokémon trade (maintainer's report). *Unverified:*
the cause is suspected to be synchronising the two cores at every cycle, so
the host spends its time switching between them instead of emulating. The
phase 14 dossier confirms or rejects this by reading gb-cycle's link code,
as a lessons-learned entry (`AGENTS.md`, oracles).

## The approach for gb-c

- **The cost is in the synchronisation, not in the second console.** Each
  core already advances in blocks (`AGENTS.md`, timing model), so two cores
  can each run a stretch (a line, a frame) and only need to meet when the
  serial port moves a bit. No lockstep between cores, as there is none
  inside one.
- **SameBoy's model.** *Unverified:* SameBoy runs two linked Game Boys at
  full speed in one process, running each core ahead and aligning them at
  serial events. The phase 14 dossier reads how it does so (its link code
  and the libretro core's dual mode) before designing gb-c's endpoint.
- **Serial traffic is slow.** With the internal clock the DMG shifts bits
  at 8,192 Hz (Pan Docs, "Serial Data Transfer"), so a trade has few
  synchronisation points per frame compared with 4,194,304 clocks per
  second.

## Measure first

Before phase 14 starts, measure how many times real time one core runs
today on a commercial ROM, in the headless mode with no window or audio
device, on the maintainer's machine. Working targets, with margin over the
bare minimum. Each figure is the speed of **one core running alone**, whose
time the session's cores then share; the session itself needs 1×:

| Case | Cores | Minimum | Comfortable |
|---|---|---|---|
| Two linked DMGs (phase 14) | 2 | 2× | above ~5× |
| Four Player Adapter (phase 17) | 4 + hub | 4× | ~10× |
| Two CGBs in double speed, link or infrared (phases 15, 20) | 2 | to measure | to measure |

If a single core falls short, the profile comes before any link code, and
any precision traded for speed is made configurable at compile time, never
with an `if` in the hot loop (`AGENTS.md`, timing model).

## Four Player Adapter

The DMG-07 is DMG-only, so each of its four cores is the cheaper DMG core.
It exchanges packets at a fixed rate, so synchronisation points stay few.
*Unverified:* the maintainer recalls GBE+ (or Shonumi's notes) saying its
DMG-07 was emulated but not playable. The phase 17 dossier checks why in
GBE+'s source and Dan Docs: host CPU cost, or the latency of four separate
instances connected over the network. gb-c runs the four cores in one
process, so network latency would not apply to it.

## The hardest case: CGB link and infrared

Two CGBs in double speed double the clocks each core runs, and CGB-only
games may need it on both sides. The infrared port (`RP`) is a level read
with no shared clock, so the two cores must meet more often than over the
serial cable, where a transfer happens only at a bit edge. Phase 15
measures one CGB core in double speed, and phase 20 measures two linked
by infrared, against the same kind of target.
