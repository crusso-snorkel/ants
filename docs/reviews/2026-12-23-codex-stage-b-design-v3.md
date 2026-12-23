# Design review of Stage B v3 (Codex)

## Overall verdict

**Needs another pass.** The architecture is convincing, and the remaining work is substantially smaller than in v2. I verified all 14 development engine solves, all 138 matching native/engine layout results, and byte-for-byte reproduction of the frozen minified source. Both original maze 17 deadlocks have credible fixes.

Three issues still warrant prototype work before importing the depot. The documented `NO_ROUTE` fallback cannot actually fire, reset recovery can repeatedly interrupt depot establishment, and the hand-out protocol still permits incomplete crews and insufficient recipients.

References below use `003` for `docs/ideas/003-stage-b-design.md`. Solver filenames, scripts and `results/` are relative to `experiments/011-stage-b-lean/`, with solver filenames under `solver/`.

## The seven v3 goals

1. **Maze 17 deadlocks — met.** Bounded replacement and host-generated parking remove both original waits (`packs.hpp:259–326`). Layout 3004 solves in 6,507 turns without resetting (`results/seeds-3000-a.jsonl:20`, `results/engine-layouts.jsonl:71`).
2. **Blocked reset votes — partly met.** The paint protocol works on initially unpainted mazes, and stuck bearers and walking hosts are addressed. Remaining eligibility and recovery defects are below.
3. **Step 0 crew regression — partly met.** Maze 9 seed 1 returns to 2,947 turns with zero aborts. Seed 13 acquires 636 abort turns and a reset. Both builds solve 144/144 with three resets (`results/stage-a-{src,now}.jsonl:11,65,83,95`).
4. **Plan overflow switch — met.** The size failure reaches `enterDepot()` directly (`gather.hpp:127–135,169–174`). All 30 reduced-capacity games switch and solve. Genuine route failure remains mishandled.
5. **Compact planner — met.** Independent `place[]`, rebuilt reverse index and 24,576 states remove the rehearsal overwrite concern (`route.hpp:149–179,250–274`). The final build starts at 12 pages (`results/pages.json:1`).
6. **Source budget — met.** I reproduced 62,395 bytes and measured **35,399** for committed Stage A with the current minifier, giving **26,996 incremental bytes**, seven fewer than reported (`minify.py:76–111`, `003:143`).
7. **Per-family limits — partly met.** The six-bit ID, extended roster and variable coordinates work. Family recognition, paint isolation and independent working storage remain incomplete (`state.hpp:12–16,61–80`, `main.cpp:66–74`).

## Future-groups headroom

**Memory is credible. Source is tight.** The 37,605 remaining bytes cover the proposed 35,000 allocation including reserve, leaving 2,605 unassigned. None of the three future solvers has demonstrated its allocation. Even the 29,000-byte Stage B kill rule leaves only about 600 additional bytes beyond those allocations (`003:147–156,273`).

The measured padding establishes at least 278,528 bytes of additional static capacity within 16 pages. The 6,836-byte native stack measurement is encouraging, although the stack probe stops at 7,000 turns (`memory.py:13–23`, `results/stack.json:1`). Implement the family storage union before adding substantial tables. The free static capacity is shared across the program until that happens.

The 996-byte observed ant-memory peak leaves 28 JSON bytes. The serialization bound itself is sound (`state.hpp:17–20,159–181`). Preserve the pack sizing checks and avoid growing the common header casually. An unexpected overflow permanently halts an ant (`main.cpp:14–17,51`).

## Findings

1. **High — Genuine `NO_ROUTE` disables both fallback resets.**  
   `actions.hpp:62–78`, `world.hpp:100–106`, `main.cpp:112–119,144–145`, `003:111`.  
   `joinsWindow()` includes turns 8,192 and 14,336, then rejects any reason except `NONE` or `CONFLICT`. `NO_ROUTE` spreads between explorers and also excludes the timed depot transition. The three synthetic failures indeed finish with zero resets (`results/madeup-rough4.jsonl:1,8`, `results/madeup-big5.jsonl:7`). Permit confirmed maze route failures to vote, and vary the subsequent planning attempt. Add a regression that explicitly reaches this branch.

2. **High — The 256-turn reset loop remains possible during depot establishment.**  
   `actions.hpp:65–68`, `world.hpp:78–89`, `packs.hpp:394–398`, `depot.hpp:529–541`.  
   After a shared reset, ants immediately become `HOME` or `WANDER`. Without a visible host they all qualify for the next window. Ant 0 can spend up to 300 turns scouting before even travelling to its site. After turn 4,096, a team entirely in depot roles can therefore reset again before establishing a host, indefinitely. Give ant 0 a bounded establishment grace period measured from the latest reset. Test a deliberately slow, cramped restart.

3. **High — Hand-out does not guarantee the advertised four-way agreement.**  
   `packs.hpp:277–295,310–326,331–356`, `crew.hpp:57–72`, `003:41,287`.  
   The host excludes selected keepers from outstanding acknowledgments. It can dissolve before they actually acquire pack 1. At subsequent meetings `waitsForCrew()` releases a pusher after 200 turns even with missing acknowledgments, and treats any neighbour with legs as evidence that everyone copied. This recreates the risk of leaving the last pusher behind. Require actual four-way receipt or abort the attempt on timeout. Preflight at least `K−1` free bearers, four remaining pushers and a viable pack-1 relay before distributing anything.

4. **High — Depot completeness depends on temporary seating geometry.**  
   `depot.hpp:226–241,271–299,412–438`, `packs.hpp:156–184`.  
   `planTrip()` excludes occupied and reserved keeper seats from its search. A seat across a bottleneck can hide a reachable frontier, making `found == false` look like a complete map. The host checks for some goals and estimates attendance, neither of which certifies completeness. Separate map-completeness search from traffic-aware trip routing. Reject sites that sever known access, and provide intermediate destinations for trips exceeding 48 legs. The rejected-route clearing, load-position check and host-cell guard are genuine v2 fixes (`depot.hpp:126–127,257,419–431`).

5. **High — Recovery evidence still misses consequential failure modes.**  
   `results/seeds-7000-b.jsonl:9`, `results/final-5000-b.jsonl:21`, `results/final-5000-18-again.jsonl:11`, `sim.cpp:94–100,115–119`.  
   Maze 20 seed 7002 gets all 20 votes at 6,400, then ultimately times out after two resets and 1,912 abort turns. Its first failure is evidently recoverable by agreement. The simulator clears readiness and pushing timestamps on each reset, obscuring subsequent causes. Maze 18 seed 5010 changes from a 17,807-turn solve to a three-reset failure across earlier builds. An available trace shows bearer 2 stranded on leg 1 while the crew times out (`build/011/trace-18-5010.txt:2708,3040,3107–3113`). Preserve per-attempt diagnostics and replay both seeds against the frozen build.

6. **Medium — The vote tests are valuable but overstated.**  
   `votes.py:6–12`, `sim.cpp:96,102–105`, `crew.hpp:90–95`, `packs.hpp:418–424`.  
   Of 190 fault games, 35 force the first reset externally. Of the remaining 155, 121 actually reset, with zero recorded desynchronization. Six give-up cases never trigger. `TEST_PACK` induces a crew abort rather than a missing or unreadable pack. Add explicit injection counters, a stranded bearer, partial votes followed by retries, and starts already painted 9 by earlier votes.

7. **Medium — Regression and geometry coverage remain weaker than the summary suggests.**  
   `sim.cpp:67–71`, `results/madeup-wide5.jsonl:4`, `results/madeup-rough4.jsonl:15`, `003:225–236`.  
   Eight synthetic games entered depot phase, but only **seven** produced packs. Board 6003 records zero holders, trips and packs. None exercised more than two packs. The fresh maze 12 hundred contains only **89 distinct permutations** under `run.py:22–25`. Generate genuinely large, winding, multi-pack boards and deduplicate the 100-layout gate. Retain maze 9 seed 13 and the original maze 18 seed 105 as explicit regression cases. The saved seed-105 success belongs to v2 (`experiments/log.jsonl:188`).

8. **Medium — Paint safety depends on recognition and original colours.**  
   `world.hpp:29–35,71–89`, `actions.hpp:75–88`, `family.py:10–18`, `limits.py:12–18`.  
   A failed vote leaves 9 underfoot, while two successful resets restore the originally unpainted maze. This is correct under `instruction.md:35`. ARC can originally contain 9, and `LOST` explicitly permits unknown or solid-family ants to vote. Restrict paint-based recovery to positively established maze contexts. The native comparisons strip piano pieces and replace ARC panels. Board 45 still has two unidentified ants (`results/limits.json:1`). The 12 real engine checks cover only 2,000 turns (`experiments/log.jsonl:198`). Extend real-board safety coverage before family integration.

## Answers to the design's three questions

1. **Start step 2 now**, in isolated commits with Stage A regression checks. More large synthetic mazes should precede approval of step 3.
2. **Keep 4,096 as the general fallback for now.** Allow explicit fatal host failures to request earlier recovery, with a restart grace period. The sick-host tests currently waste 1,596–2,596 turns (`results/votes-a.txt:1–7`).
3. **Yes, after fixing eligibility.** Give a confirmed route failure a bounded retry at an earlier window with changed gathering or planning conditions. Repeating an identical deterministic search wastes the remaining turn budget.

## Is Stage B ready to be built into src, and what remains

**Before importing the depot**, fix findings 1–4, diagnose both outstanding layout failures, and demonstrate recovery on naturally triggered multi-pack synthetic boards. Preserve the verified compact index, source budget and host-generated parking.

**Can wait until after the maze port** are the full family arena, specialized planners, further compression and broader family safety runs. Complete those boundaries before Sokoban development. Keep held-out evaluation reserved for a finalist.