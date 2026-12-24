# Status

Updated Dec 24, 2026.

**Stage C Sokoban is in `src/`: the generalization fixes, the keyword `#define` aliases and the fixes from the code reviews.** `build/program.cpp` is 71,544 minified bytes (2,235 under the 73,779 cap), 231,137 bytes of WASM, 12 start pages, SHA-256 `01e7ce502bea2f9bc078a179182cfbdcf0cb6064933ce48850d2aefabdf7b97b`.

- **Generalization:** goal-shape templates cut touching irregular crates, solid 5x5 and 8x4 crates, and most boards where crates and goals both touch. Hidden crate tiles count as goals. The search tries weight 20 before 3 after a reset, counts fixed crates in `far` and leaves them out of stored states. A joint reset waits 8 turns, varies the split and keeps walls and goals every other reset. Plans are capped at 24, and `SOLVED` and full-map exploring ants can vote for a reset.
- **Keyword aliases:** `tools/build.py` renames frequent keywords to short names with `#define` lines placed after the includes. On `e87768e` this cut 73,736 bytes to 67,982 with the same WASM. Source files still may not contain `#`. The build now enforces 73,779 bytes and 12 start pages.
- **Review fixes:** the shape-kind check is back in `add()`, so two shapes that share a bounding-box corner cannot corrupt a reconstructed push. A Sokoban ant whose map no longer fits, or that has met nobody for a long time, votes for a reset. The final push is checked against what the ants see before `SOLVED`. The search stops when its budget runs out, `addPairs()` filters shifts first, and a cut is reused while pushing. `Parts` is a real member of the scratch union. `tellApart()` handles a failed `findCrates()` and oversized touching clusters. The start position is restored before `openMap()`. Details are in `docs/reviews/2026-12-23-{codex,agy,grok}-sokoban-gen.md`.
- **Development checks on this build:** all 11 development Sokoban boards are solved in the engine (21: 1712, 22: 3524, 23: 2373, 24: 2853, 26: 1916, 27: 5128, 28: 3086, 30: 4445, 31: 1620, 32: 2344, 34: 2929). All 14 development mazes are solved in the same turns as before. `tests/warehouses.py` solves 62 of 64 synthetic boards and 10 of 10 named boards. The ASan+UBSan unit and whole-game tests pass in all 4 parts, `faults` passes 21 of 21, `safety 36 41 51 60` passes 4 of 4, and random starts on the development Sokoban boards pass 226 of 226 with no resets.
- **Open:** the two synthetic boards that fail have touching crates and touching goals. On boards the solver cannot finish, the worst-case run time for 20,000 turns is about the same as before the review fixes. Board 30 takes about 20 seconds and board 34 about 12 seconds in the engine.
- **`chuck1` is uploaded (score `1,139,640`, 11 hidden tasks solved in a row).** Packaged at `submissions/20261222_2019_chuck1/submission.json` from commit `a711adb` (Stage A + review fixes, `60,371` source bytes). It has no depot.
- Piano Movers and ARC are not solved yet.
- `experiments/splits.json` is fixed: 479 development and 204 held-out tasks.
- Deadline: Sat Jan 2, 2027 at 1:53 PM ET (18:53 UTC), from the session page.
- Uploads used: 1 of 50 (`chuck1`: `1,139,640`, 11 solved).

## How to run things

```sh
cd kit_ants_v0.15.0 && docker compose up -d engine && cd ..
tools/build.py                                                     # src/ -> build/program.cpp
python3 tests/test_units.py                                        # needs clang, not the engine
python3 tests/warehouses.py                                        # synthetic Sokoban boards
python3 tests/check_solver.py maze       # also: faults, unsupported SEED, safety TASK...
python3 tests/check_solver.py random 30 SEED CELLS crates=2 odd=1  # add TEST_LATE=1200 or similar to force a failure
tools/run_tasks.py PROGRAM.cpp 1 3 --change "what this tests"      # logs itself
tools/run_tasks.py PROGRAM.cpp --split development --change "..."  # or --family maze
python3 tests/test_run_tasks.py; node tests/engine_rules.mjs; python3 tests/check_probes.py
python3 tests/check_protocol.py map; python3 tests/check_protocol.py push
python3 experiments/003-maze-protocol/model.py                     # turn model
python3 experiments/006-map-coding/run.py                          # map sizes, needs clang
# Stage B prototype tools (smoke, sanitizers, made-up walls): experiments/013-stage-b-final/. Not needed while the depot is locked.
```

`faults 0 4` to `faults 3 4` run the fault checks in four parts at the same time. `random` and `unsupported` start and remove their own engine.

Never run `ants train` without task numbers: it goes on into held-out tasks. The runner refuses held-out tasks without `--allow-held-out`. Per-task results go to `build/runs/`, which is not in git. Runs at the same time no longer overwrite each other there.

The solver starts with 12 memory pages of 64 KiB. `tools/build.py` refuses more than 12 for mazes and Sokoban. Check that after adding a table.

## Defaults chosen without asking

- The split is 70/30. Maze 1 was placed in development by hand because the design targets it. Every other task was drawn by seed.
- Map details were studied for development boards only.
- Odd crates were built now, not later, because several crates and odd crates need the same planner.
- Reset colours were replaced by comparing walls, as one reviewer suggested.

## Next

1. Chuck decides on the next blind check, package and upload.
2. Before the final submission, confirm that all 683 practice tasks run with no invalid actions, memory overflows or runtime errors. That counts as one held-out use.
