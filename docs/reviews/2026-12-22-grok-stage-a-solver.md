I'll review the Stage A solver against the design notes, status claims, and source, starting with the handoff docs and the files most likely to hide bugs.

STATUS.md is stale relative to the commit, so I’ll verify claims from the source and experiment logs, then read the solver files with extra attention on crew and gather.

ARC boards can be much larger than the 160-tile grid, so I’m checking panel layout against the 1,000-turn sweep before judging upload safety.

# Code review of the Stage A solver (Grok)

## Overall verdict

**Yes: this build is safe to upload as chuck1.** No crash, invalid-action, memory-overflow, or premature joint `done()` path showed up on the development evidence, and the Stage A numbers match the logs.

`experiments/007-stage-a/maze.jsonl` matches the claimed solves: mazes 1, 3, 4, 8, 9 and 10, twice, same turns, 0 wrong positions or map tiles, maze 10 peak 862 bytes. Made-up totals add to 270 of 270 and 160 of 160; fault cases are 25 of 25. Safety replays for mazes 12–20, Sokoban and Piano Movers ran 20,000 turns with no paint, `done()` or reset, peak 971 bytes. Size log: 59,161 source bytes, 104,480 WASM bytes, 16 initial pages, 4,860 native stack bytes.

Upload safety here means the streak stops on a turn limit or a missed solve, without a rules failure. This program will not clear mazes 12–20, Sokoban, Piano Movers or ARC. Hidden order is unknown, so the first upload mainly measures how far the opening streak gets.

## Findings

1. **Medium — ARC evidence is thinner than the other families.**  
   `docs/ideas/002-shared-maps-design.md` and `docs/STATUS.md` already say ARC ran 1,000 turns and that paint and `done()` were not checked. The late-ant timer is 1,200 turns (`src/main.cpp:78`, `PATIENCE + 200`). All 443 development ARC starts do see a panel in the opening 5×5, so those ants halt on turn 1 (`src/main.cpp:43`, `src/world.hpp:84-87`). Hidden ARC starts are unknown. Paint 1 or 2 lives on input/output/test panels, and seeing that paint also sees the panel role, so the `trail` → `LATE` → `done()` path (`src/world.hpp:39`, `src/main.cpp:63`) should not fire on a real ARC board. Still run a 20,000-turn ARC replay that records paint and `done()` before treating ARC as fully checked.  
   **Fix:** replay development ARC for 20,000 turns with the same paint/`done()` checks used on Sokoban.

2. **Medium — finish check only inspects crates in the four crew views.**  
   `src/crew.hpp:77-81` calls `done()` when `turn == crates` and no visible crate sits off a target. It does not require every goal tile to be seen. On the development mazes the crew stays with the last crate and the earlier view checks held. A hidden board that leaves a crate off-goal and out of sight could spend the one solution check.  
   **Fix:** before `done()`, require the crew’s combined view, or a short confirm walk, to cover every planned goal tile.

3. **Medium — reset detection is a 25-tile wall signature.**  
   `src/world.hpp:26-30` and `src/actions.hpp:91-94` treat “view looks like the start” as proof of reset. A hidden maze with two places that share that wall pattern can snap an ant back to the start in memory, or skip a real reset. Units cover teams of 5 to 30 and refuse reset on a look-alike; practice mazes stayed at 0 wrong positions.  
   **Fix:** keep a second landmark, or refuse reset unless the start tile itself is unique in the finished map.

4. **Medium — `MAP_FULL` wait is safe, and it is also the hidden-maze ceiling.**  
   When the coded map or the 154-tile span does not fit, the ant keeps the old map and waits (`src/world.hpp:225-228`, `src/main.cpp:77-87`). Mazes 12–20 hit this at turn 144–276, peak 959–971 bytes, map 1,800 bits. A small ragged hidden maze can fill the same budget and stall. That loses the task at the turn limit; it does not overflow the 1,024-byte cap.  
   **Fix:** none for chuck1. Stage B is the real repair.

5. **Low — ants with ID ≥ 30 halt and never join `done()`.**  
   `src/main.cpp:43` and `IDS = 30` in `src/state.hpp:12`. Unit `team34` painted, then failed to solve. A hidden team larger than 30 cannot finish.  
   **Fix:** store a wider roster, or have high IDs wait and copy `done()` from a neighbour.

6. **Low — each crate is planned as one uninterrupted trip.**  
   `src/order.hpp:51-101` never parks a crate in a temporary hole. Mutually blocking crates become `NO_ROUTE` and a wait. Documented; one made-up seed already fails this way. Safe, not complete.  
   **Fix:** allow a temporary parking goal after Stage A.

7. **Low — `docs/STATUS.md` is stale.**  
   It still says the solver is unreviewed and uncommitted. The experiment logs and `submissions/20261222_1914_chuck1/` show the Stage A build. That does not change engine safety.  
   **Fix:** rewrite `docs/STATUS.md` after this review.

## Hidden-maze and unseen-board risks

- **Ragged or oversized maps.** The working grid is 160×160 with a 154-tile span (`src/grid.hpp:9-16`). Boards that outgrow that set `MAP_FULL` and wait. 317 of 443 development ARC boards are already taller or wider than 154 tiles; those ants halt because a panel is in the start view.
- **Team shape.** `isMaze()` needs a solids board and some ID ≥ 4 (`src/world.hpp:24`). Four-ant Sokoban maps the board and waits. Host planning also requires `isMaze()` (`src/gather.hpp:149`).
- **Crate limits.** More than 10 crates, a crate over 100 tiles, or a box over 24×24 sets `CRATE_SHAPE` (`src/shapes.hpp:46-60`). Touching crates become one blob and usually fail the goal-tile count (`src/order.hpp:39`).
- **Corridors.** Made-up tests used lanes at least six tiles wide. Narrow hidden lanes can jam gathering or parking; the abort/reset path is the recovery, not a proof.
- **Planner span.** `PLAN_STATES = 62400` (`src/codec.hpp:19`) drops to zero groups on a very large finished box and returns `NO_ROUTE`. Wait, then turn limit.
- **Sokoban / Piano / ARC.** Development Sokoban and Piano ran 20,000 turns with no paint, `done()` or reset. Piano and ARC halt on positive sighting. Sokoban never plans, because the team is four ants.
- **Memory and WASM.** 68 keys × 31 bits, JSON cap 1,021 bytes (`src/state.hpp:13-16`). Exploring map budget is 225 bytes. Peak seen: 971. Static tables already fill 16 pages; a new table loses the kit fast path. No recursion; large tables are static. Slowest logged native call is 98 ms.

## Blocks chuck1 vs. what can wait

**Does not block chuck1:** findings 2–7. They affect hidden solve rate or later stages. Development mazes 1–10 solved; unsolved development mazes, Sokoban and Piano stayed legal for 20,000 turns.

**Worth doing first, not a proven defect:** finding 1, a 20,000-turn ARC replay with paint and `done()` checks. Development ARC is safe on turn 1 because every start sees a panel; hidden starts are the unknown.

**Can wait until after chuck1:** Stage B sharing, Sokoban planning, ID ≥ 30, multi-step crate parking, and a stronger finish check.
