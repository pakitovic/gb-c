---
name: close-phase
description: Close gb-c's active phase, or prepare its closing - gate check, dossier review, differences from SameBoy, held-out run and the closing PR. Use it for "prepara el cierre", "cierra la fase", "ejecuta los held-out" or "repasa la puerta".
---

# Close a phase

The rules are in `AGENTS.md` ("Phase cycle", rules 5, 7 and 8) and `docs/AGENT_WORKFLOW.md`; where this differs, they win. The latest closed phase's dossier shows the result: "Closing review" in `docs/research/phase-17.md`.

The order matters: whatever the held-out run could be bent to fit is settled before it. Three points are the maintainer's, each asked on its own: every open decision, **the start of the held-out run**, and **the closing itself**. An answer to one is not an answer to the next, nor is the permission to push.

If the task is only to prepare the closing, stop after part 3 and report.

## 1. The gate, criterion by criterion

Make a table of each criterion of `docs/ROADMAP.md` and the evidence there is: the test's name, the run, the commit. Do this first. Phases 15 and 16 both found here that nobody had registered the save state's round trip on the new models.

- A criterion with no evidence is work: a PR of its own, with its review, before going on.
- Evidence that is a skipped test, a run before the last change to that code, or a pass that needs a hack is said as such.
- Check that the held-out tests the gate names are registered with that label, or can be when they run. Prepare their plans and budgets without looking at gb-c's result; SameBoy may be used to choose them.

## 2. Differences and open questions

1. Gather every difference from SameBoy, or from the phase's own oracle, that the dossier notes, with its kind (`docs/AGENT_WORKFLOW.md`, "Testing discipline").
2. Put them to the maintainer one at a time, with a recommendation. Those inherited from an earlier phase, already decided there, may be put together.
3. Do the same with each open question (O): resolved, with its evidence, or deferred, with what would settle it.
4. Write each answer down once it has been given, never before.

## 3. The dossier review

Read the dossier against the code of `main` and note the commit. Draft "Closing review":

- a table of each mechanism, where it lives and which test holds it. Mutate each one: a table written from memory is not a review;
- the open questions and their outcome;
- what the review found, such as text that is no longer true or is there twice;
- what rests on a hack (`docs/HACKS.md`), so the gate does not claim it by mechanism;
- the gate's table of part 1, brought up to date;
- the line budgets, from `python3 tools/checks/line_budgets.py`. An indicative row that is exceeded goes to the maintainer.

## 4. The held-out run

Only with the maintainer's yes, and with nothing of parts 1 to 3 left open.

1. Note the commit. Use a build folder of its own, because the option stays in CMake's cache:

   ```sh
   cmake --preset release -B build/held-out -DGB_RUN_HELD_OUT=ON
   cmake --build build/held-out --parallel
   ctest --test-dir build/held-out -L '^phase<n>$' -L held-out --no-tests=error --output-on-failure
   ```

   The local games and demos run on the maintainer's Mac, with `GB_LOCAL_ROMS` set. Skipped is not run, and a held-out test the gate names but no list registers does not show up here at all: compare with part 1.
2. Run it **once**, keep the log, and write down every result before looking into any.
3. For a failure, find out first whether the run was fair: a budget of frames too short or a missing button press is a fault of the test. Then look for the mechanism. Tell the maintainer before running it again or changing any code.
4. A held-out test that is debugged becomes a gate test, noted in the decision log. One whose failure is understood and kept, by the maintainer's decision, is registered `EXPECT fail` with its reason beside it.
5. A fix is a PR of its own. After it, run the whole suite again, on the Mac too.

Finish "Closing review" with the run, and tick the dossier's own gate. With Markdown alone it can be merged as documentation.

## 5. The closing

Ask the maintainer to confirm it, with the gate's table and what is weak or deferred in view. Only after a yes, open the closing PR:

| File | Change |
|---|---|
| `cmake/GbActivePhase.cmake` | The next phase's number |
| `docs/ROADMAP.md` | This phase becomes a stub marked `[x]`; the next one gets a section marked `[~]`, with its scope and the note that its dossier writes the gate, and leaves "Later phases" |
| `docs/ROADMAP-closed.md` | This phase's section, its gate ticked, each exception said in its box |
| `docs/research/phase-<n>.md` | The confirmation, in "Closing review" and the decision log |
| `README.md` | The state of both phases |
| `tools/checks/line_budgets.toml` | Only the figures the maintainer has set again |

It changes the active phase, so it needs its review and a green CI. Before opening it:

- `.github/scripts/check-active-phase.sh` passes;
- this phase's held-out tests now run as gate tests: run them with the new number in `release` and in `release-no-hacks`;
- the number of registered tests is the same as before, and the ones disabled are only those of phases still to come.

After the merge, report as `AGENTS.md` asks, look at the next nightly run, the first to take those tests to the other targets, and propose the next phase's dossier as a new thread. Do not start it.
