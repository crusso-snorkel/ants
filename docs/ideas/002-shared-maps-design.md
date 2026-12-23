# 002: Larger mazes: code the map first, share it only when it no longer fits

Status, Dec 22, 2026: **stage A is built and solves mazes 1, 3, 4, 8, 9 and 10**. Stage B is still only a design. The design was reviewed by Codex, agy and Grok; the stage A code was reviewed by the same three, and the fixes are listed under "Review fixes". Where stage A differs from sections 2, 3 and 5, the section "Result: stage A" at the end is right. Builds on `001-maze-design.md` and replaces the shared-map outline in its section 7.

## Summary

**Mazes 3, 4, 8, 9 and 10 do not need shared maps.** Today a map takes 1.7 bits per tile. If each tile is predicted from the tiles already
decoded around it, the whole map fits in one ant, half-explored states included. Mazes 12 to 20 still need sharing, but one copy
takes 3 to 11 ants, not the whole team.

So there are two stages:

- **Stage A, coded maps.** Every ant keeps the whole map, as on maze 1. Only the storage format changes. Covers mazes 3 to 10.
- **Stage B, a depot.** For mazes 12 and up. Some ants stand together as *keepers*, each holding one *district* of the map. A *host* in the middle
  sees them all, rebuilds the full map every turn and hands out routes. Everyone else works from a route and a small local map.

The old fallback in 001, "store the map in paint", is dropped (section 6).

## 1. What was measured

`experiments/006-map-coding/`, development mazes only. A working C++ coder packed and unpacked 14 mazes at many stages of exploration.
Every map came back exactly. Crates and goals are included.

- *Peak* is the largest map any ant held while a whole team explored and merged, checked every 10 turns.
- *Districts* is how many ants hold one copy at 1,300 bits each.
- *Fills at* is the turn when the first ant passes 1,300 bits.

| Maze | Size | Ants | Crates | Bits today | Bits, finished | Bits, peak | Districts | Fills at | Separate groups then |
|---|---|---|---|---|---|---|---|---|---|
| 1 | 29x29 | 6 | 1 | 1,448 | 232 | 352 | 1 | never | |
| 3 | 43x43 | 6 | 1 | 3,184 | 320 | 424 | 1 | never | |
| 4 | 50x50 | 8 | 2 | 4,306 | 432 | 512 | 1 | never | |
| 8 | 78x78 | 12 | 4 | 10,478 | 728 | 1,104 | 1 | never | |
| 9 | 85x85 | 12 | 4 | 12,443 | 888 | 1,280 | 1 | never | |
| 10 | 92x92 | 14 | 5 | 14,577 | 960 | **1,440** | 1 | 300 | 2 |
| 12 | 60x56 | 6 | 1 | 5,787 | 2,424 | 2,488 | 3 | 120 | 4 |
| 13 | 72x68 | 8 | 2 | 8,432 | 3,400 | 3,376 | 4 | 140 | 5 |
| 15 | 92x88 | 10 | 3 | 13,943 | 5,648 | 5,664 | 7 | 220 | 8 |
| 16 | 100x96 | 14 | 5 | 16,533 | 5,968 | 6,032 | 8 | 130 | 10 |
| 17 | 108x101 | 16 | 6 | 18,786 | 7,584 | 7,472 | 10 | 130 | 8 |
| 18 | 116x106 | 16 | 6 | 21,176 | 8,328 | 8,288 | 11 | 160 | 9 |
| 19 | 124x112 | 18 | 7 | 23,918 | 8,768 | 8,776 | 11 | 100 | 13 |
| 20 | 132x118 | 20 | 8 | 26,825 | 8,968 | 9,208 | 11 | 100 | 9 |

**Why it works.** Mazes 1 to 10 have straight walls, so most tiles are easy to predict. The walls of 12 to 20 are ragged and cost about 0.6 to 0.7 bits per
tile. The coder learns only from the map it is coding. It contains no maze, size or grid spacing, and any map survives, only at a higher price.

**Limits of the measurement.** Ants pass through each other in the team run, and it uses no reset or waiting. More separate blobs mean more bits, so real
peaks may differ. Bits for separate districts add up to 18 to 23% more than one map on mazes 15 to 20, because each district learns from nothing.

## 2. Memory budget

68 one-letter entries of 31 bits fit in 1,024 bytes at the longest value (15 bytes each, 1,022 with braces). That is 2,108 bits.

| Use | Bits | Left for the map |
|---|---|---|
| State today, with route legs | 602 | 1,488 (48 entries) |
| Exploring: no legs stored (216 bits less) | 386 | 1,705 (55 entries) |
| Keeper: position, box, district version, handover fields | about 250 | about 1,850 (plan on 1,300) |
| Explorer in stage B: state plus two routes of 20 legs, 10 bits each | about 790 | about 1,300 |

Maze 10 needs 1,440, so it fits while exploring and is tight with legs. Legs and map are never needed together at the peak: once the map is
finished it takes 960. Crates and goals move into the map, so their fields leave the state.

**Overflow rule, both stages.** The ant codes the new map *before* choosing an action. If it does not fit, it keeps last turn's map and changes role (section 4).
It never writes a cut-off map. A check on the exact byte count runs before `step()` returns.

## 3. Stage A: coded whole maps

1. **Format.** Box position and size, then the coded tiles in reading order: unknown, floor, wall, plus a crate mark and a goal mark on floor.
   Three neighbour contexts are mixed by how well each has predicted. Integers only, so every ant decodes the same.
2. **Crates and goals live in the map.** That removes the 4x4 limit, the single crate and the goal box from the state. Marks record *starting* places,
   so they are written only while no crew has left.
3. **Merging** works as today: decode the neighbour's map, combine, code again. A hash of the coded map skips neighbours that have nothing new.
4. **Coordinates.** Positions become 10-bit numbers. The working grid stays 160x160 but starts at the known box, not at the frame's origin. Maze 20 is 132 wide,
   so today's fixed centre at 80 would overflow.
5. **Static memory.** The coder's tables take about 270 KB beside today's 530 KB. The total must stay under 1 MiB, where the kit's fast path ends.
6. **Speed.** Decoding takes about 25 ns per tile natively: 0.2 ms for maze 10. With 14 ants for 4,442 turns, decoding and coding once a turn is about 25 seconds.
   Ants that only follow a route skip it. The platform's time limits are unknown.

Then maze 3 is maze 1 with a larger map and 18 legs, which now fit. Mazes 4, 8, 9 and 10 also need section 5.

## 4. Stage B: the depot

### Finding each other

Ants fill up after 100 to 220 turns, while the team is still 4 to 13 separate groups. So a depot cannot be agreed beforehand.

1. **Home is the origin of your frame**, which is the start tile of its lowest ID. Every ant always keeps a **route home** as a list of straight legs. Whoever adopts a
   frame also copies the other ant's route home and puts the path between them in front. Loops are cut out when a route crosses itself.
2. **A full ant walks home.** If nobody is there, it stands there as the first keeper.
3. **Two groups meet.** The higher frame joins the lower, as today. If the joining group already has keepers, one ant that knows both homes walks back and leads them
   over. It gives each keeper the route. They carry their districts with them and shift their boxes by the frame offset.

### Roles

| Role | Where | Holds |
|---|---|---|
| Host: lowest ID among the ants at home | Centre | No district. A mailbox and one transfer buffer |
| Keeper | Within 2 tiles of the host, so up to 24 | One district: a box and its coded tiles |
| Explorer | Out, or at home handing over | A route out, the route home, and a map of this trip only |

The host sees every keeper every turn, so it can rebuild the **entire known map** in static memory each turn, from last turn's snapshots. That takes about 0.4 ms
on maze 20. **This is what lets planning stay simple: no ant stores the full map, yet one ant always sees all of it.** Only keepers and host stay in one 5x5 view.

### Trips

1. The host finds unknown edges, spreads them over the waiting explorers, and publishes one route at a time: `(ant, serial number, legs)`. The explorer copies it and
   shows the serial number. Then the host moves on to the next ant.
2. The explorer follows the route by position alone, then explores nearest-first with an empty local map. It stays within a box the host gave it, so trips do not overlap.
3. It turns back at 1,100 bits, or when its box is finished. One load is about 1,100 tiles.
4. If the route is blocked by something other than an ant, it returns and hands over what it saw.

### Handing over without losing anything

**Rule: a tile may be deleted only by an ant that has read the same tiles, by hash, in someone else's memory.**

| Turn | Giver | Host | Keeper |
|---|---|---|---|
| t | Shows its map and its hash | | |
| t+1 | | Copies the map to its buffer, names a keeper | |
| t+2 | Reads its own hash in the host's memory, deletes | | Merges the buffer, shows the buffer's hash as received |
| t+3 | Free for a new trip | Reads that hash, clears the buffer | |

- If the merged district would pass 1,300 bits, the keeper refuses. The host then asks a keeper with more room to take part of it, or **the giver stays and becomes a keeper itself**.
  This costs an explorer but always works while ants remain.
- If two copies disagree on a tile, the host marks it unknown and sends someone to look. It does not halt.

### Planning and pushing

When the host sees no unknown edge that can be reached, it waits until all explorers are back, by roster. Then it plans everything in one step (section 5) and publishes
**assignments, not a map to recompute**: who pushes, where each ant parks, and a route for each. Nobody else runs the planner, so
nothing can disagree. This replaces `pick()`, `findParking()` and `planHash()` running in every ant.

**Keepers have to push too.** Mazes 12 and 15 have only two or three ants that are not keepers, and a crew needs four. So a pusher takes its district along: state with
legs (602 bits) plus 1,300 fits. While it is away the host cannot see the whole map. That is why the host plans all crates first and stores their order. When the crew is back, the map is
complete again and the host works out the next crate's route.

While pushing, the crew uses only its route legs. The paint check, side changes and the finish check need nothing beyond the 5x5 view, once the host has chosen a turning direction for each
side change. If home itself is in the way of a crate, the host first moves everyone to a place off all routes.

## 5. More ants, odd crates, several crates

**Reset colours.** A reset is noticed by "I no longer stand on my colour". Ants 0 and 7 share a colour, so if ant 7 painted ant 0's start tile, ant 0 misses the reset.
Fix: never paint on the start tile of an ant with the same colour. Each ant needs the starts of only its colour mates: with 8 colours (0 and 3 to 9) and
24 IDs, that is 2 ants, about 40 bits (3 ants for 31 IDs). Starts are passed along with the roster. **An ant that does not know them yet skips the reset**, which blocks it safely. This rule
is exact at any team size, unlike codes that use several tiles.

**Team size.** Practice mazes have four ants plus two per crate. That stays a hint only: once the map is finished, `EXPECTED` becomes 4 + 2 x crates, and the
patience timer still covers a wrong guess. `roster` grows to 31 bits. The 7-ant guard on resets goes once the colour rule is in. `standsFirm()` and the `go` delay
already follow the team size.

**Odd crates.** A crate is the connected set of crate marks. Two crates that touch look like one; the host notices because the shape matches no goal, and stops.

- Unknown tiles fully enclosed by a crate count as crate. Mazes 18 and 20 have 3 and 4 of these.
- The crew needs any four free tiles on the pushing side, not four in a row. Sides with fewer cannot be used.
- The ring of 20 tiles becomes the outline of the shape, walked in order. The host checks that each side change is clear of walls.
- Goals are matched to crates by exact shape. Goal areas that touch are split by trying shapes.
- A push that never works with four ants in place means the crate needs more. The board is then unsupported. No development maze does this.

**Several crates.** The host treats all other crates as walls and searches the order with backtracking; nearest-first gets stuck on mazes 8 and 18. One crew of four pushes one crate at a time and
returns to the host for the next. That costs walking but keeps legs small and the plan in one place. The finish check needs somebody to look at every goal area, so before `done()`
the host sends one ant to each. Two crews at once can come later.

**One-tile tunnels** (mazes 12 and up). The yield rule in 001 section 5 is still needed. The host also sends ants out along different ways where it can, and outgoing ants yield to returning ones.

## 6. Paint

Paint is **not** used to store the map.

- The host must know the whole map in one step, and it sees 25 tiles, at most 83 bits of paint. Maze 20 needs about 9,000. So paint cannot replace keepers.
- Crews and resets already use paint, and pushing a crate repaints the floor.
- On an unknown board nobody may paint.

Its two uses stay: checking pushes and noticing resets. A third is held back in case routes by position prove fragile: explorers could mark the way home with a repeating colour pattern, at one turn per tile.

## 7. Estimates

"No limit" is the turn model from 001, which assumes unlimited memory. Stage A should be close to it. Stage B adds trips and gathering; those numbers are arithmetic, not simulation.

| Maze | Stage | Keepers | Explorers | Peak map bits per ant | Turns, no limit | Turns, estimate |
|---|---|---|---|---|---|---|
| 3 | A | | | 424 | 1,179 | about 1,200 |
| 4 | A | | | 512 | 829 | about 1,000 |
| 8 | A | | | 1,104 | 2,259 | about 2,600 |
| 9 | A | | | 1,280 | 3,323 | about 3,700 |
| 10 | A | | | 1,440 | 4,442 | about 4,900 |
| 12 | B | 3 | 2 | 1,300 | 924 | about 2,000 |
| 13 | B | 4 | 3 | 1,300 | 1,253 | about 2,500 |
| 15 | B | 7 | 2 | 1,300 | 2,128 | about 5,000 |
| 16 | B | 8 | 5 | 1,300 | 2,918 | about 5,000 |
| 17 | B | 10 | 5 | 1,300 | 3,286 | about 5,500 |
| 18 | B | 11 | 4 | 1,300 | 3,576 | about 6,500 |
| 19 | B | 11 | 6 | 1,300 | 5,316 | about 8,000 |
| 20 | B | 11 | 8 | 1,300 | 4,836 | about 7,500 |

- **Trips.** Maze 20 has 15,576 tiles, about 14 loads. With 8 explorers that is two rounds of roughly 500 turns each: walking out and back, exploring, handing over.
- **Few explorers.** Mazes 12 and 15 are the tight ones: 2 explorers. Maze 15 needs about four rounds.
- All stay well under 20,000, so stage B can afford to be slow and careful.

## 8. Riskiest assumptions

1. **Peak size on maze 10.** 1,440 of at most 1,705 bits, from a model without collisions. A more ragged exploration could pass the limit.
2. **Hidden mazes look like the practice ones.** If a small hidden maze has ragged walls, it needs stage B early.
3. **Ants find each other.** On mazes 9, 12, 16 and 18, some ants never heard of each other in the model, because an ant with a finished map just stood still.
   In stage A a finished ant walks to the crate, which solves this. In stage B it rests on routes home and on leading keepers over. This is the
   least tested idea here.
4. **Positions stay right on long routes** without a map to check against. Zero wrong positions so far, but only on small boards.
5. **Planning five or more crates in one step** within the time limit. If it takes too long, the host saves progress and plans one crate at a time.
6. **Traffic around home.** Up to 11 keepers stand still in a corridor six wide. Home must leave a free lane, so the host may have to move it.

## 9. Build order and kill rules

1. **Coder in the solver**, replacing the dense box. Maze 1, all made-up mazes and all fault checks must stay green.
2. **Maze 3 solved.**
3. Reset rule and team size, several 4x4 crates, order search. **Mazes 4, 8, 9, 10.**
4. Odd crates. Can be built and tested on made-up small mazes without a depot.
5. Depot: routes home first, then handover, then trips. **Maze 12, then 13.** Then the rest.

| Kill rule | Then |
|---|---|
| **Coder:** any map that does not come back exactly in the engine, or any ant over 1,024 bytes, not fixed in one session | Keep the dense box for small maps and go straight to the depot, with 5x6 pieces from 001 |
| **Coder speed:** maze 10 takes over 120 seconds in the kit's engine | Decode only when a map changed; if still too slow, code in blocks and decode only nearby ones |
| **Maze 10 peak** over budget in replays | Use the depot there too |
| **Maze 3** not solved within one build session after the coder works | Stop and get a review before going on |
| **Handover:** a tile lost in replays, not fixed in one session | Accept it: the host sees the gap as unknown and sends an ant again. Keeping two copies is no option, there are too few ants |
| **Handover:** a wrong tile in replays, not fixed in one session | Stop and get a review. A wrong wall or floor can ruin a plan |
| **Depot:** maze 12 not solved within two build sessions | Stop at stage A and spend the time on Sokoban, which comes right after the mazes |

**How it will be tested.** The replay checker decodes every map, as it does now, and also checks that the union of all stored maps never shrinks. New fault cases: a giver that stops halfway, a keeper that refuses, two hosts, a lost explorer.

## 10. Questions for the reviewers

1. Is it right to do stage A first? It delays sharing, but covers every development maze before 12.
2. Is a 1,300-bit district the right size, or should ants keep more free room?
3. For stage B, is "home is the frame's origin" better than meeting at the first crate seen?

## Result: stage A

Built Dec 22, 2026. No kill rule was hit. Numbers are in `experiments/007-stage-a/`.

| Maze | Result | Turns | Peak memory, bytes of 1,024 | Peak map, bits of 1,800 | Seconds | Wrong positions or map tiles |
|---|---|---|---|---|---|---|
| 1 | solved | 495 | 376 | 424 | 0.3 | 0 |
| 3 | solved | 1,079 | 455 | 544 | 0.7 | 0 |
| 4 | solved | 861 | 472 | 728 | 0.7 | 0 |
| 8 | solved | 2,181 | 685 | 1,232 | 4.2 | 0 |
| 9 | solved | 3,019 | 782 | 1,352 | 6.1 | 0 |
| 10 | solved | 3,013 | **862** | 1,320 | 7.3 | 0 |

Real engine, mazes played one after another, twice, with the same turns both times.

### The four blockers from the reviews

1. **Static memory.** The coder's counts were 384 KB, as the reviewers said. They now take 132 KB: one-byte counts, and 256 entries instead of 16,384 for the smallest context.
   The planner shares that memory, because the two never run at the same time. Totals: 104,480 bytes of WASM (limit 2 MiB), 16 pages or 1 MiB at the start (limit 16 MiB),
   and 4.9 KB of the 64 KiB stack, measured natively. The slowest single call takes about 0.1 second natively. **16 pages is exactly the kit's limit for its fast path, so new tables will lose it.**
2. **Planner.** A heap replaces the slow scan, and the 2,048-tile cap is gone. All 14 development mazes plan in under half a second with sanitizers on, and every push of every plan was replayed.
3. **Reset colours are gone.** An ant remembers which of the 25 tiles around its start are walls. Before a reset it walks to a place that looks different. If the view then looks like the start,
   the reset happened. This needs no paint and nothing about other ants, so it holds at any team size. An ant that finds no such place does not call `reset()`, which blocks it for everyone.
4. **Maze 10 peaks at 862 bytes** in the real engine, and 868 with forced failures. It stays in stage A.

### What else differs from the design

- **Memory.** State and map are one stream of bits. Fields are stored only in the phases that need them. An exploring ant has 225 bytes for its map. The longest possible memory is 1,021 bytes.
- **Overflow.** A merge that does not fit is left out, and the ant goes on exploring. If its own view does not fit, it stands still and never paints. That is what happens on mazes 12 to 20.
- **Finished maps are put in one form:** whatever nobody can walk to is wall. So equal boards give equal maps and plans.
- **Odd crates came along with several crates**, because both need the same planner. On each side the planner may choose among up to four groups of four places.
- **Side changes** are rehearsed step by step for all four ants, and a change that does not work is ruled out.
- **Order.** The host searches the order and the goals of all crates, then publishes order, goals and parking places. Each pusher works out the route for its next crate itself. The crew goes from crate to crate without returning.
- **After a failed attempt the team gathers in another place**, because the same game would fail the same way.

### Checks

| Check | Result |
|---|---|
| Made-up mazes on seeds not used while fixing: 1 to 5 crates, square and odd, 22x22 to 46x46 | 270 of 270 solved |
| Made-up mazes with a late ant, a map conflict, an abort or stubborn spares | 160 of 160 solved. The old build failed 11 of 60 with a late ant |
| Forced failures on maze 1 (19) and mazes 8, 9 and 10 (6) | 25 of 25 solved |
| Boards that cannot be solved, 15,000 turns | 3 of 3 left alone: no paint, no `done()` |
| Mazes 12 to 20, Sokoban, Piano Movers: 30 development tasks, 20,000 turns | No errors, paint, `done()` or resets. At most 971 bytes |
| ARC: 443 development tasks, 1,000 turns | No errors. Paint and `done()` were not checked, only the end of the game |
| Unit checks, plans and 14 whole games under sanitizers | Pass |

About 1,000 more made-up games were played while fixing. They exposed nine problems, all fixed: mostly ants blocking each other in narrow places, and one map kept in the wrong place after a conflict.

### Known limits

1. **Each crate is moved once, all the way.** If two crates block each other, the ants stop and wait. One made-up maze of 300 (seed 32, 4 odd crates) was left unsolved: its crates can go home one by one by a looser check, but the planner found no order.
2. **Ragged walls.** A map over 1,800 bits needs stage B. A small hidden maze with ragged walls would fail.
3. **Made-up mazes are friendlier than real ones** in one way: their corridors are at least six tiles wide.
4. Ants with an ID of 30 or more give up, so such a team cannot finish.

## Review fixes

Dec 22, 2026. All three code reviews found the build safe to upload. Numbers are in `experiments/008-review-fixes/`. Mazes 1 to 10 take exactly as many turns and bytes as before.

| Finding | Fix |
|---|---|
| One reset leaves the paint of the failed attempt, which looks like a crew at work | Everyone calls `reset()` again on the next turn, which clears it. Paint now counts only on mazes that are not given up |
| Two side changes in a row gave a leg without pushes, which the crew skipped | The planner no longer allows them |
| The distance count in the side-change search could wrap at 255 | The search stops at 48 steps, the most a rehearsal allows |
| Late explorers put moved crates on their maps | Crew paint makes an explorer late at once. Late maps are not shared, and are dropped at a reset, like those of any ant without a plan. The replay checker now fails if a plan rests on a wrong mark |
| The order search forgot on which side of a crate the crew stood | The area the crew can walk in is part of the key |
| Lost ants walked in small circles, and parked ants could block resets for good | Lost ants walk further, at any time. Ants without a plan get 100 turns before a fallback reset, and so do parked ants whose crew is 4,000 turns out |
| Old presence bits came along to a new frame | Dropped |
| No gathering place in a cramped room, although part of the team would fit | The best partial set is kept |
| A wide crate against a wall lost its unseen inside; a finished map that did not fit was tried again every turn | Fixed |
| **New, found while testing:** a lost ant that had not heard of an ID above 3 never joined a reset, so nobody could | It joins now |

There are regression tests for all of them except the parked ants, the retried map and halted neighbours. Run on the old code, the tests fail, with one exception: the search queue did not overrun there, so that fix is a precaution.

**Left for later, on purpose:**

- **Goal areas that touch** can be filled in more than one way. No development maze has any. A wrong guess costs no more than waiting for the turn limit.
- **A final look at every goal** before `done()`, for the same reason.
- **Look-alike places** cannot fake a reset, as one review feared: an ant only calls `reset()` where the view differs from its start.
- Moving a crate out of the way, boards over 15,600 tiles, more choices of pushing places on very long sides, and ants with IDs from 30 up.
- An ant that leaves the gathering chain during a reset window. The next reset repairs it.

| Check | Result |
|---|---|
| Made-up mazes, fresh seeds | 269 of 270. The old build fails the last one too: moving each crate once does not work there |
| Forced failures, made-up and development mazes | 370 of 370 |
| Mazes 12 to 20, Sokoban, Piano Movers: 30 development tasks, 20,000 turns | No errors, paint or successful resets. At most 971 bytes |
| ARC: 443 development tasks, 1,000 turns | No errors or paint. Every ant stops for good on turn 1, so longer games cannot differ |

## Result: stage B

Not built. Its design is now `003-stage-b-design.md`, which replaces section 4 where they differ. The protocol experiment that the reviews asked for is in `experiments/009-stage-b-protocol/`.
