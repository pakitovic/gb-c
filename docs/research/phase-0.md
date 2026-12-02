# Phase 0 research dossier — not applicable

The phase cycle in `AGENTS.md` asks for a research dossier listing the hardware
mechanisms in scope, how SameBoy and docboy model them, the pitfalls gb-cycle
hit, and open questions.

Phase 0 (foundations without emulation) has **no hardware mechanisms in scope**:
its deliverables are the strict build, the CI matrix, the machine-model canaries
and the public API contract in `include/gb/gb.h`. There is therefore nothing to
research, no oracle disagreement to settle and no held-out set to run.

This file exists so the cycle stays explicit: the dossier step was considered
and deliberately skipped, not forgotten. The design decisions behind the API
are recorded in the pull request that introduced `include/gb/gb.h` (#5).

Phase 1 (test bench) does not emulate hardware either, but it relies on
hardware facts (the post-boot state, test-ROM result protocols); its dossier
and design decisions D1–D7 live in `docs/research/phase-1.md`.
