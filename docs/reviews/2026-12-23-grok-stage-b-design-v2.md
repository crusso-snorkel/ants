# Design review of Stage B v2 (Grok)

## Overall verdict

**Needs another pass.** The prototype is a real step up from round 1: maze 12 is 300/300 native, the minified engine run solved all 14 development mazes, and the Stage A switch no longer fires on mazes 1–10. It is still not ready to build into `src/`. Three of 54 untouched layouts of mazes 13–20 die because a reset never happens, the designed fixes were not played, bearer reset participation in the code does not match the design, and the 16-page build has under 2 KB spare while the compact planner was not replayed on the final protocol. Hidden mazes with new walls were not tried. Step 0 (`crew()`), the minifier, and the compact index can proceed; the depot protocol should not.

## The five round-1 blockers

1. **Switch: resolved.** Enter only on maze overflow or contact (`proto.py:89–90`, `world.hpp:24`). 24/24 mazes 1–10 identical without the crew fix (`easy-depot-nofix.jsonl`); 0 depot entries on 41 other-family boards (`log.jsonl` `010-no-regression`).
2. **Reset memory and 8,192 / 14,336: partly resolved.** Memory is kept and depot state is dropped (`proto.py:48–52`; `instruction.md:35`). Forced resets on maze 12 are 120/120, but `sim.cpp:95–97` forces every ant, so votes are not tested. Healthy host blocking is real, and three untouched games still fail because a vote stays blocked (`final17/19/20`).
3. **Hand-out, parking, dissolve, late packs, joint `done()`: resolved on played boards.** One poster, one copy per later pack, parking map, dissolve (`part3.hpp:291–376`). Maze 12 300/300; maze 20 used 7 packs. Joint `done()` still depends on reset recovery when a bearer or parked ant cannot leave a look-alike start.
4. **Pack bits and 16 pages: partly resolved.** Cap is 2,044 bits (`part3.hpp:5`); peak 992/1,024 (`fresh19-20.jsonl`). Prototype is 16 pages, pad 2,048 → 17 (`memory.json`). Compact 16,384-state table is 11 pages (`memory-compact.json`) but was played before the last protocol fixes (`003:176`).
5. **`crew()` jam: resolved in the prototype, not in `src/`.** Fix in `proto.py:16–22`; maze 18 seed 105 fails without it and passes with it (`010-crew-jam`). Two maze 9 games change turns (3,019→3,021, 2,947→3,285).

## Future-groups headroom

Measured: 112,596 readable / 70,176 minified (`size.json`), leaving 29,824 bytes. That is not enough for the proposed 6k+9k+18k+2k later-family budget unless the depot is rewritten from ~32.6k toward 27k. The minifier is required and the exact 70,176-byte file did solve all 14 development mazes in the engine (`log.jsonl` `20261223T062347Z-9ccb3538`). Per-part minified sizes in `003:135–141` are scaled, not measured.

Memory: 16 pages with <2 KB spare is a cliff. Compact index to 11 pages / ~352 KB is the right Group A choice and also lifts the 15,600-tile planner limit (`route.hpp:137`). Do not add Sokoban tables on the current 16-page prototype. Arena overlay and family dispatch (`003:181–226`) are the right shape, but `S = 160` (`codec.hpp:9`), `IDS = 30` / `MAX_CRATES = 10` (`state.hpp:12`), and crew paint colours (`crew.hpp:11–12`) will box in Piano (48 ants, 35 pieces, 102×94) and ARC (starts to (243, 609), paint is the answer) unless those stay family-local. `family.py:15–17` strips piano blocks and ARC tiles; the stronger evidence is the 10 real engine boards / 30,010 frames with 0 differences.

## Findings

1. **Critical — Reset votes still deadlock; the three fixes are unplayed.** `003:238–244`, `final17-18.jsonl` maze 17 seed 3004 (`first_reset` 8192, 20,001 turns), `final19-20.jsonl` maze 19 seed 3004 (`resets` 0) and maze 20 seed 3003 (`first_reset` 7424, remap only ready at 17,952). One non-voter blocks everyone (`actions.hpp:46–50`). **Fix:** play the three section 9 fixes in the prototype on those seeds and on a fresh 13–20 set before depot code enters `src/`.

2. **High — Bearers do not “always take part” in resets.** Design `003:95` says they do. Code: `proto.py:52` lets a `CARRY` ant join only when `ex.at == ex.legs`. A bearer stuck mid-route never votes; `part3.hpp:389` may still call `done()` every fourth turn after 100 turns. **Fix:** bearers join from `STALL_FROM` (or at once after the crew gives up), and `stepClear` must not use pack walls (`proto.py:66–67`).

3. **High — Forced-reset tests skip the vote.** `sim.cpp:38,95–97` replaces every action with `reset()`. 120/120 proves recovery after a joint reset, not that the team can agree. The three failures are vote failures. **Fix:** add voted-reset tests: look-alike bearer/parked tiles, one Stage A holdout, failed vote then retry.

4. **High — Compact planner is not evidence for the final protocol.** `003:176` admits compact games ran before the last fixes. `compact-16k.jsonl` changes maze 16/18/20 turns and maze 20 pack count (7→6). Pages are from the final build; play is not. Putting the depot into `src/` on the 16-page prototype leaves no room. **Fix:** replay compact 16k on the final protocol, including mazes 1–10 hashes and the three failing seeds, before any depot commit.

5. **High — Hidden mazes with new walls are unplayed.** `003:11,231`. Depot needs an open 5×5 (`part2.hpp:195–211`) and up to 14 seats in the host’s view (`part2.hpp:176–185`). A cramped site can leave `freeSeat() < 0`, so no `TAKE`, and mapping stalls. **Fix:** made-up large mazes with narrow depots, long routes, and odd walls before any claim about 12–20.

6. **Medium — `healthy()` is “someone walked”, not progress.** Design `003:94`: new tile, new ant, or hand-out step. `proto.py:47` sets `me.last` on every depot walk; `part3.hpp:421–424` uses that. A walking livelock stays healthy and blocks resets for 1,500-turn stretches. **Fix:** update `last` only on the three progress events.

7. **Medium — Slow recovery after a late reset.** Maze 20 seed 3003 reset at 7,424 and was still not pushing until 18,011. `003:232` notes a remap may not fit after turn ~12,000. **Fix:** fire stall resets early enough for the slowest measured remap+push; do not treat 51/54 as a hidden-maze pass rate.

8. **Medium — Source budget for later families is a target, not a measurement.** 70,176 + 35,000 > 100,000. Depot rewrite to 27,000 is required before Sokoban, not optional (`003:144–164,267`). **Fix:** keep the 32,000 minify kill rule; measure per-module minified size; do not paste `part1–3.hpp` into `src/`.

9. **Medium — Other-family native hashes used weakened boards.** `family.py:15–17`. Engine comparison on 10 real boards is the one that counts. ARC-2 was not in that engine set (`003:126`). **Fix:** hash real development boards of every family, including ARC-2, for 20,000 turns.

10. **Low — Existing cliffs remain.** `main.cpp:46` halts `id >= 30`; `shapes.hpp:46` rejects an 11th crate; `grid.hpp:8` SPAN 154. Safe if they halt without paint/`done()`, but a hidden maze with 32 ants cannot joint-`done()`. Do not spend Group A bytes raising these unless a hidden task forces it.

11. **Low — Step 0 changes memory on all 24 easy games.** Turn counts move only on two maze 9 games; hashes move on all 24 because `acks` is reused (`easy-depot-fix.jsonl`). Acceptable if step 0 is its own commit with full Stage A checks.

## Answers to the design's three questions

1. **Yes.** Step 0 is acceptable. All 24 easy games still solve; only two maze 9 turn counts change. Land it alone, with faults and made-up mazes, before depot code. Expect hashes to move.

2. **Play the three reset fixes in the prototype first.** 51/54 on untouched layouts of the same walls is not enough to start depot coding. The misses are liveness bugs with written but unplayed fixes, and hidden mazes will not be kinder. Maze 12 work can wait on that replay; it should not wait on a full rewrite.

3. **Rewrite enough to land the depot, not a full 27,000-byte squeeze now.** Do not paste the prototype. Merge the three walkers first. The 27,000 / 32,000 limits bind before Sokoban, after maze 12 works from `src/`. Minify from the first `src/` build.

## What must be fixed before coding vs. what can wait

**Before depot code in `src/`:** play the three reset fixes; make bearer reset participation match `003:95`; add voted-reset tests; replay the compact planner on the final protocol; try made-up walls and cramped depots. Align `healthy()` with real progress.

**Can start now, outside the depot:** step 0 alone; minifier + page check + size per module; compact index with hash checks.

**Can wait:** IDs ≥ 30, >10 crates, boards >154, full 27k rewrite, arena/dispatch (must exist before Sokoban), raising piano/ARC limits.
