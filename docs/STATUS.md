# Status

Updated Dec 22, 2026.

- **Practice mazes 1, 3, 4, 8, 9 and 10 are solved**, every development maze up to 10. Peak memory is 862 of 1,024 bytes, on maze 10. The slowest takes 7 seconds.
- **Stage A is reviewed and ready for chuck1.** Codex, agy and Grok all found it safe to upload. Their most valuable findings are now fixed, and every check was run again. The fixes themselves have not been reviewed. They are uncommitted.
- **`submissions/20261222_1914_chuck1/` holds the older build, without these fixes.** To upload the new one, package `build/program.cpp` again.
- The solver is 60,371 source bytes and 105,142 bytes of WASM, and starts with 16 memory pages.
- It also solves 269 of 270 new made-up mazes with up to five crates and odd shapes, and recovered in 370 of 370 forced failures. In the one it missed, the planner found no order that moves each crate once, and the ants wait.
- All other development tasks end at the turn limit without errors: 443 ARC tasks (1,000 turns, and every ant stops for good on turn 1), and 8 mazes, 11 Sokoban and 11 Piano Movers (20,000 turns).
- Mazes 12 to 20 do not fit in one ant's memory. They need stage B of `docs/ideas/002-shared-maps-design.md`, which is not built. Results and limits of stage A are at the end of that file.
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
python3 tests/check_solver.py random 30 SEED CELLS crates=2 odd=1  # add TEST_LATE=1200 or similar to force a failure
tools/run_tasks.py PROGRAM.cpp 1 3 --change "what this tests"      # logs itself
tools/run_tasks.py PROGRAM.cpp --split development --change "..."  # or --family maze
python3 tests/test_run_tasks.py; node tests/engine_rules.mjs; python3 tests/check_probes.py
python3 tests/check_protocol.py map; python3 tests/check_protocol.py push
python3 experiments/003-maze-protocol/model.py                     # turn model
python3 experiments/006-map-coding/run.py                          # map sizes, needs clang
```

`faults 0 4` to `faults 3 4` run the fault checks in four parts at the same time. `random` and `unsupported` start and remove their own engine.

Never run `ants train` without task numbers: it goes on into held-out tasks. The runner refuses held-out tasks without `--allow-held-out`. Per-task results go to `build/runs/`, which is not in git. Runs at the same time no longer overwrite each other there.

The solver starts with exactly 1 MiB of memory, the most the kit's fast path allows. Check that after adding a table.

## Defaults chosen without asking

- The split is 70/30. Maze 1 was placed in development by hand because the design targets it. Every other task was drawn by seed.
- Map details were studied for development boards only.
- Odd crates were built now, not later, because several crates and odd crates need the same planner.
- Reset colours were replaced by comparing walls, as one reviewer suggested.

## Next

1. Chuck commits the fixes, packages the new build and uploads it as chuck1.
2. Optional: a short review of the fixes. The list is under "Review fixes" in 002.
3. Stage B: a small protocol experiment first, then maze 12.
4. Or Sokoban with four ants first, reusing the planner, push cycle and reset. It comes right after the mazes, but the streak needs mazes 11 to 20 before it counts.
5. Before the final submission, confirm that all 683 practice tasks run with no invalid actions, memory overflows or runtime errors. That counts as one held-out use.
