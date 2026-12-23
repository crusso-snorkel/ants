# 014: scouting Sokoban, Piano Movers and ARC

Dec 23, 2026, at commit d46db38. Board files only: **no task was played** and `src/` was not changed. The design is `docs/ideas/004-sokoban-design.md`.

**Tasks read, all development:** Sokoban 21, 22, 23, 24, 26, 27, 28, 30, 31, 32, 34. Piano 36, 37, 40, 41, 44, 45, 46, 47, 48, 49, 50. ARC: all 280 arc1 and 163 arc2 development tasks for the statistics; 97, 329, 339, 523, 533 and 625 looked at in detail, and 51 for the file format. `boards.py` is the only way to open a board. It checks `experiments/splits.json` and refuses everything else.

| Script | Writes | What it does |
|---|---|---|
| `sokoban.py`, `piano.py`, `arc.py` | `sokoban.jsonl`, `piano.jsonl`, `arc.jsonl` | One line a task. The first two also draw the boards in `scratch/014/` |
| `mapsize.py` | `mapsize.jsonl` | Coded size of the whole board with the coder of `src/` |
| `probe.py` | `today.jsonl` | What today's maze planner makes of a finished Sokoban map |
| `solve.py` | `feasible.jsonl`, `unseen.jsonl` | Offline search over all crates, four weights; and what no ant can see at the start |
| `staged.py` | `staged.jsonl` | One goal at a time. **Worse: 6 of 11.** Kept as a negative result |
| `groups.py` | `groups.jsonl` | 28 and 34 in two groups of crates. The groups are given by hand |
| `replay_plan.py FILE to` or `each_leg` | `*-walked-*.jsonl` | Sends an offline plan through `planRoute()` of `src/`, by journey or by leg |
| `grow.cpp`, `grow.mjs` | nothing | Growing memory inside the kit's own instance code. No board |

**Limits.** The offline search knows the whole board and treats the crew as one group. `replay_plan.py` starts the crew from one tile and raises `MAX_LEGS` to 90 in a copy of `src/`. `groups-joined.jsonl` was made by hand from `groups.jsonl`, numbering the second group's crates after the first's. None of this is a game in the engine.

## v2: the pipeline of design version 2

Same day. All scripts open development tasks only. **No Sokoban, Piano or ARC task was played.** The 14 development mazes were played natively, and in the engine for up to 1,500 turns with their own layouts.

| File | What it does |
|---|---|
| `v2/soko.hpp` | The planner: cutting patches, groups, packed search, legs, walk |
| `v2/round.cpp`, `v2/run.py NAME [KEY=VALUE...]` | Plays the rounds on real boards and checks every step. `final.jsonl` is the main result; `asan`, `shuffled`, `reset50`, `scratch-only`, `grow-4MB`, `no-freeze`, `weight3`, `weight20` are the variants. `first`, `second` and `third` are earlier runs with a bug in the rounds |
| `v2/wasm.py`, `v2/wasm.mjs` | The same in the kit's WebAssembly, and the cost of growth for `build/program.cpp` |
| `v2/hear.py`, `v2/hear_engine.py` | When maze ants learn of a fifth ant, natively and from engine replays |
| `v2/size.py` | Minified bytes of each part |
