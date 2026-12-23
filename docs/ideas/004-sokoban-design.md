# 004: Sokoban, with Piano Movers and ARC in view

**Version 2**, Dec 23, 2026, at commit d46db38. Answers the reviews of version 1 by Codex, agy and Grok (`docs/reviews/2026-12-23-*-sokoban-design.md`). **Nothing in `src/` has changed, and no Sokoban, Piano or ARC task was played.** Numbers come from development boards, offline, with the scripts in `experiments/014-sokoban-scout/v2/`.

## Summary

| Gap in version 1 | Now, measured offline |
|---|---|
| Whole board known, crew treated as one point | **11 of 11 boards solved from what the ants have seen**, with every step of all four ants checked |
| Legs refused on 32, split on 28 and 30 | 539 of 539 legs accepted on 11 boards |
| Groups for 28 and 34 chosen by hand | Found automatically, both solved |
| 34 needed 402,269 expansions and up to 20 MiB | **90,501 expansions, 2.1 MiB in all** |
| Touching goals on 27 | Cut in exactly one way |
| No partial-map run of 26 and 27 | Both solved, 5 and 10 rounds, no reset |
| Wait of 300 turns was a guess | 336 maze layouts measured. **1,000 turns chosen** |

**One new problem, for Chuck to decide: the bytes do not fit yet.** The offline planner minifies to 13,626 bytes without its test code. The locked cap for all of Sokoban is 10,000, and the code that plays the plan in the game comes on top (section 6).

## 1. Results on the 11 development boards

One build, one setting (weight 8), nothing chosen by hand (`final.jsonl`). Memory is everything a search allocates: states, hash table, queue and distance tables.

| Task | Solved | Groups found / used | Rounds | Most expansions | Most states | Peak memory, KiB | Legs accepted / refused | Turns |
|---|---|---|---|---|---|---|---|---|
| 21 | yes | 1 / 1 | 1 | 141 | 153 | 36 | 23 / 0 | 667 |
| 22 | yes | 1 / 1 | 1 | 531 | 557 | 47 | 60 / 0 | 2,155 |
| 23 | yes | 1 / 1 | 1 | 638 | 1,020 | 62 | 17 / 0 | 1,105 |
| 24 | yes | 1 / 1 | 1 | 6,200 | 7,082 | 170 | 46 / 0 | 1,697 |
| 26 | yes | 1 / 1 | 5 | 27,264 | 33,132 | 892 | 40 / 0 | 1,021 |
| 27 | yes | 1 / 1 | 10 | 6,556 | 7,680 | 439 | 62 / 0 | 3,769 |
| 28 | yes | **2 / 2** | 1 | 2,075 | 2,682 | 87 | 78 / 0 | 1,998 |
| 30 | yes | 4 / whole board | 1 | 68,315 | 78,966 | 2,074 | 64 / 0 | 2,915 |
| 31 | yes | 2 / whole board | 1 | 2,910 | 3,118 | 93 | 22 / 0 | 566 |
| 32 | yes | 1 / 1 | 1 | 25,775 | 32,942 | 953 | 63 / 0 | 1,385 |
| 34 | yes | **2 / 2** | 1 | **90,501** | **96,041** | **2,154** | 64 / 0 | 2,077 |

Turns add up exploring, walking and pushing (two turns a push). Meeting, the family wait and lost turns are not in them. Exploring is idealised: the four share one map at every moment, and the walk back is only counted.

| Check | Result |
|---|---|
| Ten other start positions a board | 110 of 110 solved, no refused leg. The searches are the same, because only the crew's area counts; this tests exploring and walking |
| Reset forced halfway through the plan, map kept | 11 of 11 |
| Weight 3 and weight 20 | 11 of 11 each. Worst memory 7.4 MiB (30, weight 3) |
| Growth stops at 4 MiB | 11 of 11 |
| No growth at all, `scratch` only | 6 of 11: 21, 22, 23, 24, 28, 31 |
| Address and undefined-behaviour sanitizers | Clean, 11 of 11 |
| The kit's compiler and WebAssembly, memory really growing | 11 of 11, same numbers. Slowest board 4.6 s (30), then 3.2 s (34) |

**What this does not show:** no ant had only its own memory, saw only its neighbours, met the others by itself, or used the paint signal. That needs the build.

## 2. Mazes and Sokoban kept apart

### The phase

`Phase` has 3 bits and uses 0 to 6. **Sokoban takes the last value, 7 (`SOKO`), and there is no eighth.** Its roles (meet, walk, push, look again, wait for reset) are a field of its own layout.

- `fields()` writes the common `header()`, then `if (s.phase == SOKO) { sokoFields(io); return; }`. No maze phase reaches that line with another result.
- `exploringBits()` counts the `EXPLORE` layout, so `MAP_BYTES` stays 227 and the maze coding stays the same bit for bit.
- The extra fields are a struct of their own, as `Extra` is. `State` does not grow, because `near[24]` holds 24 of them.
- **Proof in step 1:** the unit tests, a new `static_assert` that `MAP_BYTES == 227`, and the 14 mazes on the same turns.

### The switch

An ant leaves the maze path in one place: `gather()`, where `explore()` finds nothing more and `finishMap()` would run. **If `!isMaze()`, it enters `SOKO` instead.** So `fillGrid()`, `findCrates()`, `findGoals()` and `CRATE_SHAPE` never run on a Sokoban board.

Does a maze ant ever get there without knowing of a fifth ant? **0 times in 336 layouts of the 14 development mazes** (`hear.jsonl`). So that line changes nothing on them. On an unseen maze it could, and the way back is below.

### The wait

| 14 development mazes, own layouts and 23 others each | Turns |
|---|---|
| Last of ants 0 to 3 to hear of a fifth, own layouts | 1,297 (maze 9) |
| The same, all 336 layouts | **2,114** (maze 19) |
| Longest time in which one ant knew exactly ants 0 to 3 | 698 (maze 12, layout 17) |
| Longest time in which all four thought so | 271 (the same layout) |
| All four thought so and had finished maps | **0** |

Engine replays of the 14 own layouts give the same turns as the native games (`hear_engine.jsonl`).

**Chosen: 1,000 turns**, counted from when ants 0 to 3 stand together with the same frame, map and roster. That is the longest single error, 698, and about 300 more. Until the first push the choice can be undone: an ant that hears of a higher ID goes back to `EXPLORE` with its map and tells the others. After the first push the team asks for a reset and starts over as a maze. No wait can prove that there is no fifth ant, as Codex says.

Piano 49 has five ants and pieces of another kind, so `identify()` settles it earlier.

### The map in `SOKO`

| Point | Rule |
|---|---|
| **Exploring is over** | No reachable tile has an unknown tile within two tiles. This is not the same as a complete map: 24 ends with 8 unseen floor tiles and 32 with 24, and both are solved |
| **Unknown** | Stays 0 in the map. `fillGrid()` never runs, so 26 and 27 keep their frontier |
| **What is stored** | Terrain and goals only. Crates are a separate list: corner now, corner at the start, shape |
| **Moved crates** | `SOKO` has its own `observe()` and never calls `mark()`. A crate tile where the list has a crate says nothing new; any other one belongs to a new crate. So neither `moved` nor `errors` is set |
| **Reset** | `settle()` branches for `SOKO` before `drop` is worked out. Terrain, goals and list stay, every crate goes back to its start corner, plan and role are cleared, `epoch` counts on |
| **Different maps** | At the meeting the ants merge until all four have the same hash. Only then does the timer run |
| **Map size** | At most 155 of 227 bytes while exploring (22). Partial maps do cost more: the finished one takes 138 |

The reset vote uses the same windows of 256 turns and the same colour as on mazes, with a condition of its own, because `joinsWindow()` needs `isMaze()`.

## 3. Crates, goals and groups

**One rule for crates and goals:** take the first tile in reading order and try every shape that can start there.

- **Crates:** 4×4 squares, where hidden tiles may be part of a square. The smallest number of squares counts, and only if there is one way. Otherwise a completely visible patch is one crate of its own shape. Otherwise it stays unclear and the team first looks for more.
- **Goals:** all goal tiles are cut into exactly the shapes of the known crates. **27 has two touching goals; there is one way.** With two ways, or none, there is no full plan yet. Two ways did not occur on any board.

**Groups, from the structure of the board:**

1. Share the goals out so that the ways of lone crates add up to the least. This picks the goals of equal crates too.
2. Two crates belong together if they touch, or if the shortest way of one runs over the start or goal of the other.
3. Search one group at a time, the others standing still as walls, in every order until one works. The crew goes on from where it really is.
4. If no order works, search all crates together.

| Task | Groups found | Used |
|---|---|---|
| 28 | The two touching pairs | Both, 2,075 expansions at most |
| 34 | Two of three crates, one for each side corridor | Both, 90,501 at most |
| 30 | 4 | None worked; whole board. The attempt with groups took 26 of the 28 searches |
| 31 | 2 | None worked; whole board |
| The other seven | 1 | Whole board |

## 4. Search and memory

**A state:** the places of the crates that may move and the first tile of the crew's area, each in as many bits as the board needs.

| Part of a state | Bytes, 3 crates on 34 |
|---|---|
| Crates and area | 5 or 6 |
| Parent and move | 4 |
| Next in the queue, next in the hash row | 8 |
| Cost | 2 |
| **Together** | **19 or 20** |

- **Queue** by cost in 4,096 rows instead of a heap. Hash rows are lists, so a growing table never has to be rebuilt.
- **Nothing is opened twice.** The first way to a state stays. So the cost of changing crates is approximate, as Codex pointed out. It was measured that way.
- **A push** needs one whole group of `findStands()` within the crew's area. Afterwards all four must be in one area.
- **Dead places** are measured with the same groups. While the map lacks goals, no place counts as dead.
- **Crates that lock each other:** a rule for this was built and tried. It saves 7% of the expansions on 34 and 24% on 32, costs about 740 bytes with the counters, and every board is solved without it. **Left out.** The table in section 1 was measured with it; without it, 34 takes 97,321 expansions and 2,298 KiB.

**Memory, decided:**

1. Every search starts in `scratch` (196,608 bytes). Six boards never need more.
2. If that is full, it starts again in grown memory, 32 pages (2 MiB) at a time, up to 12 MiB.
3. If growth is refused, it uses what it has. With nothing, only what fits `scratch` is solved. Codex's worry stands: a static fallback cannot replace the larger searches.
4. **Cap: 400,000 expansions.** The worst board needs less than a quarter of it.

With the real `build/program.cpp` a call takes 0.024 ms before growth and 0.022 ms after, so the slower path of the engine costs nothing that can be measured. Growing by 192 pages and writing them took 1.1 ms. This is a first turn on open floor, not a game.

**Start pages:** the probe starts with 25 pages because its tables are full size. In the build, the walking distances, the way tables of the groups and the board go into `scratch` or grown memory. **12 pages is a plan here, not a result.**

## 5. Plan and execution

- **A leg** is crate, direction, stand group and count. The plan is carried out exactly as written; `planRoute()` is not asked again. It would find another way for 6 legs: 4 on 28 and one each on 27 and 30. That was the "51 for 50" of version 1.
- **Refused legs:** 0. The first approach of `src/` (`fillOrder()`) accepts all of them too, from the tile of each ant.
- **The walk between legs** is worked out by every ant for all four, from places that all of them know, under the engine's rule that no ant enters a tile that was occupied. They start together, because all four see the same push succeed. This answers the open question of the free walk.
- **Patience** starts after the walk's own length, plus 64 turns. Before the first leg of a round, when places are not yet known to all, it is twice the way.
- **An ant off its walk** makes the round fail. The team looks again if all four are in sight, and otherwise asks for a reset.
- **Memory:** 8 bits a leg with one square crate, 13 with six irregular ones. With 314 bits of state and 30 a crate (an estimate, not yet written), **every plan fits whole.** The tightest are 30 (64 legs, room for 70) and 22 (60, room for 81).

**Plans that do not fit** are cut, and the team plans again. "Legs left must fall" is gone. The ants keep hashes of the last three arrangements at which they planned (crates, crew's area, map). A new plan may be longer. If an arrangement comes back, the next weight is used (8, 3, 20), and then a reset. **Not tested, because no development board cuts a plan.**

**Looking for more** (26, 27). If there is no full plan and unknown tiles are left, the team makes the fewest pushes after which something new comes into view:

- crates may enter unknown tiles, ants may not;
- every push is checked, and a failed one marks the place;
- then the four explore and plan again.

| Task | Rounds that only looked | Pushes for it | Then |
|---|---|---|---|
| 26 | 4 | 4 | Full plan, solved |
| 27 | 9 | 9 | Full plan, solved |

The same applies if the map looks complete but the full search fails, as agy asked. No hidden wall was hit on either board, so marking a failed place is untested.

## 6. Bytes: over the cap

| Family | Locked cap |
|---|---|
| Sokoban | 10,000 |
| Piano Movers | 15,000 |
| ARC | 7,500 |
| Reserve | 3,721 |
| **Sum** | **36,221** |

Version 1 guessed 8,800 bytes for Sokoban. **The offline planner, minified by our own build and without test code, is 13,626** (`size.py`):

| Part | Bytes now |
|---|---|
| Search | 5,628 |
| Telling crates and goals apart | 2,323 |
| Groups | 2,087 |
| Walk | 1,869 |
| Floods, memory, rest | 1,719 |
| **Planner** | **13,626** |
| Playing it: memory layout, meeting, pushes, looking again, reset | about 2,500, a guess |

It was written to find out whether the idea works, not to be short. The places to cut:

- The pull distances are written twice (search and groups), and there are four floods where `search()` in `grid.hpp` exists.
- Two cutters for crates and goals can be one.
- The walk may do with fewer rules for passing.
- **Groups pay only for 28 and 34.** They come late in the order, so they are the first to go.

**I do not know whether 10,000 can be reached.** The plan therefore counts bytes after every step and stops when a limit is passed. The caps stay as locked until Chuck changes them.

**Memory shared by the families** is as in version 1: `solid` to `goals` (202,200 bytes) become one union with a struct a family. Corrections from the reviews:

- `spare_`, `avoid` and `open_` serve the merging of maps and the gathering, so they stay valid until an ant enters `SOKO`.
- About 65 KB more lies in tables inside functions of `route.hpp`, `depot.hpp` and `order.hpp`. They join only if Piano or ARC needs room.
- `look()` reads neighbours before the family is known and must not touch the union.

**What Piano may reuse:** the memory that grows, the queue and hash, and the idea of a leg. Not the packed key, the moves or the leg's format: 45 has 35 pieces, and pieces turn. Nothing is made general before Piano has a search that works.

## 7. Work plan

The boxes limit one build session (mine), including test runs. They are not forecasts. Each step is one commit once Chuck agrees.

| Step | Content | Box | Done when | Sokoban bytes at most |
|---|---|---|---|---|
| 1 | Union, phase 7, dispatch, byte count a step | 45 min | 14 mazes on the same turns, 12 pages, `MAP_BYTES` 227 | 500 |
| 2 | Map in `SOKO`, meeting and wait, single-crate search, legs, walk: **21, 22** | 90 min | Both solved in the engine | 5,500 |
| 3 | Several crates, cutting crates and goals, growing memory: **23, 24** | 60 min | Both solved in the engine | 7,500 |
| 4 | Looking for more: **26, 27** | 60 min | 26 solved in the engine | 8,500 |
| 5 | Irregular crates, larger searches: **30, 31, 32** | 45 min | Two of three solved | 8,800 |
| 6 | Groups: **28, 34** | 45 min | One of the two solved | 10,000 |
| 7 | Reset, faults, shuffled starts, sanitizers, freeze | 60 min | The bar below | 10,000 |
| 8 | Reviews, then the held-out boards once | Chuck decides | | |

28 comes before 30 in the order of the tasks, but it needs groups, which are the first thing to be cut. If bytes allow it after step 4, step 6 goes before step 5.

**Acceptance bar, one frozen build:**

- Sokoban in the engine, own layouts: at least 10 of 11, and all of 21, 22, 23, 24 and 26.
- Mazes: 14 of 14 on the same turns as d46db38, again after every step.
- Ten shuffled starts a board, native: 95% on boards that count as solved.
- A reset forced in the middle of a push: boards that count as solved still solve.
- Growth refused: no crash, and the boards that fit `scratch` still solve.
- A late fifth ant, put in on purpose on a maze: the team goes back and solves the maze.
- Coded ant memory at most 1,024 bytes at its peak, and every leg carried out as planned.
- No invalid action, overflow or crash on Sokoban and on tasks 36, 41, 51 and 60.
- Sanitizers clean on every development Sokoban board and on mazes 1, 12 and 20, before the freeze.
- Sokoban at most 10,000 bytes, at most 13 start pages.

**Kill rules:**

| If | Then |
|---|---|
| A maze changes its turn count | Undo the step |
| A step passes its byte limit | Stop and cut. If it cannot be cut within its box, Chuck decides: more bytes, or fewer boards |
| 21 and 22 are not solved within step 2 and one more box | Stop, ask for a review |
| A board is solved offline and not in the engine | Compare leg by leg before anything else is changed |
| A planning call takes over 60 seconds in the engine | Halve the cap on expansions |
| Steps 1 to 7 are not finished by Mon Dec 28 | Freeze the longest streak, decide on Piano |

No made-up boards are chased. Their misses are noted, not fixed.

## 8. The reviews, point by point

### The five questions, decided

| Question | Decision |
|---|---|
| ARC at 7,500 bytes | **Locked**, with 10,000 / 15,000 / 3,721. All three agreed. An upload that shows ARC before Piano would reopen it |
| Wait before Sokoban | **1,000 turns**, measured, and it can be undone |
| Growing memory | **Yes, in steps of 2 MiB**, `scratch` first, fallback if refused |
| Groups | **By structure**, no distance rule, tested on all 11 |
| Place of 26 | **After 23 and 24**, before 30 to 32 |

### Findings

| Finding | Raised by | Answer |
|---|---|---|
| `finishMap()` turns unknown floor into wall | Codex, agy | Never runs in `SOKO`, section 2 |
| `CRATE_SHAPE` stops the ants before they meet | agy | Same |
| Moved crates set `errors` or `moved` | agy, Grok | Own `observe()` and crate list, section 2 |
| Old crate tiles after a reset | Codex, agy | Start corners kept in the list. Tested halfway through a plan |
| Exploring over is not map complete | Codex | Two separate things, section 2 |
| Partial maps may cost more | Codex | Measured: 155 bytes at most |
| Touching goals | Codex, agy | Same cutter as crates, section 3 |
| Guessed tiles kept apart from seen ones | Codex | A guessed crate is in the list, not in the map. All guesses on the 11 boards were right |
| Hidden crates that are not 4×4 | agy, Grok | **Not solved.** The patch stays unclear until it is seen whole. If it seals a room, the board is lost |
| No dead places on a partial map | Codex | Yes, section 4 |
| Cost of changing crates depends on the last crate | Codex | Accepted as approximate, measured |
| All four in one area after a push | Codex | Checked for every push |
| Crates keep their identity in sorted states | Codex | Rebuilt along the path; all legs checked on the board |
| Search and executor use different stands | all three | Same groups in both, section 5 |
| Weight 8 fails on 32 | Grok | No longer. Weights 3 and 20 remain as a second and third try |
| `planRoute()` for every leg, free walk only if refused | Grok | Turned around: `planRoute()` changes the plan. The walk was run on all legs |
| Free walk not specified; timeout too short | all three | Section 5 |
| `MAX_LEGS` of 30 | Codex, Grok | Own layout with 7 bits for the number of legs |
| Room for legs on 22 | Codex, agy | 8 bits a leg: room for 81 of 60 |
| "Legs left must fall" | all three | Replaced, section 5 |
| Limits against 34, hash table not counted | all three | Everything counted, section 1 |
| Raise the cap to 500,000 | Grok | Not needed: 90,501 |
| Goals of a group were given by hand | Codex, agy | Shared out by the solver |
| Do not block a goal that is still open | agy | Not needed: 34 is solved without it |
| Also look for more if the full search fails | agy | Yes, section 5 |
| 24 and 32 have unseen floor | agy | Both solved with it unseen |
| Growth not tried with the real program or 192 pages | agy, Grok, Codex | Done, section 4. Not in a whole game |
| Search time in WebAssembly unknown | Grok | At most 4.6 s |
| Platform may differ from the kit | Grok, agy | Cannot be tested here. That is what the fallback is for |
| Tables inside functions, `spare_`, `avoid`, `open_` | agy, Codex | Section 6 |
| `State` must not grow | Codex | Section 2 |
| No general search framework | all three | Agreed, section 6 |
| 8,800 bytes is optimistic | all three | **They were right**, section 6 |
| Search needed in step 2 | Codex | Moved there |
| 26 directly after 22 | Codex | After 23 and 24: it needs several crates and the cutter |
| Boards over 50×50 | Grok | Not tested. States grow by about a byte |

### Not verified

- Anything in the engine: meeting, memory of single ants, paint signal, reset vote, wait.
- That Sokoban fits 10,000 bytes and 12 start pages.
- Cut plans, a hidden wall behind a crate, a late fifth ant.
- That the groups carry over to other boards. The rule was written with 28 and 34 known.

## 9. Scouting (from version 1)

### Sokoban

All boards have 4 ants, one start layout and four pushers a crate. No crate starts on a finished goal.

| Task | Size | Floor | Walls | Crates | Tiles a crate | Map, bytes | Special |
|---|---|---|---|---|---|---|---|
| 21 | 26×26 | 517 | 24% | 1 | 16 | 50 | |
| 22 | 50×50 | 1,885 | 25% | 1 | 16 | 138 | 498 pushes, about 60 legs |
| 23 | 50×50 | 1,312 | 48% | 2 | 16 | 61 | Crates touch |
| 24 | 38×38 | 894 | 38% | 2 | 16 | 97 | Crates touch |
| 26 | 26×26 | 384 | 43% | 3 | 16 | 46 | Ants locked in 36 floor tiles; most of the board is out of sight |
| 27 | 50×50 | 1,151 | 54% | 3 | 16 | 113 | Two crates touch, one of them out of sight; two goals touch |
| 28 | 36×36 | 796 | 39% | 4 | 16 | 83 | Two touching pairs |
| 30 | 50×50 | 1,321 | 47% | 5 | 16 | 111 | |
| 31 | 18×18 | 200 | 38% | 3 | 11, 11, 16 | 41 | Irregular, all different |
| 32 | 22×22 | 268 | 45% | 4 | 10, 11, 12, 12 | 67 | Irregular, all different |
| 34 | 30×30 | 436 | 52% | 6 | 10 to 12 | 57 | Irregular, all different; each side corridor must be put in reverse order |

**What cannot be seen before the first push.** An ant sees through crates, two tiles far.

| Task | Floor not visible | Goal tiles not visible | Crate tiles not visible |
|---|---|---|---|
| 24 | 8 | 0 | 0 |
| 26 | 298 | 27 | 36 of 48 |
| 27 | 76 | 0 | 16 of 48 |
| 32 | 24 | 0 | 0 |
| The other seven | 0 | 0 | 0 |

**Mechanics, from `solids.js` and `arena.js`:**

- Four ants must step into the crate in one direction in the same turn. By the rules any four tiles of the side will do; our code uses the groups of `findStands()`. If two directions each have four, nothing moves.
- The crate's new tiles must be free of walls, crates and ants **as the turn began**. An ant in a notch one tile deep blocks its own crate.
- A goal takes any crate of exactly the same shape. Crates never turn.
- A joint reset puts crates and ants back and keeps paint and memory. So a dead end costs turns, not the task.

**Today's maze planner** finds a plan only for 21. It counts too few crates on 23, 24, 27 and 28 (touching), rejects 26 (sealed tiles become walls) and finds no order on 22, 30, 31, 32 and 34.

### Piano Movers

| Task | Size | Ants | Free pieces | Pinned | Tiles of a free piece | Map, bytes | What it asks |
|---|---|---|---|---|---|---|---|
| 36 | 29×19 | 4 | 1 | 0 | 27 | 24 | One bar, one quarter turn |
| 37 | 66×46 | 4 | 1 | 0 | 20 | 52 | T piece through narrow passages |
| 40 | 36×24 | 4 | 3 | 0 | 4, 16 | 28 | Three pieces make one rectangle |
| 41 | 41×78 | 4 | 4 | 0 | 20 | 59 | Packing |
| 44 | 73×42 | 4 | 5 | 0 | 20 | 61 | Packing |
| 45 | 102×94 | **48** | **35** | 0 | 24 | 211 | Packing by several crews |
| 46 | 65×65 | 4 | 1 | 12 | 16 | 110 | Rooms closed by turning gates |
| 47 | 29×31 | 4 | 1 | 2 | 33 | 46 | L piece, two gates |
| 48 | 68×26 | 4 | 7 | 3 | 9, 25 | 78 | Several goals, gates |
| 49 | 31×29 | 5 | 5 | 2 | 1, 18 | 59 | Ants start in two separate areas |
| 50 | 93×24 | 4 | 3 | 3 | 19, 24, 25 | 115 | Large gears that turn each other |

- **Weight does not exist.** Every free piece slides with four ants whose average push is within one tile of the pivot line. Two or more ants further off turn it by 15 degrees. A pinned piece turns with two ants on any lever.
- **A turn sweeps 16 one-degree masks,** which must be free of walls and ants. The ants do not move with a turn; they do with a slide.
- **Pieces push pieces.** A contact moves the struck piece too, and the whole chain moves or none of it.
- **Packing boards** ask for the area to be covered exactly, each piece at a right angle and on a 2-tile grid.
- **Every whole map is under 227 bytes,** 45 only just. The poses of the pieces come on top.

### ARC

Development tasks: 280 of ARC-AGI-1 and 163 of ARC-AGI-2. All have 4 ants and 20,000 turns.

| | ARC-1: least, median, 90%, most | ARC-2: least, median, 90%, most |
|---|---|---|
| Example pairs | 2 / 3 / 4 / 8 | 2 / 3 / 4 / 7 |
| Tests to answer | 1 / 1 / 1 / 3 (6 tasks have more than one) | 1 / 1 / 2 / 4 (28 have more than one) |
| Board width, tiles | 32 / 88 / 168 / 248 | 16 / 136 / 224 / 248 |
| Board height, tiles | 40 / 184 / 344 / 632 | 72 / 220 / 396 / 632 |
| Cells shown | 45 / 688 / 2,023 / 8,100 | 25 / 906 / 2,912 / 7,200 |
| Cells to paint | 1 / 100 / 361 / 900 | 5 / 196 / 792 / 1,800 |
| All shown grids, zlib, bytes | 34 / 98 / 258 / 1,396 | 33 / 140 / 306 / 1,673 |
| Input and output always of one size | 191 of 280 | 124 of 163 |

- **Layout:** one row of panels a pair, input left, output right, two empty cells between panels. Tests come last, with a blank answer panel of the right size.
- **Painting:** a cell is 4×4 tiles and every tile must have the right colour, also 0. Colours are 0 to 9. A single reset keeps paint; a second one in a row restores the original board.
- **`done()`** checks all answer panels once, extra tests included. Paint elsewhere does not count.
- **Memory:** one ant holds about 227 bytes of coded data. Four ants in sight of each other can be read in one call, about 900 bytes. By zlib, all shown grids fit in 900 bytes for 440 of 443 tasks, and in 225 bytes for 380.
- **Turns:** the largest answer (625, 1,800 cells) takes about 14,400 turns for four painters, counting 32 turns a cell. The median takes under 1,600.

Looked at in detail: 97, 329, 339, 523, 533, 625. The rules are different every time: hidden rectangles, overlap of two halves, falling objects, patterns that spread. **Each rule found solves only a few tasks, while a streak needs all of them.**
