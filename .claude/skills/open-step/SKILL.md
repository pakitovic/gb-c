---
name: open-step
description: Take one step of gb-c's active phase from its start to its merge. Use it when a thread begins a step, a dossier or any other change to this repository ("empieza el paso 3", "abre el siguiente paso", "implementa..."), before reading code or writing any.
---

# Open a step

The rules are in `AGENTS.md` and `docs/AGENT_WORKFLOW.md`. This is only the order to follow them in; where the two differ, they win.

## 1. Place the step

1. Update `main` and read which phase is active in `cmake/GbActivePhase.cmake`, and its gate in `docs/ROADMAP.md`.
2. In `docs/research/phase-<n>.md`, find "Order of the work" and read the step, the decisions (D), mechanisms (M) and open questions (O) it cites, and the "Step <k> as built" sections before it, which say what this step inherits.
3. Write down, for yourself and for the final report:
   - the gate criterion the step moves forward. With none, stop and ask: it is not the right time;
   - the definition of done: the test, trace or hash that will show it;
   - what is left for later steps, and which held-out tests must stay closed.

**The phase has no dossier:** the dossier is the step, with no code before the maintainer has reviewed it (`AGENTS.md`, "Phase cycle"). Take the latest closed phase's dossier as the model for its sections, and say of each claim whether it was read, measured or inferred.

**The step says "after an addendum":** the addendum comes first, in the dossier, with its questions decided before the code.

## 2. Ask what only the maintainer can answer

- Permission to push, open the PR and merge, unless this thread already has it in writing. Another thread's permission does not count.
- The decisions the step needs, one at a time, each with a recommendation. Keep working on what does not depend on the answer.
- Do not write a decision in the repository, not even in a local commit, until the maintainer has answered it. Until then it is a proposal.

## 3. Prepare the clone

- Branch from an up-to-date `main` with a `<type>/<short-slug>` name.
- Check `git config user.name` and `user.email` before the first commit: a cloud container starts as Claude, and commits must be the maintainer's. Take both from `git log -1 --format='%an <%ae>' origin/main`.
- In a cloud session, put the boot ROMs in the asset cache before configuring (`docs/AGENT_WORKFLOW.md`, "Cloud sessions"). Without them their tests are skipped, which is not a pass.

## 4. Build it, test first

1. Write the test and see it fail for the reason expected.
2. Write the mechanism, with its source cited.
3. See the test pass, then break the mechanism on purpose, one rule at a time, and see a test turn red for each. Rebuild after every change and after restoring the file, and commit first, so that restoring loses nothing.
4. Run what the change reaches in the presets below, and the whole suite in `release` once at the end.

| Preset | Why |
|---|---|
| `dev` | Assertions and warnings |
| `release` | The SameBoy comparisons, as CI runs them |
| `release-no-hacks` | A new ROM test or a pinned comparison may pass only with a hack: it then needs the label `needs-hack` |
| `asan-ubsan` | Undefined behaviour |

5. Run the formatter, the linters and both scripts of `tools/checks/` with the versions and commands of `AGENTS.md`, "Way of working". A row of the line budgets that does not fit stops the step: ask.

## 5. Record it

Add "Step <k> as built" to the dossier: what each test shows, what was found that the dossier did not expect, the differences from SameBoy with their kind, and what the next step inherits. Bring the decision log and any line of the dossier that is no longer true up to date.

## 6. Take it to `main`

Follow `docs/AGENT_WORKFLOW.md`, "Independent review", "The merge rule" and "The maintainer's Mac". In short:

1. Check the authors with `git log --format='%h %an <%ae>' origin/main..HEAD`, push, and open the PR as a draft.
2. Ask for the review with the PR's number and nothing else, and for the Mac's run, both at once.
3. Apply the findings in one push, answer the review, mark the PR ready, and add `full-ci` only with one of the reasons of `AGENTS.md`.
4. Merge under the merge rule, then clean up.

## 7. Report

Say in Spanish which gate criterion moved, which tests prove it, the preset, whether the SameBoy comparisons were on, how many tests passed, failed and were skipped, what is pending and what is open. Propose the next step; do not start it.
