I'll read the design doc, status, and the solver/scouting files needed to cross-check the Stage C proposal.

Next I’ll cross-check the solver dispatch, planner, map coding, and the scouting outputs against the design claims.

# Design review of 004-sokoban-design (Grok)

## Verdict

**Needs another design pass.** The scouting is strong, and steps 1–3 have a plausible path. The design as written still cannot claim the 11 development boards, because three required pieces are unproven or contradicted by the scout numbers.

Blockers:

1. Boards 26 and 27 are planned from full-board offline searches. The in-game partial-map search in §4.7 has no scout run.
2. Boards 28 and 34 only solved with hand-picked groups. “Nearest crates first, pairs before threes” is not shown to recover those groups, and 28 sits in catalog order before 30.
3. The written search caps would reject the only 34 solution: 400,000 expansions and a tight 12 MiB / 24-byte state budget versus `groups.jsonl` 402,269 expansions and 515,919 states.

## Architecture and feasibility

The core model matches the offline solver: crate corners plus the crew’s walk-area, one push per move, weighted A*, pull-distance heuristic, lone-crate dead places (`experiments/014-sokoban-scout/solve.cpp:18-70`, design §4.3–4.4). At weight 8 that search solves 9 of 11 full boards (`feasible.jsonl`). Today’s maze planner solves only 21 (`today.jsonl`; `src/shapes.hpp:41-71` treats a touching patch as one crate). Stage A maps fit: largest development Sokoban map is 138 of 227 bytes (`mapsize.jsonl`, `src/state.hpp:190-195`).

What is not yet a game:

- **Crate splitting.** Unique 4×4 tiling covers the four touching development cases (23, 24, 27, 28). 23 is an offset pair, corners (6,5) and (10,6). The fallback “first partial push shows the border” is the right spare rule. Hidden irregular crates are outside the development set.
- **State.** Sorting identical shapes is enough for 21–30. Irregular boards 31, 32, 34 have one crate per shape (`sokoban.jsonl`). The crew-as-one-group model ignores whether four ants can actually occupy the stand tiles; `replay_plan.cpp` is the only check of that, and it starts from one tile.
- **Heuristic and deadlocks.** Lone-crate pull distances match `solve.cpp`. Two-crate freezes are left to the search, which is why 28 and 34 die at 250,000 expansions (`feasible.jsonl`).
- **14-bit legs.** Crate 4 / direction 2 / count 6 / stands 2 fits `MAX_CRATES = 10` and `STANDS = 4` (`src/state.hpp:26`, `src/shapes.hpp:6`). Count 6 allows 63 pushes; board 22’s long straight is 39. Current crew packing is 10 bits a leg and `MAX_LEGS = 30` (`src/state.hpp:140-150`), so Sokoban needs its own memory layout. “About 50 legs on 22” is plausible only after dropping maze `Plan`/`CREW` fields. Board 30’s weight-8 plan is already 50 legs (`feasible.jsonl`).
- **Cut plans.** Replanning after a prefix is the right answer to 22’s 60 legs. “Legs left must fall” can reject a valid longer remainder from weighted A*. Track a falling heuristic or a visited crate configuration instead.
- **Acting.** The scout showed `planRoute()` accepts each leg as its own journey on all 11 boards if 32 uses weight 3 (`feasible-walked-each_leg.jsonl`). Whole journeys fail the 4-tile / 48-step limits (`src/route.hpp:8`, `feasible-walked-to.jsonl`). §4.6 then switches to an untested free walk of four ants. Keep `planRoute()` per leg as the default; use a free walk only when that call fails. `rehearse()` stays useful for short side changes (`src/crew.hpp:108-121`). `pushCycle()` paint signalling still fits (`src/crew.hpp:11-16`).
- **Weight 8 vs 32.** §4.4 freezes weight 8, but weight 8 refuses leg 34 of 32; weight 3 passes all 46 (`feasible-walked-each_leg.jsonl:25,16`). Recovery must try another weight before declaring the board lost.
- **Pushing before the map is complete.** 26 hides 298 floor tiles, 27 goal tiles, and 36 of 48 crate tiles; 27 hides 16 crate tiles (`unseen.jsonl`). The 73,103-state plan for 26 used the full board (`feasible.jsonl`, `solve.py`). Treating unknown as wall for the crew and free for the crate, one push at a time, is a different search. Reset-and-retry is available (`docs/GAME.md`), but 26 is on the must-solve bar.
- **Recovery.** 64 turns matches `STUCK` (`src/crew.hpp:6`). Re-search only when all four see the planned crates; otherwise the maze reset vote. Fine, once family dispatch has left the maze path: today a moved crate on a maze marks `moved` (`src/world.hpp:176`).

Steps 2–3 can start after the tweaks below. Steps 4–5 need another scout pass first.

## Cross-family impact and budget

The proposed split 10,000 / 15,000 / 7,500 / 3,721 adds to the 36,221 bytes left (`docs/ideas/004-sokoban-design.md:120-126`). Unused bytes are worth 1 point; a solved task is worth 100,001 (`docs/GAME.md:15-17`). Spending on Sokoban and Piano is the right direction.

The 8,800-byte Sokoban guess is thin. A real search, touching-crate split, cut plans, incomplete maps, and recovery will press 10,000. Piano at 15,000 is still a guess: turns, chains, gates, packing, and 48 ants on board 45 share little of `planRoute()` (`piano.jsonl`, design §1).

The static-array union is the right step 1. The listed sizes match the headers: shared map arrays 204,800; `scratch` 196,608 (`src/codec.hpp:23-26`); `solid`/`crateNow`/`shapes` 70,360; maze extras 131,840. Overlaying `solid` through `goals` keeps 12 start pages and gives later families about 200 KB. `look()` already reads neighbour `State` before `identify()` (`src/main.cpp:66-72`, `src/world.hpp:30-46`), so the new rule is: no family union member before the family is known.

Leg lists are the right shared plan form. A shared heap, hash, packed key, and grown buffer is useful later. A fully generic move interface in Sokoban step 3 is oversized: Sokoban keys are a handful of crate corners; Piano 45 has 35 free pieces. Build a Sokoban search first; extract the core when Piano starts.

`identify()` still only lifts ARC and Piano (`src/world.hpp:95-108`). Sokoban currently falls through the maze path (`src/main.cpp:78`). `isMaze()` is `roster >> 4` (`src/world.hpp:27`). All 14 development mazes have 6–20 ants; all 11 development Sokoban boards have 4. The maze kill rule (same turn counts as d46db38) is the right proof.

## The 5 open questions

### (a) Cutting ARC from 18,000 to 7,500 bytes

Yes, if hidden order follows the practice families. ARC cannot score until every Piano board is solved, and the scout already found that each inspected ARC rule covers only a few tasks (design §1). Keep the 3,721-byte reserve for maze fixes. If a later upload shows ARC before Piano, reverse the cut. Do not spend the 7,500 on a broad rule library now.

### (b) A 300-turn wait to tell four maze ants from a Sokoban team

300 is a guess, not a measured bound. The danger is real: maze 1 starts ants 2 and 3 next to each other, with 6 ants on the board (`kit_ants_v0.15.0/environment/tasks/train/001.json`). Detection also requires finished maps and all four together (design §3). Replay the 14 development mazes and record the latest turn at which ants 0–3 still have not heard ID ≥ 4. Set the wait from that maximum plus a margin. Keep the late-ID reset. Do not freeze 300 before those replays. The design already asks for this check before step 2.

### (c) Dynamic WASM memory growth during planning versus static tables within 13 start pages

Growth is acceptable in the kit. Linear memory max is 256 pages (`kit_ants_v0.15.0/services/engine/engine/cpp/linear-memory.js:28-41`, `compile.js:20`). After a grow, the snapshot path is dropped and later turns use fresh instances (`instance.js:114-117`). Grown tables die with the call, which matches “only the finished plan is kept.” The platform may differ, so keep the kill rule: if growth slows a whole game by more than half, put static tables in `scratch` and stay within 13 pages. Measure 192 grown pages with the real program; only 128 have been tried (`grow.cpp`). Do not grow on maze turns. Start pages stay 12 if search tables are not static.

The 12 MiB / 24-byte claim is tight: 515,919 × 24 = 12,382,056, and a bucket array is extra. Count the hash table in the budget.

### (d) The crate grouping strategy for boards 28 and 34

Nearest crates first is the wrong default. On 28 the working groups are the two touching pairs, corners (4,9)+(8,9) and (4,25)+(8,25) (`028.json` blocks, `groups.py:15`). On 34 the working groups are the left corridor crates 0–2 and the right corridor crates 3–5 (`034.json`, `groups-joined.jsonl`). Nearest-first from the starts can mix those corridors. Prefer groups that share a corridor or a connected free region, then try pairs before threes. Scout automatic grouping offline on 28 and 34 before step 5. Hand groups remain a valid fallback only after that scout.

### (e) Whether board 26 should come straight after 22 or after the multi-crate boards

After 23, 24, and 30–32. 26 needs crate identity, multi-crate search, and incomplete maps at once. Doing it straight after 22 stacks three new problems. Keep 26 on the must-solve bar, and scout the partial-map opening search now, before step 4. 27 belongs in the same scout: one crate is partly out of sight (`unseen.jsonl`).

## Risks and blind spots

- Offline plans know the whole board and treat the crew as one group (`014-sokoban-scout/README.md:15`). Engine success is still unmeasured for every Sokoban board (`docs/STATUS.md:9`).
- Four ants must stay able to reach four stand tiles. Free walks through 50×50 warehouses are unspecified.
- After the first push, Stage A maps treat moved crates as a maze event (`src/world.hpp:176`). Sokoban must own crate positions in memory or rewrite the map, and all four must agree.
- WASM search time is unmeasured. Native 34 groups took 3.0 s and 5.2 s (`groups.jsonl`). The 60-second kill rule is the right guard.
- Hidden boards may be larger than 50×50 or use unseen irregular shapes. The design correctly refuses made-up board chasing; held-out Sokoban stays a single later run.
- `findGoals()` requires crate tiles and goal tiles to add up (`src/order.hpp:24-39`). 26 starts with 21 goal tiles under crates (`unseen.jsonl`), so pads fail even on a full map (`today.jsonl`).
- Piano 49 has 5 ants and two start areas (`piano.jsonl`). Sokoban detection by “exactly ants 0 to 3” must not run after Piano evidence.

## Tweaks to fold into the build plan before Step 1

These do not replace the three blockers; they belong in the plan once those scouts exist.

1. Replay the 14 development mazes for time-to-hear ID ≥ 4; set the Sokoban wait from that, not from 300.
2. Raise the expansion cap to at least 500,000, and size grown memory for 515,919 states plus the hash table.
3. Execute each leg with `planRoute()` first; free-walk only on refusal. Lift `MAX_LEGS` in Sokoban memory.
4. On a refused leg or failed search, try weight 3 before reset. Board 32 needs this at weight 8.
5. Replace “legs left must fall” with a progress check that allows a longer replan.
6. Keep step 1 as union plus dispatch, with maze turn counts unchanged. Build a Sokoban-specific search in step 3; share the packed core with Piano later.
7. Hold ARC at 7,500 unless an upload shows a different hidden order.
8. Do not start step 4 until a partial-map scout of 26 and 27 exists. Do not start step 5 until automatic grouping has been tried on 28 and 34.
