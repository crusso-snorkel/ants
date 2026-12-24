### Mode 1: Push-formation slot routing and teammate blocking

**Verdict: Confirmed, with two sharper root causes and one correction on the reset loop.**

- **Even worse oscillation in `SOKO` than described:** In [world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L74-L76), `settle()` resets `me.sync = 0` on a successful `WALK` **only for `me.phase == CREW`**, omitting `me.phase == SOKO`:
  ```cpp
  if (me.phase == CREW) me.sync = 0;
  ```
  Because `s.sync` is still serialized in `ownFields()` ([state.hpp](file:///Users/chuck/src/ants/src/state.hpp#L92)) and zeroed in `planLegs()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L32)), once `slow` (`me.T > me.last`) becomes true in `carry()` ([crew.hpp](file:///Users/chuck/src/ants/src/crew.hpp#L115-L139)):
  ```cpp
  if (slow && (++me.sync == 7 || (me.T - me.last) % 32 == 0)) { me.acks |= 1 << me.slot; me.sync = 0; }
  ```
  `++me.sync == 7` fires **every 7 turns unconditionally**, even while the fourth ant is actively walking a detour! And even if `me.sync` were reset on walking, the second clause `(me.T - me.last) % 32 == 0` still forcibly marks `me.slot` as taken every 32 turns—so any detour longer than 7 turns (or 32 turns after fixing `me.sync`) is aborted: the ant marks the *free* slot in `me.acks`, flips to an occupied slot, walks back until `inView` sees the seated teammates (`crew.hpp:129`), flips back to the free slot, and repeats until timeout (`tooLong` at `me.last + 256`, [crew.hpp](file:///Users/chuck/src/ants/src/crew.hpp#L85)).
- **Why the 3 seated ants do not shift:**
  1. `planLegs()` assigns initial slots arbitrarily (`me.slot = me.id`, [warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L33)) rather than via `assignSlots()`, making wrong-end approaches likely.
  2. In `carry()` ([crew.hpp](file:///Users/chuck/src/ants/src/crew.hpp#L116-L125)), seated ants only shift toward *earlier* (deeper) ranks in `me.fill` (`if (i == here) break;`), and only if the target slot is `inView` and `dist[y][x] < 5`. If the 3 seated ants occupy ranks `r = 0, 1, 2` and rank `r = 3` is free while the fourth ant approaches from the `r = 0` end, none of the 3 seated ants ever shift toward `r = 3`.
  3. On `me.T == me.last + 1` ([crew.hpp](file:///Users/chuck/src/ants/src/crew.hpp#L116)), the unseated ant is also forced back onto `me.fill >> 6 & 3` (`r = 3`).
- **Correction on the reset loop:** A push timeout does **not** immediately trigger a reset. In `warehouse()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L111-L133)), `giveUp()` sets `me.abort = 1`, which exits `PUSHING` into `soko.job = MEET` (with `me.trail = 1`, so the next wait is 8 turns). Because no crate moved and `me.epoch` did not change, `planLegs()` produces the **exact same plan** up to `MOST_PLANS = 24` times ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L6-L18)) before returning `false` and entering `REST` to trigger a joint reset (which can then repeat across epochs). (Bonus side effect: during those timeouts, a seated ant at slot 0 cannot see empty slot 3, keeping `tooLong == true` and painting phantom walls—see Outlier #3.)

**Cleanest low-byte fix (~+50 to +60 minified bytes, 0 extra pages):**
1. In [world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L76): reset `me.sync` in `SOKO` too:
   ```cpp
   if (me.phase == CREW || me.phase == SOKO) me.sync = 0;
   ```
   (~+10 bytes)
2. In [crew.hpp](file:///Users/chuck/src/ants/src/crew.hpp#L131): do not forcibly abandon `me.slot` on the periodic timer if the other 3 slots are already known taken (`(me.acks & 15) != (15 ^ 1 << me.slot)`), and/or lengthen `32` to `128` for `SOKO` so a long detour completes before `tooLong` (`me.last + 256`):
   ```cpp
   if (slow && (++me.sync == 7 || (me.T - me.last) % (me.phase == SOKO ? 128 : 32) == 0) && (me.acks & 15) != (15 ^ 1 << me.slot)) { me.acks |= 1 << me.slot; me.sync = 0; }
   ```
   (~+20 bytes)
3. In [crew.hpp](file:///Users/chuck/src/ants/src/crew.hpp#L117-L119): if still unseated halfway to timeout (`me.phase == SOKO && me.T > me.last + 128 && (me.fill >> 8)`—gated on `me.fill >> 8` so 1-ended dead ends keep shifting inward), reverse the seated shift scan order (`3 - r` instead of `r`) so the 3 seated ants slide toward the free slot and open the blocked end for the fourth ant (~+25 bytes).

**What it could break:**
- Gating parts (2) and (3) on `me.phase == SOKO` guarantees **zero change** to maze turn counts.
- Within `SOKO`, if a 4th ant is genuinely nearing `r = 3` right at `me.last + 128`, the seated shift reversal could occupy `r = 3` and force it to walk 3–4 tiles to `r = 0` (leaving 128 turns before `tooLong`, which is ample). Skipping the forced flip when `count(me.acks & 15) == 3` assumes the 3 recorded slots are still occupied; if one of them vacated out of view, `++me.sync == 7` wouldn't flip—so keep `++me.sync == 7` active even when 3 bits are set, and guard only the periodic timer (or clear `me.acks` only on `++me.sync == 7`).

---

### Mode 2: Narrow-corridor rendezvous, timer, and vote deadlock

**Verdict: Confirmed, with exact off-by-one refinement on how the split vote occurs.**

- **Root cause in `meet()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L48-L76)):**
  1. `meet()` requires a full **3×3** block of `seen` floor tiles (`for (int i = 0; all && i < 9; i++) all = seen[y + i / 3][x + i % 3];`). If no 3×3 exists in the crew's reachable area (whether *after* a crate moves or right at the start), `gy` stays `0`, and line 75 (`if (!gy || (me.x == gx && me.y == gy)) return wait();`) freezes every ant in place.
  2. When the 4 ants stand in a 1-wide line `A0 - A1 - A2 - A3` (e.g., right after finishing a push leg), `A0` and `A3` are 3 tiles apart—outside each other's 5×5 sensing window (`±2`).
  3. Every turn `T`, end ants `A0, A3` get `agree == 3 != 4` and set `soko.since = T` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L64)). Middle ants `A1, A2` get `agree == 4`, read `A0`/`A3`'s **start-of-turn snapshot** (`shown`, from end of turn `T - 1`, [world.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/world.js#L162-L185)), and copy `soko.since = T - 1` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L61)). Thus `me.T - soko.since` never reaches `8` (or `FIFTH = 1000`).
- **Exact vote-deadlock mechanism in `joinsWindow()` ([actions.hpp](file:///Users/chuck/src/ants/src/actions.hpp#L80)) + [main.cpp](file:///Users/chuck/src/ants/src/main.cpp#L105-L110):**
  ```cpp
  if (me.phase == SOKO) return me.family == SOLIDS && (soko.job == REST || (!soko.job && (me.T - soko.since < 3 || me.T - soko.since > FIFTH + 200) && me.T - me.last > (me.trail || me.epoch ? 700 : 1200)) || (soko.job == SOLVED && me.T - me.last > 600));
  ```
  Because `joinsWindow()` runs **before** `meet()` (`gather()`) in `step()` ([main.cpp](file:///Users/chuck/src/ants/src/main.cpp#L105-L162)), after `me.T++`:
  - **Paint turn (`T = 256k - 1`):** End ants have `soko.since = T - 1` (`diff = 1 < 3`), middle ants have `soko.since = T - 2` (`diff = 2 < 3`). **All four** actually pass `< 3`, return `takeWindow()` (`paint(VOTE)`), and therefore **skip `meet()` on turn `T`**.
  - **Reset turn (`T + 1 = 256k`):** Because `meet()` was skipped on the paint turn, `soko.since` did not advance:
    - End ants now have `me.T - soko.since = (T + 1) - (T - 1) = 2 < 3` → call **`reset()`**.
    - Middle ants now have `me.T - soko.since = (T + 1) - (T - 2) = 3` → **`3 < 3` is `false`!** They fall through to `meet()` and call **`wait()`**.
  - Joint `reset()` fails (`actions.every(act => act.type === 'reset')`, [world.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/world.js#L176)). On `T + 2`, the end ants see `foot == VOTE`, set `unsure = true` ([world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L81)), and call `reset()` alone again while the middles wait; on `T + 3` the cycle resumes identically at every subsequent 256-turn window until turn 20,000.

**Cleanest low-byte fix (~+20 to +28 minified bytes total, 0 extra pages):**
1. **Fix the split vote (0 bytes!):** In [actions.hpp](file:///Users/chuck/src/ants/src/actions.hpp#L80), change `me.T - soko.since < 3` to `me.T - soko.since < 5` (handles up to 2 hops of snapshot lag plus the skipped paint turn, while staying below the 8-turn post-push planning wait).
2. **Avoid needing a reset when a 2×2, L-bend, or T-junction exists (~+20 to +28 bytes):** In [warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L48-L53), instead of requiring all 9 tiles of a 3×3, pick the first `seen[y][x]` center maximizing the count of `seen` tiles in its 3×3 (stopping at 9, requiring `best >= 4`):
   ```cpp
   int best = 3;
   each([&](int x, int y) {
     if (best == 9 || !seen[y][x]) return;
     int n = 0;
     for (int i : upTo{9}) n += seen[y - 1 + i / 3][x - 1 + i % 3];
     if (n > best) { best = n; gx = x; gy = y; }
   });
   ```
   (Safe in-bounds because `seen[y][x]` implies `3 <= x, y < S - 3`.) On line 75, change `(me.x == gx && me.y == gy)` to `(best == 9 && me.x == gx && me.y == gy)` so the center ant does not plug a 1-wide L/T junction while `agree < 4`.

**What it could break:**
- Boards with a 3×3 open area pick the exact same `(gx, gy)` in the exact same reading order (no behavior change).
- Raising `< 3` to `< 5` adds a 2-turn window where a team that already waited >700 (or >1200) turns since `me.last` and *just* reached `agree == 4` within 4 turns of a multiple of 256 could trigger an unnecessary reset instead of finishing its 8-turn wait (harmless recovery, costs turns).
- In a **strictly straight 1-wide corridor** with no bend or 2×2 anywhere (`best == 3`), `agree == 4` is geometrically impossible (4 ants in a line always have diameter ≥ 3 > 2), so fix (2) still leaves `gy == 0`, and fix (1) ensures they cleanly reset rather than hanging until turn 20,000.

---

### Mode 3: Irregular-crate push stands, reachability, and fallback search exhaustion

**Verdict: Confirmed—and the stand-model defect is even more severe on enclosed-hole and concave crates than described.**

- **Engine push rules ([solids.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/solids.js#L43-L68)):** A crate moves in direction `(dx, dy)` whenever **any 4 ants** stand on distinct tiles `(u, v)` with `!s.has(u, v) && s.has(u + dx, v + dy) && !s.has(u - dx, v - dy)` and push `(dx, dy)`, and the crate's shifted tiles are free of walls, other crates, and ants. There is **no contiguity requirement** and **no 4-group cap**.
- **Exact root causes in `findStands()` ([shapes.hpp](file:///Users/chuck/src/ants/src/shapes.hpp#L32-L47)):**
  1. **Interleaving interior-hole and concavity tiles into every contiguous stand:** The loop
     ```cpp
     for (int a = -1; a <= REACH; a++) for (int b = -1; b <= REACH; b++) {
       int u = DX[d] ? b : a, v = DX[d] ? a : b;
       if (s.has(u, v) || !s.has(u + DX[d], v + DY[d]) || s.has(u - DX[d], v - DY[d])) continue;
       if (n < MOST_TILES) { px[n] = u; py[n++] = v; }
     }
     ```
     collects every valid push tile at column/row `a` across *all* depths `b` before advancing `a`. On a hollow shape with an enclosed hole (e.g., a 6×6 frame with a 4×4 hole), `px[], py[]` alternates `[ext, ext, HOLE, ext, HOLE, ext, HOLE, ext, HOLE, ext]`. **Every contiguous 4-tuple `[first..first+3]` contains at least one unreachable interior hole tile**, making the crate completely unpushable! The same interleaving occurs on C/U/arch shapes with overhangs (especially when a nested crate sits in the concavity and blocks the inner push tiles).
     - If the hole interior is unseen (`grid == 0`), `places(c, x, y, d, g, open_)` fails even in reverse-reachability ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L239-L242)), setting `far = DEAD` so grouping (`guess() >= DEAD`, [sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L266)) immediately returns `false`.
     - Even if the hole interior *was* seen as `FLOOR` (so `open_` is `true` and `far` succeeds), the forward search's `area()` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L313-L322)) cannot enter the enclosed hole, so **zero** forward pushes are legal for that crate.
  2. **Endpoint drop when `n >= 8`:** Line 43 computes:
     ```cpp
     int first = groups == n - 3 ? ((n - 4) / 2 + g) % groups : ((n - 4) * (2 * ((g + 1) % STANDS) + 1)) / (2 * STANDS);
     ```
     For `STANDS = 4` and `n = 8`, `first ∈ {1, 2, 3, 0}` (drops the far end `first = 4`); for `n = 12`, `first ∈ {3, 5, 7, 1}` (**drops both ends `0` and `8`**). Any wide/irregular crate whose only unblocked stand is at an end fails `places()`.
  3. **No non-contiguous 4-subsets:** Because `s.slot[side][g]` stores only up to `STANDS = 4` contiguous 4-tuples, a single wall, pillar, or nested crate blocking the middle of a 5-tile face (where `{0, 1, 3, 4}` is a legal engine push) makes all stored stands invalid.
- **Exact root cause of fallback search exhaustion ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L17-L27), [sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L190-L210), [L250-L251](file:///Users/chuck/src/ants/src/sokosearch.hpp#L250-L251)):**
  - When single-crate `solveGroups` fails and grouping/reverse-reachability `solve(x, y, all, false)` returns `false`, `planLegs()` unconditionally falls back to:
    ```cpp
    if (!plan() && !(with(1) && solve(x, y, all, true))) return false;
    ```
  - `solve(x, y, all, true)` runs **even when there are zero unknown tiles on the map** (so `edge(grid, ...)` can never trigger). With `more == true`, `guess()` returns constant `1` (unguided BFS over **all crates jointly**), exhausts `scratch` (196 KiB), restarts in grown memory via `larger()` up to `HEAP = 14 MiB` (`need()`, `sokosearch.hpp:190-198`), and burns `MOST_OPENED >> (me.epoch / 2)` expansions (400,000 on epochs 0–1, 200,000 on epochs 2–3, etc.)—**executed independently by all 4 ants on the same turn**.
  - `planLegs()` returns `false` → `soko.job = REST` → joint reset → `me.epoch++` (wrapping `15 → 8` in [world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L106)) → repeats across resets without moving a crate.

**Cleanest low-byte fix (~+160 to +200 minified bytes, 0 extra static pages):**
1. **Exterior filter + outermost-first ordering + endpoint fix in `findStands()` ([shapes.hpp](file:///Users/chuck/src/ants/src/shapes.hpp#L32-L47)):**
   - Flood-fill a local `bool ext[REACH + 2][REACH + 2] = {}` (676 bytes on stack, 0 static pages) from `(0, 0)` (representing `(-1, -1)`) over `!s.has(x - 1, y - 1)`. Skip any `(u, v)` with `!ext[v + 1][u + 1]` to strip all enclosed-hole tiles.
   - Scan `b` in two passes (or outermost `b` per `a` first—direction-aware: `-1 → REACH` for `d ∈ {E, S}`, `REACH → -1` for `d ∈ {W, N}`—then recessed `b` in pass 2) so exterior face tiles stay contiguous instead of interleaving with overhang/concavity tiles.
   - Replace the `n >= 8` branch of `first` with `(n - 4) * ((g + 1) % STANDS) / (STANDS - 1)` (**-4 bytes**), which always includes both ends (`0` and `n - 4`) plus two interior stands (`g = 0` still balanced).
   - *(Note: Supporting arbitrary non-contiguous 4-subsets around mid-face pillars would require either a dynamic stand mode reconstructed in `warehouse()`/`rehearse()` or widening the 2-bit stand group `g`, costing ~180–250 more bytes; if `n == 5`, filling unused `g = 2` with `{0, 1, 3, 4}` is a cheap ~25-byte bonus.)*
2. **Guard and cap the `more == true` fallback ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L27)):**
   - Compute `bool anyEdge = false; each([&](int u, int v) { anyEdge |= floorAt(u, v) && edge(grid, u, v); });` and only run `solve(x, y, all, true)` when `anyEdge` is true, with a smaller budget share like `with(4)` (~+40 bytes).

**What it could break:**
- For `n <= 7` with no holes/overhangs, `findStands()` produces the exact same stands (zero change to all 4×4 square boards and simple irregular crates).
- On a hypothetical board where an ant *starts inside* an enclosed hole and must push from inside it, `!ext` would forbid that interior stand.
- `anyEdge` is 100% sound (any unknown tile reachable by moving crates must border some known `floorAt` tile, which includes crate tiles). Capping `more == true` at `with(4)` (100k expansions on epochs 0–1) could fail only if uncovering the very first fog tile requires >100k joint-crate BFS expansions.

---

### Other outliers (ranked by severity and likelihood)

1. **Premature `done()` (instant task & streak failure) when a crate on a goal seals an unseen room** — *Severity: Critical (1-shot loss) | Likelihood: Medium–High on fog-of-war / `*` boards*
   - **Root cause:** `allHome()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L41-L44)) returns `true` whenever every *seen* `CRATE` or `GOAL` tile has both bits set. In `meet()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L66)), `if (allHome())` sets `soko.job = SOLVED` without checking for unseen tiles behind crates. In `warehouse()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L133)), `search(me.x, me.y, freeFloor, edge) < 0` stops at crates (`freeFloor` excludes `CRATE`). If crate 0 starts on (or is pushed onto) goal 0 and seals off an unseen room containing crate 1 and goal 1, all 4 ants immediately call `done()` and fail the task. (Secondary risk: if touching goals of two distinct shapes are covered by the wrong shape tiling, `allHome()` returns `true` while [solids.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/solids.js#L86) requires exact `(u, v, signature)` matching.)
   - **Low-byte fix (~+30 bytes, shared with Mode 3's `anyEdge`):** Gate `SOLVED` on `!anyEdge` (where `anyEdge` checks `floorAt(x, y) && edge(grid, x, y)` across the grid, excluding known 5×5+ solid crate interiors if needed) in both `meet()` and `warehouse()`.

2. **Mid-plan `!asExpected()` skips `REST`, corrupts `grid`, and splits only the observing ant into `LOST`** — *Severity: High | Likelihood: Medium–High on partial maps / mis-cut touching or composite crates*
   - **Root cause:** In `warehouse()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L110-L133)), `const bool wrong = me.leg == me.legs && !known;` ([line 129](file:///Users/chuck/src/ants/src/warehouse.hpp#L129)) is `false` whenever `me.leg < me.legs`. If a crate turns out to be a different shape (e.g., stage 0 split a 4×8 crate into two 4×4 squares on an even epoch, [sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L170)), `!known` aborts to `MEET` with `grid` updated from the wrong `crateNow`—leaving phantom `CRATE` bits on now-empty floor. Next turn, `observe()` ([world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L204): `if (startCrate(x, y) && now == FLOOR && !isMaze()) me.errors = 1;`) fires **before** `mark()`'s Sokoban branch, sending only the ant that saw the empty tile into `LOST` ([main.cpp](file:///Users/chuck/src/ants/src/main.cpp#L138)). Meanwhile, even when `wrong` *is* true on the last leg, only the ant seeing `!known` sets `soko.job = REST`; teammates seeing `nearSoko[i].job != PUSHING` have `known == true`, set `soko.job = MEET`, never adopt `REST` from a `REST` neighbor, and wait 700 turns before voting.
   - **Low-byte fix (~+25 bytes):** Change line 129 to `const bool wrong = !known || sawRest;` (recording `sawRest |= nearSoko[i].job == REST;` in line 110) and in `meet()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L55)) propagate `if (nearSoko[i].job == REST) soko.job = REST;`.

3. **Phantom `WALL` corruption on `tooLong` when slot 0 cannot see empty slot 3** — *Severity: High | Likelihood: High whenever leg 0 times out on a partial map*
   - **Root cause:** In `warehouse()` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L115-L120)):
     ```cpp
     for (auto &q : shapes[c].group(stand)) if (const int x = me.cx + q[0], y = me.cy + q[1]; inView(x, y) && !antAt(x, y)) tooLong = false;
     ...
     for (int i : upTo{tooLong * shapes[c].n}) { ... if (!grid[y][x] && !crateNow[y][x]) grid[y][x] = WALL; }
     ```
     On any 4-wide straight stand, slot 0 and slot 3 are 3 tiles apart (`!inView`). If the 4th ant fails to reach slot 3 and `tooLong` fires, the ant at slot 0 keeps `tooLong == true` and writes `WALL` onto all unknown tiles ahead of the crate. Worse, `updateMap()` merges those bogus walls into teammates' maps, and an even-to-odd reset preserves all `WALL`s ([world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L91)), permanently blocking real floor until an ant walks within 2 tiles of it.
   - **Low-byte fix (~+35 bytes):** Propagate seated-slot bits via `me.acks` (already serialized as 4 bits in `sokoExtra`, [soko.hpp](file:///Users/chuck/src/ants/src/soko.hpp#L24)) across `PUSHING` neighbors once `here >= 0` (or when `!first`), and require `tooLong && allSeated` before writing `WALL`.

4. **`rehearse(..., roam = true)` fails tight leg transitions and is never checked by `solve()`** — *Severity: High | Likelihood: Medium–High on narrow corridors / irregular crates*
   - **Root cause:** `solve()` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L333-L349)) only checks connectivity (`area()`), never whether 4 ants can actually execute the walk between leg `k-1` and leg `k`. At runtime, `carry()` ([crew.hpp](file:///Users/chuck/src/ants/src/crew.hpp#L89)) always calls `rehearse(..., me.phase == SOKO)` with `roam = true`. In `roam = true` ([route.hpp](file:///Users/chuck/src/ants/src/route.hpp#L27-L30), [L62-L75](file:///Users/chuck/src/ants/src/route.hpp#L62-L75)), `clear` treats all unplanned `start[j]` and filled `target[j]` as permanent walls and never allows mid-path waits or 1-tile sidesteps—so overlapping stands (e.g., an ant on `start[i] == target[k]` blocking a 1-wide doorway, or head-on crossings) fail both `stay = false` and `stay = true`. Failure aborts the whole plan back to `MEET` (wasting a round trip and burning `MOST_PLANS = 24`), even though `route.hpp` already has a full 32×32 space-time BFS (`roam = false`, [route.hpp](file:///Users/chuck/src/ants/src/route.hpp#L76-L102))!
   - **Low-byte fix (~+15 bytes):** In [crew.hpp](file:///Users/chuck/src/ants/src/crew.hpp#L89), try local space-time BFS first and fall back to `roam = true` only if it fails:
     ```cpp
     if (!rehearse(s, me.cx, me.cy, from, s.group(stand), false) && (me.phase != SOKO || !rehearse(s, me.cx, me.cy, from, s.group(stand), true))) return giveUp();
     ```

5. **`guess()` bitmask DP wastes up to ~100× CPU on 7–11 distinct-shape crates (timeout risk)** — *Severity: High | Likelihood: Medium–High on large irregular-crate boards*
   - **Root cause:** In `solve()` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L250-L258)), `best[z + 1]` and `least` are initialized to `1 << 20` (`1,048,576`) while `DEAD` is `65535`. Whenever `kind[who[i]] != kind[g]`, `price()` returns `DEAD`, which satisfies `v < best[z | 1 << g]`, polluting `best[]` and forcing the loop to expand **all `2^crates` dead subsets** on every single generated push—even when every crate has a unique shape (only `crates` valid subsets!). At 10–11 crates this is ~10,000–22,000 iterations per child state (board 34 with 6 crates already takes 12 s in the engine).
   - **Low-byte fix (~-6 bytes, strictly shorter!):** Replace both `1 << 20` literals in `guess()` with `DEAD`. Since callers already reject `guess() >= DEAD` (`sokosearch.hpp:266, 347`), this is semantically identical for all solvable states and prunes all invalid shape-goal subsets immediately.

6. **Queue bucket saturation (`QUEUES = 4096`) turns `epoch % 3 == 1` into blind LIFO DFS** — *Severity: Medium–High | Likelihood: Medium on 40×40–50×50 boards with 6–11 crates*
   - **Root cause:** In `add()` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L298-L303)), `q = (cost + "\10\24\3"[me.epoch % 3] * worth) / 4`, clamped to `QUEUES - 1 = 4095`. On `epoch % 3 == 1`, weight is `20` (`5 * worth`), so any board whose initial total push distance `worth >= 820` (e.g., 7 crates averaging 120 pushes) clamps every initial state into bucket `4095`. Because `queue[q]` is a LIFO stack (`n.next = queue[q]; queue[q] = states`), search degrades into unguided depth-first search and blows `budget`.
   - **Low-byte fix (~+4 bytes):** Divide by `8` (or `>> 3`) when `q` would overflow, or scale `(cost + w * worth) >> 3` (with `w` in `{16, 40, 6}`? Better: keep `(cost + w * worth) / 4` and use `QUEUES = 8192` if heap headroom allows—`4 * 8192 = 32 KiB`, still fits `scratch`—or change `/ 4` to `/ 8` with `"\20\50\6"`? Actually `/ 8` with `"\20\50\6"` gives identical weights; to double bucket range up to `worth = 1638`, simply use `(cost + "\4\12\1"[me.epoch % 3] * worth) / 2` or `/ 4` with `QUEUES = 8192`, ~0 bytes).

7. **`solveGroups()` lacks failed-mask memoization, hitting `MOST_TRIES = 300` on 6+ independent groups** — *Severity: Medium–High | Likelihood: Medium on many-crate boards*
   - **Root cause:** Unlike `Order::go` ([order.hpp](file:///Users/chuck/src/ants/src/order.hpp#L51)), `solveGroups()` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L375-L386)) does not memoize failed `left` masks. With 7 independent single-crate groups where group 6 must move before group 5, `solveGroups()` tries `5! = 120` permutations of groups `0..4`, hits `MOST_TRIES = 300`, and never tries moving group 6 earlier—falling back to an expensive all-crate search that may exhaust memory/budget.
   - **Low-byte fix (~+45 bytes):** Keep a small local/static `bool dead[1 << MAX_CRATES]` (2 KiB on stack, cleared per top-level call—or keyed by `(left, area_min)` hash in a 256-entry stack array so different crew components aren't falsely merged) and skip already-failed `left` masks.

8. **Touching irregular crates + touching goals: `addPairs()` tie-break bug, `SMALLEST = 8`, and 3+ clusters** — *Severity: Medium–High | Likelihood: Medium (already hits 2/64 synthetic tests per `STATUS.md`)*
   - **Root cause:**
     1. In `addPairs()` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L110-L118)), `for (int j : upTo{i}) for (int turn : upTo{1 + (s.n < t.n)})` only runs `turn = 0` (`steps[i]` before `steps[j]`) when `s.n == t.n`, never trying `steps[j]` first; when tiles can map via either translation, one order disconnects the halves while the reverse keeps both connected.
     2. `SMALLEST = 8` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L15), [L22](file:///Users/chuck/src/ants/src/sokosearch.hpp#L22)) excludes crates with 4–7 tiles (e.g., 1×4, 2×2, 2×3, 5–7-tile polyominoes) from `parts().form[]` and `addPairs()`, so touching small crates cannot be cut even when their goals are isolated.
     3. `addPairs()` only splits clusters of 2 touching crates; 3+ touching irregular crates with touching goals cannot be separated.
   - **Low-byte fix (-9 bytes!):** Change `1 + (s.n < t.n)` to `2` in `addPairs()` (actually saves 9 bytes). Lowering `SMALLEST` to `4` (0 bytes) allows small touching crates, though test `looks = 200` on large clusters so tiny shapes don't eat `split()`'s search budget.

9. **Premature joint reset during long post-push fog-of-war exploration** — *Severity: Medium | Likelihood: Low–Medium on large fog-of-war boards*
   - **Root cause:** After a plan finishes, `warehouse()` sets `me.trail = 1; soko.since = me.last = me.T; soko.job = MEET;` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L130-L133)). While exploring newly uncovered rooms in `me.phase == SOKO`, `settle()` does **not** refresh `me.last` ([world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L75) checks `me.phase == EXPLORE`). If exploring a large newly exposed wing plus walking to `(gx, gy)` takes >700 turns, as soon as the ants finish exploring and enter `meet()` with `agree < 4`, `me.T - soko.since == 1 < 3` and `me.T - me.last > 700` ([actions.hpp](file:///Users/chuck/src/ants/src/actions.hpp#L80)), causing all 4 to reset and discard all solved progress.
   - **Low-byte fix (~+12 bytes):** Refresh `me.last = me.T` when `changed` is true in `updateMap()` (only actual map discovery extends the timer, so stalled ants still time out).

10. **`unseen()` misclassifies seen empty goal tiles inside >=5×5 goal pads on odd epochs; conflict detection disabled for `epoch > 0`** — *Severity: Medium | Likelihood: Low–Medium on odd epochs with large/touching goal pads*
    - **Root cause:** `unseen(x, y)` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L61-L65)) checks `grid[y - 2 + i/5][x - 2 + i%5] != FLOOR` (exact `== 1`). Any tile inside a large goal region surrounded within 5×5 only by `FLOOR | GOAL` (`9 != 1`) and `WALL` tests `unseen == true` even after an ant walks directly over it, letting `split()` place phantom crates over empty goal tiles on odd epochs. Separately, `mark()` ([world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L193-L198)) returns early whenever `me.epoch && me.roster == 15`, silently OR-ing `CRATE`/`GOAL` bits and suppressing `me.errors = 1` for all `epoch > 0` Sokoban turns (so a real position/frame desync on `epoch > 0` won't self-detect).
    - **Low-byte fix (~+8 bytes):** Not trivially distinguishable without a "seen this epoch" bit (or avoiding keeping `GOAL` on odd epochs only when `unseen` matters), though testing `!(grid[...] & FLOOR)` isn't enough since kept goals have `FLOOR | GOAL`; storing kept goals as `GOAL` only (without `FLOOR`, i.e., `t & GOAL ? GOAL : 0` in [world.hpp](file:///Users/chuck/src/ants/src/world.hpp#L91)) would cleanly distinguish unseen kept goals (`GOAL`) from visited goals (`FLOOR | GOAL`)—at the cost of updating `codec.hpp` / `mark()`, so likely not worth the bytes unless large goal pads appear.

11. **Map-size cliff at 225–227 bytes and `makeRoom()` asymmetry on `MAP_FULL`** — *Severity: Low–Medium | Likelihood: Low (only very ragged/large maps near 227 bytes)*
    - **Root cause:** `EXPLORE` allows maps up to `MAP_BYTES = 227` bytes ([state.hpp](file:///Users/chuck/src/ants/src/state.hpp#L206)), but `planLegs()` computes `most = (CAPACITY - SOKO_BITS - 8 * me.size) / legBits(crates)` ([warehouse.hpp](file:///Users/chuck/src/ants/src/warehouse.hpp#L11)): `CAPACITY - SOKO_BITS = 1809` bits = `226.125` bytes. At `me.size == 226` or `227`, `most == 0`, yet `planLegs()` runs the full multi-crate search (× 4 ants) before truncating `me.legs` to `0` and failing! Also, if a Sokoban map overflows 227 bytes during `EXPLORE`, [main.cpp](file:///Users/chuck/src/ants/src/main.cpp#L141) lets ants 1–3 clip their maps via `makeRoom()` while ant 0 sets `MAP_FULL` and waits `SLOW = 4000` turns ([actions.hpp](file:///Users/chuck/src/ants/src/actions.hpp#L81)) before resetting.
    - **Low-byte fix (~+10 bytes):** Add `if (most <= 0) return false;` at the top of `planLegs()` before running `plan()`/`solve()`.

12. **Hard shape/crate/disconnect limits (`MAX_CRATES = 11`, `REACH = 24`, `MOST_TILES = 100`, final-push area split)** — *Severity: Low–Medium | Likelihood: Low*
    - **Root cause:** `findCrates()` ([shapes.hpp](file:///Users/chuck/src/ants/src/shapes.hpp#L56), [L73](file:///Users/chuck/src/ants/src/shapes.hpp#L73)) fails if `crates > 11` or an individual crate/goal exceeds `24` tiles across or `100` tiles. Additionally, `solve()` ([sokosearch.hpp](file:///Users/chuck/src/ants/src/sokosearch.hpp#L347)) enforces `places(c, nowX[c], nowY[c], d, g, seen)` (all 4 ants in one connected component after the push) even when `v == 0` (final winning push, where ants can call `done()` from disconnected areas without meeting).
    - **Low-byte fix (~+8 bytes for the final-push check):** In `sokosearch.hpp:347`, allow `!v || places(c, nowX[c], nowY[c], d, g, seen)` when `!more`. (Raising `MAX_CRATES` or `REACH` would exceed the 12-page static memory cap due to `Shape` and `best[1 << MAX_CRATES]`.)
