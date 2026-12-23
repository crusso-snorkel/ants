# Code review of the Stage A solver (Codex)

## Overall verdict

**Safe to upload as chuck1.** I found no demonstrated regression, invalid action, memory overflow or engine failure that warrants holding back this first submission. There are genuine correctness and coordination weaknesses that could end the hidden streak early.

The packaged `chuck1` program matches the committed source assembled in memory, byte for byte, at 59,161 bytes. The recorded engine runs confirm all six development solves twice with identical turn counts, all 270 ordinary synthetic solves and all 185 forced-failure solves. The reported peak of 862 bytes on maze 10 is accurate.

The strongest reservations concern incorrect crate marks in some passing fault tests, incomplete verification before `done()`, and gathering deadlocks on unfamiliar layouts. I would address these before extending the protocol to Stage B.

This was a read-only review. I checked the existing results and engine implementation without rebuilding or rerunning simulations.

## Findings

1. **High — Late explorers can record moved crates as starting positions.**  
   `src/world.hpp:156–170,182–203`, `src/main.cpp:55–57,75–81`, `tests/check_solver.py:27–32`.

   `mark()` accepts an observation unconditionally when the previous tile is unknown. A late explorer can therefore record a crate in its new position without detecting movement. Seeing crew paint sets `trail`, but an actively walking explorer can continue updating and sharing its map because walking refreshes `last`.

   This is observable. `experiments/007-stage-a/faults.jsonl:4,13,18` reports respectively 2, 1 and 4 incorrect marks in successful late-ant runs. The checker ignores `marks_wrong` when deciding whether a test passes. All three games recovered, but the advertised map invariant is weaker than the tests suggest.

   **Fix:** Once there is reliable evidence of departure, quarantine the explorer's map immediately. Prevent further sharing of potentially contaminated starting marks. Make the replay checker distinguish acceptable discarded late maps from incorrect maps still available for planning.

2. **High — Covering all target tiles does not necessarily satisfy the engine's goal test.**  
   `src/order.hpp:24–43,81–95`, `src/crew.hpp:77–81`, `kit_ants_v0.15.0/services/engine/engine/solids.js:13–19,84–86`.

   The planner accepts any non-overlapping placement covering the target union. The engine requires each original target anchor to contain a crate with the matching shape signature. These conditions differ when touching target areas admit multiple tilings. For example, a rectangular target can accommodate an 8×4 crate at either end alongside two 4×8 crates, while only one arrangement matches the original anchors.

   The final crew check examines visible crate tiles and cannot distinguish those arrangements. A wrong tiling spends the sole solution check.

   **Fix:** Detect ambiguous target decompositions and retain the alternatives explicitly. Require a unique supported decomposition for confident completion, or deliberately treat an ambiguous choice as a scoring gamble. Add a synthetic engine test with touching targets and different shapes.

3. **Medium — Gathering can discard a usable partial meeting place and wait indefinitely.**  
   `src/gather.hpp:69–88,148–155,170–179`.

   `findPlaces()` overwrites `found` on every attempt. If it finds five usable places for a requested six, excludes those places and subsequently finds zero, it can return zero. The caller exits before the blocked-ant seating fallback. Nobody may get seated, so the host's four-ant patience fallback never starts.

   This particularly affects cramped layouts and teams smaller than the practice-derived estimate.

   **Fix:** Retain the best partial connected set across attempts. Allow four or more ants to gather there, and let additional ants join from nearby positions.

4. **Medium — The order search can incorrectly prune a solvable arrangement.**  
   `src/order.hpp:52–65,89–101`, `src/route.hpp:98–131,165–169`.

   The cache of failed arrangements includes crate positions, shapes and remaining crates, but omits the crew's arrival position. Two orders can produce identical crate arrangements while leaving the crew on opposite sides of a newly blocked passage. The subsequent reachability and route searches depend on that position.

   A failure from one side can therefore suppress a valid continuation from the other. This is independent of the documented restriction that each crate moves only once.

   **Fix:** Include the crew's reachable floor component in the cache key, or initially include `hx,hy`. Add a two-order regression case with a goal that closes a passage.

5. **Medium — Consecutive side changes can produce a route the crew cannot execute.**  
   `src/route.hpp:205–214,231–266`, `src/crew.hpp:61–64,86–100`, `tests/unit/plan.cpp:47–55`.

   The route search allows a side change followed immediately by another side change. This can become useful after a direct transition fails rehearsal and is banned. Reconstruction emits an intermediate leg with zero pushes. The crew's advancement loop skips that leg, then rehearses the final transition assuming the ants already occupy the intermediate positions.

   The planner test rehearses each transition separately, so it can accept a sequence that the actual crew skips.

   **Fix:** Execute zero-push transitions explicitly, or prohibit consecutive side changes in the search. Test the serialized crew state through such a transition.

6. **Medium — A stalled agreement can lose the communication chain needed for departure.**  
   `src/gather.hpp:131–159`, `src/actions.hpp:54–63,71–95`, `src/main.cpp:55–58`.

   Presence and acknowledgement sets accumulate without expiring. A stalled participant can leave its gathering position during a reset prelude, even when the joint reset ultimately fails. The host can subsequently retain its acknowledgement and publish `go` across a chain that no longer exists. The departure delay assumes every link remains available.

   **Fix:** Keep acknowledged participants stationary until departure or explicitly invalidate agreement when a participant moves during recovery. Test a long gathering chain with a reset window between acknowledgement and departure.

7. **Low — The safety checks overstate what the recorded replays establish.**  
   `tests/check_solver.py:27–32`, `tests/replay.py:43–49,63–75`, `src/actions.hpp:54–63`.

   The checker infers absence of `done()` from phases and counts successful resets through the epoch. It does not count individual `reset()` requests. Long engine replays also omit intermediate frames. The 30 safety records support zero observed paint, zero successful resets and no observed crew departures, but cannot establish every individual action.

   **Fix:** Add action counters to the native harness or an instrumented engine run. Include unsuccessful reset requests and assert `marks_wrong` where appropriate.

## Hidden-maze and unseen-board risks

- **Memory and WASM.** The 68 nonnegative 31-bit entries have a sound worst-case JSON bound of 1,021 bytes. The writer suppresses excess output and falls back to a small halted state. Large work arrays are static, and order recursion is bounded by ten crates. I found no obvious stack or array violation on valid solver-generated states. The reported 104,480-byte WASM and 4.9 KB native stack measurement were not independently reproduced. The engine's 16-page fast-path cutoff is confirmed at `services/engine/engine/cpp/instance.js:101–102`. Preserve the shared scratch space and measure every increase in static storage.
- **Ragged walls and `MAP_FULL`.** The 225-byte exploration budget is real. Maze 12 is particularly informative. Its finished unit-test map fits in 1,696 bits, yet exploration reaches 1,800 bits and stalls (`experiments/007-stage-a/units.txt:13`, `safety.jsonl:1`). A small hidden maze can fail during exploration even if its completed map would fit.
- **Irregular and mutually blocking crates.** Connected-component extraction merges touching crates. Enclosed unknown regions are assumed solid, and only selected groups of four pushing positions are searched. The synthetic generator also filters for one-at-a-time solvability and excludes holes (`tests/check_solver.py:50–70,138–147`). Its excellent success rate does not cover these harder cases.
- **Reset detection and large teams.** Comparing immutable wall patterns is sound because a caller first requires a different view. A look-alike location can still prevent recovery indefinitely. IDs 30 and above halt permanently. The native 34-ant case confirms that smaller IDs continue painting and calling `done()` despite completion being impossible (`experiments/007-stage-a/units.txt:31`).
- **Other families.** Four-ant Sokoban cannot satisfy `isMaze()`. Piano pieces produce BlockB or BlockC, and ARC panel roles trigger halt. I found no ordinary path to painting or completion on those standard boards. An unfamiliar five-or-more-ant Sokoban with BlockA could be misclassified. The `LOST` exception also permits reset requests before family identification. All 443 recorded ARC runs reached 1,000 turns without errors, but they lack full-duration action-level coverage.

## Anything that should block the chuck1 upload vs. what can wait

**Block now:** Nothing identified. The packaged source matches the reviewed build, the six intended development solves are reproducible in the recorded data, and scoring preserves credit for earlier successes when a subsequent task fails.

**Fix next:** Quarantine late maps, strengthen the replay assertions, preserve partial gathering sets, and correct the order cache and zero-push transitions. These are worthwhile improvements even before the larger Stage B redesign.

**Can wait:** General interleaved crate movement, ambiguous target handling beyond conservative detection, support for teams above 30, and full-duration ARC testing. Keep the current build intact as the baseline against which those changes are measured.