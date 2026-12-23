# Status

Updated Dec 23, 2026.

**Stage B is in `src/`: the locked depot plus two review fixes.** `build/program.cpp` is 63,779 minified bytes (36,221 left), stage B share 28,380 of 29,000, 12 start pages (limit 13), 188,586 bytes of WASM, SHA-256 `568ae7220be4d3a53f0a75f0a6df0ec8d1002074c089402451e7d0a26209d5a4`. The fixes have not been reviewed. Nothing of the integration is committed, packaged or uploaded. Do not tune the depot. The locked build stays unchanged in `experiments/013-stage-b-final/results/locked/`.

- **The two fixes**, from `docs/reviews/2026-12-23-codex-stage-b-code.md` and `docs/reviews/2026-12-23-agy-stage-b-code.md`: a late ant changes to frame zero before it takes a parking map (`src/packs.hpp`), and `halve()` no longer reads before its array when a cell has no tiles (`src/depot.hpp`). The other agy findings are open: checks in `take()`, family gating, `nextPack()`, and `forget()` in the unit tests.
- **All 14 development mazes are solved in the engine**, 14 of 14, in the same turns as the locked build. Turns: 1: 495, 3: 1079, 4: 861, 8: 2181, 9: 3113, 10: 2837, 12: 2562, 13: 3953, 15: 5005, 16: 5253, 17: 6061, 18: 6223, 19: 6451, 20: 6891. The slowest took 22 seconds.
- **Checks on this build:** unit tests pass, and 21 of 21 forced failures on maze 1 recover. Tasks 21, 24, 36, 41, 51 and 60 ended at the turn limit without errors, paint or `done()` before the two fixes and were not run again. The other development tasks have not been run with stage B in `src/`.
- **The tests changed with the integration:** the replay decoder reads the depot's extra fields and accepts its clipped hand-out maps, and three unit checks were updated for depot ants.
- **`chuck1` is uploaded (score `1,139,640`, 11 hidden tasks solved in a row).** Packaged at `submissions/20261222_2019_chuck1/submission.json` from commit `a711adb` (Stage A + review fixes, `60,371` source bytes; `11 * 100,001 + (100,000 - 60,371) = 1,139,640`). It has no depot.
- **New walls are the weakest point:** the locked build solved 34 of 40 unseen made-up mazes that need the depot (set e; version 4: 35), and 9 of 12 with many crates. Not to be chased now.
- **Natively solved is not enough.** The first frozen build of version 4 read outside an array, and only the engine showed it. Run the sanitizers before every freeze. The locked build passed 244 of 244 games.
- Sokoban, Piano Movers and ARC are not solved yet. Their ants wait or walk about until the turn limit.
- `experiments/splits.json` is fixed: 479 development and 204 held-out tasks.
- Held-out tasks played so far: 1. Task 2 was run once by mistake, because `ants train` without task numbers plays the whole catalog. It hit the turn limit. The board was not studied.
- Deadline: Sat Jan 2, 2027 at 1:53 PM ET (18:53 UTC), from the session page.
- Uploads used: 1 of 50 (`chuck1`: `1,139,640`, 11 solved).

## How to run things

```sh
cd kit_ants_v0.15.0 && docker compose up -d engine && cd ..
tools/build.py                                                     # src/ -> build/program.cpp
python3 tests/test_units.py                                        # needs clang, not the engine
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

The solver starts with 12 memory pages of 64 KiB. `tools/build.py` refuses more than 13. Check that after adding a table.

## Defaults chosen without asking

- The split is 70/30. Maze 1 was placed in development by hand because the design targets it. Every other task was drawn by seed.
- Map details were studied for development boards only.
- Odd crates were built now, not later, because several crates and odd crates need the same planner.
- Reset colours were replaced by comparing walls, as one reviewer suggested.

## Next

1. Have the two fixes reviewed. Then Chuck decides on commit, package and upload.
2. Set up the union of the families' arrays and the dispatch before the first Sokoban code.
3. Before the final submission, confirm that all 683 practice tasks run with no invalid actions, memory overflows or runtime errors. That counts as one held-out use.
