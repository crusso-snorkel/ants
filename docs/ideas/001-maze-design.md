# 001: Solving mazes, starting with practice maze 1

Status: version 2, Dec 22, 2026. Maze 1 is built and solved; see Result for what differs from the plan. The solver was reviewed and fixed the same day.
`002-shared-maps-design.md` replaces the shared-map outline in section 7. Revised after the Codex, agy and Grok
reviews in `docs/reviews/2026-12-22-*-maze-design.md`. Those reviews cover version 1. Version 2 has not been reviewed.

## Idea

Ants explore on their own and merge maps when they meet. When its map is complete, each ant walks to its own gathering
spot near the crate. One host plans the crate's route, and everyone copies and confirms it. Four ants push,
checking every push by the paint under their feet. The rest park and wait.

Two engine facts keep this simple:

- **Every ant can count turns**, so all ants share a clock `T` without talking.
- **A crate moves only if all four pushers push.** So all four see the same success or failure on the same turn, and their
  progress counters cannot drift apart. Any one ant can stop the crate by not pushing.

No map, size, task number or answer is stored in the program. Maze 1 numbers below only check the budget.

## 1. Position rules

`x, y` is the ant's position at the start of the current turn. Each step first settles the previous action:

| Last action | How the ant settles it |
|---|---|
| Wait, paint, done | Position unchanged |
| Walk to an empty tile | Moved, unless the next row applies |
| Walk, contested | Not moved if a lower-ID ant that stood beside the tile also claimed it and is now one tile ahead. Needs the rivals' IDs from last turn and their published direction |
| Walk beside a crate | Allowed only on odd turns. Crates move only on even turns, so a crate can never slide into the tile |
| Push (step into a crate tile) | Moved only if the paint underfoot changed as expected (section 3) |
| Joint reset | At the start position only if the ant is not standing on its own color (section 4) |

An ant never walks into a tile that was occupied at the start of the turn.

## 2. Frames, merging and memory

**Frames.** Each ant starts in its own frame, whose ID `f` is its own ant ID. After merging, `f` is the lowest frame ID
seen in the group. **Frames are compared by `f`, never by ant ID**, so an earlier merge is never undone.

**Sync turn.** A walking neighbor's published position is one move old. So two ants with different `f` that see each
other both wait one turn. An ant uses a neighbor's position only if that neighbor's published last action was not a move.

- Shift = neighbor's position minus (my position + offset I see it at).
- The ant with the higher `f` moves *everything* in one step: position, start position, map box, crate, goal tiles and
  destination. Then it adopts the lower `f`.
- Ants already in the same frame can merge maps at any time, since maps do not depend on where the ant stands.
- Two standing ants in the same frame whose positions disagree is a fatal mismatch: go to trouble (section 4).
- After two waiting turns with no result, walk on for a few turns before trying again.

**Map format.** One dense box around the known floor, plus one tile on each side. Each tile is a base-3 digit:
0 unknown, 1 floor, 2 wall. Row by row, 18 digits per value, so a value has at most 9 decimal digits.

- Keys are the letters `A`–`Z`, `a`–`u`: 47 slots, or 846 tiles. The box cannot be larger than the board, because
  floor never touches the edge. So maze 1 always fits, wherever an ant starts.
- **Frontier:** a floor tile with an unknown neighbor. No separate "seen" masks are needed.
- **Crates are stored separately.** Tiles under a crate are floor in the map. The planner adds crate footprints as obstacles.
- **No eviction on maze 1.** If the box outgrows 47 slots, the program switches to shared storage (section 6).

**Reserved values**, one-character keys, each at most 31 bits (ten digits):

| Values | Content |
|---|---|
| 1 | Position, last move, frame ID, ant ID |
| 2 | Rivals from last turn, sync wait, last action |
| 3 | Map box: origin, width, height |
| 4 | Clock, reset count, phase, family |
| 5 | Start position, old paint underfoot, failure count |
| 6–7 | Crate's starting box; goal box |
| 8–9 | Ant IDs ever heard of; ant IDs at their spots |
| 10–11 | Map hash; plan hash, which is also the confirmation |
| 12 | Crew IDs and own slot |
| 13 | Destination, or who I am yielding to and until when |
| 14 | Crate position now, current leg, pushes done in it |
| 15 | Abort, go, and finish-check flags |
| 16–20 | Route legs, three per value: direction, length, way around the crate. Room for 15; maze 1's modeled route has 9 |

**Limit:** 47 map entries of 14 bytes and 20 reserved entries of 15 come to at most **959 bytes**, leaving 65 spare. The program checks
the size before each write.

**Measured on maze 1:**

| Format | Peak map | With reserved values |
|---|---|---|
| Version 1, chunks aligned to the board | 558 | 768 (14 values) |
| Version 1, worst start alignment, two-letter keys | 722 | 932 (14 values) |
| Version 2, any alignment (model) | 657 | 957 (20 values) |
| **Version 2, real C++ in the engine, 6 ants exploring and merging** | – | **945 (20 values)** |

Both reviewers had a point. Grok's 639 bytes fits board-aligned chunks. agy was right that real alignment costs far more, but
its 1,058 bytes did not occur in the sampled maps. Version 1's worst case came close to the limit with fewer reserved values.

**Heap, stack and hash.** Unpacked grids, search queues and plans are static arrays in linear memory, never locals, because
the stack is only 64 KiB. The map hash runs over unpacked digits in shared coordinates, plus crates and goals. It never uses
JSON text, whose key order varies.

## 3. Gathering, planning and pushing

**Spots.** Every ant with a complete map computes the same ordered list and takes the spot for its ID. The list starts at the
topmost, then leftmost, crate. Each spot must:

- lie at least 3 tiles from every crate, so the crate's ring stays clear
- be in sight of another spot, so news can pass along the chain. All six need not see each other
- leave the remaining floor connected, and leave **every spot an open neighbor**

Gathering ants treat all spots as occupied in every path they plan. My model stalled until both of the last two rules were in place.

**Who is missing?** The API does not give the ant count. Ants pool every ID they hear of. IDs run from 0 without gaps, so a gap
means someone is missing. Practice mazes have 4 ants plus 2 per crate, used only as a hint. Maze 1 leaves only when IDs 0–5 are all at
their spots with the same map hash. If the hint never comes true, the host waits 1,000 turns and then goes with everyone it knows of, if at least four.

**Plan and commit.**

1. The lowest ID is host. It finds the shortest route over (crate position, pushing side).
2. It reserves the crate's whole sweep, pusher tiles, side-change paths and approaches.
3. It picks parking **outside everything reserved**, with the same rules as spots. It rehearses the full plan, including the spares leaving.
4. It publishes crew and legs. Others copy them and publish the plan hash as confirmation.
5. When all have confirmed, the host sets "go". Each ant repeats "go" for as many turns as the chain is long, then leaves.

**Push cycle.** No start turn is needed, since pushes only work when all four are ready.

- **Odd turn:** look at the paint on the crate tile ahead (paint shows under a crate). If it equals the paint underfoot,
  paint underfoot with color 1, or 2 if the tile ahead is 1. Otherwise wait.
- **Even turn:** all push.
- **Next turn:** if the paint underfoot is no longer the old color, the push worked. Otherwise it failed.

This works on bare floor and on floor painted earlier. It costs one extra turn per push. Failed pushes are normal while a
pusher is still arriving, so they are simply repeated.

**Side changes.** Ants walk the ring around the crate using move lists the host has rehearsed. Best case in a clear ring is 8 turns to an
adjacent side and 9 to the opposite one. If a wall blocks part of the ring, the planner must find a real path or reject the turn.

**Abort.** An ant goes to trouble if:

- its view contradicts the map or its position
- it sees another crew ant's abort flag, which it copies
- **64 turns pass without a successful push**

The end ants of a face are 3 tiles apart and cannot see each other. The two middle ants pass the flag on, so it crosses the face in 2 turns. During those
turns the crate cannot move, because one pusher has stopped. The 64-turn timer also covers ants that are out of sight, such as mid side change.

## 4. The reset and done protocol

**Every ant always has one of these roles:**

| Role | `done()` | At a reset window |
|---|---|---|
| Unknown family | Never | Never |
| Explorer, or walking to its spot | Never | Only at a fallback window |
| At its spot, before "go" | Never | Only at a fallback window |
| Spare, parked | On every turn outside a window | Always takes part |
| Crew, healthy | Only after its own finish check | Refuses |
| Crew, in trouble | Never | Always takes part |
| Late: finds the crate gone from its start | On every turn outside a window, from where it stands | Always takes part |

**Windows.** Every ant acts on the same schedule: paint your own color underfoot when `T % 256 == 255`, return `reset()` when `T % 256 == 0`. If one ant
refuses, nothing happens. Turns 8,192 and 14,336 are **fallback windows**: everyone except a healthy crew takes part, so a stuck
gathering cannot last forever.

**Did it happen?** On the next turn, an ant standing on its own color did not move. Otherwise it is at its start. An ant's color is 3 + its ID,
which is unique for up to 7 ants. An ant standing on its own start refuses that window and steps away first. For larger teams, colors
repeat, so parking must also avoid the starts of ants with the same color. That part is untested.

**After a reset:** position becomes the stored start, the crate returns to its starting box, and the reset count goes up. Abort, go,
confirmation, crew and legs are cleared. The map, IDs and frame are kept. Everyone gathers again. There is no "crew has left" paint
to go stale: an absent crate is the sign, and a reset restores it.

**No accidental wipe.** Two joint resets in a row would erase all paint. Resets are only allowed on multiples of 256, so two in a row cannot happen.

**Finish check.** Each crew ant returns `done()` only if all of these hold:

1. every planned crate has reached its exact goal corner, by the shared push count
2. after the last push, the two end pushers have walked to the far corners, and all four compare what they saw
3. every crate tile seen is on a goal tile, no uncovered goal tile is in view, and the whole crate has been seen
4. no abort flag is set

If a wall blocks the walk, the unseen tiles must be covered by the map and push count. If the ants have not finished 64 turns after
the last push, the crew goes to trouble and uses the next window. With several crates, the crew inspects each one at the end.

## 5. One-tile tunnels

This replaces "the higher ID backs out".

1. **Who yields.** An ant already holding priority keeps it. Otherwise the lower ID has priority.
2. **Retreat to a known place.** The yielding ant goes to the nearest known tile that is off the other ant's route.
3. **Pass it back.** If a follower blocks the retreat, the follower yields to the same winner, and so on down the queue.
4. **Dead end.** If the yielding ant has nowhere to go, the roles swap.
5. **Hold.** The yielding ant stays until the winner's group is out of sight, or 40 turns pass. Then it plans again.
6. **Escalate.** After 50 turns without progress, retreat farther, by a distance that depends on ID and turn.

Maze 1 has no one-tile tunnels. Its only narrow place is the ring around the crate.

## 6. Turn model

`experiments/003-maze-protocol/model.py`, development mazes only. All 14 now gather every ant; four did not in version 1. Every crate
is routed with all other crates as obstacles, trying other orders if one gets stuck.

| Maze | Ants | Crates | Maps complete | All gathered | Push and turn | Walking | Total |
|---|---|---|---|---|---|---|---|
| **1** | 6 | 1 | 114 | 157 | 240 | 18 | **455** |
| 3 | 6 | 1 | 462 | 604 | 517 | 18 | 1,179 |
| 4 | 8 | 2 | 445 | 474 | 250 | 68 | 829 |
| 8 | 12 | 4 | 1,283 | 1,338 | 590 | 291 | 2,259 |
| 9 | 12 | 4 | 2,169 | 2,179 | 827 | 279 | 3,323 |
| 10 | 14 | 5 | 2,716 | 2,753 | 1,342 | 306 | 4,442 |
| 12 | 6 | 1 | 723 | 727 | 142 | 17 | 924 |
| 13 | 8 | 2 | 833 | 929 | 212 | 75 | 1,253 |
| 15 | 10 | 3 | 1,424 | 1,450 | 500 | 137 | 2,128 |
| 16 | 14 | 5 | 1,505 | 1,577 | 1,017 | 278 | 2,918 |
| 17 | 16 | 6 | 1,687 | 1,746 | 1,228 | 269 | 3,286 |
| 18 | 16 | 6 | 1,727 | 1,769 | 1,390 | 373 | 3,576 |
| 19 | 18 | 7 | 3,199 | 3,389 | 1,435 | 450 | 5,316 |
| 20 | 20 | 8 | 2,127 | 2,252 | 2,019 | 513 | 4,836 |

Every maze has enough parking outside all reserved tiles. On most mazes, gathering spots do lie on the crate's route, including all six on maze 1, so
moving to parking before the first push is required.

**How far to trust this.** The totals include small guesses for agreeing (20) and the finish check (15). The model has **no memory limit**,
so mazes 3 and up leave out the cost of sharing maps. It decides who yields centrally, estimates side changes, and has no failed attempts. One failed attempt
on maze 1 adds up to about 320 turns of waiting plus a new push, so several still fit in 20,000.

The mazes themselves hardly use the tunnel rule. On small boards built to force head-on meetings, 269 of 270 runs gathered everyone; one dead-end case did not
finish within 3,000 turns. The rule is good, not proven.

## 7. Later mazes and families

**Maze 3 and up: shared maps.** Outline only.

- *Pieces.* 5x6 tiles in the shared frame, two-letter keys. An open piece uses two base-3 values (28 bytes). A finished one uses a single value
  with one bit per tile (16 bytes). A piece is finished only when every tile beside its floor has been seen, including across its edges.
- *Room.* About 45 finished pieces beside the reserved values. The development mazes need 7 to 31 per ant if shared evenly.
- *Safe handover.* The giver deletes a piece only after reading the same value in the receiver's memory.
- *When full,* an ant stops exploring and carries pieces toward the crate or the nearest ant. It never drops the only copy. A bit list, or paint on the
  largest boards, records which pieces are finished, so nobody explores them again.
- *Planning.* Only the **carriers** stand in the host's view, not every ant: 2 for maze 3, 3 for maze 12 and 13 for maze 20. The others pass their pieces along the
  chain. The host unpacks them all in one step in static memory. A missing piece shows up as floor leading nowhere, and an ant is sent to explore it.
- *Afterwards* the crew carries route legs only. The paint check does not need the map.

**Irregular crates.** Any four free, reachable tiles on the pushing side will do; a side with fewer than four cannot be used. Pushers may be out of
each other's sight, which the paint check allows. Mazes 18 and 20 have 3 and 4 crate tiles that cannot be seen from outside. Unknown tiles fully enclosed by a crate count as crate.

**Several crates.** All other crates are obstacles, and the order is searched with backtracking. This is needed: nearest-first gets stuck on mazes 8 and 18.
Goal areas are matched to crate shapes, since they are seen only as one set of tiles.

**Shared core.** Clock, position, frames, map store, and the reset and done schedule take two answers from each family: "am I ready for done?" and "do I want a reset?" They do not
assume six ants, square crates or spares.

- **Sokoban:** four ants, all crew, no spares. All four give the finish check and all four take part in resets. It needs a planner that avoids
  dead ends and can interleave crates. Some crates start against walls, so their outline must be inferred from the visible sides.
- **Piano Movers:** its own motion rules. Ants stay put when a piece turns, so the paint check does not apply to turns.
- **ARC:** positive identification only, from seeing an `Input`, `Output`, `Test` or `Answer` tile, or hearing of one. Crates or goal tiles identify the other families.
  **Until then, no ant paints, resets or calls done.** Not seeing a panel is never evidence. Every answer region needs its own finish check.

## 8. What I checked

| Claim | How | Result |
|---|---|---|
| Map packing, sync turn, frame adoption, merging | `tests/check_protocol.py map`, C++ in the engine, tasks 1 and 21 | 12,000 positions and 883,560 map tiles, 0 wrong |
| The sync turn is necessary | Same probe without it | Goes wrong on maze 1: 136 of 498 positions |
| Maze 1 fits in memory | Same probe, 20 reserved values | 945 bytes at peak |
| Paint check on bare and repainted floor, with a late pusher and hidden blockers | `tests/check_protocol.py push`, C++ on a synthetic open room | Every failed push noticed; 3,738 positions, 0 wrong; solved |
| Abort crosses the face | Same | Known on turns 60, 61, 61, 62 |
| A refused and a successful reset are told apart | Same | All ants correct, then pushed again and finished |
| Crates move before walkers; paint shows under crates; consecutive resets wipe paint | `tests/engine_rules.mjs` | 11 of 11 pass |
| Contested walking | `tests/check_probes.py`, from version 1 | 200,000 positions, 0 wrong |

**Not checked:** the planner and side-change moves in C++, spots and parking in C++, commit and "go", the 64-turn timer, fallback windows, late ants,
the finish walk, both probes combined in one program, and everything in section 7. Platform time limits are unknown.

## 9. Riskiest assumptions

1. The pieces work together. Each has been tested alone, not as one program within 1,024 bytes.
2. Side changes run without collisions, also next to walls. This is the largest untested part of maze 1.
3. Ants always reach their spots. The model says so, but it is not the solver.
4. Hidden mazes need four pushers. The engine lets a board change that number, and the program cannot see it. No development maze does.
5. Shared maps work from maze 3 on. Only sizes have been calculated.

## 10. Build order and kill rules

1. Clock, position, map and merging, from the probe. Then gathering.
2. Planner, commit, side changes, pushing, finish. **Goal: maze 1 solved.**
3. Force failures on purpose: a blocked push, an abort, a late ant, a reset. Maze 1 must still be solved.
4. Maze 3 (shared maps), maze 12 (shaped crate and tunnels), then maze 4 (two crates).

| Kill rule | Then |
|---|---|
| **Maze 1:** not solved within two build sessions, or ants still disagree on the plan after confirming the hash | The host hands out one move at a time through neighbors' memory. Slower, but there is time |
| **Open-floor push check:** any wrong position in replays of the synthetic room, including blocked, late and repainted cases, that one session cannot fix | Push only along walls or landmarks, and re-measure |
| **Maze 3 map sharing:** replaced by the kill rules in `002-shared-maps-design.md` | |

## Result

**Maze 1 is solved** in 493 turns, from what the ants sense. Source: 27,950 bytes. Peak memory: 882 of 1,024 bytes. No kill rule was triggered.
`tools/run_tasks.py` and `ants train` agree. All results are in `experiments/004-maze-solver/`.

| Check | Result |
|---|---|
| Made-up mazes in the same style, random starts (`tests/check_solver.py random`) | 570 of 570 solved, slowest 691 turns |
| Forced failures on maze 1: abort early and late, spares that will not leave, a sleeping ant | 5 of 5 still solved |
| Every believed position and stored map tile in those replays | 0 wrong |
| Mazes 3 and 12 | Not solved. The map outgrows one ant after 38 and 53 turns, and all ants then wait |

**Bugs the made-up mazes found.** Maze 1 alone passed with the first three still in place:

1. Parking could seal the way to the first pushing side. It now keeps all four slots reachable, as section 3 asked.
2. A route that starts with a side change has no push to prove everyone has arrived. The crew now forms up from back to front, then leaves in order.
3. Ants planned only around the ants in sight and walked back into parked ones. They now plan around every assigned place.
4. Two ants could sidestep each other forever. Now one ant in eight takes the direct way at any time. This must be longer than the team, so larger teams need a longer cycle.

**Where the program differs from this design:**

- Reserved values take 17 entries, not 20, so the limit is 914 bytes.
- All four pushers change sides in the same direction. Going to the opposite side takes 13 turns, not 9, but nobody can collide.
- At the finish, ants do not compare notes. Each one refuses `done()` unless what it sees is right.
- A board counts as a maze only once an ant with ID 4 or higher is known. Sokoban teams therefore explore, gather and wait.
- An ant that meets something unsupported stops and waits: a full map, a crate or goal that is not 4x4, a second crate, or no route.
- The tunnel rule, map sharing, other crate shapes and several crates are **not built**.

### After the code reviews

The build is now 30,943 bytes. Maze 1 still takes 493 turns; peak memory is 901 bytes. Results are in `experiments/005-review-fixes/`.

| Reviewers' finding | Fix |
|---|---|
| Map boxes could leave the grid after a frame change | Both corners are checked, for our own box, the crate and the goal, and for every neighbour's box |
| An odd crate in a 4x4 box could lead to `done()` | An ant counts as late only if it sees a crew, or a crate that was fully seen is gone, or a crew left paint behind |
| A map conflict stopped an ant for good, so no reset could work | The ant stands still, joins resets, and starts over with an empty map after one |
| Unsupported mazes painted and reset at turns 8,192 and 14,336 | They no longer take part in resets |
| At most 15 route legs | 24. Maze 3 needs 18 |

Also fixed: reset windows missed during a frame change, the "go" delay and the yielding cycle for larger teams, and planner tables that were tied to the map size.

**New bugs found while checking this:**

1. A late ant remembered the crate where the crew had pushed it. After the reset it was wrong for good. It now forgets its map and crate on a reset.
2. Two ants could block each other's last steps to their gathering places. A stuck ant now joins from where it stands.
3. If an ant that had already signed in got lost, the host waited forever for its confirmation. The team now asks for a reset after 64 turns.

| Check | Result |
|---|---|
| Made-up mazes, no forced failure | 765 of 765 solved, slowest 617 turns |
| Maze 1 with forced failures | 19 of 19 solved |
| Made-up mazes with a forced abort or map conflict | 120 of 120 solved, two of them only after the fallback reset |
| Made-up mazes with an ant that sleeps past turn 1,200 or 1,400 | **49 of 60 solved** |
| Mazes with two crates or an odd crate, 15,000 turns | 12 of 12: no paint, no `done()` |

Reserved values take 20 entries again, so the limit is 959 bytes.

**Known weakness.** If the team leaves without a missing ant, that ant may see the crate in two places and give up on the board without knowing that a crew exists.
Then no reset works. That is the 11 of 60 above. It needs an ant to be missing for over 1,000 turns, which never happened without forcing it.

**Update, Dec 22, 2026.** Stage A in `002-shared-maps-design.md` replaced the map format, reset colours, planner and crate handling described here. The weakness above no longer shows: 80 of 80 made-up mazes with a late ant were solved.
