# Agent workflow — gb-c

How agents work on gb-c day to day. `AGENTS.md` says *what* is built and the rules the code must keep; this file says *how* a task moves from a thread to `main`. It is mandatory, like `AGENTS.md`, and it holds the maintainer's standing decisions that used to be passed from thread to thread by word of mouth. Where a thread's own instructions from the maintainer differ, the maintainer's latest words win.

## Skills

Three procedures that every phase repeats are written as skills, step by step. Read the one that fits before starting, even if the session does not list it. They say in which order to do things; the rules stay in this file and in `AGENTS.md`, which win where they differ.

| Skill | For |
|---|---|
| [`open-step`](../.claude/skills/open-step/SKILL.md) | A step of the active phase, from its start to its merge |
| [`review-pr`](../.claude/skills/review-pr/SKILL.md) | The independent review of a PR |
| [`close-phase`](../.claude/skills/close-phase/SKILL.md) | The closing of a phase, from the gate's check to the closing PR |

## Threads

- **The maintainer approves each thread before it starts.** A thread does one small task tied to a gate criterion of the active phase, with an objective definition of done. Steps that the dossier's order allows in parallel run in parallel only when the maintainer says so.
- **Questions one at a time.** When a decision is the maintainer's, ask it as one question with a recommended answer, not as a list.
- **Permission to push, open a PR and merge is asked once, in writing, at the start of the thread.** Once given, it covers the thread's push, pull request and merge under the merge rule below. A thread with no decision of the maintainer's pending may push and open its PR without asking again.
- **A PR that needs a review is opened as a draft** and stays one until the review's findings are in it ("Independent review"; maintainer's decision, 2026-12-22). A PR that needs none, of documentation or comments only or of ROM report lists only, is opened ready.
- **Before opening a PR, decide whether it needs the full tier**, but add the label only after the review ("Independent review"). A PR carries the label `full-ci` only for one of the reasons `AGENTS.md` lists ("CI runs in tiers"), and its description names the reason; with none, it runs the fast tier, and the nightly run checks the other targets after the merge.
- **A PR a thread opens is followed to the end:** CI, review, the Mac and the merge. It is never left adrift.
- **Report when finished:** which gate criterion it advances, which tests prove it, what is pending and any open questions. State the preset the tests ran in and whether the SameBoy comparisons were on, since the counts differ.

## Branches and commits

- Work never stays on a `claude/...` branch: rename it to `<type>/<short-slug>` (`AGENTS.md`, "Git conventions") before the first push.
- Commits are authored and committed as the maintainer, with no AI attribution (`AGENTS.md`, "Way of working").
- With threads in parallel, rebase on `main` before asking for a merge: CI does not start on a PR that conflicts with `main`, so check that the PR has checks.

## Independent review

- **Every PR that changes code is reviewed by a new thread**, not the author's, before it is merged. A PR of documentation or comments only needs no review.
- **The reviewer gets only the PR number, `AGENTS.md` and the skill `review-pr`**, which is the same for every PR: no summary from the author and no list of what to check, so that the review is not anchored. The reviewer tries to break the change (mutations, edge cases, divergence from SameBoy) and does not report style, which CI checks.
- A merge waits until the review's blocking findings are in the PR.
- **From draft to ready** (maintainer's decision, 2026-12-22). A draft runs the fast tier on each push, and the review works on it as it is. Then the author's thread, in this order:
  1. pushes the commits that apply the findings, together in one push, and answers the review in a comment, which also says why a finding is not applied; a review with no findings needs neither;
  2. marks the PR ready for review;
  3. only if the PR has one of the reasons `AGENTS.md` lists, adds the label `full-ci`. Most PRs have none and are merged with the fast tier green.

  The full tier is about 36 jobs, more than GitHub runs at once for the account, and every push to a labelled PR cancels the run in progress and starts it again: added at the end, it runs once, on the code that will be merged, and does not hold back the other PRs' runs. If a labelled PR needs more than one further push, take the label off and add it again after the last.
- **A finding that comes back in several reviews is proposed as a check** (a test, a lint, a CI step), so that the next PR does not depend on a reviewer remembering it.

## The merge rule

The author's thread merges with **squash**, without asking again, when:

1. every required CI job is green. The macOS workflow ("CI macOS") does not block a merge; it is read by hand;
2. the review's blocking findings are in the PR;
3. no issue "CI: main is red" or "CI: the nightly run is red" is open, unless this PR is the fix (`AGENTS.md`, "Way of working"). The thread that merges the fix of a nightly failure starts a manual run of `ci.yml` on `main` with `tier: nightly` (`gh api -X POST repos/pakitovic/gb-c/actions/workflows/ci.yml/dispatches -f ref=main -f 'inputs[tier]=nightly'`), so the issue closes that day and merges are not held until the next night.

Two kinds of PR merge at once, without waiting for CI or the Mac:

- **Documentation only:** Markdown and nothing else, `docs/ROADMAP.md` included. Changing the active phase is not one: it is `cmake/GbActivePhase.cmake`, so it waits for CI like code.
- **ROM report lists only** (`tests/roms/reports/`), but only after `make rom-report` has been run locally on the change.

## The maintainer's Mac

- Whenever a change touches code, it is also tested on the maintainer's Mac (Remote Control, `~/workspace/gb-c`), **in parallel** with opening the PR. The session on the Mac only tests.
- **The Mac does not block the merge.** If the maintainer allows the session, its result counts; if not, the nightly run will see the change on every target.
- After a merge, the session on the Mac cleans up what it created (`AGENTS.md`, "Clean up after a merge").

## Testing discipline

- **SameBoy is the default.** When oracles disagree and nothing decides, align with SameBoy (`AGENTS.md`, "Oracles and their role").
- **Every difference from SameBoy that is noted says its kind:** (a) internal to how SameBoy works (a buffer, its bookkeeping), which changes nothing observable, or (b) one that moves gb-c away from both SameBoy and the hardware (maintainer's decision, 2026-12-13).
- **At a phase's closing,** the maintainer goes through every noted difference one at a time and decides, for each, whether gb-c matches SameBoy or the difference stays documented.
- **Held-out tests of the active phase are not run** until the closing step the maintainer approves (`AGENTS.md`, rule 5).

## Cloud sessions

- The official boot ROMs cannot be downloaded from the cloud (the pinned sources cut the connection). The project's shared files hold them; copy the ones a task needs into `~/.cache/gb-c-assets` before configuring, and the build checks each by SHA-256 as usual. They never enter the repository (`AGENTS.md`, rule 10).
