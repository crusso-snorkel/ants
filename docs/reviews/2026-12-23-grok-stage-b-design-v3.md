# Design review of Stage B v3 (Grok)

## Overall verdict

**Needs another pass.** The lean prototype is a real step up: the frozen 62,395-byte build solved all 14 development mazes in the engine, maze 17 seed 3004 now finishes in 6,507 turns, and provoked sick-host, give-up and pack faults recover with a full paint vote. It is still not ready to enter `src/`. Maze 20 seed 7002 never becomes ready after two resets, a true `NO_ROUTE` freezes for 20,001 turns, maze 9 layout 13 gains a reset that Stage A did not take, and only 8 of 106 made-up mazes used the depot.

## The seven v3 goals

1. **Maze 17 hand-out deadlocks — met** on played boards. Seed 3004 solved in 6,507 turns (`seeds-3000-a.jsonl`); maze 17 is 6/6 and 12/12. Pack 1 swaps after 150 turns, at most 6 times; dissolution waits at most 500 turns; there is no usher (`packs.hpp:259-290`).
2. **Blocked reset vote — partly met.** Colour 9, joint `reset()`, then a second `reset()` matches `instruction.md:35` (`actions.hpp:84-88`, `world.hpp:71-74`, `main.cpp:62-65`). Sick 35/35, pack 45/45 and give-up 34/34 resets all show `best_vote == ants`. Forced tests still skip the vote (`sim.cpp:38,102-105`; `votes-forced.jsonl` has `votes: 0`). Lost tests recover mostly without a reset (7/35), and `trouble` stays 0 so those votes are unrecorded. Piano and ARC return in `otherFamily()` before any vote (`main.cpp:67-70`).
3. **Step 0 `crew()` maze 9 — partly met.** Seed 1 is 2,947 turns, no reset, no abort, same as Stage A. Layout 13 now takes 3,543 turns, 636 aborts and 1 reset; Stage A solved it with none (`stage-a-now.jsonl` vs `stage-a-src.jsonl`). That trips the kill rule in `docs/ideas/003-stage-b-design.md:269`.
4. **NO_ROUTE switch gap — partly met.** Plan overflow now sets `MAP_FULL` and enters the depot (`gather.hpp:133,173`). The gap test is 30/30. A true `NO_ROUTE` does **not** wait until turn 8,192: `joinsWindow()` requires `why == NONE || CONFLICT` (`actions.hpp:78`), and made-up 4000, 4007 and 5006 ran 20,001 turns with 0 resets.
5. **Compact planner index and start pages — partly met.** Final games use `PLAN_STATES=24576` (`codec.hpp:19-20`) and `place[]` has its own storage (`route.hpp:156`). Saved `pages.json` records only 24,576: 182,782 WASM bytes, **12** start pages. The design table’s 16,384 → 11 pages is not in that file. 12 pages is under 16; it is not 11.
6. **Source toward 27,000 — met** on the measured file. `size.json`: 62,395 minified, 37,605 left. Stage B is 27,003 over the claimed Stage A 35,392, 3 bytes over the 27,000 budget and under the 29,000 kill rule. Depot 12,964 + packs 10,331 + extra 1,057.
7. **Per-family limits — partly met.** `LIMITS[4]` (`state.hpp:14-16`) and the common header (`state.hpp:62-70`) hold on the roam tests: piano 45 heard ID 47, ARC start 609, walk 533, 0 wrong positions. `MAX_CRATES=10`, `S=160` and crew colours stay maze-local (`state.hpp:16`, `codec.hpp:9`, `world.hpp:35`). Two of 48 ants on piano 45 were still family-unknown after 3,000 turns. Native `family.py:12-13` still strips piano blocks and ARC tiles. The array union is not built.

## Future-groups headroom

37,605 bytes remain. The 6k+9k+18k+2k allotment leaves 2,605 unassigned, which is tight for ARC. Start memory is 12 pages inside the 1 MiB fast path; stack max is 6,836 of 65,536. Peak ant memory is 996/1,024 (maze 18 seed 3000). Group A choices that still box later families: unknown ants keep 10-bit coordinates until they learn the family (`state.hpp:15,68-69`); `limits.py:16-18` places an Input tile beside every ARC start, so delayed identification is untested; piano still uses 10-bit coordinates; the 160×160 grid and 10-crate planner must stay behind maze/Sokoban dispatch. Engine safety on 12 other-family boards is only 2,000 turns (`log.jsonl` `20261223T092621Z-a8f2f9a1`).

## Findings

1. **Critical — Maze 20 seed 7002 never becomes ready.** `seeds-7000-b.jsonl`: unsolved, 20,001 turns, `ready: 0`, 2 resets, first reset 6,400, 1,912 aborts, 6 packs. Two remaps did not finish the depot. **Fix:** trace this seed through site choice, seating and trips; do not treat 125/126 as a pass.

2. **High — True `NO_ROUTE` never votes and never switches.** `gather.hpp:173` sets `NO_ROUTE` when `makePlan()` fails without `MAP_FULL`. `actions.hpp:78` then blocks every window, including 8,192 and 14,336. `main.cpp:113` enters the depot only if `!why || MAP_FULL`. Design §4 says the fallback still fires; the made-up misses show it does not. **Fix:** let `NO_ROUTE` join a bounded window, or enter Stage B, and correct the design text.

3. **High — Maze 9 layout 13 gains a reset.** Prototype `crew.hpp:149-150` marks a slot taken after 7 waits or every 32 turns once late. Layout 13: Stage A 3,145 / 0 resets; prototype 3,543 / 636 aborts / 1 reset. Layout 10 improved. **Fix:** keep the seed-1 repair, restore layout 13, or rewrite the kill rule before step 2 lands.

4. **High — New-wall depot evidence is thin.** 103/106 made-up mazes solved; depot used in 8 games (1 rough4 + 7 wide5). The three misses match Stage A and never reset. **Fix:** play more large made-up mazes that actually need the depot, including cramped sites, before any claim about hidden mazes 12–20.

5. **High — Recovery can miss the clock, and some depot ants disagree on position.** Maze 18 seed 5010 failed in `final-5000-18-again.jsonl` (3 resets, `misplaced: 1`) and later solved in 17,807 turns with `misplaced: 1` (`final-5000-b.jsonl`). Maze 17 seed 5001 solved only at 18,701 with 3 resets and `misplaced: 2`. `sim.cpp:73` counts a frame-0 depot ant whose stored place is wrong. Design §8 reports 0 wrong kept tiles and does not mention these. **Fix:** explain every `misplaced` count; treat a remap that finishes after ~12,000 as a miss risk.

6. **Medium — Forced-reset and lost tests still skip or hide the vote.** `votes.py:12` uses `RESET_AT`; `sim.cpp:102-105` overwrites every action. Lost games that reset have `votes: 0` because `sim.cpp:115` counts windows only after `trouble`. **Fix:** drop forced resets from the vote claim; record `best_vote` on every reset, including lost-ant recovery.

7. **Medium — Page table in the design is unsupported.** `pages.json` only stores `PLAN_STATES=24576`. Pad 0 is 12 pages; pad 32,768 is 13. **Fix:** save the 16,384 and 32,768 page runs, or delete the 11-page row.

8. **Medium — Open depot risks remain as listed in design §9.** Trips over 48 legs are skipped (`extra.hpp:6`, `depot.hpp:250-264`). Free recipients are not counted before hand-out (`packs.hpp:294-295`). First depot reset window is turn 4,096 (`actions.hpp:6,68`). 28 bytes of ant memory remain. **Fix:** add intermediate trip goals, a recipient preflight, and a measured earlier window only after 7002 is understood.

9. **Medium — Other-family safety evidence is short.** Engine: 12 boards, 2,000 turns, turn limit, no invalid/overflow. Native family check still simplifies boards (`family.py:12-13`). Piano 45 left 2 ants unknown (`limits.txt:7`). **Fix:** hash real development boards of every family for 20,000 turns; keep IDs ≥30 waiting until the family is known (`main.cpp:73`).

10. **Low — Stage A 35,392-byte baseline is not in the saved 011 results.** Incremental 27,003 depends on that figure. **Fix:** record the Stage A minify with the same `minify.py`.

## Answers to the design’s three questions

1. More large made-up mazes that need the depot should come first. Step 2 (vote, header, compact index, `crew()`) can start only after layout 13 and the `NO_ROUTE` freeze are decided. Depot modules should stay out of `src/` until 7002 is solved or explained.
2. Turn 4,096 is conservative for a slow healthy depot. Seed 7002 reset at 6,400 and still never became ready, so an earlier window alone does not fix the miss.
3. Yes. A true `NO_ROUTE` on a maze should ask for an earlier reset or enter Stage B. Current code does neither.

## Is Stage B ready to be built into src, and what remains

**Needs another pass.**

**Before depot code in `src/`:** diagnose and replay maze 20 seed 7002; make true `NO_ROUTE` vote or switch, and fix design §4; settle maze 9 layout 13 against the kill rule; play more large made-up mazes that use the depot; explain `misplaced` on 5010 and 5001; save the missing page measurements.

**Can start outside the depot, after those Stage A decisions:** minifier, page check and per-module size in `tools/`; vote, header and compact index, with vote tests that actually record the vote.

**Can wait until after Stage B lands, before Sokoban:** array union and family dispatch; 48-leg intermediate stops; recipient preflight; 20,000-turn other-family hashes; raising maze cliffs (30 IDs, 10 crates, 154-tile span) unless a hidden task forces it.
