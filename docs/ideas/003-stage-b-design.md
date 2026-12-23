# 003: Stage B, a shared map for mazes 12 to 20

Version 4, Dec 23, 2026. Answers the three reviews of version 3 (`docs/reviews/2026-12-23-*-stage-b-design-v3.md`). **Nothing in `src/` has changed.** The solver described here is in `experiments/012-stage-b-new-walls/solver/`. Version 3 stays frozen in `experiments/011-stage-b-lean/`.

All numbers come from development boards or made-up boards. "Native" means our own simulator with a checker; "engine" means the kit's engine.

## Summary

| | Version 3 | Version 4 |
|---|---|---|
| Development mazes solved in the engine, own layouts | 14 of 14 | 14 of 14 |
| The 294 layouts of mazes 13 to 20 that version 3 played last, native | 293 solved, 10 with a reset | 294 solved, 7 with a reset |
| **40 made-up mazes that need the depot, never used while fixing (set c)** | 27 solved | **34 solved** |
| The same kinds, 40 boards used to find one bug (set b) | 24 solved | 33 solved |
| The same kinds, 25 boards used while fixing (set a) | 20 solved | 24 solved |
| Maze 20, layout 7002 | not solved in 20,000 turns | 8,443 turns, no reset |
| Maze 18, layout 5010 | 17,807 turns in one build, not solved in another | 6,189 turns, no reset |
| Maze 9, layout 13 | 3,543 turns, 1 reset | 3,165 turns, no reset |
| Games with a fault put in on purpose | 190 of 190 solved | 220 of 220 solved |
| Source, minified | 62,395 bytes, 37,605 left | **64,388 bytes, 35,612 left** |
| Stage B's share (limit 29,000) | 26,996 | **28,989** |
| Start pages (limit 13) | 12 | **12** |

**What reviewers should look at first:**

- **A bug that native play had hidden.** The first frozen build read outside an array. Only the engine showed it, on made-up boards. It is fixed, the build was frozen again, and the tests below were repeated on it, except the one with cut trips (section 7).
- **The misses on new walls.** They have three causes, and none is fixed (section 7).

## 1. Maze 20, layout 7002

The simulator now keeps one record per attempt, across resets: when the host stood, when the map was ready, the hand-out, who gave up and in which line, how many ants voted, and how long the host waited for news. For 7002 it showed three separate faults:

| Attempt | What happened | Fix |
|---|---|---|
| 1 | An ant without a parking map stood in front of the crate. The crew gave up in pack 3 | A depot ant that sees a crew steps away from its crates at once |
| 2 | The bearer of pack 5 walked 32 turns on and 32 back, for ever, on a leg 31 tiles long. The crew gave up waiting | It walks on three times as long as it walks back |
| 3 | The third mapping came too late | Follows from the first two |

The same bearer fault caused the lost attempts on maze 18, layout 5010.

## 2. The switch from stage A to stage B, and `NO_ROUTE`

**Version 3 was wrong here.** It said that a true `NO_ROUTE` waits for the fallback resets at 8,192 and 14,336. It could not: `joinsWindow()` refused every reason except `NONE` and `CONFLICT`. The team stood still until turn 20,000.

An ant on a maze enters the depot phase when one of these holds:

1. Its map does not fit.
2. The map fits, but the plan does not.
3. It meets a depot ant of the same attempt.
4. It still has no plan about 4,000 turns after the last reset.
5. **New:** two attempts found no plan. The third uses the depot, which plans from another place and in parts.

**When there is no plan,** the ants vote at the next window. The finished map is kept, and the team gathers somewhere else, so the next search starts from different places.

| Regression: planning fails on purpose, mazes 1, 3, 4, 8, 9, 10, 4 layouts each | Solved | Games by number of resets |
|---|---|---|
| First attempt fails | 24/24 | 23 with 1, 1 with 2 |
| First two fail | 24/24 | 24 with 2 |
| First three fail, so the depot takes over | 24/24, 24 with the depot | 22 with 2, 2 with 3 |

The version 3 boards 4000 and 4007 now vote (at 2,816 and 1,792) and reach the depot. They are still not solved: the planner finds no plan there either.

## 3. After a reset

**Grace period.** A depot ant may vote against a missing host only four windows (1,024 turns) after the last reset, not from global turn 4,096. Stage A's own switch counts from the last reset too. A host that says itself that it has failed is voted out at the next window.

| Reset forced at | Boards | Solved | New host after |
|---|---|---|---|
| 3,840 | 10 made-up mazes | 10/10 | 87 to 183 turns |
| 5,888 | the same 10 | 9/10 | 87 to 183 |
| 4,864 | mazes 17 and 20, 5 layouts each | 10/10 | 125 to 183 |

In no game did resets follow each other every 256 turns. Not solved: 13021. It ran out of turns.

**Health.** A host counts as healthy for 2,500 turns after its last progress, not 1,500. On the largest boards one trip out and back takes up to 1,500 turns, and healthy depots were being reset.

**After a failed depot** the next one uses another site at once, not only after two failures.

## 4. Paint

An ant paints colour 9 only when it knows that the board is a maze: it has seen a crate and heard of at least five ants. A lost ant that does not know walks about until it hears.

| An ant gets lost on turn 50, family still unknown | Version 3 painted on | Version 4 |
|---|---|---|
| 11 piano boards | 11 | 0 |
| 38 ARC boards | 38 | 0 |
| Maze 8, where it has to paint | yes, solved | yes, solved |

The boards are development boards without the tiles that would give the family away (`paint.py`).

## 5. Maze 9 and stage A's mazes

The number of turns before a crew gives up is now 256 before the first push, and 64 after it as in stage A. Nothing else of stage B's waiting rules applies to stage A's crew.

| Maze 9, layout | 1 | 5 | 10 | 13 | 15 |
|---|---|---|---|---|---|
| Stage A | no reset | reset | reset | no reset | reset |
| Version 3 | no reset | reset | no reset | **reset** | reset |
| Version 4 | no reset | reset | no reset | **no reset** | reset |

Mazes 1, 3, 4, 8, 9 and 10 with 24 layouts each: 144 of 144 solved, 2 resets (stage A: 3), 1,971 turns fewer in total. **No layout has a reset that stage A does not have.**

## 6. The hand-out and the depot

| Point | Now |
|---|---|
| All four hold pack 1 | At least one pusher is never a keeper, so the host never leaves with pack 1 held by nobody. The host leaves only when no keeper is still a pusher, or after 500 turns. At later meetings a crew never goes on without all four: it gives up after 500 turns, and the team votes |
| They leave together | The four agree on a common turn. Leaving one by one left two pushers behind |
| Enough free ants | Counted before the first pack is handed out. If there are too few, the attempt fails at once |
| Seats and a complete map | Before the map counts as complete, the host looks again without the seats. If its own seats hide unknown floor, the site has failed and the next one is elsewhere |
| Long trips | Up to 62 legs. A longer one is cut there, and the ant takes the map of the rest along |
| Fewer legs | Ways are chosen with a price on corners, so that they need less memory |
| Parking in narrow lanes | Two ants that meet head-on, each on the way to a place behind the other, trade places. Without this a crew gave up twice behind three stuck ants |

**Lost ants.** On long winding mazes this was the main cost. Ants that got lost before the depot existed knew where it was, but not the way, and up to ten of them stood in a dead end behind its wall.

- **A lost ant copies the way from any ant on a trip that it meets.**
- Ant 0 walks home when its memory is full and the family is not known yet. Only ant 0 can start a depot.
- Ants that nobody has helped after 300 turns follow walls.

**Misplaced positions on 5010 and maze 17, layout 5001.** They were not errors of the ants. For one turn after a reset an ant cannot tell yet whether it happened (its start tile was already colour 9), and the checker counted that turn. It is no longer counted, and there are now no misplaced ants in any development layout. The 18,701 turns on 5001 had another cause: the depot stayed in a pocket with a narrow exit after it had failed there. It now takes 5,735 turns without a reset.

## 7. New walls

**The boards** (`newwalls.py`) have long winding corridors, 100 to 109 tiles a side, 3 to 6 crates and 10 to 16 ants. Five kinds, from 6 to 10 tiles wide. All need the depot. As on all development mazes, crates and goals start one tile away from the walls.

| Kind | Crates | Version 3, set c | Version 4, set c | Version 4, set b | Turns on set c: least, middle, most |
|---|---|---|---|---|---|
| 6 wide | 3 | 7/8 | 7/8 | 8/8 | 5,661 / 8,173 / 12,092 |
| 6 wide | 5 | 1/8 | 5/8 | 6/8 | 10,409 / 11,755 / 19,303 |
| 8 wide | 4 | 8/8 | 8/8 | 7/8 | 6,371 / 8,515 / 12,027 |
| 8 wide | 6 | 5/8 | 6/8 | 4/8 | 7,688 / 11,473 / 13,111 |
| 10 wide | 5 | 6/8 | 8/8 | 8/8 | 6,215 / 10,461 / 11,613 |
| **All** | | **27/40** | **34/40** | 33/40 | |

- **Set c was made after the last change to the solver** and played once with the frozen build. 32 of the 34 solved boards needed no reset. Version 3 solved 1 that version 4 did not: 10063.
- **In the engine:** set c 34 of 40 solved, set b 33 of 40 solved, the 42 layouts from 3000 on 42 of 42 solved. 122 of these 122 games took the same number of turns as natively.
- **Set b was the clean set first.** Its engine games showed the bug below, so it no longer counts as clean.
- Set a, 25 boards of the same kinds, was used while fixing: 24 solved.
- **An earlier version of the generator** let crates touch walls. Their shape cannot be seen there, so those 50 boards were dropped. No development maze has such a crate.
- A separate program (`solvable.py`) finds an order for all 80 boards of sets b and c. So all misses are the solver's.

**Why boards of set c were missed:**

| Boards | Cause | What it would take |
|---|---|---|
| 10063, 11060, 11067 | **An ant that is not in the crew stands in front of the crate.** Two are free depot ants, one is the host on its seat. The crate hides the crew from them, so the rule "step aside when you see a crew" does not fire. The crew gives up after 64 turns without a push, and there is no time for a second attempt | A free depot ant without a host in sight steps away from any crate, crew or not. The host must not sit on a crate's way |
| 13060 | The planner only tries neighbouring places, as below | As below |
| 11066, 13063 | The map is complete and no pack was made, though an order with neighbouring pushers exists. That fits a journey too long for one pack, but these two were not traced | As below |

**The first cause was found after the freeze and is not fixed.** A repair would have needed a new freeze and another full run, and would have used up set c. It should be the first change of the build in `src/`, and be judged on a new set.

**Why boards of set b were missed:**

| Boards | Cause | What it would take |
|---|---|---|
| 11044, 11045, 13045, 13046 | **One crate's journey is too long for a pack.** It crosses most of the board, and with the bearer's own directions the pack is over the 1,024 bytes | Splitting one crate's journey between two packs |
| 12040, 13040, 13044 | **The planner only tries four neighbouring places to push from.** These boards need places that are not next to each other. This is stage A's planner, not the depot | More groups of places in `findStands()`, and room for them in the table |

13046 may need the second fix as well: with more than 3,072 places for a crate, the planner's table has room for only one group a side.

Every finished attempt on these boards fails alike, because the map is the same.

**The bug that native play hid.** The first frozen build solved 33 boards of set b natively, but 31 in the engine: one game ended with "memory access out of bounds" (11043), one ran to the turn limit (12045), and one took 16 turns more (10046). A depot ant that steps out of a crew's way searched the grid before its map was laid, and read outside the array. The reads returned harmless values natively. The change that did it was the repair of layout 7002, and all 14 development mazes and the smoke set passed with it. Now the map is laid first. `sanitize.sh` plays the boards that found it, and belongs before every freeze. The evidence is in `results/broken-build/`.

## 8. Limits per family

As in version 3: a common header, limits by family, and a layout of its own for each family behind the header.

| Gap of version 3 | Now |
|---|---|
| Two of 48 ants on piano 45 never learnt their family | All 48 know it. Ants with IDs from 30 up walk about until they have heard, instead of waiting |
| The start coordinate could wrap on wide ARC boards | An ant does not join a frame in which its start would leave 8 to 1,015. No game has reached this case, so it is checked by reading only |
| Other families played for 2,000 turns only | 20 development boards (4 Sokoban, 5 piano, 11 ARC) in the engine for all 20,000 turns: no invalid action, no overflow, no crash. None is solved, as before |

**The union of the families' arrays is still not built.** It comes before the first Sokoban code.

## 9. Development mazes

One frozen build, SHA-256 `c77e6d93…`, minified. **Engine, own layouts, 14 of 14:**

| Maze | 1 | 3 | 4 | 8 | 9 | 10 | 12 | 13 | 15 | 16 | 17 | 18 | 19 | 20 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Turns | 495 | 1,079 | 861 | 2,181 | 3,113 | 2,837 | 2,435 | 3,391 | 4,695 | 4,649 | 5,507 | 6,781 | 7,692 | 7,319 |

**One replay of the layouts that version 3 had played, native, all 20,000 turns:**

| Maze | Solved | With a reset | Turns: least, middle, most | Packs, most |
|---|---|---|---|---|
| 13 | 42/42 | 1 | 2,818 / 3,581 / 7,493 | 1 |
| 15 | 42/42 | 0 | 3,865 / 4,501 / 5,361 | 1 |
| 16 | 42/42 | 0 | 3,911 / 5,057 / 7,040 | 2 |
| 17 | 42/42 | 1 | 4,263 / 5,837 / 11,025 | 3 |
| 18 | 42/42 | 1 | 5,335 / 6,223 / 11,179 | 3 |
| 19 | 42/42 | 1 | 5,349 / 6,175 / 12,759 | 4 |
| 20 | 42/42 | 3 | 6,169 / 7,203 / 13,133 | 6 |
| **All** | **294/294** | **7** | | |

Layouts with a reset: 13:5010, 17:4000, 18:20005, 19:3000, 20:4000, 20:7001, 20:20004. The causes: no host before turn 4,096 (19:3000, 20:7001), a host without progress (17:4000, 20:4000), a depot in its own way (13:5010), a crew that gave up (18:20005, 20:20004).

- **Maze 12:** 200 of 200 games on 177 distinct layouts (720 exist), 0 with a reset, 1,785 to 3,487 turns.
- **Kept tiles that were wrong:** 0. Ants that disagreed about a reset: 0. Highest use of ant memory: 1,000 of 1,024 bytes.
- **Sanitizers:** 124 whole games with address and undefined-behaviour checks, no report: sets a and b, 3 layouts of every development maze, and the faults (`sanitize.sh`).

**Faults, with the vote left to the ants:**

| Fault | Games | Solved | With a reset | From the fault to the reset, turns |
|---|---|---|---|---|
| The host falls silent (`sick`) | 35 | 35 | 35 | 828 to 2,596 |
| A crew gives up (`giveup`) | 40 | 40 | 34 | 33 to 618 |
| A crew gives up in pack 1, 2 or 3 (`pack`). The pack itself stays readable | 45 | 45 | 45 | 15 to 313 |
| Ants are wrong about their place (`lost`) | 35 | 35 | 6 | not timed |
| No room for the plan (`gap`) | 30 | 30 | 1 | 412 |
| Reset from outside (`forced`) | 35 | 35 | 35 | not timed |

`gap` cuts the room for a plan to 200 bits; `forced` resets come from outside and say nothing about the vote. Resets are now counted for every game with the number of votes.

## 10. Source and memory

| Module | Bytes | Module | Bytes |
|---|---|---|---|
| state | 2,939 | actions | 1,692 |
| codec | 2,563 | gather | 3,963 |
| grid | 1,504 | crew | 5,238 |
| shapes | 1,402 | main | 2,523 |
| route | 5,983 | **depot** | **14,187** |
| spots | 1,478 | **packs** | **10,171** |
| order | 4,143 | **extra** | **1,116** |
| world | 5,457 | include line and rest | 29 |
| | | **Total** | **64,388** |

- **Stage A alone is 35,399 bytes** with the same minifier (version 3 said 35,392). So stage B costs 28,989. **Only 11 bytes are left under the kill rule.** Every fix of section 7 needs room first.
- The same minifier could replace long keywords such as `return` by macros. That was not done, because it would move the measure.

| Planner table | 16,384 | **24,576** | 32,768 |
|---|---|---|---|
| Start pages | 11 | **12** | 13 |

All three are saved in `results/pages.json`. A 13th page is reached after 16 to 32 KB more static data, a 17th after about 278,000 bytes. The deepest stack in whole games is 6,836 of 65,536 bytes.

| Room for what comes next | Bytes |
|---|---|
| Left | 35,612 |
| Sokoban, Piano Movers, ARC (targets) | 6,000 + 9,000 + 18,000 |
| Reserve | 2,000 |
| **Not assigned** | **612** |

## 11. Remaining risks

| Risk | What is known |
|---|---|
| **New walls** | 6 of 40 missed on set c, for the three reasons of section 7. Whether hidden mazes are like this is not known. The development mazes are not: every layout is solved |
| No room under the kill rule | 11 bytes. The next fix needs a cut elsewhere, or a decision by Chuck |
| No plan repeats | A depot that finds no plan resets and finds none again. It costs nothing but time |
| Late finishes | The slowest solved new board took 19,303 turns (11062, after a reset). A reset after about turn 8,000 is usually fatal on such a board |
| Cut trips | No game on the development mazes needed one. With trips cut at 10 legs for a test, 5 of 8 games were solved (first frozen build): a small cut works, a large one does not |
| Slow planning | The version 3 board 5006 can spend minutes in one step. The task limit is 7,200 seconds. The slowest step on development mazes is 1.8 seconds, natively |
| A sick first depot | Is replaced from turn 4,096 on. A host that knows it has failed is replaced at the next window |
| Ant memory | 24 bytes to spare at the peak. The packs' reserve went from 64 to 16 bits; their size check counts the largest state there can be |
| Fixed limits on mazes | 30 IDs, 10 crates, 154 tiles a side, 6,144 places for a crate. The most seen on sets a and b is 4,858 |

## 12. Order of work

Each step is its own commit, with all checks of stage A.

1. **Minifier, page check and size per module** in `tools/build.py`. No change to `src/`.
2. **`crew()` patience, vote, common header with limits, compact index.** None of it depends on the depot.
3. **`depot.hpp`, `extra.hpp`, `packs.hpp` and the switch,** after a code review of the modules in 012.
4. **Sanitizer, vote, no-route, late-reset, paint and new-wall tests** move to `tests/`.
5. **The planner fixes of section 7,** with cuts that pay for them, on new boards.
6. **Held-out mazes 11 and 14 once,** for a finalist.
7. **Union of the families' arrays and dispatch,** before the first line of Sokoban code.

## 13. Kill rules

| If | Then |
|---|---|
| A sanitizer reports anything, or an engine game differs from the native one | Not a candidate until it is explained |
| Maze 12 is not solved in the engine from `src/` within two build sessions | Keep stage A, go on to Sokoban |
| Mazes 1 to 10 lose a game, or a layout gains a reset, against stage A on the 144 layouts | Undo the step |
| Fewer than 95 of 100 **distinct** maze 12 layouts pass from `src/` | Stop and compare with the prototype |
| Fewer than 90% of new layouts pass on mazes 13 to 20 after two rounds of fixes | Ask for a review |
| A kept tile is wrong in any run | Stop until it is explained |
| Stage B grows over 29,000 bytes minified, or the build starts with more than 13 pages | Cut before adding |

## 14. The third reviews, point by point

| Finding | Raised by | Answer |
|---|---|---|
| Layout 7002 never becomes ready; diagnostics lost at resets | Codex 5, Grok 1, agy 4c | Section 1 |
| True `NO_ROUTE` never votes or switches | Codex 1, Grok 2, agy 2 | Section 2 |
| Reset loop while a depot is set up | Codex 2, agy 1 | Section 3 |
| Pack 1 not held by all four; free ants not counted; all four keepers | Codex 3, agy 4 | Section 6 |
| Seats can hide unknown floor | Codex 4 | Section 6 |
| Paint on boards that are not mazes | Codex 8, agy 2 | Section 4 |
| Maze 9, layout 13 | Codex, Grok 3 | Section 5 |
| Too few new walls | all three | Section 7: 105 boards that all need the depot |
| Trips over 48 legs | Codex 4, agy 3, Grok 8 | Section 6. Weak for large cuts, section 11 |
| Misplaced ants on 5010 and 5001 | Grok 5 | Section 6 |
| Two unknown ants on piano 45; start coordinate wraps | agy 5, Codex 8, Grok 7, 9 | Section 8 |
| Other families only 2,000 turns | all three | Section 8 |
| Page table and stage A size not saved | Grok 7, 10 | Section 10; both saved |
| Forced resets are not vote tests; votes not counted | Codex 6, Grok 6 | Section 9. A stranded bearer and starts painted before the vote have no test of their own |
| Maze 12 layouts repeat | Codex 7 | Distinct layouts are counted, section 9 |
| `TEST_LOST` hits a seated keeper | agy 6 | Not changed. It explains the lost tiles in that test |
| Earlier window for a sick depot | agy, Codex | Only for a host that knows it has failed. On new walls a first host took up to 2,759 turns to appear, so a general window at 2,048 would reset healthy teams |
| Union of arrays | all three | Deferred, as asked |

## 15. Questions for the reviewers

1. Should steps 1 to 3 start now, with the ant in front of the crate fixed on the way and the two planner limits as known gaps, or should all three be fixed in the prototype first?
2. The kill rule leaves 11 bytes. Is one crate split over two packs worth 500 to 1,000 bytes that later families would lose?
3. Are the made-up boards harder than hidden mazes are likely to be? Their corridors leave a crate only one or two tiles on each side.
