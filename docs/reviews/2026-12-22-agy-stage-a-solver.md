# Code review of the Stage A solver (agy)

## Overall verdict

**Safe to upload as a baseline (`chuck1`) — with a strong recommendation to land three tiny fixes (~10 lines total) first if you want the cleanest possible hidden-maze streak.**

Because only your highest score across 50 uploads counts (0 used so far), uploading `chuck1` carries no leaderboard risk. The build matches `src/` cleanly (`59,161` of `100,000` bytes, zero `TEST_` macros), passes sanitizers, fits inside the kit's 1 MiB (`16`-page) WASM snapshot fast path (`[instance.js:103](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/cpp/instance.js#L103)`), caps memory at `1,021` bytes with a hard overflow fallback (`[src/main.cpp:12-16](file:///Users/chuck/src/ants/src/main.cpp#L12-L16)`), and matches the experiment logs in `[experiments/007-stage-a/](file:///Users/chuck/src/ants/experiments/007-stage-a/maze.jsonl)` (peak `862` bytes on maze 10, `0` wrong positions/tiles, `0` paints/resets on all 30 safety tasks).

However, code inspection turned up **four real correctness/liveness bugs** that did not surface on development mazes 1–10: a post-reset stale-paint path that can trigger a premature joint `done()`, a zero-push leg bug in `planRoute()`/`crew()`, an `unsigned char` wraparound buffer overflow in `planRoute()`'s local BFS, and reset livelocks in open rooms or straight corridors. None of these breaks unseen ARC, Piano Movers, or 4-ant Sokoban boards, but any of them can cut a hidden-maze streak short.

## Findings

1. **High — Stale paint after a single `reset()` can cause contagious `LATE` and a premature joint `done()`**
   - References: `[src/world.hpp:38](file:///Users/chuck/src/ants/src/world.hpp#L38)`, `[src/main.cpp:47-49](file:///Users/chuck/src/ants/src/main.cpp#L47-L49)`, `[src/main.cpp:53](file:///Users/chuck/src/ants/src/main.cpp#L53)`, `[src/main.cpp:69-72](file:///Users/chuck/src/ants/src/main.cpp#L69-L72)`, `[src/world.hpp:94-101](file:///Users/chuck/src/ants/src/world.hpp#L94-L101)`
   - **What goes wrong:** A single joint `reset()` keeps all board paint (`[world.js:154](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/world.js#L154)`). After any epoch-0 abort/reset where a crew painted `1` or `2`, ants in epoch 1+ immediately set `me.trail = 1` on seeing that leftover paint, even with no active crew. Because `[src/main.cpp:69](file:///Users/chuck/src/ants/src/main.cpp#L69)` runs before `if (!fits) return finish(wait());` and checks neither `isMaze()` nor `!me.why`, any ant stalled with `calm == false` (e.g., `MAP_FULL` in epoch 1 or `findPlaces(n) <= me.id`) flips to `LATE` with `me.trail == 1` after `1,200` turns and returns `done()`. Worse, `crewLeft()` (`[src/world.hpp:97](file:///Users/chuck/src/ants/src/world.hpp#L97)`) propagates `me.trail = 1` from a `LATE` neighbor and `[src/main.cpp:47](file:///Users/chuck/src/ants/src/main.cpp#L47)` runs before `calm`, overwriting `me.why = NONE` (even for `NO_ROUTE`/`CRATE_SHAPE` ants). If the team catches `LATE` with no active crew, all ants return `done()` together on an unsolved board (`Goal not met`).
   - **Fix:** Perform a second `reset()` on the turn immediately after `settle()` detects a reset (all ants know deterministically at `T+1` that the reset at `T` succeeded) to wipe old paint cleanly. Also guard `[src/main.cpp:69](file:///Users/chuck/src/ants/src/main.cpp#L69)` with `isMaze() && !me.why`.

2. **High — `planRoute()` can emit zero-push legs (`len == 0`), causing `crew()` to skip a side-change dance and abort deterministically**
   - References: `[src/route.hpp:208](file:///Users/chuck/src/ants/src/route.hpp#L208)`, `[src/route.hpp:250-264](file:///Users/chuck/src/ants/src/route.hpp#L250-L264)`, `[src/crew.hpp:60-65](file:///Users/chuck/src/ants/src/crew.hpp#L60-L65)`, `[src/crew.hpp:85-98](file:///Users/chuck/src/ants/src/crew.hpp#L85-L98)`
   - **What goes wrong:** `[src/route.hpp:208](file:///Users/chuck/src/ants/src/route.hpp#L208)` only blocks side changes at the start state (`m.back[at] == NEVER`), not after another side change. If direct side change `s1 -> s3` fails `rehearse()` and is added to `bans[]`, the next Dijkstra pass can chain `(x, y, s1) -> (x, y, s2) -> (x, y, s3)` with zero pushes in between, emitting a leg `L` with `out.len[L] == 0`. When leg `L-1` completes, the `while (me.pushed >= me.len[me.leg])` loop in `[src/crew.hpp:60](file:///Users/chuck/src/ants/src/crew.hpp#L60)` increments to `L`, sets `me.begun = me.T`, and immediately satisfies `0 >= 0` on the next iteration—skipping `L` straight to `L+1`. Line 85 then rehearses `s2 -> s3` while all four pushers are still standing at `s1`, causing `step < 0` and `giveUp()`. Because planning is deterministic, the next attempt repeats the abort.
   - **Fix:** Forbid consecutive zero-push side changes at `[src/route.hpp:208](file:///Users/chuck/src/ants/src/route.hpp#L208)`: `if (m.back[at] == NEVER || m.back[at] / per == at / per) continue;`.

3. **High — `unsigned char` wraparound in `planRoute()`'s side-change BFS can overflow `queue[1024]`**
   - References: `[src/route.hpp:220-230](file:///Users/chuck/src/ants/src/route.hpp#L220-L230)`
   - **What goes wrong:** `far[FIELD * FIELD]` is `unsigned char` initialized to `255` as the unvisited sentinel. Inside the `32 x 32` (`1,024`-tile) window, a winding corridor can exceed distance `254`. When `far[q] == 254`, line 228 writes `far[neighbor] = 255` (re-marking it unvisited!) and enqueues it; subsequent expansions re-enqueue visited tiles and wrap `far` to `0`, overflowing `queue[1024]` into adjacent static memory.
   - **Fix:** Because `rehearse()` caps dances at `STEPS = 48`, add `if (far[q] >= STEPS) continue;` at `[src/route.hpp:225](file:///Users/chuck/src/ants/src/route.hpp#L225)`.

4. **High — Reset livelock in open rooms and straight corridors (`stepClear()` 10-turn prelude and `LOST` 3×3 square walk)**
   - References: `[src/actions.hpp:49](file:///Users/chuck/src/ants/src/actions.hpp#L49)`, `[src/actions.hpp:63-80](file:///Users/chuck/src/ants/src/actions.hpp#L63-L80)`, `[src/main.cpp:55-57](file:///Users/chuck/src/ants/src/main.cpp#L55-L57)`
   - **What goes wrong:** Two paths can permanently block a needed joint reset:
     1. A `LOST` ant skips BFS (`[src/actions.hpp:66](file:///Users/chuck/src/ants/src/actions.hpp#L66)`) and runs `walk((me.id + me.T / 3 + i) & 3)` (`[src/actions.hpp:78](file:///Users/chuck/src/ants/src/actions.hpp#L78)`). Over `PRELUDE = 10` turns, `T / 3` cycles through all 4 directions (3 steps each), walking in a closed 3×3 square (or oscillating ±6 tiles in a straight corridor). If it started in a look-alike open room or long corridor, it never clears `me.home`.
     2. A parked `SPARE` out of sight of an aborting crew keeps `me.abort == 0`, so it only runs `stepClear()` during the 10-turn prelude. If its parking spot is >10 steps from a tile with `wallsInView() != me.home`, it blocks the reset at `T % 256 == 0`, then `spare()` walks it right back to the parking spot for the next 245 turns.
   - **Fix:** For `LOST`, run `stepClear()` outside the prelude too (until `wallsInView() != me.home`) and use a slower direction cycle (`T / 16` or wall-following). For `SPARE`, widen `PRELUDE` or track a failed reset window so it stays cleared instead of walking back.

5. **Medium — Frame adoption carries stale `me.present` bits; stale `me.plan.hash` blocks `LATE` transition**
   - References: `[src/main.cpp:74-78](file:///Users/chuck/src/ants/src/main.cpp#L74-L78)`, `[src/main.cpp:47](file:///Users/chuck/src/ants/src/main.cpp#L47)`, `[src/gather.hpp:132-146](file:///Users/chuck/src/ants/src/gather.hpp#L132-L146)`, `[src/world.hpp:273](file:///Users/chuck/src/ants/src/world.hpp#L273)`
   - **What goes wrong:** Adopting a lower frame at `[src/main.cpp:75](file:///Users/chuck/src/ants/src/main.cpp#L75)` does not reset `me.present`, so a seated ant injects phantom `present` bits from its old frame into the new frame. A host in the new frame can then call `makePlan()` before the rest of the old group has switched frames—risking split plans across two frames that neither side can leave (`[src/world.hpp:273](file:///Users/chuck/src/ants/src/world.hpp#L273)`). Separately, `[src/main.cpp:47](file:///Users/chuck/src/ants/src/main.cpp#L47)` gates `late` on `!me.plan.hash`: if a latecomer builds a competing plan just as the real crew departs, `crewLeft()` never turns it into `LATE`, forcing the crew to time out and abort 600 turns after finishing.
   - **Fix:** On frame adoption set `me.present = me.present ? (1 << me.id) : 0;`. Remove `&& !me.plan.hash` from `[src/main.cpp:47](file:///Users/chuck/src/ants/src/main.cpp#L47)` and clear `me.plan = Plan{}` on entering `LATE`.

6. **Medium — `finishMap()` mishandles wall-touching large odd crates, crate-split maps, and `keepMap()` failure**
   - References: `[src/gather.hpp:30-46](file:///Users/chuck/src/ants/src/gather.hpp#L30-L46)`, `[src/world.hpp:187-191](file:///Users/chuck/src/ants/src/world.hpp#L187-L191)`
   - **What goes wrong:** (a) Unknown interior tiles of a crate ≥5 wide and ≥3 deep flush against a wall touch both `CRATE` and `WALL`; line 34 requires all known neighbors to be `CRATE`, so line 40 turns those crate tiles into `WALL` (`CRATE_SHAPE`). (b) Floor or goals behind a crate blocking a corridor are overwritten with `WALL`, and `takeMap()` (`[src/world.hpp:189](file:///Users/chuck/src/ants/src/world.hpp#L189)`) skips conflict checks when `now == WALL`, silently overwriting a neighbor's real floor. (c) If `keepMap()` returns `false` inside `finishMap()` (line 45), `me.why` stays `NONE` and `me.whole` stays `0`, so the ant re-runs `finishMap()` every turn and joins fallback resets.
   - **Fix:** Set `me.why = MAP_FULL` if `finishMap()` fails `keepMap()`. Revisit crate-enclosure and unreachable-floor handling when expanding to tighter/odd hidden mazes.

7. **Medium — Hard planner area cliff at `15,600` tiles and `groups == 1` degradation above `7,800` tiles**
   - References: `[src/codec.hpp:18](file:///Users/chuck/src/ants/src/codec.hpp#L18)`, `[src/route.hpp:139-143](file:///Users/chuck/src/ants/src/route.hpp#L139-L143)`, `[src/shapes.hpp:29](file:///Users/chuck/src/ants/src/shapes.hpp#L29)`
   - **What goes wrong:** `groups = PLAN_STATES / (b.w * b.h * 4)` (`PLAN_STATES = 62,400`) hits `0` (`NO_ROUTE`) above `15,600` tiles (`~125 × 125`; Maze 20 is `15,576`, only 24 tiles below the cliff) even if the map compresses under `1,800` bits. Above `7,800` tiles (already Maze 10 at `8,464`), `groups` drops to `1` (middle slot group only). Additionally, for sides with `n >= 8` pushing slots, `[src/shapes.hpp:29](file:///Users/chuck/src/ants/src/shapes.hpp#L29)` never selects the rightmost group `first = n - 4`.
   - **Fix:** Defer full indexing over valid `fit(x, y)` states to Stage B (keeping static memory under 1 MiB—only ~22 KB headroom remains in the 16-page fast path). Fix `[src/shapes.hpp:29](file:///Users/chuck/src/ants/src/shapes.hpp#L29)` to span `0..n-4` symmetrically.

8. **Low — Minor edge cases (`Order::dead`, `me.rivals` at `id == 63`, `me.last` 15-bit wrap)**
   - References: `[src/order.hpp:47-55](file:///Users/chuck/src/ants/src/order.hpp#L47-L55)`, `[src/actions.hpp:15](file:///Users/chuck/src/ants/src/actions.hpp#L15)`, `[src/crew.hpp:48](file:///Users/chuck/src/ants/src/crew.hpp#L48)`, `[src/state.hpp:69](file:///Users/chuck/src/ants/src/state.hpp#L69)`
   - **What goes wrong:** `Order::dead` omits crew position/component, risking false pruning if a crate splits the map; on a ≥64-ant board, a halted neighbor with `id == 63` writes `(63 + 1) << (6 * j)` overflowing into rival slot `j + 1`; `me.last = me.T + 2 * route.approach` can wrap 15 bits (`32,767`) near turn 19,000 on long approaches.
   - **Fix:** Skip `near[i].s.act != WALK` in `walk()`'s rival loop; clamp `me.last` to `32767`; include crew component in `Order::dead` when revisiting multi-crate planning.

## Hidden-maze and unseen-board risks

- **Hidden mazes:**
  - **Ragged walls / `MAP_FULL`:** Any maze whose explored map exceeds `225` bytes (`1,800` bits) stops cleanly on epoch 0, as on mazes 12–20. The danger is only on a borderline maze that fits on epoch 0, paints, resets, and hits `MAP_FULL` on epoch 1 (Finding #1).
  - **Board dimensions & irregular crates:** Straight-wall mazes larger than `15,600` bounding-box tiles fail `planRoute()` (`NO_ROUTE`), wall-touching odd crates ≥5×3 lose interior tiles in `finishMap()`, mutually blocking crates give up safely (`NO_ROUTE`), and teams with `id >= 30` halt those ants safely (blocking `done()` and `reset()`, as seen in `team34` in `[experiments/007-stage-a/units.txt:29](file:///Users/chuck/src/ants/experiments/007-stage-a/units.txt#L29)`).
  - **Reset detection:** `wallsInView() == me.home` has zero false positives or false negatives, but open rooms and long straight corridors can trigger Finding #4's reset livelock.
- **Unseen Sokoban, Piano Movers, and ARC boards:**
  - **ARC:** Always 4 ants (`[arc.js:1](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/public/arc.js#L1)`), panels have role `>= Tile::Input` -> `halt(NOT_MAZE)`. Cannot paint, reset, or call `done()` (all 443 dev ARC tasks only checked exit status, but static audit confirms no `CREW`/`LATE` path is reachable because `BlockA` never appears and `roster >> 4 == 0`).
  - **Piano Movers:** Emits only `BlockB`/`BlockC` (`[piano.js:31](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/piano.js#L31)`), never `BlockA`, so ants halt on contact; IDs ≥30 halt on turn 1.
  - **Sokoban:** Always 4 ants (`roster >> 4 == 0`), so `isMaze()` stays `false`: ants explore, never plan, never paint, never reset, and never call `done()`. If an unseen Sokoban board ever had ≥5 ants, Stage A would treat it as a valid 4-pusher maze (safe—`done()` only fires if all crates reach matching goals).
- **WASM / memory / stack:** Static data plus the `64 KiB` stack sits at ~`1,026 KB` of `1,048 KB` (`16` pages). Any new `160×160` static array (`25.6 KB`) will push initial memory to 17 pages and lose the kit's fast path. Stack depth is safe (~`5 KB` of `64 KiB`). Also note `[docs/STATUS.md:6](file:///Users/chuck/src/ants/docs/STATUS.md#L6)` still says "uncommitted" after commit `d580aca`.

## What should block chuck1 vs. what can wait

- **Hard blockers for `chuck1`:** **None** if you simply want an immediate baseline submission (upload 1 of 50, highest score wins, zero safety risk on non-maze families).
- **Strongly recommended before `chuck1` (~10 lines, zero static-memory cost):**
  1. Guard `[src/main.cpp:69](file:///Users/chuck/src/ants/src/main.cpp#L69)` with `isMaze() && !me.why` and wipe paint with a double `reset()` (Finding #1).
  2. Add `|| m.back[at] / per == at / per` at `[src/route.hpp:208](file:///Users/chuck/src/ants/src/route.hpp#L208)` (Finding #2).
  3. Add `if (far[q] >= STEPS) continue;` at `[src/route.hpp:225](file:///Users/chuck/src/ants/src/route.hpp#L225)` (Finding #3).
- **Can wait for Stage B / `chuck2`:**
  - `stepClear()` open-room / `LOST` walk improvements (Finding #4).
  - Frame-adoption `me.present` cleanup and removing `!me.plan.hash` from `late` (Finding #5).
  - `finishMap()` wall-touching odd crates and `MAP_FULL` exit (Finding #6).
  - Compact `fit(x, y)` indexing for `planRoute()` above `15,600` tiles and symmetric `findStands()` (Finding #7).
  - `Order::dead` component hashing, `id == 63` rival guard, and `me.last` clamping (Finding #8).
