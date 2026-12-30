# What reviews of gb-c keep finding

Distilled from the independent reviews of earlier PRs, which are comments on each of them. Read it after your own pass. Keep it short: a finding that becomes a check of CI leaves this list.

**Tests that do not bite**

- A mechanism or guard no test holds. Resets, the first line of a frame, VBlank and the LCD off are the usual ones.
- A test that passes on any failure: `WILL_FAIL`, `EXPECT fail` or a loose `PASS_REGULAR_EXPRESSION` also accept a crash or a usage error. It must pin the line or the picture it expects.
- A tool that ignores an argument it does not know, so a misspelt check checks nothing.
- A comparison pinned to its first divergence hides the later ones, and the explanation beside it may be wrong. A pin on the first frame after the boot ROM proves nothing.
- A ROM that does not measure what its name says, or hangs on both sides and so compares equal. Read its source and mutate the mechanism.
- A test of a list of models that names only one of them. Between CGB revisions, the CGB-D is the one left out.
- CGB code that tells `gb_cgb_mode` from `gb_is_cgb` with no ROM in compatibility mode that shows it.

**Save states**

- A field checked alone and not against the others, or a value that wraps.
- Something armed in one step that runs in the next and is not saved: save right after the write that arms it.
- A flag the load refuses although the hardware can reach it, for example with the LCD off.
- Cuts of a round trip that all land in the ROM's final HALT. Count where they land, and mutate the load with valid values, since garbage is refused and proves nothing.
- The digest of an uncut run does not see a load that goes wrong.

**Against SameBoy**

- A line cited at the wrong place or commit.
- A hack or a case copied with another shape: SameBoy replaces an update and gb-c does both.
- An access that misses one of the bus's paths, such as the interrupt dispatch.
- A comparison that holds only with `GB_HACKS`. The fast tier does not run it without them: run `release-no-hacks` on the new tests.
- "No test shows it on model X": read the source of the sister ROM and the consoles it was verified on.

**Portability**

- MSVC: signed and unsigned compared after integer promotion, and two calls with side effects in one expression, whose order is not specified.
- A refactor said to change nothing: measure the speed, and run both cores side by side.

**The PR itself**

- A decision of the maintainer's that is still pending, or that the code does not follow.
- A gate box, dossier section or comment the change made false.
- A commit whose author is not the maintainer.
- `Fixes #<n>` on an issue of a red `main`: it closes with the merge, before any green run.
- The SDL3 player's own files have no unit tests: read each changed call by hand.
- A job cut by its time limit: see whether it is always the same shard before raising the limit.
