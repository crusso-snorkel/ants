# Design review of 002-shared-maps-design (Codex)

## Overall verdict

**Approve Stage A with revisions. Stage B needs a protocol experiment before implementation.**

The compression result is convincing enough to justify changing the solver. The claim that Stage A covers every development maze through 10 is premature. The current planner cannot even represent maze 4, the static memory estimate is wrong, and the proposed reset protocol has a correctness hole.

Stage B's largest risk is getting the team together while preserving information. The district capacity calculations are useful, but they establish very little about whether a working depot can form.

## Stage A risks

**Codec and peak memory (§§1–3).** `experiments/006-map-coding/codec.jsonl` records 700 successful round trips. Good evidence for the codec itself. However, `codec.cpp` tests single-ant snapshots, while `team.cpp` measures encoded sizes without decoding them. Neither exercises persistent JSON packing, frame changes or corrupted inputs.

I independently measured every changed map using an in-memory reproduction of the integer coder against the collision-aware gathering model in `experiments/003-maze-protocol/model.py`.

| Maze | Reported peak | Collision-aware model | Forced returns to starts at turns 300 and 600 |
|---|---:|---:|---:|
| 8 | 1,104 | 1,120 | 1,160 |
| 9 | 1,280 | 1,304 | 1,176 |
| 10 | 1,440 | 1,312 | 1,352 |

These simulations retained learned maps and used modeled movement and waiting. They did not exercise the actual solver's reset protocol. The results support feasibility, with no guarantee of a worst-case bound.

The hidden-board risk is substantial. Maze 12 costs 2,424 bits despite having only 3,360 tiles. A similarly ragged 92×92 board could easily exceed 5,000 bits. The overflow rule currently depends on an unbuilt Stage B. Specify what an overflowing Stage A ant actually does, including how it avoids repeatedly rejecting the same merge.

Recalculate the budget after widening coordinates, roster masks, box dimensions, hashes and reset metadata. `src/state.hpp` currently allocates seven bits per box dimension and six per leg length. The proposed 1,705 bits are provisional.

**Runtime and static memory (§3).** `codec.hpp` declares `counts[3][16384][2][2]` as `uint16_t`. That array alone occupies **393,216 bytes**, exceeding the claimed 270 KB. Every codec invocation clears it.

`src/route.hpp` limits planning to 2,048 tiles. Maze 4 needs 2,500 and maze 10 needs 8,464. Simply resizing the four planner arrays for maze 10 adds approximately 334 KB. Combined with the quoted 530 KB baseline and actual codec tables, this exceeds the proposed 1 MiB target. The kit documents a 16 MiB hard limit.

The 25-second estimate assumes native encode speed equals measured decode speed and excludes neighbor decoding. `instruction.md` specifies fresh C++ state every call, so unchanged maps still require decoding whenever navigation needs them. Benchmark complete WASM turns, especially crowded gathering turns. Skip unnecessary encoding and neighbor decoding, and reuse scratch storage across planning and coding.

**Multiple crates (§5).** `experiments/003-maze-protocol/model.jsonl` reports 27 route searches for maze 8 versus five for maze 10. Complexity depends heavily on assignment and order. The model uses a heap and a 40-second search budget. `planRoute()` scans every state to select each next vertex, giving quadratic worst-case behavior.

Search crate-to-goal assignments and order jointly, memoize failed arrangements, and impose a deterministic resumable search budget. Include crew access, return paths and parking. The model walks directly between crates, whereas §5 returns the crew home each time. Its turn estimates omit that difference.

**Irregular crates (§5).** Four free contact tiles may be unreachable simultaneously. Concave outlines can have disconnected walking paths, and enclosed unknown cells could be holes. Require explicit four-ant approach and side-change paths. `src/crew.hpp` also aborts upon seeing any crate outside the expected rectangle, which must change even for multiple square crates.

**Reset colors (§5).** `ownColour()` currently uses seven colors. Switching to eight changes the collision pairs to IDs 0 and 8, etc. More importantly, skipping a reset does not remove paint left during an earlier refused window. A later successful reset can land an ant on stale matching paint. The kit explicitly preserves paint. Require a proven start-tile exclusion invariant **before painting**, including incomplete rosters, frame changes and lost ants. The roster alone cannot establish that every color mate is known.

## Stage B risks

**Rendezvous (§4).** A full singleton returning to its own start and becoming a stationary keeper can remain isolated forever. The proposed messenger requires contact that may never occur. `team.cpp` also computes groups from accumulated individual rosters, an imperfect proxy for connected groups. Require active scouts, repeated patrols, and an explicit recovery rule for a depot with no explorers.

**Congestion.** The 24 visible positions are an upper bound. Counting accessible floor candidates around development starts, excluding crates and the center, gives only ten at some starts on mazes 18 and 20. Eleven keepers cannot fit there even before reserving a handover lane. Select a reachable depot site using connectivity and traffic checks.

**Handover.** At t+2 the giver deletes before keeper acceptance. A refusal, host replacement or reset leaves the host buffer as the sole copy. The proposed fallback of making the giver a keeper is then ambiguous. Retain the giver's copy through durable keeper acknowledgment. Bind acknowledgments to frame, epoch, sender, sequence, rectangle and payload. Reject §9's permission to lose tiles. A missing district may contain the only evidence of an unexplored branch.

**Routes and pushing.** My minimum-leg search on development maze 16 found reachable tiles requiring 20 straight legs from ant 0's start even with perfect map knowledge. The proposed allowance has no detour margin. Add route checkpoints, landmark validation and bounded recovery. Freeze shard ownership during pushing, verify return routes against the moved crates, and define recovery if a carrying pusher aborts or resets. The host must never plan from an incomplete district set.

## Answers to the three open questions

1. **Stage A first? Yes.** It has strong experimental support and directly benefits the challenge's consecutive-pass scoring. Make overflow and codec interfaces compatible with later sharing.
2. **1,300 bits per keeper? Yes, provisionally.** `team.jsonl` shows that reducing this to 1,000 increases maze 15 from seven keepers to nine, leaving zero explorers after the host. Keep 1,300 as a target and measure actual serialized role transitions.
3. **Frame origin or first crate? Frame origin.** It is deterministic and survives crate movement. Use it as a rendezvous reference, with a separately advertised physical depot chosen for capacity and access. Different groups can discover different crates first.

## Changes before Stage A vs. can wait for Stage B

### Before Stage A

1. Correct static and persistent memory budgets, resize the planner and replace linear minimum selection.
2. Specify atomic overflow behavior, bounded codec reads and writes, and canonical map hashing including coordinates and marks.
3. Require every-turn replay checks under collisions, delayed ants, resets, fragmented exploration and synthetic ragged walls. Measure complete WASM runtime.
4. Prove reset-paint safety before removing the seven-ant guard.
5. Define multi-crate assignment, order, frozen starting marks and finish validation before attempting maze 4.

### Can wait for Stage B

1. Simulate rendezvous with real capacity limits, isolated groups, moving depots and blocked approaches.
2. Implement durable handover acknowledgments and test interruption at every transfer turn.
3. Validate online district splitting, route capacity, keeper mobility and recovery after failed pushes.
4. Generalize irregular-crate movement using explicit reachable contact paths before relying on the large-maze turn estimates.