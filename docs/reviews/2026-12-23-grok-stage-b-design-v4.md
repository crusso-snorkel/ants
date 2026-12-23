# Design review of Stage B v4 (Grok)

## Overall verdict

**Needs another pass.** The frozen build `c77e6d93…` (64,388 bytes) is a real advance: 14/14 development mazes in the engine, 294/294 layouts of mazes 13–20, 144/144 Stage A layouts with no gained reset, and set c at 34/40. Goals 1–6 hold on the prototype. Goal 7 is only partly met: the crate-block miss is unfixed, two set-c misses are untraced, Stage B sits 11 bytes under its 29,000 kill rule, and `sanitize.sh` still omits set c. Depot modules should stay out of `src/` until those are closed on a new unseen set.

## The seven v4 goals

1. **Maze 20 layout 7002 and maze 18 layout 5010 — met.** Native replay: 7002 in 8,443 turns, 5010 in 6,189, both with 0 resets (`results/named-layouts.txt:2–3`, `results/final-dev-7000.jsonl`, `results/final-dev-5000.jsonl`). Per-attempt records survive resets (`sim.cpp` attempts). `engine-final.sh:11` does not replay these two seeds in the engine.

2. **True NO_ROUTE voting or switching earlier — met.** `joinsWindow()` now admits `NO_ROUTE` (`solver/actions.hpp:75–78`). Synthetic first-three-fail: 24/24, all switched (`results/no-route-3.jsonl`). Boards 4000 and 4007 vote at 2,816 and 1,792 and enter the depot; both remain unsolved (`results/no-route-boards.jsonl`). Design section 2 is corrected.

3. **Post-reset depot setup loop — met.** Depot votes wait until `(me.born + SETUP) * WINDOW` (`solver/actions.hpp:70`). Forced resets at 3,840: 10/10, new host after 87–183 turns; at 5,888: 9/10 (13021 ready at 19,561, then out of turns); at 4,864 on mazes 17 and 20: 10/10, host after 125–183. No 256-turn reset chain.

4. **Paint leak and per-family limits — met.** Paint only if `isMaze()` (`solver/world.hpp:26`, `solver/main.cpp:86–94`). `results/paint.txt`: 0 paints on 49 stripped piano/ARC boards; maze 8 still paints and solves. Piano 45: all 48 ants family piano (`results/limits.txt:6`). Start wrap guard at `solver/world.hpp:291`. Array union remains deferred, as allowed.

5. **Maze 9 layout 13 — met.** Layout 13: 3,165 turns, 0 resets (Stage A 3,145 / 0). Layout 1: 2,947 / 0. 144/144 solved, 2 resets (maze 9 layouts 5 and 15, both also Stage A resets), 258,443 turns vs Stage A 260,414. No layout gained a reset (`results/final-small.jsonl` vs `experiments/011-stage-b-lean/results/stage-a-src.jsonl`).

6. **Hand-out edge cases and trips over 48 legs — met.** Swap never seats four keepers (`solver/packs.hpp:285`); free-ant preflight `fail(8)` (`solver/packs.hpp:305`); completeness rechecked without seats (`solver/depot.hpp:337–339`, `457–458`); four-way wait 500 turns (`solver/crew.hpp:72`). 294 layouts: misplaced 0. Maze 17 seed 5001: 5,735 turns, 0 resets. Trips cut at 62 legs with the rest map (`solver/extra.hpp:7`, `solver/depot.hpp:298–305`, `planTrip` cut at `344`). `results/cut-trips.jsonl` (5/8) predates the refreeze.

7. **New walls that need the depot — partly met.** Set c IDs 10060–14067, made after the freeze, played once: 34/40, all 40 used the depot, 32 of 34 solved with no reset. Set c is a fair unseen test. Sizes are 85, 100, 106, 109, not “100 to 109” (`docs/ideas/003-stage-b-design.md:125`). Causes: 13060 matches planner groups (`results/groups-c.txt:7–9`); 11066 and 13063 became ready, `failed: 1`, packs 0, and were not traced; 10063’s second attempt did start pushing (18,784) and finished 2/3 crates, so “no time for a second attempt” (`003:147`) is false for that board. The crate-block rule still requires `crewLeft()` (`solver/packs.hpp:441–443`).

## Future-groups headroom and source size

Verified: `build/012/final.cpp` and `small.cpp` SHA-256 `c77e6d930b4c35720a64576f28645b24e0a2638b992edea782d13c0089183755`, 64,388 bytes. Stage A minify 35,399 (`results/size-stage-a.json`). Stage B share **28,989**, 11 bytes under 29,000. Left of 100,000: **35,612**. After 6,000 + 9,000 + 18,000 + 2,000: **612** unassigned. Start pages **12** at `PLAN_STATES=24576`; pad 32,768 reaches 13 (`results/pages.json`). Stack max 6,836. Measurement matches v3’s minifier and page probe (`minify.py`, `memory.py`).

35,612 bytes can cover the later-family targets only if Stage B stops growing. The 11-byte Stage B remainder boxes every section-7 fix. `S=160`, `MAX_CRATES=10`, maze crew colours, and the unbuilt family union still have to stay behind dispatch before Sokoban. Peak ant memory 1,000/1,024 on maze 17 seed 20001; `PACK_BITS = CAPACITY - 16` (`solver/packs.hpp:10`).

## Findings

1. **High — A depot ant that cannot see the crew stands in front of the crate.** `solver/packs.hpp:441–443` calls `backOff()` only when `crewLeft()`. On 10063, 11060 and 11067 the crew abort line is the stall timeout; 11060 and 11067 never remap in time. **Fix:** any free depot ant steps off a crate’s approach even with no crew in sight; keep the host off that lane. Replay on a new unseen set.

2. **High — Stage B has 11 bytes left, so the next fix cannot land.** `results/size.json`: 64,388 − 35,399 = 28,989. Design section 7 already says every miss fix needs room first (`003:232`). **Fix:** cut bytes before any depot change; do not spend 500–1,000 bytes on pack splitting unless Chuck raises the kill rule.

3. **High — Two set-c misses are unexplained, and 10063 is only partly explained.** `results/final-walls-c.jsonl`: 11066 ready at 3,583 and 15,302, `failed: 1`, packs 0; 13063 ready at 9,879, same. `fail(1)` is `layPacks()` returning 0 (`solver/packs.hpp:302–303`). `results/groups-c.txt` shows neighbouring orders on both, so this is not the 13060 planner hole. 10063 attempt 2 pushed from 18,784 and reached 2/3 crates. **Fix:** trace `layPacks` / pack size on 11066 and 13063; correct the 10063 write-up.

4. **Medium — `sanitize.sh` is necessary and still incomplete.** It found the first freeze’s OOB (`results/broken-build/sanitized-3.jsonl`: index 523/514/565). The refrozen 124 games report 0 crashes. `sanitize.sh:3` omits `--full` (`run.py:8` QUIET=4000) and omits set c. Saved sanitized games happened to run to completion (`stopped: 0`). **Fix:** `--full`, include set c, keep it before every freeze.

5. **Medium — Engine “same turns” is overstated.** `engine.py:36` marks a miss `same: false` because native ends at 20,001 and the engine at 20,000. Set c: 34 `same: true`, 6 misses `same: false`. Log `012-engine-walls-c` records `same_turns_as_native: 40`; design section 7 says 122 of 122. Solved games do match. **Fix:** compare pass/fail and solved turn counts; ignore the 20,001 vs 20,000 limit mismatch.

6. **Medium — Planner limits remain.** `solver/shapes.hpp:21–36` keeps neighbouring groups of four; `solver/route.hpp:152–153` drops groups when `spots * 4` fills `PLAN_STATES`. Set b 12040, 13040, 13044: `groups-b.txt` all NO. 13060 on set c: all/four/one NO. **Fix:** more groups only after a byte cut, or leave as a known gap.

7. **Medium — Named 7002/5010 and cut trips were not rechecked on the refrozen engine build.** Native named layouts pass. `engine-final.sh:11` runs walls c/b and 42 layouts from 3000, not 7002 or 5010. `cut-trips.jsonl` is older than `build/012/final.cpp`. **Fix:** engine-replay 7002 and 5010; rerun the cut-trip test on `c77e6d93`.

8. **Medium — Late finishes and one never-ready board.** Set c 11062 solved at 19,303 after a reset at 9,472. Set a 11023 never became ready, reset at 14,336, votes 0. A reset after about turn 8,000 is usually fatal on these boards (`003:253`). **Fix:** treat never-ready mapping as its own miss class; keep 11023 in the regression set.

9. **Low — Leftover test and measurement gaps.** `TEST_LOST` still injects on ant 2 without `!fixed` (`solver/packs.hpp:431–432`); lost games show 7,771 lost tiles and votes 0. `family.py:13` still strips piano blocks. `limits.py:18` still puts an Input tile beside every ARC start. `paint.py:10` strips blocks and targets. Design board-size claim vs narrow3 = 85. **Fix:** when tests move to `tests/`, use real development boards and guard `TEST_LOST`.

## Answers to the design’s three questions

1. **Steps 1 and 2 can start** (minifier, page check, Stage A vote/`crew()`/header). **Step 3 should wait** until the crate-block is fixed in the 012 prototype, bytes are cut under 29,000, 11066 and 13063 are traced, and a new unseen set is played. Planner limits can stay known gaps.

2. **No.** Splitting one crate across two packs is not worth 500–1,000 bytes that later families would lose, unless Chuck raises the 29,000 Stage B kill rule. Set b’s pack-size misses can wait.

3. **The made-up boards are likely harder than typical hidden mazes:** narrow winding corridors, 85–109 tiles, crates with one or two free tiles beside them. Hidden mazes 12–20 still need the depot, and all 294 played layouts solved, so set c is a stress test rather than a forecast of hidden pass rate.

## Is Stage B ready to be built into src, and what remains

**Needs another pass.** Do not copy `depot.hpp`, `extra.hpp` or `packs.hpp` into `src/` yet.

**Before depot code in `src/`:** fix the crate-block (`solver/packs.hpp:441–443`); cut Stage B under 29,000 with room for that fix; trace 11066 and 13063; correct the 10063 diagnosis; play a new unseen wall set; run `sanitize.sh --full` including that set; engine-replay 7002 and 5010.

**Can start outside the depot:** step 1 minifier/page/size in `tools/`; step 2 vote, `NO_ROUTE`, header and compact index, with Stage A 144-layout checks.

**Can wait until after Stage B lands, before Sokoban:** family array union and dispatch; planner group expansion; pack splitting; `TEST_LOST` guard; `family.py` / `limits.py` on real boards; raising maze cliffs (30 IDs, 10 crates, 154-tile span) unless a hidden task forces it.
