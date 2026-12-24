# Sokoban solver review

All three failure modes are possible in the current source. **Mode 2 has a particularly clear timing bug. Mode 3 has a demonstrable discrepancy between the engine's push rules and the solver's stand enumeration.** Mode 1 already has several countermeasures, but two of them can interfere with each other.

I reviewed the source, the bundled engine's movement and completion rules, and the relevant unit tests. I confirmed that `build/program.cpp` is 71,544 bytes. This was entirely read-only. The byte estimates below are approximate **minified source bytes**. I did not rebuild or run the compiled solver, so the proposed fixes and their start-page counts remain unverified.

## Mode 1: Push-formation slot routing and teammate blocking

**Confirmed, with some important qualifications.**

The solver already attempts to deal with blocked formations. The problem is that its recovery logic can interrupt a perfectly good detour.

### Root cause

The first formation of a Sokoban plan uses a different algorithm from subsequent formations.

- [`warehouse.hpp:30–36`](src/warehouse.hpp#L30), `planLegs()` initially assigns `me.slot = me.id` and calculates a common filling order using `fillOrder()`.
- [`route.hpp:118–155`](src/route.hpp#L118), `fillOrder()` works backwards from ant 0's location, determining which slots should be filled deepest first.
- [`warehouse.hpp:110–113`](src/warehouse.hpp#L110) passes `first = !me.leg && !me.pushed` to `carry()`. Only this initial approach uses the opportunistic slot-selection algorithm. Subsequent changes use `rehearse()`.

The problematic behavior is in [`crew.hpp:103–141`](src/crew.hpp#L103), `carry()`.

**1. Seated ants have limited willingness to shuffle.**

Lines 117–125 allow an ant already on a slot to move to an earlier slot in the filling order, provided that the destination is visible, free, and reachable in fewer than five steps.

The loop stops at its own slot.

```cpp
if (i == here) break;
```

Consequently, if the empty slot is in the wrong direction relative to the predetermined filling order, nobody moves into it. A valid shuffle in the opposite direction is unavailable.

**2. The approaching ant can blacklist a slot while making progress.**

The decisive condition is [`crew.hpp:131`](src/crew.hpp#L131).

```cpp
if (slow && (++me.sync == 7 || (me.T - me.last) % 32 == 0)) {
    me.acks |= 1 << me.slot;
    me.sync = 0;
}
```

The comment says this is intended for an ant walking in circles. However, the counter advances regardless of whether the ant is making progress.

In [`world.hpp:73–76`](src/world.hpp#L73), `settle()` resets `me.sync` after a successful walk only for `CREW`.

```cpp
if (me.phase == CREW) me.sync = 0;
```

Sokoban uses `SOKO`. Furthermore, the normal synchronization update in [`main.cpp:159`](src/main.cpp#L159) is bypassed during `PUSHING` by the early return at line 86.

Thus, once `slow` is true, a Sokoban ant can blacklist its destination after seven successful walking steps.

**3. The routing algorithm can already find the long detour.**

[`actions.hpp:52–62`](src/actions.hpp#L52), `walkTo()`, with `queue=true`, preferentially searches for a path avoiding other assigned slots. It can also route around visible ants or queue if necessary.

The problem is that the destination can change before this route finishes.

I checked this interaction in a small in-memory model of the routing and retargeting conditions, with three occupied slots on an 80-tile loop. The approaching ant changed targets 26 times in 256 turns without arriving. With successful walks resetting the counter and periodic retargeting disabled, it completed the 76-step detour. This was an isolated logic check, not an engine replay.

### Why it repeats

The first formation times out at `me.last + 4 * STUCK`, where `STUCK = 64`, and `me.last` initially includes twice the estimated approach distance.

See [`crew.hpp:6,85–86`](src/crew.hpp#L85) and [`warehouse.hpp:36`](src/warehouse.hpp#L36).

After an abort, `warehouse()` reconstructs the map and normally returns to `MEET`. There is no record of the failed formation or approach direction. The same search can consequently produce the same first push.

Eventually `MOST_PLANS = 24` forces `REST` and a reset. Epoch changes can vary the search, but they do not directly address this routing problem.

### Recommended fix

**First choice, approximately +35–65 bytes.**

In `settle()`, reset `sync` on successful Sokoban pushing-phase walks too.

```cpp
if (me.phase == CREW ||
    (me.phase == SOKO && soko.job == PUSHING))
    me.sync = 0;
```

In `carry()`, restrict the unconditional 32-turn retarget to the maze crew.

```cpp
if (slow && (++me.sync == 7 ||
    (me.phase != SOKO && (me.T - me.last) % 32 == 0))) {
```

This allows an ant following a long, unobstructed detour to keep its destination.

**Second choice, approximately +50–100 bytes.** After a sufficiently long stall, reverse the seated ants' filling priority for a synchronized interval. This allows a vacancy to propagate along a row in the opposite direction.

I would try the first fix independently before adding the second.

**Regression risk:** An ant successfully walking back and forth can now retain a bad target until timeout. Reversing filling priority can also disturb a formation that is almost complete. Keep both changes Sokoban-specific because `carry()` is shared with the maze solver.

---

## Mode 2: Narrow-corridor rendezvous, timer, and vote deadlock

**Confirmed, including the split vote. There is a precise off-by-one interaction between the two voting turns.**

### Root cause

[`gather.hpp:186–190`](src/gather.hpp#L186) enters `meet()` once local exploration finishes.

[`warehouse.hpp:49–55`](src/warehouse.hpp#L49), `meet()`, searches for the first fully reachable 3×3 square. If none exists, `gy` remains zero.

Line 74 then prevents any rendezvous movement.

```cpp
if (!gy || (me.x == gx && me.y == gy)) return wait();
```

Agreement is evaluated before that return, so a team already within mutual sight can still plan without a 3×3 square.

Consider four ants in a straight line.

```text
A B C D
```

The sensing radius is two tiles in each coordinate, implemented in [`world.hpp:20–23`](src/world.hpp#L20).

| Ant | Ants visible, including itself | `agree` |
|---|---|---:|
| A | A, B, C | 3 |
| B | A, B, C, D | 4 |
| C | A, B, C, D | 4 |
| D | B, C, D | 3 |

The timer logic in [`warehouse.hpp:56–65`](src/warehouse.hpp#L56) produces the deadlock.

```cpp
if (nearSoko[i].since > soko.since)
    soko.since = nearSoko[i].since;

if (agree != 4) soko.since = me.T;
```

Each end publishes the current turn as `since`. Each middle ant copies an end's previous-turn timestamp.

After a push or reset, planning requires eight turns of agreement. Neither pair reaches eight.

### Why the reset also fails

The key condition is [`actions.hpp:80`](src/actions.hpp#L80), `joinsWindow()`.

```cpp
(me.T - soko.since < 3 ||
 me.T - soko.since > FIFTH + 200)
```

There is also a progress timeout of 700 turns after a push or reset, or 1,200 turns initially.

Voting happens over two turns. [`main.cpp:102–108`](src/main.cpp#L102) checks eligibility before `meet()`, and [`actions.hpp:96–100`](src/actions.hpp#L96) paints on the first turn and requests reset on the second.

Let `W` be a multiple of 256, after the progress timeout has expired.

| Turn | End ants' timer age | Middle ants' timer age | Result |
|---|---:|---:|---|
| `W-1` | 1 | 2 | All four paint |
| `W` | 2 | 3 | Only the ends request reset |

The first voting turn skips `meet()`. Therefore, no timer is refreshed between the two eligibility checks.

At `W`, the middle ants fail the strict `< 3` condition.

The engine requires unanimity in [`engine/world.js:165–172`](kit_ants_v0.15.0/services/engine/engine/world.js#L165). The ends' extra reset attempt through `unsure` cannot repair this because the middle ants have already left the voting sequence.

This can repeat through the 20,000-turn limit.

### Recommended fix

**Immediate fix, zero additional bytes.**

Change the Sokoban freshness threshold from:

```cpp
me.T - soko.since < 3
```

to:

```cpp
me.T - soko.since < 4
```

This fixes the exact stationary four-ant-line vote failure.

A slightly more robust alternative is to compare the timer against `windowEnd()` using an appropriate threshold on both voting turns. This costs roughly **+5–20 bytes** and gives both decisions a common time reference.

**Rendezvous improvement, approximately +100–180 bytes.**

Change `meet()` to prefer a full 3×3 square, falling back to a reachable center with the greatest number of reachable tiles in its surrounding 3×3 region, requiring at least four.

That accommodates 2×2 rooms, narrow bends, T-junctions and other small gathering pockets.

**A perfectly straight one-tile corridor still needs special handling.** Four distinct ants cannot all be mutually visible there. Supporting planning in that geometry requires relayed agreement, for example a MEET-only indication that a middle ant saw all four compatible participants, together with a canonical planning origin derived from the shared reachable region.

Estimated cost is **+200–350 bytes**.

Do not simply change `agree != 4` to `agree < 3`. An end ant might then plan without seeing ant 0, use a different `(hx,hy)`, and execute a different plan.

**Regression risk:** The wider vote threshold can interrupt a newly forming agreement slightly more often. Relayed agreement is substantially riskier because it must preserve simultaneous planning, matching maps, matching epochs and a common planning origin.

---

## Mode 3: Irregular-crate push stands, reachability, and fallback search exhaustion

**Confirmed. The stand model is incomplete, and an incorrect reverse-reachability rejection can bypass the entire ordinary solution search.**

### What the engine actually permits

The authoritative implementation is [`engine/solids.js:43–82`](kit_ants_v0.15.0/services/engine/engine/solids.js#L43), `resolve()`.

The engine groups pushes by:

- Actual crate identity.
- Movement direction.

Four ants pushing the same crate in the same direction are sufficient, provided the translated footprint is free of walls, other crates and ants.

There is **no requirement that the four contacts be consecutive, collinear, evenly spaced, or on the outer bounding-box face**.

### Where the solver is stricter

[`shapes.hpp:32–47`](src/shapes.hpp#L32), `findStands()`, first enumerates individually usable push positions.

```cpp
if (s.has(u, v) ||
    !s.has(u + DX[d], v + DY[d]) ||
    s.has(u - DX[d], v - DY[d])) continue;
```

These three conditions are correct. In particular, the final exclusion prevents the translated crate from covering the ant's starting tile, which the engine prohibits.

The problem comes afterwards.

```cpp
int groups = n < 4 ? 0 : n - 3 < STANDS ? n - 3 : STANDS;
```

The solver stores at most four groups, each containing four consecutive entries from the ordered position list.

`STANDS = 4` is defined in [`codec.hpp:22–29`](src/codec.hpp#L22).

With five possible contacts, the engine potentially permits five different four-contact subsets. The solver stores two.

With eight contacts, the engine potentially permits 70 subsets. The solver stores four.

### Concrete counterexample: a hollow crate

Consider a 4×4 ring being pushed east.

```text
####
#..#
#..#
####
```

`findStands()` enumerates the following positions relative to the crate origin.

| Index | Position | Location |
|---:|---|---|
| 0 | `(-1,0)` | Outside |
| 1 | `(-1,1)` | Outside |
| 2 | `(2,1)` | Inside hole |
| 3 | `(-1,2)` | Outside |
| 4 | `(2,2)` | Inside hole |
| 5 | `(-1,3)` | Outside |

The valid external formation is `{0,1,3,5}`.

Every four-consecutive-entry group contains at least one hole position. An outside crew cannot reach those positions.

The engine would accept the external formation. The solver never generates it.

This also explains failures on shapes with deep notches, nested pieces or obstructed portions of a long face.

### How that becomes a search failure

[`sokosearch.hpp:224–229`](src/sokosearch.hpp#L224), `solve()`, defines `places()`, which checks only the precomputed groups.

The reverse search at [lines 233–244](src/sokosearch.hpp#L233) requires one of these groups to be available on `open_` for every reverse step.

There is an important qualification here. Reverse search uses known floor, without checking actual crew connectivity or excluding other movable crates. It is deliberately optimistic in those respects. An enclosed hole containing known floor might therefore pass the reverse test while failing the forward search. A wall, unknown tile, or other unavailable contact can make the reverse test itself fail.

At [lines 263–266](src/sokosearch.hpp#L263), the grouping pass does this:

```cpp
if (guess() >= DEAD) return false;
```

Now examine [`warehouse.hpp:19–27`](src/warehouse.hpp#L19).

```cpp
if (solveGroups(all, x, y)) return true;
wipe(group);
return with(1) && solve(x, y, all, false) &&
       (solveGroups(all, x, y) ||
        (group[0] != all && with(1) && solve(x, y, all, false)));
```

The first all-crate `solve()` after `wipe(group)` is the grouping pass. If it rejects the reverse assignment, short-circuit evaluation prevents both grouped search and ordinary all-crate search.

The remaining option is `solve(..., true)`.

That search:

- Allows crates to enter unknown tiles.
- Gives every state a heuristic value of one.
- Succeeds when the crew can reach a tile adjacent to unknown territory.
- Retains the same restricted push groups.

See [`sokosearch.hpp:219–220,251,293–295,338–348`](src/sokosearch.hpp#L219).

It can spend substantial time rearranging crates in pursuit of an exploration opportunity that does not exist.

### Memory and time limits

The relevant limits are real.

| Resource | Limit |
|---|---:|
| Initial singleton search budget | 50,000 expansions |
| Full search budget | 400,000 expansions |
| Group-order attempts | 300 |
| Initial scratch search storage | 192 KiB |
| Dynamically grown search heap | 14 MiB |
| State storage | `16 + 2 × moving` bytes |
| Plans per reset epoch | 24 |

Sources: [`warehouse.hpp:6–27`](src/warehouse.hpp#L6), [`sokosearch.hpp:184–212`](src/sokosearch.hpp#L184), [`codec.hpp:19–38`](src/codec.hpp#L19).

For an illustrative 50×50 map with ten moving crates, the grown heap holds roughly 398,650 states after its fixed tables. Generated states can substantially outnumber expanded states, so memory exhaustion can occur before the expansion budget is reached.

`need()` returns failure when growth is unavailable. This is normally a controlled search failure. Dynamic search growth is separate from the 12-start-page restriction.

### Recommended fixes

**1. Add an external-contact group, approximately +150–250 bytes.**

Keep the existing slot storage and encoding. For irregular shapes, construct an additional candidate by taking the outermost usable contact in each transverse row or column.

For an eastward push, for example, take the leftmost usable contact in each row.

Use an unused group if available, otherwise replace one sampled group, preferably on alternate epochs.

This handles the hollow 4×4 example and many deep-notch cases without increasing `STANDS`, `Shape`, or the encoded stand width.

**2. Add nonconsecutive sampling, approximately +80–150 bytes.**

For sides with more than four candidates, use some of the four group slots for evenly distributed or epoch-dependent subsets. In particular, include an interior omission for a five-contact face.

Keep the enumeration deterministic during planning and replay.

**3. Skip provably useless exploration searches, approximately +60–100 bytes.**

Before `solve(..., true)`, run a cheap optimistic flood from the planning origin over `floorAt`, allowing traversal through all movable crates. Check for any reachable `edge(grid,x,y)`.

If even removing all crates cannot expose a frontier, this fallback cannot succeed.

The guard must run against the same grid interpretation used by the search, including the inferred hidden tiles.

**Regression risk:** Replacing existing stand samples can lose previously successful routes. More legal formations can also increase branching. The optimistic frontier check is the lowest-risk performance fix.

I would avoid simply increasing `STANDS`. Four groups are embedded in the stand encoding, search loops and replay representation, and the shape arrays consume significant static memory.

---

# Other outliers

Ranked by expected combination of severity and likelihood on unfamiliar boards. Likelihood estimates are qualitative, based on the code and existing test coverage.

## 1. Incorrect crate decomposition can persist throughout an attempt

**Severity: High. Likelihood: Medium–high on crowded irregular boards.**

[`sokosearch.hpp:69–100,138–180`](src/sokosearch.hpp#L69), `split()` and `tellApart()`.

The solver accepts the first successful decomposition, generally preferring fewer crates. It explores a bounded set of square templates, goal patches, crate patches and two-way decompositions.

Specific limits include:

- `SMALLEST = 8` for generating reusable forms.
- `MOST_FORMS = 60`.
- `looks = 200` per decomposition stage.
- `cuts = 2000` for goal cutting.
- `addPairs()` infers two translated subpieces.

A cluster of three unfamiliar touching pieces whose goals also touch may have no individual shape represented in the template set. A geometrically plausible incorrect decomposition can win before the correct one is considered.

The existing tests cover several two-piece cases, but the repository's status also records residual failures involving touching crates and touching goals.

**Fix:** Vary the preferred decomposition after unsuccessful planning attempts, using `soko.plans` as well as `me.epoch`. Preserve the selected interpretation throughout `PUSHING`.

Approximately **+50–120 bytes**.

**Risk:** Replay must use exactly the same ordering as planning. Changing the ordering between `tellApart()` in `meet()` and `warehouse()` could corrupt the executed plan.

## 2. Failed formations can manufacture imaginary walls

**Severity: High. Likelihood: Medium.**

[`warehouse.hpp:104–126`](src/warehouse.hpp#L104).

After a timeout, the solver clears `tooLong` only if it can see an empty required slot.

```cpp
if (inView(x, y) && !antAt(x, y)) tooLong = false;
```

It subsequently marks unknown tiles ahead of the crate as walls.

An ant that cannot see the distant vacant slot can conclude that the crate is physically blocked even when the team never formed correctly. A failed push also cannot identify which particular leading tile was obstructed.

[`world.hpp:88–94`](src/world.hpp#L88) can retain these guessed walls across a reset.

**Fix:** Require affirmative evidence that the formation was complete before inferring an obstruction. At minimum, suppress the inference for first-formation timeouts where the ant cannot verify all four slots.

Approximately **+40–90 bytes**.

**Risk:** Genuine invisible walls may be rediscovered repeatedly. A conservative inference also needs to accommodate legitimate widely spaced formations.

## 3. Search connectivity does not guarantee an executable formation change

**Severity: High. Likelihood: Medium.**

[`sokosearch.hpp:334–348`](src/sokosearch.hpp#L334) accepts pushes using component reachability before and after the push.

Actual formation changes are constructed by [`route.hpp:13–113`](src/route.hpp#L13), `rehearse()`.

In Sokoban mode this routine:

- Greedily selects the farthest target and nearest available ant.
- Treats filled destinations as permanent obstacles.
- Selects a shortest spatial path and varies its departure time.
- Tries a second ordering that keeps ants already on destinations.

It does not exhaust alternative assignments, temporary evacuation moves, or longer paths with intermediate waits.

Unlike the maze planner's rejection-and-retry logic at [`route.hpp:288–295`](src/route.hpp#L288), Sokoban discovers rehearsal failure during execution and simply gives up.

**Fix:** Add one more deterministic rehearsal ordering, such as reversing the target-selection priority after the existing two attempts.

Approximately **+60–120 bytes**.

**Risk:** Rehearsal is recomputed by every walking ant every turn, so additional failed attempts increase execution time. Keep the new branch restricted to previous failures.

## 4. The completion test can accept the wrong arrangement

**Severity: Critical. Likelihood: Low–medium, concentrated on ambiguous touching shapes.**

[`warehouse.hpp:40–45`](src/warehouse.hpp#L40), `allHome()`, checks whether the known crate and goal tile sets coincide.

The engine checks actual crate origins and shape signatures in [`solids.js:84–86`](kit_ants_v0.15.0/services/engine/engine/solids.js#L84).

For example, an 8×4 bar and two adjacent 4×4 squares can exchange identically sized target regions while preserving exact tile coverage. The solver's coverage test cannot distinguish those arrangements.

`asExpected()` helps detect incorrect physical movement, but does not establish the identities of concealed pieces.

This is particularly serious because unanimous `done()` ends the task immediately, including when the answer is wrong.

There is also a test coverage gap. [`tests/unit/game.cpp:90–94`](tests/unit/game.cpp#L90) checks tile coverage, so the native simulator can accept this same false positive.

**Fix:** Preserve and validate inferred per-shape goal assignments for ambiguous completed plans when possible. As a cheaper safeguard, avoid immediate completion after an aborted plan with inconsistent observations.

Approximately **+40–100 bytes** for the latter safeguard. A complete solution to shape-identity ambiguity is unlikely to be cheap.

I would also strengthen the native simulator's completion check, which would consume **zero submission bytes**.

## 5. Exploration can overlook information within sensing distance

**Severity: High. Likelihood: Medium on holey or thick shapes.**

[`grid.hpp:25`](src/grid.hpp#L25), `edge()`, tests only four orthogonal neighbors. [`gather.hpp:9–17`](src/gather.hpp#L9) and the exploratory Sokoban search use this definition.

An ant actually senses a 5×5 square. A reachable tile from which a hidden goal or crate tile could be observed two cells away may never count as an exploration destination.

This matters around thick crate edges, diagonal gaps and inaccessible cavities. It can leave avoidable ambiguity for `tellApart()`.

**Fix:** In Sokoban exploration, use a second frontier pass checking the 5×5 sensing footprint when the ordinary frontier search fails. Consider the same criterion for exploratory search once its cost has been assessed.

Approximately **+80–150 bytes**.

**Risk:** More exploration and more map data. Applying the larger check to every state of the fallback search could be expensive.

## 6. Grouping misses dependencies involving pusher access

**Severity: High. Likelihood: Medium on interlocking boards.**

[`sokosearch.hpp:263–284`](src/sokosearch.hpp#L263).

Grouping merges crates that touch, or whose selected shortest crate path intersects another crate's start or assigned goal.

It does not explicitly account for:

- Another crate blocking the required pushing stands.
- Another crate blocking the crew's walking route.
- Dependencies that occur on a different shortest path.
- A crate that must temporarily leave an already solved position.

The solver does have an all-crate fallback when grouping succeeds and produces multiple groups. The practical problem is the cost of discovering these dependencies through a much larger joint search.

**Fix:** While tracing the chosen reverse path, also test whether the other crate occupies a required stand region. A simpler approximation is to merge crates lying within one additional tile of a traced footprint.

Approximately **+80–160 bytes**.

**Risk:** Over-grouping increases the search state space. I would prioritize stand enumeration before making grouping more aggressive.

## 7. Reset recovery progressively starves difficult searches

**Severity: High. Likelihood: Medium on difficult boards.**

[`warehouse.hpp:16–18`](src/warehouse.hpp#L16) sets the search budget using:

```cpp
budget = MOST_OPENED / share >> me.epoch / 2;
```

[`world.hpp:102`](src/world.hpp#L102) wraps epoch 15 to epoch 8 for known four-ant teams.

| Epoch | Full search budget |
|---:|---:|
| 0–1 | 400,000 |
| 2–3 | 200,000 |
| 4–5 | 100,000 |
| 8–9 | 25,000 |
| 14–15 | 3,125 |

Once the counter reaches eight, the solver never again receives more than 25,000 expansions.

A correct decomposition or useful remembered goal layout discovered late may therefore receive insufficient search effort.

**Fix:** Periodically allow a larger budget, or cap the shift at four or five.

Approximately **+10–35 bytes**.

**Risk:** This deliberately trades runtime for recovery probability. The current decay exists to protect the overall execution budget.

## 8. A map can fit while no plan fits

**Severity: High. Likelihood: Low–medium on large, noisy boards.**

[`state.hpp:27–30,201–207`](src/state.hpp#L27) provides 2,108 memory bits and a 227-byte map limit.

[`warehouse.hpp:11,28–29`](src/warehouse.hpp#L11) computes the number of legs that fit after reserving `SOKO_BITS = 299`.

A 225-byte map leaves nine bits for legs. Even a single-crate leg requires eleven bits. Maps of 225–227 bytes consequently cannot hold a plan under the current reservation.

The code may perform the entire search before discovering this.

**Fixes:**

- Return early if `most < 1`, approximately **+12–20 bytes**.
- Recheck the fixed reservation. Summing the current worst-case serialized Sokoban fields gives 295 bits, four fewer than reserved. Changing `299` to `295` costs **zero bytes** and recovers some borderline plans.
- For a more substantial improvement, compress the walking rival representation for four-ant Sokoban.

**Risk:** Any reduction in reserved bits needs serialization tests covering worst-case walking states. [`main.cpp:14–18`](src/main.cpp#L14) permanently halts an ant on overflow.

## 9. Equivalent push formations waste repeated search work

**Severity: Medium–high. Likelihood: High when many stands are available.**

[`sokosearch.hpp:287–311,338–349`](src/sokosearch.hpp#L287).

For each stand group, the search can repeat:

- The translated-footprint collision check.
- Goal assignment through `guess()`.
- A full reachable-area flood.
- Hash lookup.

Several groups for the same crate and direction often produce identical crate positions and the same reachable crew component. Deduplication happens after most of that work.

Also, every grown search allocates a reverse-distance table for every crate, even when `more` skips reverse search.

**Fix:** Allocate zero reverse-distance cells for `more`, adjusting the node-base calculation consistently. Cache the heuristic across groups of the same translated crate if profiling justifies it.

Approximately **+20–50 bytes** for the memory improvement and **+70–150 bytes** for heuristic reuse.

**Risk:** Different groups can produce different post-push components. Do not globally discard alternative groups merely because the crate moves to the same location.

## 10. Hard shape limits and unusually expensive decomposition

**Severity: High when encountered. Likelihood: Low on ordinary-sized boards.**

[`codec.hpp:22–33`](src/codec.hpp#L22), [`state.hpp:26`](src/state.hpp#L26), [`shapes.hpp:53–84`](src/shapes.hpp#L53).

The representation supports:

- Eleven crate entries.
- 100 tiles per crate.
- A 24×24 bounding box.
- Sixty decomposition templates.

Oversized touching components can sometimes be reconstructed from smaller templates, which is already supported. A genuine larger individual crate cannot be represented.

There is a separate runtime issue in [`sokosearch.hpp:69–89`](src/sokosearch.hpp#L69). The `looks` counter is decremented when a complete candidate reaches the bottom of `split()`. Large numbers of unsuccessful partial branches can be explored before reaching that point.

**Fix:** Add a separate inexpensive recursive-node counter or charge partial branches against a proportionally larger decomposition budget.

Approximately **+25–60 bytes**.

**Risk:** A tighter limit can eliminate difficult but correct decompositions. Increasing static shape limits is particularly unattractive under the existing 12-page restriction.

---

## Recommended byte allocation

I would prioritize the following changes in the next candidate.

| Change | Estimated added bytes |
|---|---:|
| Fix the reset-vote threshold | 0 |
| Reset routing counter on progress and remove periodic Sokoban retarget | 35–65 |
| Add fallback rendezvous geometry | 100–180 |
| Add outermost and nonconsecutive stand groups | 230–400 |
| Skip impossible exploration fallback | 60–100 |
| Avoid false wall inference | 40–90 |
| Add another rehearsal ordering | 60–120 |
| Guard zero-leg capacity and correct reservation | 12–20 |
| Avoid unused fallback distance storage | 20–50 |
| **Total** | **557–1,025** |

That would leave roughly **1,210–1,678 bytes** of the current allowance, before minifier renaming effects. None of these changes requires another large static table.

The remaining allowance could accommodate the straight-corridor agreement protocol if testing establishes that resetting alone is insufficient.

**My highest-confidence changes are the zero-byte voting fix, the routing counter correction, and additional stand enumeration.** Each addresses a specific demonstrated discrepancy in the current implementation. The most useful new regression tests would be a blocked four-slot row with a long alternative route, a four-ant corridor spanning an actual reset window, and a hollow 4×4 crate pushed exclusively from outside.