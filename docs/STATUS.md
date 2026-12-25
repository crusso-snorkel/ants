# Status

Updated Dec 25, 2026.

**Stage D Piano Movers Phase 4b (boards 48 and 49) is on top of `bf2a4b0` and passed the full 37-board development gate.** `build/program.cpp` is 86,851 minified bytes (6,776 more than `bf2a4b0`, 1,928 left under the 88,779 byte Piano budget, 13,149 under 100,000), 425,976 bytes of WASM, 12 start pages, SHA-256 `be471aa9a7e673767120614d392d291036c782653eab25e3b7ac10effd2719b0` (byte-identical WASM across normal, `--no-macros` at 106,010 bytes, and plain builds at 119,820 bytes). Development Piano boards 48 (1,876 turns) and 49 (1,210 turns) are newly solved, 10 of 11, and deferred board 45 still halts safely.

**Stage D Piano Movers Phase 4a (locked) is committed on top of `45607e0` and passed the full 37-board development gate.** `build/program.cpp` is 80,075 minified bytes (62 less than `45607e0`, 8,704 left under the 88,779 byte Piano budget, 19,925 under 100,000), 388,349 bytes of WASM, 12 start pages, SHA-256 `0ed091818affa68c47c608a7dc346413ab2b6cd57b9c481636f1dfa3ff5bfcf7` (WASM `4423d94208951a20000407b37d568d5f8ea286b195f8a0d414074e78330605c7`, byte-identical across normal, `--no-macros`, and plain builds).

**Stage D Piano Movers Phase 1 to 3 (locked) is in `src/`: integer geometry, candidate-pose perception, turn and slide execution, a planner for up to 8 free pieces, all Phase 3 review bug fixes, and token-run macro minification. The locked Phase 3 build passed the full 37-board development gate. It sits on top of Stage C Sokoban: the generalization fixes, the keyword `#define` aliases, the review fixes, the outlier fixes, any-4 contact-tile stands with step-by-step delivery, the review fixes for those two, dead-end recovery, and odd-attempt helper reachability with dead-end retention.** `build/program.cpp` is 70,189 minified bytes (18,590 under the 88,779 byte Piano budget), 284,770 bytes of WASM, 12 start pages, SHA-256 `9957dae33879d1affeeb1a6935e21525fad3935e7958dd0aaf698db5e117dcfc`.

- **Generalization:** goal-shape templates cut touching irregular crates, solid 5x5 and 8x4 crates, and most boards where crates and goals both touch. Hidden crate tiles count as goals. The search tries weight 20 before 3 after a reset, counts fixed crates in `far` and leaves them out of stored states. A joint reset waits 8 turns, varies the split and keeps walls and goals every other reset. Plans are capped at 24, and `SOLVED` and full-map exploring ants can vote for a reset.
- **Keyword aliases:** `tools/build.py` renames frequent keywords to short names with `#define` lines placed after the includes. On `e87768e` this cut 73,736 bytes to 67,982 with the same WASM. Source files still may not contain `#`. The build now enforces 73,779 bytes and 12 start pages.
- **Review fixes:** the shape-kind check is back in `add()`, so two shapes that share a bounding-box corner cannot corrupt a reconstructed push. A Sokoban ant whose map no longer fits, or that has met nobody for a long time, votes for a reset. The final push is checked against what the ants see before `SOLVED`. The search stops when its budget runs out, `addPairs()` filters shifts first, and a cut is reused while pushing. `Parts` is a real member of the scratch union. `tellApart()` handles a failed `findCrates()` and oversized touching clusters. The start position is restored before `openMap()`. Details are in `docs/reviews/2026-12-23-{codex,agy,grok}-sokoban-gen.md`.
- **Outlier fixes:**
  - The Sokoban reset vote uses `< 4` instead of `< 3`, so four ants in a line can reset together.
  - `guess()` starts from `DEAD`.
  - A failed push writes walls only when no required stand is empty.
  - The detour counter resets after Sokoban walks, and Sokoban ants retarget every 128 turns.
  - Sokoban stands list the outermost place of each row first, reach from end to end on long sides, and include groups that leave one place out among 5 or 6 places.
  - The fallback exploration search runs only if something unseen is reachable.
  - The Sokoban epoch wraps to 4, and planning returns early when no leg fits.
  - Ants can meet around the reachable centre with the most reachable tiles in its 3x3, at least four.
  - A rest or lost neighbour spreads rest after a plan.
  - Side changes retry with each ant sent first to each place.
  - A home crate that hides unseen space no longer triggers `SOLVED` before any plan.
  - Discovering map tiles refreshes the progress timer.
  - Seated ants may shift the other way after 128 turns.
  - The review audits are in `docs/reviews/2026-12-24-{codex,agy}-sokoban-outliers.md`.
- **Any-4 stands and step-by-step delivery:**
  - A Sokoban push can use any four contact tiles on a side that are mutually reachable in one connected component before and after the push, not only the fixed precomputed groups. The longest-lived 4-tile stand is chosen when a leg is converted, and a non-default group is stored in 28 extra bits (`OWN`).
  - Unseen tiles inside hollow-crate holes count as possible hidden goals, and they are marked as floor again on each turn of the plan.
  - The planner delivers one crate at a time. It moves on to subsets of 2 to 4 crates with temporary parking only when needed, requires more crates home after each step, and backtracks and restarts with another order. The full joint search is used only for 5 or fewer crates.
  - The review fixes clear old contact-tile indices when the crate or side changes, include the last 2-crate pairs, allow 5-crate groups on boards with 6 or more crates at a small budget, cap each search by the remaining total budget and charge look-ahead for the states it uses, and let ants infer a wall behind a wide stand after a successful push.
  - Smaller rewrites save bytes, such as making `wanted` a `bool` and caching `count(some)`.
- **Dead-end recovery:**
  - When a round gets stuck, the planner remembers which crates were still not home at its first dead end. Later steps in the next rounds must start with one of those crates, so a crate that is easy to bring home but shuts out the rest goes home later.
  - The order in which pushes are tried shifts each round, so retries explore different moves.
  - On odd-numbered attempts after a reset, a crate that is already home may leave its goal and stay away, so a crate that blocks a door can move out of the way (the cork case). Every step still brings at least one crate home.
  - The planner counts the crew position as one tile instead of a pair, which saves bytes.
  - New tests: the named boards `four-shutters` and `five-shutters` in `tests/warehouses.py`, and the `deadEnds()` unit test, which covers the cork case.
- **Odd-attempt helper reachability and dead-end retention:**
  - On odd-numbered attempts, when a helper search moves only some of the crates and leaves others as helpers, the crates outside the moving set are left out of the reverse-distance obstacles. A helper whose way home is only blocked for now by another crate can then step aside instead of being treated as stuck.
  - On odd-numbered attempts, a failed round that brought no crate home no longer records its crates in `stuck[]`, so it cannot hide what earlier dead ends found out.
  - Even-numbered attempts behave as before.
  - The `deadEnds()` unit test adds two cases, one for a helper that steps aside and one for keeping the earlier `stuck[]` record.
  - Sokoban board 35 moved from held out to development, so the split is now 480 development and 203 held-out tasks.
- **Development checks on this build:** all 12 development Sokoban boards are solved in the engine, with board 35 solved in 7,042 turns and the other 11 in the same turns as before. All 14 development mazes are solved in the same turns as before. `tests/warehouses.py` solves 61 of 64 synthetic boards, 24 of 24 named boards (the 22 earlier ones plus `four-shutters` and `five-shutters`), and 38 of 40 hollow-crate boards. The ASan+UBSan unit and whole-game tests pass in all 4 parts, `faults` passes 21 of 21, `safety 36 41 51 60` passes 4 of 4, and random starts on the development Sokoban boards pass 226 of 226 with no resets.
- **Open:** the three synthetic boards that fail have touching crates and touching goals. 2 of the 40 hollow-crate boards still fail. The first push of a plan cannot yet infer a wall behind a stand wider than 5 tiles. Wrapping the epoch to 4 makes long unsolved boards somewhat slower, and the slowest measured unsolved run took about 300 seconds.
- **Stage D Piano Movers Phase 1+2:**
  - `chuck2` was packaged from `a94d02f` at `submissions/20261224_1521_chuck2/` and committed as `05ef2af`. It is not uploaded.
  - `src/piano.hpp` holds the integer geometry, the 15 degree swept masks, the contact chains and the candidate poses. `src/haul.hpp` holds perception, the 2-ant turn and 4-ant slide execution, turn confirmation and the single-piece solver. The dispatch in `src/main.cpp`, `src/gather.hpp` and the other shared files sends Piano boards there and leaves mazes and Sokoban as they were. `tools/build.py` now allows 88,779 bytes.
  - Adding `int`, `for` and `const int` keyword aliases in `tools/build.py` plus `COS`/`SIN` factoring and local variable trims in `src/piano.hpp` and `src/haul.hpp` cut `build/program.cpp` by 3,688 bytes from 81,026 (`9cdaa0f`) to 77,338 minified bytes, leaving 11,441 bytes under the 88,779 byte Piano budget. The compiled WASM is byte-identical to `9cdaa0f` (262,120 bytes, 12 start pages, SHA-256 `2ad6cc69...a5f3`).
  - Development checks: the unit tests and the ASan+UBSan tests pass, including the new Piano geometry, sweep and lever tests against `tests/piano_reference.mjs`. Development Piano boards 36 (215 turns) and 37 (780 turns) are solved. The other 9 development Piano boards (40, 41 and 44 to 50) halt safely, 9 of 9. All 14 development mazes and all 12 development Sokoban boards are solved in exactly the same turns as `a94d02f`.
- **Stage D Piano Movers Phase 3 (several free pieces):**
  - Perception: every patch of crate is a piece, up to 8, and the map keeps where it began. `me.wrong` now has 32 bits: with several pieces, four for each, one for each idea of where its middle is. An idea is ruled out only if what the ants see contradicts it, not when a plan or a walk fails. On a Piano board the ants also look at unseen tiles beside a piece before they stop exploring, because two tiles of a piece in a pocket on board 41 were never seen.
  - Packing (`cover()` in `src/piano.hpp`): exact cover of the goal tiles, tile by tile, so it needs no 2-tile grid of its own. It takes the cover with the least total motion. On board 40 two covers fit and only one is right. Nothing on the board tells which, and least motion picks the right one there.
  - Order: a piece goes home only if the rest can still slide out of the finished packing in some order (`leavesRoom()`), and if every other piece could still get home past those that are there.
  - Contact (`shove()`, `pushOut()` in `src/haul.hpp`): a slide takes along every piece that it strikes. A piece that ants cannot get home themselves is pushed by another one, as few tiles as it takes to free it, or round one corner. This solves the square on board 40 and the pockets on boards 41 and 44. Turns never strike another piece on purpose.
  - A plan is for one piece at a time. The poses of all pieces are kept in memory, 20 bits each, and the next plan is worked out from them. One search budget covers each plan and shrinks with every second reset.
  - Review bugs fixed: two ants that notice a mismatch in the same turn now agree on one word, a turn that did not happen no longer rules out the right idea, the first push after a walk waits for the paint, a ban on a look or on a push into contact counts, and Piano keeps its map after every reset. The minifier aliases were in already.
  - Smoke checks in the engine: 36 (207 turns), 37 (914), 40 (983), 41 (2,466) and 44 (1,998) are solved. The changed exploring moved 36 from 215 to 207 turns and 37 from 780 to 914.
  - Native checks: the unit and whole-game tests, including 40, 41, 44 and five made-up boards with two or three pieces, pass under ASan and UBSan. Mirrored and turned versions of 40, 41 and 44 with the given and with random starts: 27 of 27 solved. Made-up boards with two or three pieces (`made_up_many()` in `tests/pianos.py`): 158 of 160 solved in 6,000 turns.
  - Full development gate on `5fa17f17...a1d6` (81,750 bytes, 4,412 more than `a6132f6`, 7,029 left under 88,779, 279,259 bytes of WASM, 12 start pages): passed. Development Piano boards 36 (207 turns), 37 (914), 40 (983), 41 (2,466) and 44 (1,998) are solved, 5 of 5. Development Piano boards 45 to 50 are safe, 6 of 6, with 0 paint turns, 0 resets, 0 block moves and no false `done()`, and every ant halts cleanly as `NOT_MAZE`. All 14 development mazes and all 12 development Sokoban boards are solved in exactly the same turns as `a6132f6`. The ASan+UBSan unit tests pass.
  - Open: the two made-up boards that fail have a thin bar that must go lengthwise through a door. Pieces that touch at the start count as one, pinned pieces are still left alone, and there is no way yet to park a piece out of the way. A cover other than the least motion one is never tried.
- **Phase 3 lock (committed on top of `af1c13e`, full 37-board development gate passed):**
  - Planner: `pushOut()` checks its last search and never cuts a chain short; a search that ran out of patience or memory no longer counts as proof that a pose is hopeless; `shove()` moves everything or nothing, and its callers check it; no place to push from lies where a piece that goes along will be; bans are for one piece and one way to get there; if the four cannot walk to the best places, up to 7 others are tried; `leavesRoom()` slides pieces out between the walls, and a packing that fails it is the last choice instead of none.
  - Ideas of a piece: `me.wrong` is shifted as unsigned, and two ants that notice in the same turn put their bits together. A slide that stalls, or was a turn, now rules out ideas.
  - Confirming: a turn needs somebody who sees it. Before `SOLVED` the ants look at every piece that can be seen, with more than one look if needed. On Piano boards a crate in sight where the map has no floor counts as a mismatch.
  - Map: `fillGrid()` fills tiles that a piece hides at an unseen wall (Piano only). A mask that is too large blocks the move. The search queue no longer wraps.
  - `tools/build.py` gives repeated runs of tokens short names with `#define` (`squeeze()`), and checks each build by comparing the preprocessor's tokens. The WASM is byte-identical with and without it. Sizes: 81,750 bytes (`af1c13e`), 83,516 with the fixes, 70,189 with the runs; 284,770 bytes of WASM, 12 start pages, SHA-256 `9957dae3...dcfc`. That leaves 18,590 under 88,779.
  - Full development gate on `9957dae33879d1affeeb1a6935e21525fad3935e7958dd0aaf698db5e117dcfc` (70,189 minified bytes, 11,561 less than `af1c13e`, 18,590 left under 88,779, 284,770 bytes of WASM, 12 start pages): passed. Unit tests pass under ASan and UBSan. Development Piano boards 36 (209 turns), 37 (922), 40 (983), 41 (2,498) and 44 (2,019) are solved, 5 of 5. Development Piano boards 45 to 50 are safe, 6 of 6, with 0 paint turns, 0 resets, 0 block moves and 0 false `done()`. All 14 development mazes and all 12 development Sokoban boards are solved with an exact turn-for-turn match against `af1c13e`. Of 354 made-up and development Piano games that can be done by geometry, 346 are solved (345 before).
  - Open: the two thin-bar boards still fail. The search looks at everything that it can reach, without a single ban, so the bans were not the reason. `findWay()` still keeps the crew in one room and knows two rooms for each pose.
- **Stage D Piano Movers Phase 4a (pinned pieces, committed on top of `44248bf`, full 37-board development gate passed):**
  - Map: a tile has two more bits on Piano boards, `PIN` (a pinned piece was there at the start) and `NOW` (hinge marks). The map keeps only the start. The angles of gates that have been turned are kept apart, five bits each, and `turnPins()` lays them over the grid while the ants explore between two plans.
  - Hinges: which end of a gate is the hinge cannot always be seen before it turns. `hang()` takes the end with more room, or else the left or lower one. Ants that see it swing the other way write that down as proven, which counts more than what others assumed, and a reset follows. This is how board 46 is worked out.
  - Gears: `gears()` splits a patch of touching pinned pieces by their cores and by symmetry. `shove()` now follows all contact rules of the kit, for turns and pinned pieces too, so gears that mesh turn together. Pieces that turn together are one gate with a row of states.
  - Search (`src/pins.hpp`): one free piece, or two, with up to two gates. If more gates are in the way they are opened first, one after the other. With nothing to bring home yet, `openUp()` opens gates towards what nobody has seen.
  - Making room: `park()` moves a piece out of the way of another, gates included. `bothHome()` moves the last two together. In even attempts `bothHome()` comes first, in odd ones `park()`.
  - Refused at the start: a goal in sight that no piece fits, bars that begin askew, and small pinned or free pieces that touch and fit no goal. Then all ants halt as before.
  - Engine: 36 (209 turns), 37 (922), 40 (983), 41 (2,498) and 44 (2,019) take the same turns as in the Phase 3 lock. 46 is solved in 2,422 turns with two resets, 47 in 1,006 and 50 in 1,745. The longest run took 15 seconds.
  - Native: 46, 47 and 50 in all eight mirrored and turned versions, 24 of 24 solved. Most memory used 957 of 1,024 bytes.
  - Tests: `tests/piano_reference.mjs` now prints 4,000 random contacts of free and pinned pieces from the kit's own `contactMotion()`, and `shove()` agrees with all of them. New unit tests cover hinges, gate memory, gears and two pieces that pass each other. Seven mirrored boards and three made-up boards that must be left alone are part of `tests/test_units.py`.
  - Full development gate on `06b84fb59bb94ccaeafece31886f860632253dca593e0eb02be8b8dde4b884ed` (80,137 minified bytes, 9,948 more than `44248bf`, 8,642 left under 88,779, 381,487 bytes of WASM, 12 start pages): passed. Unit tests pass under ASan and UBSan. Development Piano boards 36 (209 turns), 37 (922), 40 (983), 41 (2,498), 44 (2,019), 46 (2,422), 47 (1,006) and 50 (1,745) are solved, 8 of 8. The five earlier boards take the same turns as in the Phase 3 lock. The deferred development Piano boards 45, 48 and 49 halt safely, 3 of 3, with 0 paint turns, 0 resets, 0 block moves and no false `done()`. All 14 development mazes and all 12 development Sokoban boards are solved with a frame-for-frame match against `44248bf`. The most memory one ant used is 957 of 1,024 bytes on board 50, and 911 on board 46. `me.wrong` still has room for 8 free pieces only.
  - Open: a plan step can take up to about 3 seconds natively. A gate shape drawn the other way round (`######.....`) covers other tiles at 30 degrees and is not recognised. No development board has one that starts square. If the wrong end is ever proven for a gate, the ants fall back to what was assumed.
- **Phase 4a lock pass (locked on top of `45607e0`):**
  - Hinges: a gate that has not turned at all no longer proves that it hangs at its other end. That end gets a weak mark, so it has a try after the reset, and two marks that do not agree take turns with `me.epoch`. Bars of two or three tiles have no proof mark, for its tile would be one of the other end's. A gear tooth is no gate for `eachGate()`.
  - Pushing: `runsOver()` also keeps the pushers off places from which they would step to where another piece turns in, and a repeated slide is checked again for each tile. The planner has no moves yet that need the second check. Phase 4b will.
  - Gates: `addGate()` keeps the driver and refuses a train that does not come back to where it was. `listGates()` tries every push it lists. Unseen tiles under a turned gate are no wall for `seek()`, and no gate turns off the grid. If one gate push is banned, another one is looked for.
  - Planning: a board with only pinned pieces in sight no longer divides by zero, and `openUp()` works there. `park()` replays the moves and checks that the parked piece can still get home. Its map of good poses is cut off at 32,768 states. A search now stops as soon as it meets the crew of an earlier step with the same poses, also with two pieces, where it used the wrong crew region. That cuts the longest call natively by 1.4 to 3 times on boards 41, 44, 47 and 50, with the same turns.
  - A lost Piano ant votes for a reset if there has been a plan. A Piano map may have 220 bytes instead of 227, or the state in front of it would not fit.
  - Memory: 89 bits less before the legs, 120 while `me.wrong` is 0, and 2 bits less for each leg. The tightest plan has room for 27 legs instead of 15 on board 50 (map of 159 bytes) and 32 instead of 19 on board 46 (151 bytes). Most memory used natively: 926 bytes on board 50 (957 before), 876 on 46 (911), 983 on a mirrored 50.
  - `tools/build.py`: names of runs that no longer pay are dropped, the names used most get one letter in the end, runs may have 48 tokens, seven keyword aliases are gone, and local variables lose their `const`. `--no-macros` builds without the runs, and the WASM is byte-identical.
  - Full development gate on `0ed091818affa68c47c608a7dc346413ab2b6cd57b9c481636f1dfa3ff5bfcf7` (80,075 minified bytes, 8,704 under 88,779, 19,925 under 100,000, 388,349 bytes of WASM, 12 start pages, byte-identical WASM across normal, `--no-macros`, and plain builds): passed. ASan and UBSan unit tests pass. Development Piano boards 36 (209 turns), 37 (922), 40 (983), 41 (2,498), 44 (2,019), 46 (2,422), 47 (1,006), and 50 (1,745) are solved, 8 of 8, frame-for-frame identical to `45607e0`, with peak per-ant memory drops (board 50: 957B to 926B, board 46: 911B to 876B) and engine speedups (board 41: 14.95s to 8.59s, board 44: 13.47s to 6.43s, board 50: 10.71s to 6.14s). Deferred boards 45, 48, and 49 halt safely, 3 of 3, with 0 paint turns, 0 block moves, 0 resets, and 0 false `done()`. All 14 development mazes and all 12 development Sokoban boards are solved and frame-for-frame identical to `45607e0` and `44248bf`.
  - Looked at and left alone: `findSlots()` cannot tell which pad belongs to which piece, for every exact cover fits what the ants see. The two memory failures reported for `listGates()` and `seek()` cannot happen. Two pieces at once still may not turn away from their goals.
 - **Stage D Piano Movers Phase 4b (boards 48 and 49, on top of `bf2a4b0`, full 37-board development gate passed):**
   - Full development gate on `be471aa9a7e673767120614d392d291036c782653eab25e3b7ac10effd2719b0` (86,851 minified bytes, 6,776 more than `bf2a4b0`, 1,928 left under 88,779, 13,149 under 100,000, 425,976 bytes of WASM, 12 start pages, byte-identical WASM across normal, `--no-macros` at 106,010 bytes, and plain builds at 119,820 bytes): passed. ASan and UBSan unit tests pass.
   - Development Piano boards are solved, 10 of 11: 36 (209 turns), 37 (922), 40 (983), 41 (2,498), 44 (2,019), 46 (2,422, 883 bytes peak), 47 (1,006), 48 (1,876 turns, 739 bytes peak, 46.52 seconds), 49 (1,210 turns, 783 bytes peak, 41.75 seconds), and 50 (1,745, 926 bytes peak). Boards 48 and 49 are new.
   - The deferred development Piano board 45 halts safely at the turn limit, with 0 paint turns, 0 block moves, 0 resets, and 0 false `done()`.
   - All 14 development mazes and all 12 development Sokoban boards are solved and frame-for-frame identical to `bf2a4b0`. Development Piano boards 36, 37, 40, 41, 44, 45, 47, and 50 are frame-for-frame identical to `bf2a4b0` too. Board 46 is solved in the same 2,422 turns with the same block positions, but the ants walk other paths between frames 51 and 255, and its peak memory is 7 bytes higher (883 instead of 876).
   - Open: the mirrored variants 49-1, 49-2, 49-3, 48-5, and 48-6 fail or time out, and 48-2, 48-4, and 48-7 are not tested yet. Boards 48 and 49 take 42 to 47 seconds on the engine. Only 1,928 bytes remain under the 88,779 byte Piano budget before Phase 5 (board 45).
- **`chuck1` is uploaded (score `1,139,640`, 11 hidden tasks solved in a row).** Packaged at `submissions/20261222_2019_chuck1/submission.json` from commit `a711adb` (Stage A + review fixes, `60,371` source bytes). It has no depot.
- Piano Movers solves development boards 36, 37, 40, 41, 44, and 46 to 50 so far. ARC is not solved yet.
- `experiments/splits.json` has 480 development and 203 held-out tasks after moving Sokoban board 35 to development.
- Deadline: Sat Jan 2, 2027 at 1:53 PM ET (18:53 UTC), from the session page.
- Uploads used: 1 of 50 (`chuck1`: `1,139,640`, 11 solved).

## How to run things

```sh
cd kit_ants_v0.15.0 && docker compose up -d engine && cd ..
tools/build.py                                                     # src/ -> build/program.cpp
python3 tests/test_units.py                                        # needs clang, not the engine
python3 tests/warehouses.py                                        # synthetic Sokoban boards
python3 tests/check_solver.py maze       # also: faults, unsupported SEED, safety TASK...
python3 tests/check_solver.py random 30 SEED CELLS crates=2 odd=1  # add TEST_LATE=1200 or similar to force a failure
tools/run_tasks.py PROGRAM.cpp 1 3 --change "what this tests"      # logs itself
tools/run_tasks.py PROGRAM.cpp --split development --change "..."  # or --family maze
python3 tests/test_run_tasks.py; node tests/engine_rules.mjs; python3 tests/check_probes.py
python3 tests/check_protocol.py map; python3 tests/check_protocol.py push
python3 experiments/003-maze-protocol/model.py                     # turn model
python3 experiments/006-map-coding/run.py                          # map sizes, needs clang
# Stage B prototype tools (smoke, sanitizers, made-up walls): experiments/013-stage-b-final/. Not needed while the depot is locked.
```

`faults 0 4` to `faults 3 4` run the fault checks in four parts at the same time. `random` and `unsupported` start and remove their own engine.

Never run `ants train` without task numbers: it goes on into held-out tasks. The runner refuses held-out tasks without `--allow-held-out`. Per-task results go to `build/runs/`, which is not in git. Runs at the same time no longer overwrite each other there.

The solver starts with 12 memory pages of 64 KiB. `tools/build.py` refuses more than 12 for mazes and Sokoban. Check that after adding a table.

## Defaults chosen without asking

- The split is 70/30. Maze 1 was placed in development by hand because the design targets it. Every other task was drawn by seed.
- Map details were studied for development boards only.
- Odd crates were built now, not later, because several crates and odd crates need the same planner.
- Reset colours were replaced by comparing walls, as one reviewer suggested.

## Next

1. Review Phase 4b (boards 48 and 49), then fix the mirrored variants of 48 and 49, speed up boards 48 and 49, and recover bytes. Then Phase 5 (board 45) within the 1,928 bytes left under 88,779.
2. Before the final submission, confirm that all 683 practice tasks run with no invalid actions, memory overflows or runtime errors. That counts as one held-out use.
