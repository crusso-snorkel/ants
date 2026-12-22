# Review of 001-maze-design.md (Codex, ASTRA 6.3)

## Overall verdict

**Lockstep execution is worth pursuing for maze 1, but the design needs another pass before implementation.** The engine supports deterministic pushing, simultaneous execution and persistent communication. The main weaknesses are establishing a trustworthy shared state, detecting divergence and recovering collectively. The budget experiments establish promising route lengths but provide little evidence that the proposed coordination protocol will finish.

## Fatal flaws / high-risk issues

### 1. Shared coordinates can silently corrupt maps (§1)

A neighbor publishes its position before its move resolves. On the next turn, its visible location has changed, but its published position may still describe the previous turn. An observer cannot necessarily determine whether that move won a contest outside its own view.

`tests/probes/dead_reckoning.cpp` establishes that an ant can reconstruct **its own** walking position. It does not establish that another ant can reconstruct it.

Require a stationary synchronization turn before adopting a foreign frame or merging maps. Publish a confirmed position, frame ID and epoch. Transform all coordinates together, including crate observations, targets and pending destinations.

### 2. The memory model lacks a safe degradation strategy (§§2, 6)

`experiments/002-maze-budget/entries.py` samples every fifth turn, uses one chunk alignment and assumes unlimited underlying knowledge. Its 601-byte maze 1 result is an estimate. `storage.jsonl` gives 42 floor chunks at the worst alignment. At 16 bytes each, those consume 672 bytes before frontier masks and metadata.

Dropping seen masks can repeatedly recreate eliminated frontiers. Conversely, treating forgotten observations as confirmed walls can prevent exploration from finishing.

Specify the encoding, reserved metadata budget, frontier semantics and eviction policy explicitly. Shared storage also needs ownership, transfer acknowledgment and a way to find missing chunks. An evenly divided theoretical capacity does not establish that exploration can maintain that distribution.

### 3. Failed pushes need an observable result (§§2–3, 7)

Periodic paint marks leave indistinguishable stretches of open floor. A blocked push can leave all four ants seeing precisely their expected surroundings while their internal positions advance incorrectly.

There is a straightforward solution for ordinary crates. Before each uncertain push, have each pusher paint its current tile a color different from the paint visible under the crate tile immediately ahead. Push on the following turn, then inspect the tile underfoot. Success and failure now have different observations.

`engine/world.js` exposes paint independently of occupancy, and `engine/solids.js` advances accepted pushers with the crate. This costs one additional turn per protected push. Use it universally in the first implementation.

### 4. Gathering and parking require route reservations (§3)

Connectivity alone is insufficient. On maze 1, parking at `(7,10)` lies outside the initial crate ring and leaves the floor connected, yet obstructs the crate's westward exit (`environment/tasks/train/001.json`).

Reserve the complete crate sweep, pusher positions, face-change paths and approaches before selecting permanent parking. Include spare evacuation in rehearsal.

Also distinguish mutual visibility from host visibility. All mutually visible ants must fit within a 3×3 bounding box. A host can see a 5×5 area, but participants at opposite edges cannot see each other. The four pushers on a 4×4 face already exceed mutual visibility.

### 5. The reset protocol can deadlock indefinitely (§4)

A single pusher detecting divergence cannot force the other three to enter recovery. A late explorer can also veto every scheduled reset. `world.js` requires unanimity and provides no explicit reset acknowledgment.

The proposed view-change test is fragile because nearby ants and paint can change independently. Persistent departure marks can also mislead explorers after a reset restores the crate.

Introduce explicit execution epochs, abort propagation and an agreed recovery deadline. For maze 1, gather all six before departure. Establish a globally scheduled fallback reset that every ant honors if the attempt remains unfinished, and invalidate stale protocol state afterward.

### 6. Tunnel yielding lacks a progress guarantee (§6)

The higher-ID ant may have followers behind it, no nearby passing place, or another conflicting encounter during retreat. It may immediately re-enter after backing up.

Define retreat to a known junction, propagate yielding through queued ants and retain directional priority until the opposing group clears the tunnel. Detect repeated configurations and escalate to a longer retreat.

## Medium/low issues

- **Map agreement (§3).** Equal hashes establish neither completeness nor agreement on crew assignments, crate identity, ordering or start time. Commit a canonical plan with explicit acknowledgments.
- **Face changes (§3).** `tests/engine_rules.mjs` searches an unobstructed ring with interchangeable ants. Its assertions allow up to 10 and 15 turns. Retain actual move sequences and validate assigned identities and obstacles.
- **Crate reconstruction (§6).** `storage.jsonl` reports three hidden crate tiles on maze 18 and four on maze 20. Walking around the outline cannot always reveal the complete footprint.
- **Finish verification (§4).** The near-edge test is useful for an isolated square pad. `solids.js` checks exact origins and shape signatures for every target. Multi-crate completion needs stronger evidence.
- **Probe coverage (§7).** The flood-fill benchmark excludes joint movement search, serialization and rehearsal. Respect the 64 KiB stack limit in `instruction.md`.

## Turn budget and scalability

Maze 1 has ample apparent slack. Adding paint before all 74 pushes raises the nominal estimate from roughly 325 to 399 turns. Spend that margin on synchronization and verification.

The larger estimates are substantially weaker. In `results.jsonl`, the sharing model fails to gather everyone within 6,000 turns on mazes **9, 16, 17 and 20**. Its gathering condition merely requires reaching within three tiles of any crate. It also merges newly observed maps immediately and uses randomized sidestepping.

`budget.py` computes each crate route independently, ignoring other crates, and estimates face changes from one ant's reachability plus a queueing allowance. Maze 20's 1,266 pushing turns are encouraging, but the proposed 6,000–7,000 total remains unsupported. Measure complete executions including failed attempts, storage transfers, parking and recovery.

## Compatibility with later families

**Sokoban** can reuse mapping and execution, but needs reversible planning, deadlock detection and potentially interleaved crate moves. Four ants leave no spare capacity for coordination failures.

**Piano Movers** can reuse synchronization. `engine/piano.js` implements contact chains, swept collisions and rotations that leave pushers stationary. It needs separate motion and observation models.

**ARC** can reuse walking and communication. Require positive family identification before using paint as scratch storage. Completion needs acknowledgment from every assigned answer region.

## Prioritized design changes before C++

1. Specify confirmed-coordinate exchange, canonical map merging and exact byte accounting.
2. Define a six-ant maze 1 protocol with explicit roles, plan acknowledgment, abort propagation and guaranteed recovery deadlines.
3. Adopt paint-based push verification and test blocked pushes on featureless floor.
4. Plan parking, approaches and face changes jointly against the complete reserved route.
5. Extend the existing simulation to enforce real memory limits, delayed snapshots, tunnel arbitration and reset behavior. Require repeatable end-to-end maze 1 completion.
6. Before maze 3, establish a working distributed-storage protocol. Before multi-crate mazes, add footprint uncertainty, interference-aware planning and global completion verification.