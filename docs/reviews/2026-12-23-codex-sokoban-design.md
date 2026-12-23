# Design review of 004-sokoban-design (Codex)

## Verdict

**Needs another design pass.**

The overall approach is sound. Nine offline solutions make weighted A* a convincing choice, and the scouting gives good reasons to pursue the other two. Three blockers remain before I would commit to the build plan.

- Stage A destroys information needed for incomplete-map exploration, and the proposed recovery cannot reliably restore it.
- The search and crew planner disagree about which pushes are executable. The replay results already demonstrate this.
- Board 34 exceeds the proposed expansion limit, and its demonstrated search has no convincing memory allocation within 12 MiB.

These are specific design problems. None calls for replacing the architecture.

## Architecture and feasibility

### Mapping and crate identification

Keep single-ant maps. The 138-byte maximum is encouraging, although it measures complete boards. Partial maps with irregular exploration boundaries can cost more. Measure peak occupancy during exploration and after moving crates (`mapsize.py:5–15`, `src/state.hpp:190–195`).

The critical problem is `finishMap()`. It turns unreachable floor into walls, sets `whole`, and immediately validates crates and goals (`src/gather.hpp:51–62`). Subsequently `observe()` ignores newly visible floor in those walls, and `updateMap()` stops merging maps (`src/world.hpp:179–187,237–253`). Board 26 can therefore lose exactly the information it needs before the proposed family decision.

Introduce a distinction between **exploration exhausted** and **map complete**. Preserve unknown tiles and observed inaccessible floor until the family decision. Even 24 and 32 have unseen floor despite having all crate and goal tiles visible (`unseen.jsonl:4,10`). Equal tile counts cannot establish completeness.

The 4×4 split is sensible for complete square patches. Apply it to goals too. Board 27 has two touching goals, and `findGoals()` currently permits overlapping candidate placements (`src/order.hpp:22–40`). The assignment heuristic requires a consistent, nonoverlapping goal decomposition. Keep inferred square tiles separate from observations, especially on 26. A successful push can resolve ambiguity only if the team can first select four valid stands.

### Search

The reverse-pull distances, minimum assignment and static dead-square pruning are good choices on a complete map. Disable hard dead-square pruning against provisional walls or missing goals. Pair deadlocks can wait.

Two state details need resolution.

- The 20-point switching cost depends on the previous crate. The scout sorts corners and omits `last` from the key while charging for it (`solve.cpp:59,73–78`). This merges states with different continuation costs. Either include the last crate by canonical position or explicitly accept the approximation and retain the measured behaviour.
- A single crew component is sufficient only while all four remain connected after each push. The scout floods from one successor stand (`solve.cpp:73–76`). Verify all four land in that component, particularly on irregular crates. Maintain stable crate identities when reconstructing legs from sorted keys.

### Execution and storage

The strongest warning comes from the replay itself. Board 30's 50 submitted legs become **51**, and 28's 72 become **74** (`feasible-walked-each_leg.jsonl:23`, `groups-joined-walked-each_leg.jsonl:1`). `planRoute()` can find a different path to an endpoint. The replay also starts from one representative ant and raises `MAX_LEGS` to 90 (`README.md:18`).

Require each proposed straight run to have a valid stand group throughout, or serialize the actual replacement legs. The scout accepts any four reachable stands, whereas `findStands()` keeps at most four ordered groups (`src/shapes.hpp:19–36`). This is a plausible explanation for 32's refusal.

Free walks are appropriate. Reuse the first-approach logic, including fill order, congestion handling and distance-based timeout. Current `crew()` assumes subsequent legs are rehearsed and aborts if an ant is off its slot (`src/crew.hpp:104–161`). A failed individual push is normal while the other three are arriving. Only abort after a coordinated attempt fails or progress stalls.

The 14-bit format works, but 50 legs on 22 leave only **304 bits** for everything beyond the map and legs. Use a dedicated serializer with worst-case `WALK` accounting. Current leg counts are five bits and `MAX_LEGS` is 30 (`src/state.hpp:26,140–150`). For a single square crate, omit crate and stand IDs. All 60 legs then cost just 480 bits.

Replanning need not produce fewer legs. Use repeated arrangement, crew component and knowledge hashes to detect cycles instead.

## Cross-family impact and budget

Accept **10,000 / 15,000 / 7,500 / 3,721** as provisional caps. The 8,800-byte Sokoban estimate is optimistic, especially the combined 1,600 bytes for incomplete maps and recovery. Measure cumulative minified deltas after each step.

The proposed 202,200-byte union checks out against the declarations. However, `spare_` participates in shared map merging (`src/world.hpp:258–271`), and `avoid` and `open_` support gathering. Keep these available for as long as the shared routines need them. Avoid enlarging `State` casually because `near[24]` contains 24 copies (`src/world.hpp:10–11`).

Share the heap, hash table, bounded allocator and concept of a leg. Defer generic move callbacks and a common packed-key format until Piano has a working search. Piano 45 alone has 35 movable pieces, exceeding a four-bit piece ID, and its map consumes 211 bytes before poses (`mapsize.jsonl:17`). Turning, chain reactions and packing will require different state and execution representations.

## The 5 open questions

### (a) Cut ARC to 7,500 bytes?

**Yes.** The streak scoring makes the reallocation rational, subject to the acknowledged uncertainty about family order. Treat 7,500 as an option to attempt ARC. There is little evidence that it buys dependable coverage. Preserve the reserve until Piano's actual costs are known.

### (b) Is a 300-turn wait enough?

**No guarantee.** Four ants cannot establish that a fifth does not exist by waiting. The existing code deliberately requires positive higher-ID evidence for maze planning and reset voting (`src/world.hpp:26–27`, `src/actions.hpp:72–85`).

Start the timer only after four ants agree on frame, map and roster. Cancel on higher-ID evidence. Measure the longest qualifying false meeting on development maze replays and retain a reversible decision. Check identical maze completion turns after introducing actual behaviour, not just the dispatch skeleton.

### (c) Grow WASM memory or stay static?

**Grow memory, with checked allocation and a bounded fallback.** Static `scratch` holds only 196,608 bytes. It cannot reproduce the larger searches. The kit explicitly switches to fresh instances after growth (`cpp/instance.js:114–117`), so benchmark complete games with the real binary.

Board 34's second group needs **402,269 expansions and 515,919 stored nodes** (`groups.jsonl:4`). At 24 bytes each, only 200,856 bytes remain in 12 MiB for everything else. Specify node, heap, bucket and auxiliary storage separately. Cap insertions as well as expansions, and handle growth failure cleanly.

### (d) How should 28 and 34 be grouped?

**Use structural dependencies before distance.** Start with touching pairs on 28 and crates sharing a narrow side corridor on 34. Rank candidate subsets by whether their compatible goals remain pull-reachable with outsiders fixed. Try both group orders and permit backtracking if the second fails.

The scout supplies both membership and corresponding goals by hand, and restarts the second search from a fixed crew tile (`groups.py:5–15`). Automatic grouping must establish those choices and carry the actual ending crew component forward.

Also exempt subgroup searches from the 100,000-state trigger. Even 32's successful weight-3 alternative stores 161,147 states (`feasible.jsonl:21`).

### (e) When should 26 come?

**Immediately after 22, with the minimum multi-crate machinery needed for 26.** Ideally prove touching squares on 23 first. Defer 30–32. Board 26 exercises the most consequential architectural uncertainty and sits early in the scoring sequence.

## Risks and blind spots

Recovery needs explicit ownership of original crate positions, current positions and permanent terrain knowledge. Rewriting the map at a cut and then resetting crates to their starts leaves stale occupancy. Existing reset logic sometimes drops maps entirely (`src/world.hpp:74–90`). Changing search weight cannot repair either problem.

The work plan also has a dependency inversion. Step 2 requires solving 22 before Step 3 introduces search, although the existing planner refuses 22 even with the larger leg limit (`feasible-walked-to.jsonl:18`).

## Tweaks to fold into the build plan before Step 1

1. Define the incomplete-map lifecycle, observation rules, crate snapshots and reset restoration.
2. Specify exact push legality, stand selection, successor connectivity and free-walk synchronization.
3. Write down the complete search-memory layout and reconcile the limits with 34.
4. Move a minimal single-crate search into Step 2. Bring 26 forward and make 28 the first grouping target.
5. Add acceptance checks for peak encoded size, exact leg execution, cut-and-replan progress, failed memory growth and late maze identification.

With those decisions settled, the existing scouting is strong enough to justify building toward the ten-board acceptance bar. Solving all eleven remains a credible stretch goal.