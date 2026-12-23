# Design review of Stage B v4 (Codex)

## Overall verdict

**Needs another pass.** The architecture is sound, and the development results are convincing. I verified 14/14 engine solves, 294/294 large-maze layout solves, 177 distinct maze 12 permutations, and byte-for-byte reproduction of the frozen source (`c77e6d93…`).

The remaining blockers are narrower than in v3. Crate obstruction still loses games, long-route handling has an unchecked failure path, and the evidence does not establish all three claimed causes of the new-wall misses. The 11-byte margin makes fixing these during integration particularly risky.

References below use `003` for `docs/ideas/003-stage-b-design.md`. Solver filenames are under `experiments/012-stage-b-new-walls/solver/`, with scripts and `results/` relative to its parent.

## The seven v4 goals

1. **7002 and 5010 — met.** Both solve without resets in 8,443 and 6,189 turns. Maze 17 seed 5001 also recovers to 5,735. Attempt histories survive resets (`results/final-dev-7000.jsonl:30`, `results/final-dev-5000.jsonl:5,75`, `sim.cpp:68–86,133`).
2. **True `NO_ROUTE` — met.** Voting is enabled, gathering varies by epoch, and the third failed search enters the depot. All 72 injected games solve. Natural failures 4000 and 4007 vote at 2,816 and 1,792, then exhaust their planning options (`actions.hpp:70–79`, `gather.hpp:90,173–176`, `results/no-route-boards.jsonl:1–2`).
3. **Post-reset setup — met, with a test gap.** Four windows of grace remove the immediate reset loop. Forced restarts solve 29/30, but all observed replacement hosts appear within 183 turns (`actions.hpp:63–70`, `world.hpp:85–89`, `003:67–73`).
4. **Paint and family limits — met for the specified repairs.** Zero paints on 49 unidentified boards, all 48 Piano 45 ants identified, and frame adoption checks both start coordinates. Twenty actual other-family engine games reach the turn limit safely (`results/paint.txt:5–8`, `results/limits.txt:6`, `world.hpp:291`, `experiments/log.jsonl:216`).
5. **Maze 9 — met.** Layouts 1 and 13 solve in 2,947 and 3,165 turns without aborts or resets. Against committed Stage A, all 144 layouts solve, resets fall from three to two, and total turns fall by 1,971 (`results/final-small.jsonl:72,140`, `../011-stage-b-lean/results/stage-a-src.jsonl:83`).
6. **Hand-out and long trips — partly met.** Four-way departure, keeper-seat rechecking and recipient arithmetic improve substantially. Actual recipient availability and reliable continuation beyond 62 legs remain unresolved (`packs.hpp:281–305,336–361`, `depot.hpp:334–345`).
7. **New walls — met for coverage.** All 40 distinct set-c boards enter the depot, 37 produce packs, and 34 solve against v3’s 27. The failure classifications need qualification.

## Future-groups headroom and source size

| Measure | Verified result |
|---|---:|
| Frozen source | 64,388 bytes |
| Stage A with identical minifier | 35,399 bytes |
| Incremental Stage B | 28,989 bytes |
| Remaining Stage B allowance | 11 bytes |
| Remaining overall source | 35,612 bytes |
| WASM / start pages | 190,756 bytes / 12 |

The minification algorithm and page measurement match v3. All three planner sizes have saved measurements (`minify.py:76–111`, `memory.py:8–13,28–34`, `results/size-stage-a.json:1`, `results/size.json:1`, `results/pages.json:1`).

**Static memory looks workable. Source is precarious.** The proposed 6,000 + 9,000 + 18,000 allocations and 2,000 reserve leave 612 unassigned bytes. None of those future solver budgets has been demonstrated. The padding tests support roughly 278 KB additional static storage within the 1 MiB fast path. Peak measured native stack is 6,836 bytes.

Keep the 160-square grid, ten-crate limit, 30-ID roster and four-pusher planner behind family dispatch. Implement the storage union before Sokoban. The common header is a reasonable foundation, although delayed ARC recognition still needs testing.

## Findings

1. **High — Non-crew ants can still block a moving crate.**  
   `packs.hpp:435–446`, `crew.hpp:105,169–196,211–225`, `results/final-walls-c.jsonl:8,15,22`.

   All three reported obstruction misses abort at the crew timeout (`build/012/fin.hpp:1485`). A free ant needs to see a crew before yielding. A parked spare can return `done()` indefinitely. A crate can conceal its pushers from either.

   Make unassigned depot ants yield to nearby crates independently of crew visibility. Give obstructing parked ants an escape rule and check the host’s eventual position against the actual pack routes. Preserve the map-opening guard. Record the blocking ant, role and tile when a push fails.

2. **High — Long-route reconstruction needs a safety bound and a real continuation mechanism.**  
   `depot.hpp:271–305,481–492,538–550`, `packs.hpp:143–149`, `results/cut-trips.jsonl:1–8`.

   `writeLegs()` initializes weighted distances to 32,000 but reconstructs without checking that the destination received a finite distance. A sufficiently winding route can retain the old BFS direction, whose encoded length is zero. Reconstruction then makes no progress and writes past `back[]`.

   Reject unreachable weighted destinations, zero-length legs and exhausted reconstruction storage. Separately, the cut suffix must fit within `CLIP_BITS`. If it cannot, the host can send the shortened directions without the promised map. Bearer routes still reject cuts entirely. Only five of eight reduced-limit tests passed, on the broken build.

3. **High — Hand-out still relies on historical attendance and timeout assumptions.**  
   `depot.hpp:381–389,470–475,498–515`, `packs.hpp:239–249,281–305,355–361`.

   The preflight counts everyone ever recorded in `ex.team`, including absent scouts. The host still excludes keepers from pack-1 acknowledgments and dissolves after 500 turns regardless. A keeper can accept parking after 300 turns without having acquired its crew pack. `muster()` correctly prevents departure with fewer than four, but recovery can consume another full mapping attempt.

   Require enough currently available recipients, or explicitly bound their recruitment. Require actual pack-1 receipt before releasing keeper-pushers, with a failed hand-out triggering recovery. Test an absent bearer and a trapped keeper independently.

4. **Medium — The three-cause explanation overstates the evidence.**  
   `003:145–162`, `packs.hpp:153–180,301–305`, `results/groups-c.txt:1–9`, `build/012/trace-11045.txt:359–366`.

   I independently confirmed that 13060’s last crate cannot reach its unique goal using consecutive stands even with the other crates removed. The oversized-pack diagnosis is credible for 11044, 13045 and 13046. However, 11045’s saved trace ends with **“no bearer way”**. Boards 11066 and 13063 merely report failure code 1, which covers several distinct causes.

   Record separate failures for route search, meeting selection, bearer routing, map encoding and pack capacity. Try alternative pack boundaries or meeting positions before committing to splitting a crate.

5. **Medium — Sanitizers and parity checks are not yet enforceable gates.**  
   `sanitize.sh:3–13`, `run.py:19–28`, `sim.cpp:45,147–155`, `engine.py:34–36`, `results/broken-build/sanitized-3.jsonl:1–3`.

   The original out-of-bounds access is convincingly fixed. All 124 saved sanitizer games are clean. However, `sanitize.sh` prints success even after finding crashes and omits `--full`. The simulator reports 20,001 for timeouts, so **109/122** paired games have exact turn parity. The other 13 agree on failure but explicitly report `same:false`.

   Fail the script on crashes, missing rows or incomplete games. Normalize timeout accounting and compare every paired result automatically.

6. **Medium — Recovery diagnostics still admit stale state.**  
   `sim.cpp:68–86`, `results/late-reset-dev.jsonl:5`, `results/final-walls-c.jsonl:20`.

   Excluding `unsure` explains the misplaced-position anomaly, corroborated by `build/012/trace-17-5001.txt:3193–3194,4977–4978`. Other counters still record old roles during that turn. Maze 17 seed 5001 reports pushing at 4,865 before its replacement host exists. Board 11062 reports readiness one turn after reset and finishes at 19,303.

   Exclude uncertain state from all attempt milestones. Force a host setup lasting over 256 turns and test starts already painted 9. Preserve the 1,000-byte observed memory peak as a regression check. The serialization ceiling is 1,021 bytes, and the pack allowance has only 16 bits of explicit reserve (`state.hpp:23–26`, `packs.hpp:10,125–135`).

## Answers to the design’s three questions

1. **Start steps 1 and 2 now.** Keep step 3 outside `src/` until obstruction, route safety and hand-out recovery are addressed. Both planner extensions can wait.
2. **No, defer the 500–1,000-byte split.** Establish how many failures genuinely require it. Try cheaper meeting selection and pack-boundary changes first.
3. **Probably harder in corridor clearance, with uncertain overall difficulty.** Set c is a credible unseen sample from the established generator. Its walls are distinct from earlier sets, and its file timestamp follows the last solver edit, although it precedes the formal refreeze. It shares generator assumptions with sets a and b, including guaranteed clearance and a constructed crate order (`newwalls.py:10–27,67–84`). Its 85% result cannot estimate hidden-task success reliably.

## Is Stage B ready to be built into src, and what remains

**Before importing the depot**, recover source room, fix findings 1–3, enforce sanitizer and parity checks, and validate the revised build on fresh winding boards. Retain the 144-layout Stage A comparison and the named failure regressions.

**Can wait** are split-crate packs, broader stand enumeration, further planner optimization and the family storage union. Complete the union and delayed-recognition tests before Sokoban. Reserve held-out evaluation for a finalist.