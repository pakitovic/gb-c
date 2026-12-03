# Hacks register

Every hack in gb-c is listed here (`AGENTS.md`, anti-hack rule 8). A hack is
the last resort: allowed only after the mechanism has been researched in
depth and compared against SameBoy, docboy and other open-source emulators,
and only with the maintainer's explicit approval. This register exists so
that someone can remove each hack once the real mechanism is understood.

**Current hacks: none.**

## Template

Copy this block for each new hack, newest last.

```markdown
### H<n>. <short name>

- **Where:** `<file>:<function>` (the code carries a `HACK:` comment).
- **Motivating test:** `<test name>` (never a held-out test before its phase closes).
- **Approved:** <date>, by the maintainer; decision log of `docs/research/phase-<N>.md`.
- **Behaviour:** what the hack does, in hardware terms (latch, delay, phase).
- **Source it follows:** SameBoy `<file:line>` / docboy `<file:line>` / none.
- **What was tried:** the mechanisms considered and why each failed.
- **Emulators read:** SameBoy, docboy, …, with what each does.
- **Guard test:** the test that turns red if the hack is removed.
- **What would remove it:** the evidence or experiment that would explain the mechanism.
```
