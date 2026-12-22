# Review of 001-maze-design.md (agy, Gemini 4 Neon)

## Overall verdict

**Revise before writing C++.** The core split—dead-reckoned mapping, a single planning phase, and deterministic execution—is promising, and the engine probes are well-executed. However, the design has several fatal protocol flaws (1-turn stale neighbor coordinates on map merge, unverified `reset()` detection and deadlock with late explorers, Maze 1 memory overflow under real key/alignment costs, and silent push-failure desync) that will break even on Maze 1 and collapse on cave/multi-crate mazes.

## Fatal flaws / high-risk issues

1. **1-turn stale coordinates corrupt frame adoption and map merging (Section 1).**
   In [world.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/world.js#L139-L166), `sense().memory` exposes the neighbor's *start-of-turn* snapshot (`shown`). As confirmed in [dead_reckoning.cpp](file:///Users/chuck/src/ants/tests/probes/dead_reckoning.cpp#L7-L20), an ant cannot settle turn `t-1`'s move until turn `t`, so its published `(x, y)` lags by one move whenever it walked on turn `t-1`. An observer cannot tell whether that move succeeded (the rival may have been outside the observer's 5×5 window). Adopting a moving ant's frame in one turn shifts the map by ±1 tile and permanently breaks replica identity.

2. **1,024-byte budget overflows even on Maze 1 (Section 2).**
   [entries.py](file:///Users/chuck/src/ants/experiments/002-maze-budget/entries.py#L15) fixed chunk alignment to `(0, 0)` and priced entries at 15 bytes (1-letter keys). Real ant starts shift chunk alignment: Maze 1 ant 4 already needs 36 full chunks (worst-case 42 in [storage.jsonl](file:///Users/chuck/src/ants/experiments/002-maze-budget/storage.jsonl#L1)), plus ~11 partial "seen" masks = 47–53 entries. Only 93 single-byte JSON ASCII keys exist (excluding `"` and `\`), whereas unknown-bounds relative `(cx, cy)` × 2 layers requires up to 286 keys on Maze 1, forcing 2-letter keys (16 bytes/entry) or a key table. At 16 bytes, 53 entries = 848 bytes, plus ~210 bytes of metadata = **1,058 bytes > 1,024**. Dropping distant "seen" masks on overflow causes infinite re-exploration once full chunks alone exceed budget (Maze 3 is 72 chunks = 1,152 bytes).

3. **Broken `reset()` detection and late-ant deadlock (Section 4).**
   Detecting a joint `reset()` at `T % 64 == 0` via "its view changes" has both false positives (another ant or crate enters/exits the parked ant's 5×5 on turn `64k`, tricking it into snapping to `start`) and false negatives (a parking spot matching the start's static 5×5). Worse, [world.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/world.js#L158) requires **every** ant to return `reset()` simultaneously. If the host starts with 4 ants while a late ant is still exploring (not parked), a troubled crew's `reset()` at `T % 64 == 0` is ignored forever.

4. **Failed-push desync and broken abort propagation (Sections 1, 3, 6).**
   Dead reckoning was only tested without moving crates ([dead_reckoning.cpp](file:///Users/chuck/src/ants/tests/probes/dead_reckoning.cpp#L11-L18)). In [solids.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/solids.js#L69-L76), crates move before walkers—so a moving crate can block a walker—and pushers intentionally step into `BlockA`. When a stray ant blocks the front of a crate (4–10 tiles away, outside all pushers' 5×5 views) on open floor, pushers see an unchanged view and desync silently. Even if one pusher notices a wall mismatch, opposite ends of a 4-tile face are **3 tiles apart** (outside 5×5 visibility), so the other pushers keep marching off-plan. Finally, Section 6 drops the map on Maze 3+ to carry route legs, which disables the Section 3 predicted-5×5 mismatch check entirely.

5. **Gathering geometry cannot scale past 9 ants and blocks passages (Sections 3, 6).**
   Pairwise mutual visibility in a 5×5 view restricts all ants to a **3×3 square (max 9 tiles)**—impossible for Mazes 8–10 and 15–20 (10–20 ants). Even star-gathering around a host (25 tiles max) is brittle with 20 ants and impossible on 48-ant Piano Task 45. Meanwhile, [results.jsonl](file:///Users/chuck/src/ants/experiments/002-maze-budget/results.jsonl#L1-L14) already shows `all_at_crate: null` on 4/14 dev mazes under `meet` (Tasks 9, 16, 17, 20) and 5/14 under `solo` because parked/waiting ants seal corridors and crate rings.

6. **Crate tiles treated as walls and hidden crate interiors (Sections 2, 6).**
   Marking everything except known floor as "blocked" treats a crate's starting footprint as permanent walls, preventing the planner from pushing crates off/through those tiles unless crate footprints are stored separately and OR'd into walkable floor. Also, Section 6's claim that "the crate's outline comes from walking around it" is disproved by [storage.jsonl](file:///Users/chuck/src/ants/experiments/002-maze-budget/storage.jsonl#L12-L14): Tasks 18 and 20 have 3 and 4 interior crate tiles unreachable by 5×5 sight from outside.

7. **Head-on tunnel rule deadlocks in cave mazes (Section 6).**
   Tasks 12–20 contain 317–1,368 one-tile-wide corridor tiles. "Higher ID backs out" fails on 3-ant sandwiches, dead-end tunnels with no turnout, and livelock re-entry when the retreating ant's nearest frontier remains down the same tunnel.

8. **One-shot `done()` check is unsafe on multi-crate and shaped boards (Section 4).**
   A pusher only sees 2 tiles deep into a crate, cannot verify far edges or other crates' placement, and [solids.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/solids.js#L85) requires exact shape-to-pad signature matching. A single premature joint `done()` ends the entire 563-task evaluation streak ([instruction.md](file:///Users/chuck/src/ants/kit_ants_v0.15.0/instruction.md#L33)).

## Medium/low issues

- **ARC exclusion before painting (Section 2):** In [arc.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/public/arc.js#L8-L19), panels have 8-tile floor gaps; ants must rule out ARC only on positive evidence (`BlockA`/`BlockB`/`BlockC`/`Target`, `player_id >= 4`, or peer flag), never by absence of panels at `t = 0`.
- **Paint breadcrumbs conflict with lockstep (Section 2):** Painting "every few tiles" along push routes either requires a separate pre-painting walk or interrupts pushing, and still permits multi-turn drift between marks.
- **Ambiguous gathering crate (Section 3):** "Goes to the crate" is undefined on multi-crate mazes (Tasks 4, 8–10, 13, 15–20); ants need a deterministic canonical rendezvous.
- **Face-change cost underestimate (Section 3):** [engine_rules.mjs](file:///Users/chuck/src/ants/tests/engine_rules.mjs#L76-L111) assumes a completely open 4-sided 1-tile ring; wall-adjacent crates require dynamic pathing around the open sides.
- **Per-call Wasm scrub overhead (Section 7):** [linear-memory.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/cpp/linear-memory.js#L46) zeroes all initial Wasm memory pages on every ant call (`<= 8 MiB`), and [plan_cost.cpp](file:///Users/chuck/src/ants/tests/probes/plan_cost.cpp) only timed unweighted BFS, not Dijkstra with inner face-change BFS.

## Turn budget and scalability

Maze 1 (~325–900 turns) easily fits inside 20,000 turns, and raw travel/push distance is likely feasible even on Maze 20. However, [results.jsonl](file:///Users/chuck/src/ants/experiments/002-maze-budget/results.jsonl) hides the real scaling walls: [budget.py](file:///Users/chuck/src/ants/experiments/002-maze-budget/budget.py#L81) routes each crate **ignoring all other crates**, assumes unlimited memory, and still deadlocks on 4/14 dev mazes during gathering. Scaling to Maze 20 (563 chunks ≈ 9 KiB, 8 crates up to 70 tiles each) fails without a real distributed map or **paint-backed external map/breadcrumbs**, since ants cannot even explore without forgetting which regions peers already mapped.

## Compatibility with later families

- **Sokoban (Tasks 21–35):** Always 4 ants (no spares). Every dev Sokoban board has crates touching walls at start (cannot walk around them to map outlines), Tasks 22 and 26 have crates starting on pads, Tasks 22/23/27/30 exceed single-ant memory (85–99 chunks), and multi-crate boards require joint multi-crate deadlock-aware search rather than one-crate-at-a-time routing.
- **Piano Movers (Tasks 36–50):** [piano.js](file:///Users/chuck/src/ants/kit_ants_v0.15.0/services/engine/engine/piano.js#L34-L48) introduces 15° rotations where pushers stay stationary (`spin ? [] : ants`), swept-tile chain collisions that break walker dead reckoning, pinned gates (`BlockC`), and 48 ants on Task 45—incompatible with both the 5×5 gather model and grid-only crate planner.
- **ARC (Tasks 51–683):** Reuses clock, dead reckoning, and `done()` cleanly once family detection strictly precedes any painting or periodic `reset()`.

## Prioritized design changes before C++

1. **Require a 1-turn stationary handshake before frame adoption/merging.** Only adopt a neighbor's `(x, y)` and merge maps when `neighbor.memory["d"] == 0` (it waited/painted last turn), or have two meeting ants both `wait()` one turn to exchange settled coordinates.
2. **Fix memory packing and use paint for exploration state.** Stop storing per-chunk "seen" masks in RAM; use paint (once ARC is positively ruled out) for visited/frontier breadcrumbs or drop to a 2-bit/tile packed representation using base-64/custom-key indexing with explicit origin offset so Maze 1 comfortably fits with ≥250 bytes spare. Always store crate footprints separately from wall bits (and flood-fill enclosed interiors for >5-wide crates).
3. **Replace open-loop lockstep pushing with lightweight heartbeat + paint verification.** Have the host plan *once* and pass compact route legs `(dir, steps)` to the 4 pushers (avoiding replica divergence and per-turn replanning). To detect failed pushes on open floor without relying on walls, paint a parity/alternating color under pushers' feet (or every step along a single pusher's lane) so a failed push immediately shows the wrong paint underfoot on the next turn; propagate aborts across the face via a 2-turn relay if pushers are >2 tiles apart.
4. **Harden the `reset()` and `done()` protocols.** Mark each ant's parking tile with a dedicated paint color (never equal to start) and detect `reset()` only via static tile/paint change (ignoring `Player`/`BlockA`). Wait for **all** ants to park (or enforce a global phase deadline where late ants stop and join the `T % 64 == 0` reset window) before allowing resets. Only call `done()` after all crates in the plan are placed and verified across their footprints.
5. **Replace "gather in one 5×5" with a chain/relay rendezvous and non-blocking parking.** Pick parking spots on dead-end leaves or map-graph non-articulation points off the planned crate routes (verify via graph cut check, not ad-hoc distance). For >6 ants, use a sequential check-in/relay at a canonical landmark (e.g., lexicographically smallest crate) rather than fitting all ants in one 5×5.
6. **Add a proper tunnel-yielding and crate-aware dead-reckoning rule.** Extend dead reckoning to detect walker-blocked-by-moving-crate cases, and replace "higher ID backs out" with corridor-reservation / backtrack-to-junction with a temporary ban on re-entering the yielded tunnel.
7. **Upgrade the planner for multi-crate collisions early.** Include static/other crates as obstacles in `push_plan` and plan crate order explicitly so Maze 4+ and Sokoban don't require a rewrite.
