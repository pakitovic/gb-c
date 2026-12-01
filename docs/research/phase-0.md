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

Phase 1 (test bench) has no hardware mechanisms either; its design decisions
D1–D6 live in `docs/phase1-test-bench.md`. The first dossier with real content
is expected for Phase 2 (SM83 CPU).
