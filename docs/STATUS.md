# Status

Updated Dec 22, 2026.

- **Practice maze 1 is solved**: 493 turns, 30,943 source bytes, 901 of 1,024 memory bytes at peak, 0.2 seconds.
- **The five issues from the code reviews are fixed**, plus three more bugs found while checking. Details are at the end of `docs/ideas/001-maze-design.md`. The fixes have not been reviewed.
- The solver also solves 765 of 765 made-up mazes of the same kind, and maze 1 with 19 of 19 forced failures.
- **Known gap:** if an ant is missing for over 1,000 turns and then turns up, the team fails to recover in 11 of 60 forced cases. It never happened without forcing.
- All other development tasks end at the turn limit without errors: 443 ARC tasks (1,000 turns), 11 Piano Movers (6,000), 11 Sokoban and 13 mazes (15,000).
- **The design for larger mazes is written**: `docs/ideas/002-shared-maps-design.md`. Main finding: with a better map format, one ant can hold all of mazes 3, 4, 8, 9 and 10. Only mazes 12 and up need shared maps. It is not built and not reviewed.
- `experiments/splits.json` is fixed: 479 development and 204 held-out tasks.
- Held-out tasks played so far: 1. Task 2 was run once by mistake, because `ants train` without task numbers plays the whole catalog. It hit the turn limit. The board was not studied.
- Deadline: Sat Jan 2, 2027 at 1:53 PM ET (18:53 UTC), from the session page.
- Uploads used: 0 of 50.

## How to run things

```sh
cd kit_ants_v0.15.0 && docker compose up -d engine && cd ..
tools/build.py                                                     # src/ -> build/program.cpp
python3 tests/test_units.py                                        # needs clang, not the engine
python3 tests/check_solver.py maze       # also: faults, unsupported SEED, safety TASK...
python3 tests/check_solver.py random 30 SEED CELLS                 # add TEST_LATE=1200 or similar to force a failure
tools/run_tasks.py PROGRAM.cpp 1 3 --change "what this tests"      # logs itself
tools/run_tasks.py PROGRAM.cpp --split development --change "..."  # or --family maze
python3 tests/test_run_tasks.py; node tests/engine_rules.mjs; python3 tests/check_probes.py
python3 tests/check_protocol.py map; python3 tests/check_protocol.py push
python3 experiments/003-maze-protocol/model.py                     # turn model
python3 experiments/006-map-coding/run.py                          # map sizes, needs clang
```

`faults 0 4` to `faults 3 4` run the fault checks in four parts at the same time. `random` and `unsupported` start and remove their own engine.

Never run `ants train` without task numbers: it goes on into held-out tasks. The runner refuses held-out tasks without `--allow-held-out`. Per-task results go to `build/runs/`, which is not in git.

## Defaults chosen without asking

- The split is 70/30. Maze 1 was placed in development by hand because the design targets it. Every other task was drawn by seed.
- Map details were studied for development boards only.
- The late-ant gap was left open, because it needs a rare event and the next stage changes that code.

## Next

1. Review the fixes and `docs/ideas/002-shared-maps-design.md`. Its last section has three questions.
2. Chuck decides whether to upload this build. Expect at least 1 solved only if the first hidden task is a small single-crate maze.
3. Build the coded map, then maze 3, then several crates (mazes 4, 8, 9, 10), under the kill rules in 002.
4. Odd crates, then the depot for mazes 12 and up.
5. Sokoban with four ants, reusing the planner, push cycle and reset.
6. Before the final submission, confirm that all 683 practice tasks run with no invalid actions, memory overflows or runtime errors. That counts as one held-out use.
