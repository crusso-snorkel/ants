# Review of 001-maze-design.md (Grok)

## Overall verdict

The lockstep idea is plausible for maze 1 after the engine facts in `tests/engine_rules.mjs` and `tests/check_probes.py`. It is not yet a buildable protocol. Failed-push detection, reset participation, post-reset pose, maze-3 memory, and the `done()` set are still open. Several budget claims also omit model failures in `experiments/002-maze-budget/results.jsonl`. Do not start C++ until those gaps are closed in the design.

## Fatal flaws / high-risk issues

**Failed pushes on open floor (§3, §7.2).** After a successful push, crate and pushers move together, so the crate stays in the same relative place. On open floor a 5×5 view of crate-plus-floor can match a failed push. `world.js` reports paint under a crate, so a mark on the destination tile would separate the two cases, but §2 only sketches “a mark every few tiles” and never says who paints, when, or how a mark is read. Risk 2 already calls this unsolved. Maze 1’s top room is 20 tiles wide (`environment/tasks/train/001.json`), so this appears on the first target board.

**Walking rule applied to pushers (§1).** “A move fails if the tile was occupied at the start” is true for walkers (`solids.js`). Pushers step into a crate tile and succeed when the crate moves. The position probe never moved a crate (`docs/ideas/001-maze-design.md`, “What I checked”). Dead reckoning needs a separate push-success rule, tied to the landmark check above.

**Joint `done()` set is incomplete (§4).** Partial `done()` is a safe idle (`engine_rules.mjs`, `world.js`). The one solution check is not (`instruction.md`). Spare ants idle on `done()`, so one false crew finish fails the task. A late ant is told only to park. If that ant never returns `done()`, the task runs out the 20,000-turn clock. Crew checks cover only the near crate row; a 4×4 pusher cannot see the far edge.

**Reset handshake does not include every ant (§4).** Joint `reset()` requires every ant (`instruction.md`, `world.js`). The design assigns the `T % 64 == 0` reset to parked ants and a crew in trouble. Explorers, ants walking to a face, and late ants are unspecified. After reset, memory survives and bodies return to `fixedStarts`, so every ant must restore frame, pose, and phase. The design never says how. A parking view that matches the start view leaves pose unknown.

**1,024-byte maps break before gather on maze 3 (§2, §6).** `entries.jsonl` peaks at 1,186 bytes of map on maze 3, and 2,356 on maze 12. Sharing is deferred to “other single-crate mazes,” after maze 1. Maze 3 is the next build step. Even split shares of 31 chunks (`storage.jsonl`) plus seen-masks and state sit on the 68-entry cap in `probes.txt`. The host also cannot keep the full map: planning must unpack neighbor memories into the 16 MiB heap during one `step()`, inside one 5×5. That rendezvous is unspecified for 14–20 ants.

**Frame merge rule is ambiguous (§1).** “Adopt the frame with the lower ID” does not say ant ID or current frame ID. If ant 4, already in frame 1, meets ant 2 still in frame 2, a literal lower-ant-ID rule undoes the earlier merge. The crate corner check works only while that crate is unmoved.

**Parked ants and tunnels (§3, §5, §6).** Maze 1’s crate starts in a pocket with one-tile clearance on north, east, and south (`001.json`). The only room exit is the six-tile gap at `y=14`. The meet model never brings every ant to the crate on tasks 9, 16, 17, and 20 (`results.jsonl`: `all_at_crate: null`). Cave mazes 12–20 contain hundreds of one-tile runs. “Higher ID backs out” fails when that ant has no reverse pocket. Maze 1 itself has no one-tile corridors; the first cave in the plan is maze 12.

**Irregular crates (§6).** Maze 12’s crate is 6×2 with a 2-wide stem (`012.json`). Four ants cannot contact that stem from the short side. `storage.jsonl` reports crate tiles hidden from every adjacent floor tile on tasks 18 and 20, so “walk around it” does not recover the full shape. The planner’s “four pushers have floor” test does not prove those tiles are reachable under the no-swap rule in `solids.js`.

## Medium/low issues

- Map hash must be over canonical unpacked bits. `JSON.stringify` key order follows insertion order (`worker.js`).
- `entries.py` costs 15 bytes per chunk and matches the 571-byte maze-1 peak. The design’s 600–640 band is slightly high; maze 1 map plus a short state block still fits (measured 639 bytes with 16 state keys).
- The face-change test asserts only `<=10` and `<=15`. A read-only replay of that BFS gives 8 and 9, so those two numbers hold.
- `budget.py` treats other crates as absent during push search, and uses random sidesteps. Multi-crate turn sums are optimistic.
- `pushersRequired` is absent from every practice JSON, matching risk 6. Hidden boards can still change it (`solids.js`).
- Ant count is not in the C++ API. Family and “wait for six” need a discovered ID set.
- 64 KiB stack (`instruction.md`): map unpack and rehearsal buffers must live off-stack. The flood-fill probe is not a full crate planner.
- Evaluation time limits remain unstated (`verify-policy.js` uses one submission-wide deadline).

## Turn budget and scalability

Maze 1’s 158 push turns and 118-turn meet-to-crate figures match `results.jsonl`. The 8/9 face-change costs are real. Gather (20) and first-face (25) are guesses. Allowing 900 turns is comfortable against 20,000 if the protocol works.

The §5 table is selective. Tasks 9, 16, 17, and 20 finish mapping in the meet model and still never get every ant to the crate. Maze 20’s 6,000–7,000 turn guess ignores that gather failure, re-planning after each of 8 crates, and route storage. Turns are unlikely to be the first limiter. Coordination, memory, and blocked corridors are.

One crew and parked extras can fit the clock on paper. It does not scale until parking, tunnel yield, and per-crate re-gather are specified. Shared routes must also fit in 1,024 bytes after the map is dropped.

## Compatibility with later families

Sokoban reuses crate rules and cannot reuse this handshake: practice boards have 4 ants (`021.json`, `storage.jsonl`), so every ant is crew and nobody can idle on `done()`. Dead-end crates need a reset rule with no parked cohort. Sokoban 22 already needs 24.8 chunks per ant.

Piano Movers uses `piano.js`: slides need four ants near the center line, turns need two or more off-center pushes, and pinned pieces only rotate. Crate lockstep does not carry over. The design is right to split the motion model.

ARC needs early family detection from `Input`/`Output`/`Test`/`Answer` roles, then painting. “No paint until ARC is ruled out” is compatible only if detection finishes before any maze mark. Hidden order is unknown (`WORKFLOW.md`); a maze-only program can score 0 if the first hidden task is ARC.

Keep clock, pose, canonical map packing, and a family-specific `done()`/`reset()` set. Do not freeze maze-1 assumptions (6 ants, 4×4, spare idlers, crate-corner frame check) into the shared core.

## Prioritized design changes before C++

1. Specify failed-push detection: paint destination or landmark tiles, name the painter, and define the exact 5×5 mismatch test, including open floor.
2. Split pose updates into walk, contest, successful push, failed push, and post-reset restore to start pose.
3. Define the `done()` set for every ant, including late arrivals, and a conservative finish check that cannot fire on a partial pad match.
4. Define joint reset for every role, pose/phase recovery, and a guard against a second reset on the next turn.
5. Add an explore-time share protocol that keeps each ant under 1,024 bytes on maze 3, with a canonical pack/hash and a heap-only unpack for host planning.
6. Replace frame merge with “lowest frame ID in the component,” using sight offsets plus published poses from the start-of-turn memory snapshot (`world.js`).
7. Write parking, corridor-cut, and one-tile yield rules, and re-run the budget model until `all_at_crate` is non-null on the development mazes.
8. Extend the planner to irregular contacts, hidden crate tiles, other crates as obstacles, and reachable pusher tiles; record route-byte costs for maze 20.
9. Split the `done()`/`reset()` core so Sokoban (4 crew, no spares) and later families can plug in without maze-1 spare idlers.
10. Keep the maze-1 kill rule, and add a kill if open-floor push checks or maze-3 memory shares fail their first replay tests.
