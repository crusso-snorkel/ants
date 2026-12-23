# Status

Updated Dec 23, 2026.

**Stage B depot locked at 2:27 PM ET.** The locked depot build is the second freeze of version 5, `experiments/013-stage-b-final/results/locked/program.cpp`, SHA-256 `2962b475d6c5d2dacb333aeb07d68aba26194e54daf4961bae6defd7e50f1e28`, 63,762 minified bytes, Stage B share 28,363, 12 start pages. In the engine it solves all 14 development mazes. The depot is not in `src/` yet. Do not change this depot build. See `experiments/013-stage-b-final/results/locked/LOCKED.md`.

- **Practice mazes 1, 3, 4, 8, 9 and 10 are solved**, every development maze up to 10. Peak memory is 862 of 1,024 bytes, on maze 10. The slowest takes 7 seconds.
- **`chuck1` is uploaded (score `1,139,640`, 11 hidden tasks solved in a row).** Packaged at `submissions/20261222_2019_chuck1/submission.json` from commit `a711adb` (Stage A + review fixes, `60,371` source bytes; `11 * 100,001 + (100,000 - 60,371) = 1,139,640`).
- The solver is 60,371 source bytes and 105,142 bytes of WASM, and starts with 16 memory pages.
- It also solves 269 of 270 new made-up mazes with up to five crates and odd shapes, and recovered in 370 of 370 forced failures. In the one it missed, the planner found no order that moves each crate once, and the ants wait.
- All other development tasks end at the turn limit without errors: 443 ARC tasks (1,000 turns, and every ant stops for good on turn 1), and 8 mazes, 11 Sokoban and 11 Piano Movers (20,000 turns).
- Mazes 12 to 20 do not fit in one ant's memory. They need stage B. **Version 4 of its design, `docs/ideas/003-stage-b-design.md`, answers the third reviews and waits for a verdict.** Nothing of it is in `src/` yet.
- **The stage B solver exists outside `src/`**, in `experiments/012-stage-b-new-walls/solver/`. In the engine it solves all 14 development mazes, and natively all 294 layouts of mazes 13 to 20 that version 3 had played. Version 3 stays frozen in `experiments/011-stage-b-lean/`.
- **New walls are the weakest point:** 34 of 40 new made-up mazes that need the depot, set c, played once after the freeze (version 3: 27). The misses have three known causes, none fixed: an ant outside the crew stands in front of the crate, the crate needs pushers that do not stand next to each other, or one crate's journey is too long for one pack.
- **Natively solved is not enough.** The first frozen build of version 4 read outside an array, and only the engine showed it. `sanitize.sh` finds this kind of bug and belongs before every freeze.
- **Known gaps of stage A in `src/`:** the jam in `crew()`, mazes whose map fits but whose plan does not, `NO_ROUTE` that blocks every later reset, and paint on boards that are not mazes. All are fixed in 012 only.
- **Source:** 64,388 bytes minified, 35,612 left for Sokoban, Piano Movers and ARC. Stage B's share is 28,989, 11 bytes under its kill rule. **Memory:** 12 start pages.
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
cd experiments/012-stage-b-new-walls                               # stage B, all native unless noted
python3 smoke.py                                                   # after each edit: 11 games, about 25 s
bash sanitize.sh                                                   # before a freeze: 124 games with memory checks, about 17 minutes
python3 minify.py                                                  # -> build/012/small.cpp, bytes per module
python3 run.py 6 --first 30000 --tasks 13,20 --out results/NAME.jsonl   # reshuffled start layouts; --full = no early stop
python3 newwalls.py FIRST COUNT results/BOARDS.jsonl               # new walls that need the depot
python3 run.py 1 --full --boards results/BOARDS.jsonl --out results/NAME.jsonl
python3 replay.py 20:7002                                          # one game, attempt by attempt
bash final.sh; bash engine-final.sh                                # everything, once, on a frozen build/012/final.cpp; over an hour
python3 engine.py ../../build/012/final.cpp results/NAME.jsonl     # the same games in the real engine, starts and stops its own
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

1. Get version 4 of `docs/ideas/003-stage-b-design.md` reviewed. Its section 15 has three questions.
2. Then follow its section 12: minifier and page check, the fixes for stage A, then the depot modules.
3. Make every ant outside the crew step away from a crate, and test that on a new set of boards. Then decide whether the two planner fixes are worth their bytes. All need cuts elsewhere first.
4. Set up the union of the families' arrays and the dispatch before the first Sokoban code.
5. Before the final submission, confirm that all 683 practice tasks run with no invalid actions, memory overflows or runtime errors. That counts as one held-out use.
