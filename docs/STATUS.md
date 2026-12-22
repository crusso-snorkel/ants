# Status

Updated Dec 22, 2026.

- The kit runs, and repeated runs give identical replays.
- `experiments/splits.json` is written: 479 development and 204 held-out tasks, split by family. It is fixed now.
- `tools/run_tasks.py` plays any practice tasks and keeps going after a failure. It matched `ants train` on 11 tasks with two programs.
- **Practice maze 1 is solved**: 493 turns, 27,950 source bytes, 882 of 1,024 memory bytes at peak, 0.19 seconds. `ants train` agrees.
- The solver also solves 570 of 570 made-up mazes of the same kind, and recovers from five forced failures.
- Mazes 3 and 12 fail because one ant cannot hold the map. Mazes with several crates fail as well.
- Sokoban, Piano Movers and ARC boards are recognised or given up on, and the ants wait. All 443 development ARC tasks (1,000 turns) and all 36 development boards of the other families (6,000 turns) ran without errors.
- The design and its results are in `docs/ideas/001-maze-design.md`. Neither version 2 nor the solver code has been reviewed.
- Held-out tasks played so far: 1. Task 2 was run once by mistake, because `ants train` without task numbers plays the whole catalog. It hit the turn limit. The board was not studied and nothing was changed because of it.
- Deadline: Sat Jan 2, 2027 at 1:53 PM ET (18:53 UTC), from the session page.
- Uploads used: 0 of 50.

## How to run things

```sh
cd kit_ants_v0.15.0 && docker compose up -d engine && cd ..
tools/build.py                                                     # src/ -> build/program.cpp
python3 tests/check_solver.py maze       # also: faults, random 30 SEED, safety TASK...
tools/run_tasks.py PROGRAM.cpp 1 3 --change "what this tests"      # logs itself
tools/run_tasks.py PROGRAM.cpp --split development --change "..."  # or --family maze
python3 tests/test_run_tasks.py; node tests/engine_rules.mjs; python3 tests/check_probes.py
python3 tests/check_protocol.py map; python3 tests/check_protocol.py push   # push starts and removes its own engine on port 8081
python3 experiments/003-maze-protocol/model.py                              # turn model, about 15 seconds
```

Never run `ants train` without task numbers: it goes on into held-out tasks. The runner refuses held-out tasks without `--allow-held-out`. Per-task results go to `build/runs/`, which is not in git.

## Defaults chosen without asking

- The split is 70/30. Maze 1 was placed in development by hand because the design targets it. Every other task was drawn by seed.
- Map details were studied for development boards only.

## Next

1. Review the solver code in `src/` and the results.
2. Chuck decides whether to upload this build. Expect at least 1 solved only if the first hidden task is a small single-crate maze.
3. Shared maps for maze 3, under the kill rule in the design. Then shaped crates and tunnels (maze 12), then several crates (maze 4).
4. Sokoban with four ants, reusing the planner, push cycle and reset.
5. Before the final submission, confirm that all 683 practice tasks run with no invalid actions, memory overflows or runtime errors. That counts as one held-out use.
