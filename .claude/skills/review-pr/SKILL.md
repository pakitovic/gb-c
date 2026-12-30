---
name: review-pr
description: Independent review of a gb-c pull request by a thread that did not write it. Use it whenever the task is to review a PR of this repository ("revisa la PR 377"), in place of a generic code review skill, and not on your own changes.
argument-hint: "[PR number]"
---

# Review a pull request

Try to break the change. The rules are in `AGENTS.md` and `docs/AGENT_WORKFLOW.md`, "Independent review"; where this differs, they win.

You have the PR's number and the repository. If whoever asked also sent a summary or a list of things to check, set it aside until your own pass is done.

## Limits

- Only review: no push to the PR's branch and no merge.
- Do not run or open the active phase's held-out material. A script that reads CTest's files directly does not see that a test is disabled: leave out the label `held-out` by hand.
- Do not report layout or anything else a CI job already checks.

## 1. Your own pass

1. Note the head commit (`gh api repos/pakitovic/gb-c/pulls/<n> --jq .head.sha`), fetch it into a worktree of its own and read the diff, the description, and the parts of the dossier it cites.
2. Open the sources it cites, at the pinned commit. Does the line say what the code claims? Does the code do what the dossier says, and is every decision it needs already taken?
3. Build, and run the tests the change reaches. See each new test fail without the change.
4. Mutate each mechanism, guard and reset the change adds, one at a time, against both the unit tests and the SameBoy comparisons. A mutant that survives is a finding: propose the test that kills it. Rebuild after each one, and make sure the mutant compiled.
5. Look for the case the tests do not reach: the LCD off, double speed, HALT, a reset, a state saved halfway, another model, two mechanisms at once. Where SameBoy models it, compare on a small synthetic ROM (`sameboy-compare make-rom --synthetic`).
6. Check each figure and claim of the description and the dossier that you can compute another way.

## 2. The recurring findings

Only now read [recurring-findings.md](recurring-findings.md) and look for each one that applies. It comes from earlier reviews and says nothing about this PR; reading it first would narrow your own pass.

## 3. Publish

Check that the head commit is still the one you reviewed; if not, look at what changed. Then post **one comment** on the PR, in English:

- the commit reviewed and the verdict in the first line, such as "**No blocking finding.** Two to fix";
- **B1, B2…** blocking: wrong behaviour, a broken rule of `AGENTS.md`, a decision not taken, a test that proves nothing the gate rests on;
- **S1, S2…** should be fixed: a rule no test holds, a wrong citation;
- **N1, N2…** optional;
- for each one, what happens, how to reproduce it, and the smallest fix, tried if you can;
- **What was checked**, with the presets and the counts, and **Not checked**, with the reason. A skipped test is not checked.

If a finding has come back in several reviews, propose the check that would catch it, and suggest adding it to `recurring-findings.md` if it is not there.

Then report in Spanish in one short message: the verdict, the findings in a line each, and the link. The author's thread applies them.
