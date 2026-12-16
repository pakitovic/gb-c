# CLAUDE.md — gb-c

The project rules are in `AGENTS.md`, the way agents work in `docs/AGENT_WORKFLOW.md` and the phases in `docs/ROADMAP.md`. They are mandatory. Closed phases are in `docs/ROADMAP-closed.md`: read a phase there when a task cites it.

@AGENTS.md
@docs/AGENT_WORKFLOW.md
@docs/ROADMAP.md
@cmake/GbActivePhase.cmake

## Language

- Everything written to the repository (code, comments, docs, commits, branch names, PRs) is in **English**.
- Chat with the maintainer is in **Spanish (Spain)**.

## Checklist before every task

1. Which phase is active according to `cmake/GbActivePhase.cmake` (brought in below)? Work only on that one; its scope and gate are in `docs/ROADMAP.md`.
2. Which gate criterion does this task move forward? If none, it is not the right time.
3. Is there a test that fails before the change? If not, write it first.
4. Is the change explained by a hardware mechanism with a cited source?
5. No push or PR without the maintainer's explicit permission, asked once per thread (`docs/AGENT_WORKFLOW.md`).
