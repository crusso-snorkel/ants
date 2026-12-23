# Design review of 002-shared-maps-design (Grok)

## Overall verdict

Stage A is the right next build: the codec numbers in `experiments/006-map-coding/` match section 1, and finished maps of mazes 3–10 really are a few hundred bits (`codec.jsonl`: 320 to 960). The design is not ready to implement as written. The peak-size case for maze 10 rests on a pass-through team (`team.cpp`), the 1 MiB static-memory claim is low, the current planner cannot run on these boards, and 8-ant reset colours are still broken in `src/`. Stage B’s depot is a plausible sketch and the least tested part of the note (section 8.3). Build the coded map, coordinates, overflow rule, and real-exploration measurement first; do not start keepers until maze 10 has been replayed under engine collision rules.

## Stage A risks

**Codec on unseen or ragged maps.** The integer coder in `codec.hpp` learns only from the map it is packing, and every development snapshot round-tripped (`codec.jsonl`, `rows_wrong: 0`). That does not make Stage A safe on hidden boards. Mazes 1–10 compress because walls are regular; mazes 12–20 cost about 0.6–0.7 bits per tile (section 1). A hidden maze the size of maze 8 with cave walls would be thousands of bits and would miss the one-ant budget. Section 9’s kill rule is a human stop. The solver needs an automatic overflow path: keep last turn’s map, never write a truncated one (section 2), and change role instead of `halt(MAP_FULL)` as `src/main.cpp` does today.

**Memory ceiling under real exploration.** `team.cpp` lets ants walk through each other, never waits, never resets, and checks size every 10 turns. Maze 10 peaks at **1,440 bits** (`team.jsonl`), against **1,705** bits left while exploring (section 2): 265 bits of slack. Collisions, the two-turn frame sync in `src/main.cpp`, and tunnel waits keep maps in more pieces for longer, and section 1 already notes that extra blobs cost bits. Maze 9 is already at 1,280. Re-measure peaks in the engine before treating maze 10 as Stage A. The overflow turn 300 on maze 10 is against the 1,300-bit district budget, not the 1,705 exploring budget; the design should not mix those two ceilings.

**Runtime, WASM, and static memory.** Native decode is about 25–29 ns/tile (`codec.jsonl`). The 25 second maze-10 estimate (section 3.6) counts one decode per ant per turn. Merging decodes every neighbour, then codes again, and WASM will be slower than the native timing. The 120 second kill rule is the right gate; measure it in the kit engine, including merges. Static memory is understated: `counts[3][1<<14][2][2]` alone is **384 KB**, not “about 270 KB”. Today’s solver is already near 530 KB. `instance.js` keeps the fast restore path only while the image is at most 1 MiB (`initial>16` pages). A maze-10 planner at 92×92×4 states is about 430 KB if it keeps the current `route.hpp` layout. Codec plus a grown planner can leave the 1 MiB path even if 16 MiB still holds.

**Planning order and performance.** `src/route.hpp` still uses `PLAN_TILES = 2048` and an O(n²) scan for the next Dijkstra state. Maze 4 is already 50×50. Mazes 4, 8, 9 and 10 need the multi-crate order search in section 5: `model.jsonl` used 27 route searches on maze 8 and 5.6 s in Python. The host must plan with a heap, a hard time bound, and saved progress (section 8.5). `EXPECTED = 6` and `roster >> 7` in `src/gather.hpp` and `src/actions.hpp` still assume a tiny team.

**Irregular crates.** Development mazes 1–10 are all 16-tile 4×4 crates; 12–20 are not. Stage A can keep the current 4×4 halt. Do not treat “four ants somewhere on the pushing side” as proven for hidden boards: `solids.js` uses `pushersRequired`, default 4, and a board may name another number. Enclosed crate tiles must be inferred; large practice crates have many interior tiles that a 5×5 never sees.

**8+ ant reset colours.** `ownColour()` is `3 + id % 7` (`src/world.hpp`). Maze 4 already has 8 ants, so IDs 0 and 7 share colour 3. Section 5’s fix is the right one: do not paint a colour-mate’s start, carry those starts with the roster, and skip the window until they are known. The 7-ant guard must stay until that rule is in the solver. This belongs in Stage A, before maze 4.

Coordinates must change in the same step. Positions are 8-bit with origin `MID = 80` (`src/grid.hpp`). Maze 8 is 78 wide, so a start near one edge already walks off the 160 grid.

## Stage B risks

**Rendezvous across 4–13 groups.** `team.jsonl` matches section 1: first overflow at turns 100–220, with 4 groups on maze 12 and 13 on maze 19. On mazes 9, 12, 16 and 18, `everyone_heard_of` is 0. Routes home, frame adoption, and leading keepers to a new origin are specified in section 4 and untested. A group that has not yet met the lowest frame does not know the depot.

**Keeper congestion.** The host sees a 5×5, so keepers must stand within 2 tiles. Maze 16 needs 8 keepers; ant 0’s start has only **17** floor tiles in that window. Maze 20 needs 11 keepers plus a host in a 20-tile window. Maze 19’s origin is a 5-tile horizontal run and sits 5 steps from a crate. Section 8.6 is right that home may have to move; the design should say how, with a deterministic open-tile rule and a free lane.

**Handover races.** The four-turn hash protocol (section 4) is the right shape, and 001 already requires hashes over unpacked tiles, not JSON. Gaps remain: one host buffer serialises every giver; the giver must stand in the host’s 5×5; a coded-map hash changes when the box grows even if old tiles did not; two hosts can form while groups are still split. Losing a tile is recoverable (section 9). A wrong tile is not.

**Long-route drift.** Explorers follow legs by position, with only a trip map. Shortest paths from ant 0 already need **43** straight legs on maze 16, **46** on maze 18, and **36** on maze 20. Two routes of 20 legs (section 2) are too short. Position checks in 001 have zero errors only on small boards (section 8.4). A drifted handover writes tiles in the wrong place.

**Keepers pushing with shards.** Section 4 is right that keepers must push: maze 12 has 6 ants, 3 districts, and a crew of 4. While a keeper is away the host cannot see that district, so planning every crate before anyone leaves is required. Failure modes: a keeper-pusher that never returns; a reset while shards are scattered; the host joining the crew and leaving nobody to rebuild the map; 602 + 1,300 bits leaving little room if the pusher also needs a local map. Maze 12 and 15, with 2 explorers, are the tight turn cases (section 7).

## Answers to the three open questions

**1. Should Stage A come before any sharing?** Yes. Mazes 3, 4, 8 and 9 stay under 1,300 bits even at peak (`team.jsonl`: 424, 512, 1,104, 1,280). The same codec, hash, and overflow rule are what Stage B districts need. Do not delay the depot design until Stage A is perfect, and do not start maze 12 until maze 10 has survived real collisions. If maze 10’s engine peak exceeds the exploring budget, use the depot there, as section 9 already says.

**2. Is 1,300 bits per keeper the right size?** Yes as the district and explorer-trip cap, with little room to shrink. At 1,000 bits, maze 20 needs 15 districts; at 700 it needs 23, more than 20 ants (`team.jsonl`). Keepers themselves can hold more than 1,300: their state is about 250 bits (section 2). Larger keeper districts would cut the 11-keeper crowd on mazes 18–20. Explorers should still turn back near 1,100–1,300. Leave the JSON byte check; 1,300 bits is not the same as spare bytes after keys and 31-bit packing.

**3. Should home be the lowest-ID start or the first crate?** Use the frame origin for the first depot. Filling starts at turns 100–220, often before a crate is the natural meeting place, and every ant already has a start tile. The first crate is the wrong first rendezvous for groups that have not seen it. After the map is complete, the host may move the depot off crate routes (section 4 already allows this). Ant 0’s start is not always a good standing place, so “origin” should mean a deterministic tile near that start, not necessarily the start tile itself.

## Changes before Stage A vs. can wait for Stage B

**Before Stage A**

1. Re-run maze 8–10 peaks with engine collisions, sync waits, resets, and per-turn size checks; keep the 1,440 / 1,705 comparison honest.
2. Put the real coder in the solver with 10-bit coordinates, box-relative origin, crate and goal marks in the map, and the section 2 overflow rule.
3. Recount static memory with the 384 KB tables and a planner large enough for maze 10; stay inside 16 MiB, and note if the 1 MiB fast path is lost.
4. Replace `PLAN_TILES = 2048` and the O(n²) Dijkstra; add a bounded multi-crate order search before mazes 4, 8, 9 and 10.
5. Fix 8+ ant reset colours and drop the 7-ant guard only after that; maze 4 cannot ship without it.
6. Time decode, code, and neighbour merges on maze 10 in the kit engine against the 120 second kill rule.
7. Hash unpacked tiles in shared coordinates; keep maze 1, made-up mazes, and fault checks green.
8. Make overflow a role change, not a permanent halt, so a ragged hidden maze can fall through to sharing later.

**Can wait for Stage B**

1. Depot roles, routes home, leading keepers across a frame merge, and the handover state machine.
2. Raising the 20-leg route cap, landmark checks on long trips, and the optional paint trail in section 6.
3. Moving home for congestion, free lanes, and keeper parking inside the host’s 5×5.
4. Irregular crates, interior-tile inference, and shape-to-goal matching (practice 12+).
5. Keepers leaving to push, host-not-pushing rules, and planning the next crate only after shards return.
6. One-tile tunnel traffic around home, two crews at once, and the maze-12 two-session kill rule.
