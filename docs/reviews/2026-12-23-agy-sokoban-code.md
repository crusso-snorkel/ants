### Findings

#### High

1. **Single-ant abort in `PUSHING` causes permanent `LOST` deadlock via `asExpected()` + `useful()`**
   - **Locations:** [src/crew.hpp:72-78](file:///Users/chuck/src/ants/src/crew.hpp#L72-L78), [src/warehouse.hpp:82-98](file:///Users/chuck/src/ants/src/warehouse.hpp#L82-L98), [src/world.hpp:174-182](file:///Users/chuck/src/ants/src/world.hpp#L174-L182), [src/world.hpp:203-207](file:///Users/chuck/src/ants/src/world.hpp#L203-L207), [src/state.hpp:123-126](file:///Users/chuck/src/ants/src/state.hpp#L123-L126)
   - **What is wrong:** During `SOKO` `PUSHING`, `me.plan.pack` is `0`, so `asExpected()` checks `(view[v][u] == Object::BlockA) != crateNow[y][x]` even on **unknown** (`!grid[y][x]`) tiles. If a previously unseen crate comes into one ant's 5×5 view (or one ant sees a wrong guessed 4×4 boundary, or drops off `rehearse()`), only that ant calls `giveUp()`. Because `s.abort` is neither serialized in `SOKO` nor propagated in `warehouse()`, that ant immediately updates its map to `crateNow` and enters `MEET`, while the other three remain in `PUSHING` holding the pre-plan map. On the next turn, `useful()` accepts maps from any `o.phase == SOKO` neighbor regardless of `nearSoko[i].job`, so the aborted ant merges a teammate's pre-plan map against its post-push map. `mark()` sees `FLOOR` vs `FLOOR | CRATE` with `!isMaze()`, sets `me.errors = 1`, and [src/main.cpp:139](file:///Users/chuck/src/ants/src/main.cpp#L139) sends the ant to `LOST` permanently (Sokoban ants never vote for reset).
   - **Why it matters:** On any unseen partial-map board where pushing/approaching reveals a new crate to one ant first, or any single-ant walk/guess failure after ≥1 push, the team permanently deadlocks.
   - **Suggested fix:** (a) In `asExpected()`, guard the `BlockA` check with `floorAt(x, y)` when `me.phase == SOKO` (already true for guessed crate tiles because `tellApart()` marks them `FLOOR | CRATE`, but false for unseen tiles). (b) In `useful()` / `updateMap()`, refuse maps from `SOKO` neighbors with `nearSoko[i].job == PUSHING`. (c) Use the free 4th value of the 2-bit `SokoJob` enum (`STOP = 3`) to broadcast an abort across all four ants before switching to `MEET`.

2. **Heap buffer underflow / OOB read and potential infinite loop in `solve()` when `tellApart()` fills outside `me.box` or a crate reaches `me.box` edges**
   - **Locations:** [src/sokosearch.hpp:17-42](file:///Users/chuck/src/ants/src/sokosearch.hpp#L17-L42), [src/sokosearch.hpp:83-84](file:///Users/chuck/src/ants/src/sokosearch.hpp#L83-L84), [src/sokosearch.hpp:118-123](file:///Users/chuck/src/ants/src/sokosearch.hpp#L118-L123), [src/sokosearch.hpp:145-149](file:///Users/chuck/src/ants/src/sokosearch.hpp#L145-L149)
   - **What is wrong:** `cover()` places 4×4 squares without checking `inside(a, b)` or `me.box`, and `tellApart()` writes `grid[y][x] |= FLOOR | CRATE` into those unknown tiles without expanding `me.box`. In `solve()`, `far` is sized to `b.w * b.h` for `b = me.box`. If a partial 4×4 crate's visible edge sits on the top or left boundary of `me.box` (e.g., the pattern in [tests/unit/units.cpp:459](file:///Users/chuck/src/ants/tests/unit/units.cpp#L459)) and all goals are visible (as on board 27), `homeX[c] < b.x` or `homeY[c] < b.y`, making `b.number(nowX[c], nowY[c])` negative (reading into `queue[]`) or wrapping onto the previous row. Similarly, in the grouping path trace ([src/sokosearch.hpp:145-149](file:///Users/chuck/src/ants/src/sokosearch.hpp#L145-L149)), `left[b.number(x + DX[k], y + DY[k])]` does no `b.has(...)` check: if a crate starts on `b.x`/`b.y` (possible on partial maps without an outer wall) or if the `far` BFS traversed a `tellApart()`-filled tile outside `b`, `b.number()` underflows/wraps and `k++` can run past `3` into OOB `DX[k]` and an infinite loop.
   - **Why it matters:** Undefined behavior / WASM trap or infinite hang on partial maps where a crate touches the known bounding box edge, or on boards near `SPAN = 154` where `cover()` can place `a < EDGE` (putting `slot` at `-1`) or `a + 3 >= S - EDGE`.
   - **Suggested fix:** In `cover()`, require `inside(a, b) && inside(a + 3, b + 3)`. In `solve()`, compute `Rect b = knownBox();` (after `tellApart()` has run) so every floor/crate tile is inside `b`, guard `price()` and the `far` BFS with `b.has(...)`, and guard the `while` loop at line 147 with `k < 4 && (!b.has(x + DX[k], y + DY[k]) || ...)`.

3. **Out-of-bounds reads in `cutGoals()` for irregular shapes near grid boundaries**
   - **Locations:** [src/sokosearch.hpp:52-54](file:///Users/chuck/src/ants/src/sokosearch.hpp#L52-L54)
   - **What is wrong:** `const int x = a - s.x[0];` can be negative (up to `EDGE - (REACH - 1) = -20`) and `x + s.x[i]` / `y + s.y[i]` can exceed `S - 1` (up to `156 + 23 = 179`), yet `!hits(goalTaken, c, x, y)` and `grid[y + s.y[i]][x + s.x[i]]` are indexed without bounds checking.
   - **Why it matters:** Out-of-bounds memory read / ASan failure on wide boards (near `SPAN = 154`) containing irregular crates whose top-leftmost tile has `s.x[0] > 0` or large `w`/`h`.
   - **Suggested fix:** Check `inside(x, y) && inside(x + s.w - 1, y + s.h - 1)` in `good` before calling `!hits(goalTaken, c, x, y)`.

4. **`planLegs()` truncates `me.legs` to `0` when `most == 0` (`me.size == 227`), entering `PUSHING` with a 0-leg plan**
   - **Locations:** [src/warehouse.hpp:11](file:///Users/chuck/src/ants/src/warehouse.hpp#L11), [src/warehouse.hpp:23-26](file:///Users/chuck/src/ants/src/warehouse.hpp#L23-L26), [src/warehouse.hpp:62-63](file:///Users/chuck/src/ants/src/warehouse.hpp#L62-L63)
   - **What is wrong:** When `me.size == MAP_BYTES` (`227`), `CAPACITY - SOKO_BITS - 8 * 227 = 6 < legBits(crates)` (which is 11–14), so `most == 0`. Line 24 (`if (me.legs > most) me.legs = most;`) runs *after* the `!me.legs` check on line 23, so `planLegs()` sets `me.legs = 0`, switches to `PUSHING`, and returns `true`. Next turn in `warehouse()`, `soko.len[0]` is `0` (not serialized), so `next` is `true`, `me.leg` increments to `1` (`!= me.legs`), `carry()` fails `on(me.slot)`, and `warehouse()` marks fake `WALL`s ahead of crate 0 and loops back to `MEET`.
   - **Why it matters:** On any Sokoban board whose coded map hits 227 bytes, the ants enter a corrupt 0-leg loop that poisons the map with fake walls.
   - **Suggested fix:** Return `false` immediately at the top of `planLegs()` if `most <= 0` (also avoids wasting a full search when zero legs fit).

5. **Premature `done()` (instant loss) on partial maps, and permanent `REST` on already-solved boards**
   - **Locations:** [src/warehouse.hpp:23](file:///Users/chuck/src/ants/src/warehouse.hpp#L23), [src/warehouse.hpp:47](file:///Users/chuck/src/ants/src/warehouse.hpp#L47), [src/warehouse.hpp:76](file:///Users/chuck/src/ants/src/warehouse.hpp#L76), [src/warehouse.hpp:89-96](file:///Users/chuck/src/ants/src/warehouse.hpp#L89-L96)
   - **What is wrong:** (a) When a plan finishes (`me.leg == me.legs`), `warehouse()` calls `done()` if every known `crateNow` tile is on `GOAL`. On a partial map where unseen crate(s) and goal(s) exist behind a visible crate, if the visible crate(s) match visible goal(s) (or an explore push in `solve(..., more=true)` lands a crate on a goal), all four ants call `done()` while unseen crates remain unmoved—immediately failing the task. (b) Conversely, if a plan's final push places the last crate onto a goal that still had one unseen tile (`t == 0`), `home` is `false`; the ants re-explore that tile, meet, and re-run `planLegs()`. Now `solveGroups()` succeeds with `me.legs == 0`, line 23 rejects `!me.legs`, and line 47 sets `soko.job = REST` forever instead of calling `done()`.
   - **Why it matters:** Either fails a solvable partial-map board immediately on premature `done()` or hangs forever on a solved board.
   - **Suggested fix:** Before calling `done()` in `warehouse()`, verify no reachable floor tile touches an unknown tile (or that all reachable floor has no `edge(grid, x, y)` after the move); if a frontier exists, go to `MEET` to explore first. And in `meet()`/`planLegs()`, if `cutGoals(0)` and `solveGroups()` succeed with `me.legs == 0` (and no reachable frontier), call `done()` instead of entering `REST`.

---

#### Medium

6. **`meet()` ignores `nearSoko[i].job` and freezes permanently if no 3×3 open floor exists**
   - **Locations:** [src/warehouse.hpp:35-44](file:///Users/chuck/src/ants/src/warehouse.hpp#L35-L44), [src/warehouse.hpp:54](file:///Users/chuck/src/ants/src/warehouse.hpp#L54)
   - **What is wrong:** (a) `meet()` counts any neighbor with `o.phase == SOKO` toward `agree`, without checking `nearSoko[i].job == MEET`. If teammates are in `PUSHING` or `REST` (where `since` is not serialized and reads as `0`), a late ant in `MEET` sees `agree == 4`, keeps `soko.since == 0`, and if `me.T >= FIFTH` runs `planLegs()` alone. (b) `meet()` only searches for a 3×3 square of reachable floor (`gy`). On a tight board or starting compartment with only 1–2 tile wide corridors, `gy == 0` and every ant returns `wait()` forever without walking toward teammates.
   - **Why it matters:** Causes single-ant desync in `meet()` and complete failure to gather on narrow-corridor boards.
   - **Suggested fix:** Add `nearSoko[i].job == MEET` to the `continue` check at line 41. If no 3×3 patch is found (`!gy`), fall back to the first reachable tile in `seen[][]` in reading order (e.g., track the first `seen[y][x]` during the same `each()` scan, ~25 bytes).

7. **Subgroup search in `solve()` computes `far` with immovable crates removed (`load(false)`)**
   - **Locations:** [src/sokosearch.hpp:111-118](file:///Users/chuck/src/ants/src/sokosearch.hpp#L111-L118), [src/sokosearch.hpp:123](file:///Users/chuck/src/ants/src/sokosearch.hpp#L123)
   - **What is wrong:** When `solveGroups()` calls `solve(..., mine, false)` with `mine != all`, crates outside `mine` are immovable walls during that search, yet `far` is still computed after `load(false)` (all crates removed). Two consequences: (a) if a still crate blocks the only corridor to a goal, `far` reports it reachable, so `solve()` burns up to `MOST_OPENED = 400,000` expansions (multiple seconds in WASM × up to `MOST_TRIES = 40` tries) instead of failing immediately; (b) if an earlier group already placed an identical-shape crate onto goal `g`, `price()` still assigns `0` to the solved crate on any goal and pulls the active crate toward the occupied goal `g`.
   - **Why it matters:** Severe timeout risk and degraded heuristic on unseen multi-group boards with identical crates or blocked corridors.
   - **Suggested fix:** Insert one line before line 113: `for (int o : upTo{crates}) if (!(mine >> o & 1)) put(o, true);`. During the initial grouping call `mine == all` so grouping is unchanged; during subgroup solves, still crates immediately prune dead orders and block occupied goals.

8. **`warehouse()` marks fake `WALL`s ahead of crate `c` on every `me.abort`, even when no push was attempted**
   - **Locations:** [src/warehouse.hpp:85-88](file:///Users/chuck/src/ants/src/warehouse.hpp#L85-L88)
   - **What is wrong:** Any `me.abort`—including `rehearse()` failure, walk desync (`step < 0`), `!asExpected()`, or approach timeout before the crew even reaches crate `c`—triggers the wall-marking loop that writes `WALL` into unknown tiles ahead of `shapes[c]`. (Also lacks an `inside(x, y)` guard if a crate is near the grid edge.)
   - **Why it matters:** Falsely marks unexplored open floor as `WALL`, suppressing `explore()` and `solve(..., more=true)` from ever pushing in that direction again.
   - **Suggested fix:** Only run the failed-push wall marking when the crew was actually in position pushing (`!me.begun` and `me.T > me.last + STUCK`, not on `rehearse()`/`!asExpected()` aborts), and guard `inside(x, y)`.

9. **`tellApart()` has an off-by-one cap at `MAX_CRATES` when any two crates touch or a 10th crate is partial**
   - **Locations:** [src/sokosearch.hpp:31-42](file:///Users/chuck/src/ants/src/sokosearch.hpp#L31-L42)
   - **What is wrong:** `shapes[c]` occupies its slot while `cover(c, most)` appends the replacement squares at `shapes[had .. most - 1]`, and only afterward does `shapes[c] = shapes[--crates]` reclaim the slot. Because `most <= MAX_CRATES`, splitting a patch into `k` squares requires `had + k <= MAX_CRATES` even though the final crate count is `had + k - 1`. With 10 crates where 2 touch (`had = 9`), `most` caps at `10` (only 1 square allowed); with 10 separate crates where 1 is partial (`had = 10`), the loop never runs at all.
   - **Why it matters:** Boards with 10 crates fail `tellApart()` whenever any two touch or one is partially hidden.
   - **Suggested fix:** Copy `shapes[c]` to a local `Shape` and swap the last patch into `c` (`--crates`) before calling `cover()`, restoring on failure—no extra static memory needed.

10. **`cover()` commits to the first 4×4 tiling without checking uniqueness**
    - **Locations:** [src/sokosearch.hpp:11-29](file:///Users/chuck/src/ants/src/sokosearch.hpp#L11-L29)
    - **What is wrong:** Unlike the v2 design ("only if there is one way"), `cover()` returns `true` on the first `i in 0..15` that fits. When fewer than 4 rows/columns of a 4×4 crate are visible with unknown tiles on both sides, `cover()` arbitrarily shifts the square down-right (`i = 0`) and fills those guessed tiles into `grid`.
    - **Why it matters:** On partial maps where a crate is first glimpsed around a corner, an arbitrary shifted 4×4 guess plans pushes against phantom crate edges that fail `asExpected()` or `pushCycle()`.
    - **Suggested fix:** Either require unique placement for a 1-square cover when unknown tiles are filled, or prefer not committing to a full plan when `tellApart()` had to guess ambiguous tiles (pushing to explore first).

---

#### Low

11. **`SOKO` `MEET` with `MAP_FULL` falls into `makeRoom()`, calling `extra()` on a `SOKO` ant**
    - **Locations:** [src/main.cpp:140-144](file:///Users/chuck/src/ants/src/main.cpp#L140-L144), [src/depot.hpp:12](file:///Users/chuck/src/ants/src/depot.hpp#L12), [src/state.hpp:128-129](file:///Users/chuck/src/ants/src/state.hpp#L128-L129)
    - **What is wrong:** If a Sokoban map exceeds 227 bytes while `me.phase == SOKO` (`soko.job == MEET`), ants with `me.id != 0` enter `makeRoom()`, which calls `roomBits()` -> `extra(c, ex)` on a `SOKO` ant and shrinks the map to `WANDER_BITS`, causing a forget/re-merge loop. Also `s.tried` is not serialized in `SOKO`.
    - **Why it matters:** Only affects unsolvable >227-byte Sokoban maps, but mixes `DEPOT` logic into `SOKO`.
    - **Suggested fix:** Guard line 142 with `me.phase == EXPLORE`.

12. **Unused `SokoTables` member and outdated comment in the shared union**
    - **Locations:** [src/shapes.hpp:15-30](file:///Users/chuck/src/ants/src/shapes.hpp#L15-L30)
    - **What is wrong:** `struct SokoTables` and `TABLES = 202200` are never used anywhere in `src/` (only asserted in [tests/unit/units.cpp:277](file:///Users/chuck/src/ants/tests/unit/units.cpp#L277)); Sokoban directly uses the maze struct fields (`solid`, `crateNow`, `shapes`, `spare_`, `tileCrate`, `open_`, `goalTaken`) and `scratch`/grown memory. The comment on lines 15–16 ("so they hold until an ant enters SOKO") is now misleading.
    - **Why it matters:** Wastes ~70 minified bytes and could mislead future Piano/ARC work if someone assumes `sokoTables` is where Sokoban lives.
    - **Suggested fix:** Drop `SokoTables`/`TABLES` (updating the unit test) while keeping the `static union { struct { ... }; };` shell ready for Piano/ARC, and fix the comment.

13. **`nearSoko[24]` allocates 8.4 KiB of unused BSS and is not cleared in `look()`**
    - **Locations:** [src/soko.hpp:29](file:///Users/chuck/src/ants/src/soko.hpp#L29), [src/world.hpp:44-46](file:///Users/chuck/src/ants/src/world.hpp#L44-L46)
    - **What is wrong:** `nearSoko[24]` stores 24 full `Soko` structs (352 bytes each = 8,448 bytes), though only `since` (and `job`, once fixed) is ever read from neighbors. In `look()`, `nx[nears - 1]` is zeroed before decoding, whereas `nearSoko[nears - 1]` is not (safe in fresh-instance WASM, fragile in native harnesses that reuse globals).
    - **Why it matters:** Unnecessary BSS pressure against the 12–13 start-page budget as Piano and ARC are added; latent native-test hazard.
    - **Suggested fix:** Zero `nearSoko[nears - 1]` in `look()`, and optionally shrink `nearSoko` to `{int job, since;}` while decoding legs into a single temporary `Soko` if page headroom gets tight later.

14. **`Node::cost` (`unsigned short`) wrap-around on very deep search paths**
    - **Locations:** [src/sokosearch.hpp:66](file:///Users/chuck/src/ants/src/sokosearch.hpp#L66), [src/sokosearch.hpp:206](file:///Users/chuck/src/ants/src/sokosearch.hpp#L206)
    - **What is wrong:** `n.cost` increments by up to 21 per push (crate switch penalty = 20) and wraps at 65,536 (>3,121 switches).
    - **Why it matters:** Unlikely on typical boards, but could mis-prioritize queue buckets on a pathological search.
    - **Suggested fix:** Clamp `cost` at `65535` (or lower switch penalty if needed).

15. **`legBits(crates)` wastes 1 bit/leg for 2, 4, and 8 crates**
    - **Locations:** [src/soko.hpp:10](file:///Users/chuck/src/ants/src/soko.hpp#L10)
    - **What is wrong:** `42 - __builtin_clz(crates | 1)` computes bits for `crates` rather than `crates - 1` (since crate indices are `0..crates-1`), costing 1 extra bit per leg when `crates` is 2, 4, or 8.
    - **Why it matters:** Tightens the cut-plan threshold by ~10% on 2-, 4-, and 8-crate boards.
    - **Suggested fix:** `42 - __builtin_clz((crates - 1) | 1)` (+2 bytes; `crates >= 1` whenever `PUSHING`).

---

### Generalization Risks

- **Automatic crate grouping (`solveGroups()`):**
  - The dependency rule (touching or shortest lone path crossing another crate's start or goal) is well-structured, and the fallback to whole-board search covers cases where groups couple indirectly.
  - Main risks on unseen boards: (1) Finding 7 (`far` ignores still crates), which can cause `MOST_TRIES = 40` × `MOST_OPENED = 400,000` wall-clock blowups when a still crate blocks a corridor; (2) boards with ≥5 independent groups whose only valid ordering falls after `MOST_TRIES = 40` tries will unnecessarily fall back to whole-board search and OOM/cap out; (3) the grouping rule only checks *one* arbitrary shortest path (`k = 0..3` first match), so if two crates have two symmetric corridors, choosing one corridor may miss or add a coupling—usually harmless due to backtracking, but sensitive to `MOST_TRIES`.
- **Irregular crates & touching goals:**
  - `tellApart()` only splits patches into 4×4 squares (`cover()`), so touching **irregular** crates or partially hidden irregular crates are treated as one merged blob and cannot be solved (known limitation noted in the v2 design).
  - `cutGoals()` stops at the first exact tiling of goal tiles; if touching irregular goals admit two valid tilings and only the second is reachable/solvable, `planLegs()` never backtracks into `cutGoals()`.
- **Partial-map exploration & failed-push wall marking:**
  - High risk until Findings 1, 2, 5, and 8 are fixed: unseen crates coming into view during `PUSHING`, partial crates touching the `me.box` edge, premature `done()`, and blind `solve(..., more=true)` pushes wedging a crate into a dead-end corner (with no reset to recover!).
- **Cut-plan replanning & repeated arrangements:**
  - The current code has **no cycle detection and no alternate weights** (only weight 8). On an unseen board whose map is ~160–210 bytes (leaving room for only ~15–35 legs per round), crate renumbering via `tellApart()` plus greedy weight-8 search can oscillate between two arrangements until turn 20,000, or merge previously solved groups into an unsolvable single group mid-plan.
- **Late 5th ant / ants never reaching `SOKO`:**
  - The late-5th-ant path (`main.cpp:84` + `me.trail` -> `LATE` -> reset) actually works cleanly both before pushing (returns to `EXPLORE` with map intact) and after pushing (all 4 ants have `me.trail == 1` after the first painted push, so switching to `EXPLORE` immediately triggers `tooLate()` -> `LATE` -> joint reset).
  - One narrow edge case: if a 4-ant team on a >4-ant maze never hears of ant 4+, yet *one* ant sees paint 1/2 from another crew (`me.trail = 1`) while the other three have `me.trail = 0`, that ant waits 8 turns instead of 1,000 in `meet()` and desyncs.
  - On a Sokoban board where an ant never reaches `SOKO` (e.g., separated by a crate or trapped in `LOST`), the remaining ants wait indefinitely in `MEET` (expected if unreachable, fatal if caused by a recoverable fault).
- **Missing Step 7 (reset after wrong push/plan):**
  - **Yes, this is a real risk on unseen boards.** Without a Sokoban reset, *any* blind partial-map push that wedges a crate into a dead end, any unrecoverable `rehearse()` failure, or any cut-plan dead end permanently strands the team in `REST`.

---

### Cross-Family Safety

- **Group A mazes (Stage A & Stage B):** Very well isolated.
  - `fields()` in [src/state.hpp:112-128](file:///Users/chuck/src/ants/src/state.hpp#L112-L128) is bit-for-bit identical for all `phase != SOKO`, guarded by `static_assert(MAP_BYTES == 227)`.
  - `gather()` only branches to `SOKO` when `!isMaze()`, and `rehearse()`/`carry()` preserve exact maze behavior when `roam == false` (`me.phase == CREW`).
  - Only subtle touchpoint is `useful()` ([src/world.hpp:205](file:///Users/chuck/src/ants/src/world.hpp#L205)) letting `EXPLORE` ants copy from `SOKO` ants (safe for late 5th ant recovery once `PUSHING` maps are excluded per Finding 1).
- **Piano Movers & ARC headroom:**
  - `Phase` uses all 8 slots (`0..7`), which is fine because `fields()` dispatches on `s.family >= PIANO` first ([src/state.hpp:114](file:///Users/chuck/src/ants/src/state.hpp#L114)), letting Piano and ARC reuse all 3 phase bits freely.
  - The 202 KiB union in [src/shapes.hpp:19-30](file:///Users/chuck/src/ants/src/shapes.hpp#L19-L30) is clean for Piano/ARC to add union members, since `main.cpp:76-80` dispatches before touching any of those tables.
  - Watch static BSS growth: `dance.at[4][1001]` (+7.6 KiB in [src/route.hpp:8](file:///Users/chuck/src/ants/src/route.hpp#L8)) and `nearSoko[24]` (+8.4 KiB in [src/soko.hpp:29](file:///Users/chuck/src/ants/src/soko.hpp#L29)) added ~16 KiB of BSS. Current start pages are still 12 (limit 13), and shrinking `nearSoko` later easily recovers 8.2 KiB if Piano/ARC need a page.

---

### Byte Efficiency and Step 7 Recommendation

Current build: **73,237 minified bytes** (+9,458 vs `d46db38`, **542 bytes** remaining under the 73,779 cap).

**Easy, low-risk byte savings (~330–385 bytes):**
1. **Drop `const` on local variables** in `sokosearch.hpp` (19 uses) and `warehouse.hpp` (8 uses) — [tools/build.py:107](file:///Users/chuck/src/ants/tools/build.py#L107) strips `inline` but keeps `const `, costing 6 bytes each: **~160 bytes**.
2. **Remove unused `SokoTables` / `TABLES`** in [src/shapes.hpp:17-30](file:///Users/chuck/src/ants/src/shapes.hpp#L17-L30) (keep the anonymous `union { struct { ... }; };`): **~70 bytes**.
3. **Collapse the `planLegs()` fallback** in [src/warehouse.hpp:16-21](file:///Users/chuck/src/ants/src/warehouse.hpp#L16-L21) — `solveGroups()` already restores `startX`/`startY`/`me.legs`, so replacing the 5-line retry with `if (found && !solveGroups(all, hx, hy)) found = group[0] != all && solve(x, y, all, false);` saves **~55 bytes**.
4. **Short type aliases (`using u8 = unsigned char; using u16 = unsigned short;`)** for the 11+ occurrences across `soko.hpp`, `sokosearch.hpp`, and `route.hpp` (renamed to 1–2 chars by `build.py`): **~80–100 bytes**.

That lifts headroom from **542 bytes** to **~870–925 bytes**, which easily pays for:
- Fixing Findings 1–9 (~200–280 bytes net), **and**
- **Recommendation: Add a minimal Step 7** (~250–350 bytes):
  1. Allow Sokoban `REST` (when `me.trail == 1`, i.e., crates have moved) and `LOST` ants (when `me.family == SOLIDS`) to join the existing 256-turn reset window in `joinsWindow()` ([src/actions.hpp:69-77](file:///Users/chuck/src/ants/src/actions.hpp#L69-L77))—safe because `SOLIDS` never paints answers, and paint `VOTE` is cleared by the existing double-reset logic.
  2. On a `SOKO` reset in `settle()` ([src/world.hpp:73-93](file:///Users/chuck/src/ants/src/world.hpp#L73-L93)), retain observed `WALL` tiles (clearing `FLOOR`/`CRATE`/`GOAL` to unknown, or keeping `WALL` only) so a reset after a partial-map dead-end push remembers the hidden walls that caused the dead end instead of deterministically repeating the same doomed push.
  3. Optionally vary the search weight by `me.epoch % 3` (`{8, 3, 20}`) in [src/sokosearch.hpp:176](file:///Users/chuck/src/ants/src/sokosearch.hpp#L176) (~25 bytes), giving cut-plan / hard-board recovery on reset nearly for free without storing arrangement hashes.
  4. Run the Step 7 shuffled-start (10 starts × 11 boards), forced-reset, and sanitizer acceptance tests.

---

### Overall Verdict

**Needs another pass.** While the core solver architecture is clean, compact, and well-isolated from Group A mazes, the audit uncovered five High-severity bugs (notably the single-ant `asExpected()` abort -> `LOST` deadlock, `b.number()` heap underflow / loop risk on partial crates touching `me.box`, `cutGoals()` OOB on wide boards, `most == 0` 0-leg corruption, and premature `done()` / solved-board `REST` hang) plus the lack of any Sokoban reset recovery on partial-map dead ends; with ~350+ bytes of easy savings available, both the bug fixes and a minimal Step 7 fit comfortably under the 10,000-byte Sokoban cap.
