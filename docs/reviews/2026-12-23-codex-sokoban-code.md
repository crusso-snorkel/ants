# Sokoban code review

Reviewed HEAD `57584bf` against `d46db38`, including all four commits, the requested diff, implementation, tests, and design context. This was a read-only review. I did not run builds or tests, modify files, or access held-out material. The reported 11/11 result and build size are taken as given.

The implementation is compact and thoughtfully integrated. The principal remaining risks are unchecked search coordinates, execution after an unsuccessful `done()`, and failure recovery.

## High severity

### H1. Out-of-bounds access when fitting irregular crates to goals

**`src/sokosearch.hpp:51–64`, `src/shapes.hpp:34–36`**

`cutGoals()` computes a candidate origin using `x = a - s.x[0]`, then calls `hits()` before checking whether the shape fits inside the grid.

An irregular crate whose first occupied row starts several columns into its bounding box can produce a negative candidate origin near the left edge. Similarly, a candidate near the bottom or right edge can extend beyond the array. The three-tile grid margin is insufficient for shapes up to 24 tiles across.

This is C++ undefined behavior. In WASM, an invalid array access can silently read another static table instead of trapping.

**Suggested fix:** Reject candidates whose bounding rectangle extends outside `me.box` before calling `hits()` or indexing `grid`. Both corners can be checked with `Rect::has()`.

### H2. Inferred crates can invalidate search coordinates

**`src/sokosearch.hpp:17–45, 92–114, 126–131, 149–160`, `src/state.hpp:36–37`**

`cover()` can infer crate tiles outside the observed map rectangle. `tellApart()` writes those tiles into `grid` without expanding `me.box`. The distance tables subsequently use the original rectangle.

For example, a square inferred from its bottom two visible rows can have its origin above `me.box.y`. Its `b.number()` is then negative, and `price()` reads outside that crate's distance table.

There are two further unchecked assumptions:

- `blocked()` and `places()` index the grid directly during candidate pushes.
- The grouping descent at line 158 increments `k` without a `k < 4` limit. An invalid distance field can therefore lead to out-of-bounds direction lookup.

**Suggested fix:** Use a search rectangle covering the inferred crates, validate candidate footprints against the physical grid, and bound the four-direction descent. Reject an inconsistent distance field and fall back safely.

### H3. An unsuccessful `done()` leaves the executor in an invalid state

**`src/warehouse.hpp:67–88, 97–106`, `src/soko.hpp:20–27`**

After the final push, `me.leg` becomes `me.legs`. When `home` is true, `warehouse()` returns `done()` while retaining `PUSHING` and that exhausted leg index.

If the game continues because another ant did not call `done()`, the next invocation reads the first unencoded leg. Its zero length advances the index again. The equality test at line 82 then fails, and execution can resume using the previous crate and stand.

A late, unseen fifth ant makes this scenario possible even when the original four executed perfectly. They can push a solved crate off its target.

**Suggested fix:** Make completion persistent and idempotent. Reserve the unused fourth `SokoJob` value for a finished state, or guard exhausted plans before reading `soko.len[me.leg]`. Repeated completion calls must never resume pushing.

### H4. A late fifth ant can cause premature unanimous completion

**`src/main.cpp:83, 100–111`, `src/world.hpp:36, 112–119`, `src/warehouse.hpp:104–106`**

The fifth-ant transition assumes the stored map remains suitable for maze exploration. That is true before pushing. After movement, the stored map can contain obsolete crate positions, and `me.trail` can already be set from Sokoban push paint.

The transition to `EXPLORE` can immediately become `LATE`. Late ants with `trail` call `done()` once clear of crates. If all five ants receive these signals, they can unanimously finish an unsolved maze without a maze crew actually controlling completion.

The design explicitly intended a reset after the first push in this situation (`docs/ideas/004-sokoban-design.md:80`).

**Suggested fix:** Distinguish the pre-push handoff from the post-push handoff. After evidence of movement, quarantine the map, suppress completion, and participate in a coordinated reset.

## Medium severity

### M1. A maximum-size map permits a zero-leg pushing plan

**`src/warehouse.hpp:10–30`, `src/soko.hpp:5–10`, `src/state.hpp:27–28, 206–207`**

The capacity calculation leaves only six bits at `me.size == 227`:

`2108 − 286 − 227 × 8 = 6`

Every leg requires at least 11 bits under the current encoding. Consequently, `most` becomes zero.

The code checks `!me.legs` before truncating the plan, then enters `PUSHING` with zero serialized legs. The executor subsequently reads an absent leg.

**Suggested fix:** Reject zero capacity before searching or check the leg count again after truncation. Add an execution test at exactly 227 bytes.

### M2. Every abort is treated as evidence of a hidden wall

**`src/warehouse.hpp:87–96`, `src/crew.hpp:84–104`, `src/world.hpp:173–182`**

An abort can result from a failed rehearsal, positioning error, timeout, unexpected observation, or unsuccessful push. All of these mark unknown cells ahead of the crate as walls.

A crew that never reached its pushing positions can therefore permanently exclude a valid route. Even a genuine failed push proves only that something obstructed the footprint, not that every unknown leading tile is a wall.

The current test explicitly simulates a timeout and expects wall marking (`tests/unit/units.cpp:478–487`).

**Suggested fix:** Restrict wall inference to repeated unsuccessful push attempts while correctly positioned. Treat navigation and observation failures separately. Preserve the existing ability to replace guessed walls with observations.

### M3. Partial-map search can ignore another crate occupying unknown terrain

**`src/sokosearch.hpp:104–118, 208–223`**

In exploration mode, `blocked()` ignores solid cells whose `grid` value is zero. However, `solid` represents both unavailable terrain and other crates.

Once one crate has entered unknown terrain, another candidate crate can overlap its unknown footprint in the search model. This invalidates the physical plan and potentially the assumptions used when reconstructing interchangeable crate identities.

**Suggested fix:** Separate dynamic crate occupancy from unknown terrain. Permit pushes onto unknown terrain only when no other crate occupies it.

### M4. Local failure can permanently split the team

**`src/warehouse.hpp:43–53, 67, 88–107`, `src/world.hpp:203–206`, `src/main.cpp:84, 89–99`, `src/actions.hpp:79–85`**

`REST` has no recovery path. A pusher that cannot reopen its map or reconstruct crates also waits indefinitely.

Meanwhile, meeting agreement counts matching SOKO neighbors regardless of their job, and map sharing accepts SOKO ants that may still carry pre-push maps. An asynchronous abort can therefore create conflicts between different generations of the map.

Once an ant becomes `LOST`, the maze-only reset condition prevents a four-ant Sokoban team from recovering.

**Suggested fix:** Require matching meeting jobs and epochs for agreement. Exclude active pushing maps from ordinary exploration merges. Provide a shared recovery window for stalled Sokoban teams.

### M5. Completed plans can declare victory from incomplete information

**`src/warehouse.hpp:15–23, 82–104`, `src/sokosearch.hpp:51–67`**

Completion checks whether predicted crate tiles lie on known goals. It skips `asExpected()` on the final turn and does not incorporate newly exposed observations before calling `done()`.

A partial map that happens to contain matching known crates and goals can consequently produce premature completion. Conversely, an initially solved arrangement produces zero legs and enters `REST`.

**Suggested fix:** Validate the final observation and distinguish a solved arrangement from a failed search. When pushing has opened an unexplored area, explore it before committing to completion.

### M6. Crate separation commits to ambiguous interpretations

**`src/sokosearch.hpp:11–48, 51–67`, `src/shapes.hpp:64–84`**

The solver accepts the first minimum-square covering and the first successful goal partition. Unlike the design, it does not establish uniqueness or try another interpretation when subsequent planning fails.

There is also a concrete capacity issue. `cover()` temporarily appends replacement squares before removing the original patch. Nine detected patches, one representing two touching squares, require eleven temporary slots to represent ten actual crates. The ten-slot limit prevents that split.

**Suggested fix:** Reuse the original patch's slot during splitting. For ambiguous partitions, defer commitment or retry another partition after search failure.

### M7. The native game harness cannot exercise reset voting correctly

**`tests/unit/game.cpp:71–86`, `src/world.hpp:54`, `src/actions.hpp:91–95`**

The simulator applies paint actions only for colors 0 through 3. Reset voting uses color 9.

The simulated board therefore never records the vote paint needed for `takeWindow()` to issue a reset. Existing isolated reset tests manually supply that paint, so they do not expose this integration gap.

**Suggested fix:** Simulate all legal paint colors and assert that a forced whole-game reset actually advances the epoch and restores the board.

## Low severity

### L1. Search costs can wrap

**`src/sokosearch.hpp:72–73, 183–188, 217–218`**

`Node::cost` is an unsigned short. Long searches with repeated 20-point crate-switch penalties can exceed 65,535.

This is defined unsigned narrowing, but it can corrupt queue priorities and waste the expansion budget.

**Suggested fix:** Saturate the stored cost. Queue priorities already saturate, so preserving arbitrarily large costs offers little benefit.

### L2. Leg encoding wastes a bit for powers of two

**`src/soko.hpp:9–10`**

The crate-number width uses the bit width of `crates`, although the largest ID is `crates - 1`. This wastes one bit per leg for one, two, four, or eight crates.

**Suggested fix:** Encode the width required by the maximum ID, with an explicit zero-width case for a single crate. Recheck `MOST_LEGS` if this increases maximum plan capacity.

### L3. Replay diagnostics do not represent Sokoban progress accurately

**`tests/unit/decode.cpp:41–46, 52–64`, `tests/replay.py:72–88`**

The decoder consumes Sokoban fields correctly, but reports planning through the maze plan hash and crate progress through `CREW`. It also compares rewritten crate maps against initial crate positions.

Correct Sokoban replanning can consequently appear as mark errors, while genuine execution divergence is harder to identify.

**Suggested fix:** Expose Sokoban job, leg, push count, and expected current crate positions in replay diagnostics.

### L4. The native growth mock has an unhandled allocation failure

**`tests/unit/fake_engine.hpp:10–15`**

`aligned_alloc()` is unchecked. If it returns null, the mock can report a successful allocation based at address zero.

**Suggested fix:** Return `-1` on allocation failure. Add a test refusing growth after one or more successful chunks.

## Generalization risks

| Area | Assessment |
|---|---|
| Automatic grouping | **Moderate risk.** The fallback to joint search is valuable. The 40 attempts are individual recursive group searches, rather than 40 complete permutations. The grouping heuristic also follows one distance gradient without checking each push's stand legality. See `src/sokosearch.hpp:141–164, 249–261` and `src/warehouse.hpp:15–20`. |
| Search scalability | **Moderate to high risk.** Goal assignment runs over all crate subsets for every evaluated successor, even when solving a small group. Ten crates substantially increase work. The 400,000-expansion limit applies per search, so total planning cost can be considerably higher. See `src/sokosearch.hpp:129–140, 197–218, 249–261`. |
| Irregular and touching shapes | **High risk.** Ambiguous coverings, the 100-tile connected-patch limit, and the 24-tile extent limit apply before separation. See `src/shapes.hpp:6, 64–84` and M6. |
| Cut-plan replanning | **Moderate risk.** Forward reconstruction correctly recovers physical crate identities after canonical sorting. However, no arrangement history prevents repeated deterministic prefixes. The design's repetition safeguard is absent. See `src/sokosearch.hpp:226–245`, `src/warehouse.hpp:21–30, 97–107`, and `docs/ideas/004-sokoban-design.md:158`. |
| Shuffled starts | **Insufficiently demonstrated.** The checked-in suite uses one seeded sample per development board plus special board-26 cases. A reachable region without a 3×3 meeting area can leave separated ants waiting indefinitely. See `tests/test_units.py:20–30, 52–57` and `src/warehouse.hpp:36–62`. |

The existing recovery mechanisms are useful. Successful pushes are detected through paint, walks have timeouts, rehearsals have a second attempt, and aborted or truncated plans can return to exploration. These cover recoverable local failures. They cannot reliably recover an irreversible bad push.

## Cross-family safety

**Maze encoding looks preserved.** The non-SOKO field order remains intact, `MAP_BYTES` is statically pinned to 227, and the shared rehearsal retains the maze-specific 48-step path (`src/state.hpp:112–163, 201–207`, `src/route.hpp:6–18, 80–107`). The main regression risk is the late-fifth-ant transition in H4.

**WASM growth looks structurally sound.** The allocator grows in 32-page increments, refuses growth beyond 12 MiB, and propagates allocation refusal. Existing WASM addresses remain valid across linear-memory growth. The configured maximum is 204 total pages with the reported 12-page start. I found no inherent pointer-relocation defect in `src/sokosearch.hpp:72–100, 181–189`. Actual engine page limits and runtime behavior were not independently measured.

**Future-family headroom needs attention.**

- `src/shapes.hpp:17–30` reserves the shared 202,200-byte union, but Sokoban currently uses the maze-side tables alongside `scratch`. Future Piano and ARC implementations must respect those lifetimes.
- `src/state.hpp:17, 76–83` consumes the final three-bit phase value. Future families should use family-specific subphases.
- `src/soko.hpp:8, 29` allocates 8,448 bytes for 24 neighboring Sokoban records. Only their meeting information is currently consumed outside decoding (`src/warehouse.hpp:43–49`). Retaining compact neighbor metadata and decoding through a temporary could reclaim approximately **8 KiB of static memory**.

## Byte savings and Step 7

The reported **542-byte remaining allowance** is tight. These are estimated minified source savings, without rebuilding.

| Opportunity | Location | Estimated saving |
|---|---|---:|
| Derive final crew position during forward reconstruction, eliminating the separate final-node decode | `src/sokosearch.hpp:229–244` | 60–110 bytes |
| Call joint search directly after failed grouped search, avoiding group rewrites and recursive dispatch | `src/warehouse.hpp:16–22` | 35–65 bytes |
| Consolidate repeated crate-position initialization and restoration | `src/sokosearch.hpp:102–104, 227–245, 253–259`, `src/warehouse.hpp:12, 24, 71` | 30–70 bytes |
| Simplify the unused Sokoban-specific union wrapper while retaining the shared storage layout | `src/shapes.hpp:17–30` | 20–40 bytes |

Potential combined savings are roughly **145–285 bytes**, subject to minifier behavior. I would preserve grouping and the second rehearsal attempt.

### Recommendation — add a minimal Step 7

Prioritize the bounds and completion fixes first. Then implement the smallest useful recovery mechanism:

1. Reuse the synchronized reset windows for positively identified, stalled four-ant Sokoban teams, including `REST` and `LOST`.
2. Ensure active warehouse dispatch cannot bypass a required recovery vote.
3. On confirmed reset, discard the rewritten map, clear Sokoban execution state, and restart exploration using the existing double-reset paint cleanup.
4. Bound retries. A deterministic retry of the same irreversible mistake offers little benefit without some change in planning or exploration.

Relevant integration points are `src/main.cpp:69–84`, `src/actions.hpp:72–95`, and `src/world.hpp:73–92`.

I estimate **250–450 additional minified bytes** for basic recovery using the existing protocol. The bounds and completion fixes will compete for the same allowance. I would defer multi-arrangement history and alternative search weights if necessary.

The highest-value remaining work is free of submission-byte cost: fix the paint simulator, run ten shuffled starts per development board, inject a unilateral execution failure and a post-push fifth ant, exercise partial growth refusal, and test maximum-size plans. Those checks align with the existing acceptance criteria in `docs/ideas/004-sokoban-design.md:229–240`.

## Overall verdict

**Needs another pass**

The 11/11 development result is strong, but unchecked search coordinates and incorrect behavior after an ignored `done()` are freeze blockers. A focused safety pass and minimal coordinated recovery are justified within the remaining budget.