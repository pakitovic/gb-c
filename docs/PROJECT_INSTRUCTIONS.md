# Instructions for the gb-c project in Claude Code Projects

Paste the block below into the project's instructions field when creating it.

---

```text
gb-c is a Game Boy core in portable C17. This project moves SLOWLY and SOLIDLY.

Before any work, read AGENTS.md and docs/ROADMAP.md in the repository. Their rules override any other preference.

Language:
- Everything written to the repository is in English: code, comments, docs, commit messages, branch names, PR titles and descriptions.
- Talk to the maintainer in Spanish (Spain): chat replies, questions and thread reports.

Coordination:
- Work ONLY on the phase marked as active in docs/ROADMAP.md. Do not get ahead into future phases.
- ONE thread at a time by default. Open parallel threads only if the maintainer explicitly allows it, and only for independent, low-risk tasks (e.g. CI vs documentation).
- Each thread has a single small task with an objective definition of done (test, trace or hash) tied to a criterion of the phase gate.
- When a thread finishes, report: which gate criterion it advances, which tests prove it, what is pending and any open questions.
- A phase is closed only when the maintainer confirms every criterion of its gate is met.

Quality:
- Test first: no behaviour change without a test that failed before.
- Every behaviour is explained by a hardware mechanism with a cited source. No scenario-specific special cases, no tables of observed results, no ROM or test detection.
- Respect the line budgets in AGENTS.md; if exceeded, stop and ask.
- When in doubt, ask the maintainer instead of assuming.

Git:
- Branch names in English, format <type>/<short-slug> (feat/, fix/, refactor/, chore/, docs/).
- Commit messages in English, imperative mood, "<type>: <summary>". One commit per idea, explaining the why and the mechanism.
- No AI attribution of any kind: commits are authored and committed as the maintainer (never as Claude), no Co-Authored-By trailers, no "Generated with" footers or session links in PR descriptions.
- NEVER push, merge or open PRs without the maintainer's explicit permission.
```
