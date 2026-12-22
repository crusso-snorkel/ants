# Code review of the maze 1 solver (Codex)

## Overall verdict

**Maze 1 is convincingly solved. Keep this implementation as a regression baseline.** The recorded results support 493 turns, 882 bytes of peak memory, 570 successful synthetic mazes and five successful fault-injection runs.

The principal risks are unchecked coordinates during frame adoption, insufficient evidence for declaring an ant late, and assumptions about complete maps embedded throughout planning and execution. Maze 3 also has a route-length problem independent of map storage.

This review used read-only source inspection, existing experiment results and an independent calculation on the maze 3 map. I did not build or run the solver.

## Correctness bugs and edge cases

### High — Frame adoption can produce out-of-bounds array accesses

`src/main.cpp:49–55`, `src/world.hpp:102–105`, `src/grid.hpp:21–27`

After shifting frames, `step()` validates the map's origin but never its far corner. A translated box can start inside the grid and extend past index 159. `unpack()` skips out-of-range coordinates, but `merge()` subsequently reads `other[y][x]` unconditionally over the entire advertised box. This is C++ undefined behavior.

Crate and goal coordinates also escape validation. A negative translated coordinate can wrap during eight-bit serialization and later reach unchecked `floorAt()` calls in `spots.hpp` and `route.hpp`.

Validate complete translated rectangles, including any required ring margin, before publishing them. Reject invalid incoming boxes before indexing scratch arrays.

### High — Missing crate tiles can authorize an unsupported `done()`

`src/world.hpp:122–141`, `src/main.cpp:21`

`observe()` treats four visible empty cells inside a remembered 4×4 bounding box, with no visible crate cells inside it, as proof that a crew has departed. An irregular crate with a missing corner can satisfy this condition without ever moving. The transition also clears `CRATE_SHAPE`.

A `LATE` ant then calls `done()` indefinitely outside reset windows. Unanimity protects against an isolated mistake, but the protocol permits multiple ants to make the same unsupported inference.

Require evidence of a committed departure for the current epoch. At minimum, preserve shape rejection and require a previously verified solid footprint before interpreting disappearance as movement.

### High for larger teams — Reset detection can silently corrupt positions

`src/world.hpp:19,54–57`, `src/actions.hpp:44–58`

IDs 0 and 7 share a reset color. If ant 7 paints ant 0's starting tile before a successful joint reset, ant 0 concludes that the reset failed. Its coordinates, epoch and possibly crate progress remain stale.

This is safe for six ants under the current paint convention. It becomes a real protocol defect with eight ants. Enforce the supported team limit until reset detection accounts for shared colors and starting positions.

### Medium — Map conflicts can permanently disable recovery

`src/main.cpp:44`, `src/world.hpp:54–58,77–80`, `src/crew.hpp:67`

An exploration conflict immediately enters permanent `HALT`. A crew conflict triggers abort, but successful reset leaves `errors` intact. On returning to exploration, that ant can halt permanently, preventing every subsequent joint reset and finish.

Separate recoverable localization errors from unsupported-board failures. On recovery, discard or revalidate suspect map data and clear the corresponding error state.

### Medium — Parking and departure assume agreement remains valid

`src/gather.hpp:84–113`, `src/crew.hpp:40–42,87–98`

`present` and `acks` accumulate monotonically. A previously present ant can resume exploring after learning new floor, while its old confirmation remains valid. The plan hash is checked when copied, without revalidation after subsequent map changes. Parking is recomputed locally, and `approach()` ignores `findParking()` failure.

Bind commitments to a stable map revision and invalidate them when geometry changes. Treat failed parking computation as an abort condition. The current four-pusher requirement limits the consequences primarily to stalls.

## Divergence from the design and safety on non-maze boards

**Memory and stack look sound for the current representation.** `state.hpp` packs 502 bits into 527 available bits. `grid.hpp` bounds the complete key set at 914 JSON bytes, including punctuation. The unsigned packing operations and base-3 arithmetic fit their types. Large search structures are static, and I found no recursion or large automatic allocation suggesting a 64 KiB stack breach.

The odd/even push protocol, contested-walk settlement and same-direction ring traversal are consistent with the inspected engine rules for one square crate requiring four pushers.

The finish check is weaker than the design. `crew.hpp:27–37` accepts local agreement without recording aggregate coverage, and a zero-leg plan skips the inspection walk entirely. This is reasonable for a verified square crate with reliable push counts, but unsafe to generalize to arbitrary footprints.

I found no direct accidental ARC paint path under the kit's family definitions. ARC has no `BlockA`, Piano Movers uses `BlockB` and `BlockC`, and four-player Sokoban cannot satisfy `isMaze()`. Unsupported solids can nevertheless participate in fallback paint and reset because `isMaze()` ignores `why`.

The safety evidence has limits. `tests/check_solver.py:report()` checks timeout and absence of paint, without checking individual `done()` actions. `tests/replay.py:59` checks map tiles every 50 turns. The recorded results therefore establish less than the design's claim that every stored tile and every safety action was checked.

## Structural obstacles for maze 3+ and later families

- **Maze 3 exceeds the route representation.** `state.hpp` allows 15 legs. Independent breadth-first search over legal 4×4 placements on practice maze 3, allowing unrestricted direction changes, requires at least **17 straight segments**. The budget experiment independently records 16 face changes. Shared storage alone cannot solve this board.
- **Planner capacity depends on serialization capacity.** `route.hpp:26–40` allocates 3,384 states. A 43×43 map requires 7,396 under its current indexing. Increasing `fits()` alone would introduce array overruns.
- **Distributed maps conflict with local recomputation.** `pick()`, `findParking()`, `planHash()` and `walkTo()` assume every participant has the same complete grid. The proposed carrier architecture needs explicit assignments and a way to navigate with partial knowledge.
- **Family-specific assumptions permeate the core.** The single crate rectangle, four crew members, 24-bit roster, eight-way yielding cycle and maze-specific reset decisions belong behind family-specific planning and coordination interfaces.

## Fix now vs. defer

### Fix now

1. Validate translated coordinates, rectangle extents and all incoming map bounds.
2. Require positive departure evidence for `LATE`, and preserve unsupported-shape failures.
3. Repair conflict recovery and invalidate stale commitments. Handle parking failure explicitly.
4. Expand route capacity and decouple planner storage from serialized map capacity. Seventeen legs fit within the existing metadata budget with wider leg counters.
5. Add regression cases for frame overflow, irregular footprints, reset-color collisions, stale acknowledgments and individual premature `done()` actions.

### Defer to maze 3+

1. Implement shared map ownership, acknowledged transfers, completeness checks and host-side reconstruction.
2. Replace independent parking recomputation with published assignments and partial-map navigation.
3. Introduce footprint-based crates, goal matching, multi-crate ordering and explicit finish coverage.
4. Generalize team sizing, tunnel yielding and reset participation before enabling larger teams or additional families.