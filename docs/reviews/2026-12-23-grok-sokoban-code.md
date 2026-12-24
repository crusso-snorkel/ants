---
name: Sokoban Step 6 Review
overview: "Independent read-only audit of the Sokoban solver from d46db38 to HEAD (57584bf). Development 11/11 is plausible, but freeze is blocked by missing recovery, unguarded search loops, and abort desynchronization."
todos:
  - id: fix-bounds
    content: "Bound reconstruction, grouping path walk, and all stamp/hits/grid index sites"
    status: pending
  - id: sync-abort
    content: Broadcast Sokoban abort so all four remap together
    status: pending
  - id: min-step7
    content: "Add minimal reset recovery for REST, deadlocks, and SOKO settle/mark"
    status: pending
  - id: freeze-checks
    content: "Rerun sanitizers, development Sokoban, and 14 maze turn counts before freeze"
    status: pending
isProject: false
---

# Sokoban Step 6 code review

Read-only audit of `d46db38..57584bf` (`src/`, `tests/`, development Sokoban only). No builds or task runs in this review. Byte figures below are the ones given for the current checkpoint: 73,237 minified bytes, 542 under the 73,779 Sokoban cap, 12 start pages.

## High

- `src/sokosearch.hpp:233` — Crate identity recovery is `int c = 0; while (kind[c] != kind[push >> 4] || next cell != to) c++;` with no `c < crates` stop. If the reconstructed board and the stored slot ever disagree, this walks off `kind[]` / `nowX[]` and can hang the turn. Why it matters: a hung or trapping `step()` fails the task. Suggested fix: stop at `crates`, treat failure as a failed search, and do not emit legs.

- `src/sokosearch.hpp:157-159` — Grouping walks a pull path with `k` unbounded: `while (left[b.number(x+DX[k], y+DY[k])] + 1 != left[b.number(x,y)]) k++;` then `x += DX[k]`. If no neighbour has distance `d-1`, `k` runs past 3 and reads off `DX`/`DY`. `b.number` is also unchecked against the map box. Why it matters: undefined behaviour in the planner that runs on every board with more than one crate. Suggested fix: require `b.has(x,y)`, try only `k = 0..3`, and abort grouping if no predecessor exists.

- `src/shapes.hpp:34-37`, `src/sokosearch.hpp:22-26`, `src/sokosearch.hpp:58-59`, `src/warehouse.hpp:94-95` — `stamp`, `hits`, `cover`, `cutGoals`, stand checks, and failed-push wall marks index `grid` / `goalTaken` / `crateNow` with no `inside()` test. Irregular shapes can place a corner at `firstGoal - s.x[0]`, which can leave the 160×160 grid. Why it matters: sanitizer OOB, or a silent wrap that corrupts the map. Suggested fix: reject any placement whose tiles or stands are not `inside()`.

- `src/warehouse.hpp:88-106`, `src/state.hpp:123-128`, `src/crew.hpp:156` — Maze crews copy `abort` from neighbours. Sokoban drops `abort` from the SOKO layout and never reads a neighbour’s give-up. One ant that leaves its rehearsed walk remaps and returns to `MEET` while the other three keep pushing. Why it matters: four-ant pushes then fail, maps diverge, and `done()` is no longer joint. Suggested fix: keep a 1-bit abort (or reuse `trail`/`job`) in SOKO memory and make every pushing ant take the same remap path when any of the four has given up.

## Medium

- `src/warehouse.hpp:51-52`, `src/warehouse.hpp:106`, `src/actions.hpp:84-85`, `src/world.hpp:80-90` — `REST` is a permanent wait. Sokoban never joins a reset window (`joinsWindow` still requires `isMaze()`). `settle()` has no SOKO branch: a joint reset would send ants to `EXPLORE` with crates back at the start and the old crate marks still on the map, then `mark()` would set `errors`. Why it matters: a deadlocked crate, a failed plan, or a cut prefix has no recovery, so the task burns 20,000 turns. Suggested fix: the minimal Step 7 below.

- `src/warehouse.hpp:93-95`, `src/crew.hpp:84` — Any `giveUp()` marks unknown tiles in front of the current crate as walls, including a walk timeout or a failed rehearsal. Why it matters: false walls can make a later search report no path. Guessed walls can be corrected later (`src/world.hpp:177-179`), but only after `trail` is set and only if someone sees the tile. Suggested fix: mark walls only when a coordinated push was attempted and the crate did not move.

- `src/sokosearch.hpp:186`, `src/sokosearch.hpp:217` — `Node::cost` is `unsigned short`. A long weighted path can exceed 65,535 and wrap, after which queue order is wrong. Why it matters: unseen boards with long solutions can emit a bad plan. Suggested fix: store cost as `unsigned` or cap and fail the search on overflow.

- `src/main.cpp:137-139`, `src/depot.hpp:64` — If a Sokoban map does not fit, ants 1–3 call `makeRoom()`, which skins and clips like a depot wanderer. Ant 0 does not. Why it matters: the four maps diverge and `meet()` never sees a common hash. Development maps were measured well under 227 bytes; a ragged hidden map can still hit this. Suggested fix: on `!isMaze()`, do not clip; keep the old map or go to `REST`.

- `src/sokosearch.hpp:51-67` — `cutGoals` keeps the first tiling and never checks uniqueness. Design 004 said two tilings mean “no full plan yet.” Why it matters: touching or repeated goal shapes on an unseen board can assign the wrong homes and send the search down a false solution. Suggested fix: if a second tiling exists, fail `cutGoals` and look for more / rest.

- `src/warehouse.hpp:23` — After a cut, `me.legs = most` keeps a prefix of a weighted A* path. That prefix is not a plan to the goals and can park a crate in a dead end. Development boards 22 and 30 fit with little spare room (about 65 and 71 legs). Why it matters: unseen boards with larger maps or longer solutions will cut, and without reset a dead prefix is fatal. Suggested fix: pair cutting with arrangement hashes and reset (Step 7).

- `src/sokosearch.hpp:11-33` — Touching patches are split only as 4×4 squares. Two touching irregular crates become one blob, `cutGoals` fails, and the team goes `REST`. Why it matters: boards 31/32/34 keep irregular crates apart; a hidden board need not. Suggested fix: if a fully seen patch is not a unique square cover, try splitting it into the known irregular shapes before giving up.

- `src/gather.hpp:190`, `src/world.hpp:27` — Family choice is “not a maze,” i.e. no ID ≥ 4 in the roster. A 4-ant board that is Piano or ARC, seen before any `BlockB`/`BlockC` or ARC panel, can enter `SOKO`. Later family evidence still `halt(NOT_MAZE)` (`src/main.cpp:75-78`). Why it matters: those families already fail until they have solvers, but a false Sokoban start can paint or push first. Suggested fix: enter `SOKO` only after `BlockA` and targets are known and no other-family tile has been seen.

## Low

- `src/shapes.hpp:18-29` — `sokoTables.heap` is never used. Search lives in `scratch`, then grown WASM memory (`src/sokosearch.hpp:77-94`). The union still keeps start pages down because the maze tables remain live in `SOKO` (`solid`, `shapes`, `crateNow`, `goalTaken`, `open_`, `spare_`). The comment at `src/shapes.hpp:15-16` says those tables last only until `SOKO`. Suggested fix: correct the comment; do not write `sokoTables` unless Sokoban stops using the maze tables.

- `src/sokosearch.hpp:91-94` — All four ants run the same search on the planning turn. Board 34 was already multi-second in the design scout. Why it matters: time, not correctness, if the engine timeout is tight. Suggested fix: let ant 0 plan and the others copy legs from its memory once they are in sight.

- `src/warehouse.hpp:36-42` — Meeting needs a fully seen 3×3 of reachable floor. A cramped hidden pocket with no 3×3 waits forever. `shutout26` covers one seating jam, not a missing 3×3. Suggested fix: fall back to the largest clique the reachable floor allows, still requiring all four in one view.

- `src/soko.hpp:10`, `src/warehouse.hpp:11` — `legBits` / `SOKO_BITS = 286` match the pushing layout (header + walk fields + map + 58 SOKO bits = 282). The unit round-trip in `tests/unit/units.cpp:279-300` is the right check. No change unless fields are added.

- `src/route.hpp:7`, `src/route.hpp:26` — Whole-board rehearsals cap at `STROLL = 1000`. Enough for 50×50; a 154-wide winding warehouse could refuse a legal side change. Suggested fix: on refusal, replan rather than mark walls.

- `tests/test_units.py:54-57` — Native games use shuffled starts and 8,000 turns, which is good. They do not force reset, abort broadcast, cut-plan cycles, refused `memory.grow` in a whole game, or a late fifth ant after the first push. Suggested fix: add those as freeze checks, still on development boards only.

## Generalization risks

- **Grouping.** Structural groups (touch, or a lone-crate pull path crossing another start/goal) plus `MOST_TRIES = 40` and a whole-board fallback are enough for 28 and 34. There is no distance threshold. Failure modes: more than a handful of groups, `MOST_TRIES` exhaustion, or a group order that only works as one search. Fallback to all-together is the right last try, but it can exceed `scratch` and then grown memory.

- **Goals and shapes.** Touching 4×4 goals are handled if the tiling is unique. Irregular goals use the same cutter. Ambiguous tilings and touching irregular crates are the weak cases.

- **Partial maps.** Unknown stays unknown (`finishMap()` is skipped). “Look for more” lets crates enter unseen tiles and forbids ants from doing so. Failed pushes can mark unseen fronts as walls. That is the right shape for 26/27. False wall marks and `REST` after a dead search are the remaining holes. Hidden non-4×4 crates that seal a room are still unsolved, as design 004 already said.

- **Cut plans.** Prefix cut plus replan from the new crate poses is implemented. Crate numbers are rebuilt by `tellApart()` after the map is rewritten, which is the board-30 issue. There is no hash of the last arrangements, no weight cycle (8 / 3 / 20), and no reset if the same pose returns. A cut/replan loop can run to the turn limit.

- **Fifth ant / missing ants.** Before the first push, `FIFTH = 1000` and `src/main.cpp:83` send a late ID ≥ 4 back to `EXPLORE` with the map kept. After `trail`, the wait drops to 8 turns and a fifth ant still forces `EXPLORE`, but crates may already have moved. An ant that never reaches `SOKO` leaves the others in `meet()` until the turn limit. Both are acceptable if rare; neither has a reset fallback.

- **Missing Step 7.** This is a real unseen-board risk. Dead ends, false walls, cut prefixes, and one ant off its walk all currently end in `REST` or desynchronized `MEET`. Development 11/11 does not cover those paths. Cheapest safe version: on `REST` or team abort, join a reset window; in `settle()`, keep the SOKO map, restore crate marks from the start corners stored at plan time, clear `job`/`trail` only as needed, and ignore crate-position mismatches until the next observe. Skip weight cycling and shuffled-start tuning unless bytes remain.

## Cross-family safety

- Maze maps stay bit-identical if `MAP_BYTES == 227` holds (`src/state.hpp:207`) and no maze ant enters `SOKO`. Dispatch is only `!isMaze()` after explore finds no frontier (`src/gather.hpp:188-190`). Non-SOKO encoding still writes maze `moves`/`born`/`abort` (`src/state.hpp:123-128`). `look()` still does not touch the family union.

- Residual maze risk: ants 0–3 finish reachable floor and sit 1,000 turns before any of them has heard ID ≥ 4. Design 004 measured 0 such events on 336 development layouts, longest false “only 0–3” window 698. An unseen maze slower than 1,000 turns could start Sokoban planning. The undo path exists only before the first push.

- `walk()` now lets `SOKO` step beside crates on even turns (`src/actions.hpp:26`), same as `CREW`. Maze phases are unchanged.

- Start memory: overlaying the 202,200-byte maze tables keeps the 12-page start. Sokoban search uses `scratch` (196,608 bytes) then `memory.grow` by 32 pages, heap cap 12 MiB (`src/sokosearch.hpp:73-84`). That leaves Piano/ARC the same static union. Do not add Sokoban tables beside the union.

- Piano/ARC still `halt(NOT_MAZE)`. Sokoban does not consume their byte caps except by sharing helpers (`carry`, `rehearse`, `asExpected`). Those helper edits are small and gated on `phase == SOKO` where the walk length differs (`src/crew.hpp:87-88`).

- `makeRoom()` on a too-large `SOLIDS` map is the one shared path that can hurt Sokoban without helping mazes.

## Byte savings and Step 7

Easy savings, estimated minified:

- Drop unused `SokoTables` name and keep the anonymous union: ~15–30 bytes.
- Guard loops without new features: ~20–40 bytes.
- Have only ant 0 search: little or no byte win, possible time win.
- Comment-only cuts: ~0 after minify.

There is no safe 500-byte cut that keeps 28/34 grouping. 542 bytes is enough for a **minimal Step 7** (reset vote, SOKO `settle`/`mark` repair, team abort, `REST` → reset) if it stays near 200–400 bytes. Full Step 7 (three arrangement hashes, weights 3 and 20, fault injection, ten shuffled starts as a coded feature) will not fit.

**Recommendation: add a minimal Step 7.** Skip the rest until a later byte cut. Do not freeze on Step 6: unseen boards can deadlock or desynchronize with no way back, and reset is the contest’s intended recovery.

## Verdict

**Needs another pass.** The Step 6 planner, partial-map loop, and maze isolation are coherent enough to explain 11/11 development solves, but unguarded search loops, unsynchronized abort, and the missing reset/`REST` recovery are freeze blockers. Add the bounds checks and a minimal Step 7, then rerun sanitizers and the 14 development mazes on the same turns before any freeze.