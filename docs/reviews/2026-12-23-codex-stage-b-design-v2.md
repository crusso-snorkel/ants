# Design review of Stage B v2 (Codex)

## Overall verdict

**Needs another pass.** The prototype establishes that the shared depot is viable. I verified the 14 engine solves, 300 native maze 12 successes, 51/54 later-maze successes and the measured memory savings. The implementation is substantially stronger than v1.

However, the diagnosis of maze 17 is demonstrably wrong. Its trace exposes two distinct hand-out deadlocks, including a game where **every crate reached its target and the team still failed**. The proposed reset fixes would leave these defects in place. Resolve them in the prototype before porting the protocol into `src/`.

References below abbreviate `docs/ideas/003-stage-b-design.md` as `003`, and the two experiment directories as `009/` and `010/`.

## The five round-1 blockers

1. **Stage A → B switch — partly resolved.** Genuine overflow and contact replace the dangerous thresholds. All 24 no-fix regression hashes match. Finished-map and plan-storage failures still have gaps (`010/proto.py:88–90`, `src/gather.hpp:127,167,182`).
2. **Reset semantics — partly resolved.** Memory retention, role clearing, consecutive resets and healthy-host vetoes are implemented. Voting and progress detection remain defective (`010/proto.py:47–53`, `010/part3.hpp:421–425`).
3. **Hand-out through joint `done()` — partly resolved.** Real bearers, parking, pack exchange and dissolution work in successful games. Missing pushers and an inaccessible usher can strand the team (`010/part3.hpp:299–335`).
4. **Pack bits and static memory — resolved for the measured prototype.** Role-specific counting, replanning and a 64-bit margin are implemented. The compact build starts at 11 pages (`010/part3.hpp:119–150`, `010/results/memory-compact.json:1`).
5. **Stage A crew jam — partly resolved.** The occupancy mask and bounded retry address the cause. Maze 9 acquires a new abort and reset, and the successful isolated seed-105 replay is absent from the saved results (`010/proto.py:16–22`, `010/results/easy-depot-fix.jsonl:11`).

## Future-groups headroom

**The memory architecture is credible. The source budget remains speculative.**

The compact build costs 70,526 bytes, leaving **29,474**. The proposed later-family allocations total 33,000, plus 2,000 reserve. That requires another **5,526 bytes of savings**. The measured minified Stage A alone is already 38,245 bytes against a 38,000 target (`010/results/size.json:1`, `003:145–163`). The 32,000-byte depot kill rule permits significantly more spending than the proposed architecture can afford.

Keep the compact index and arena. The measured 352–360 KiB of additional capacity is convincing. Document scratch lifetimes now, particularly the compact index's use of `m.where` across rehearsals that overwrite another member of the same union (`010/proto.py:35–39`, `src/codec.hpp:23`, `src/route.hpp:59`). Make that storage explicitly independent of the active union member. The final stack measurement is still null (`010/results/memory.json:1`).

Define the common memory header and dispatch boundary before the depot rewrite. Keep roster width, crate counts, coordinate range, paint interpretation and reset policy family-specific. Piano's 48 ants and ARC's answer paint already contradict assumptions embedded in the proposed shared core (`003:202–222`, `src/world.hpp:39,93–98`, `src/main.cpp:46–47`).

## Findings

1. **Critical — Maze 17's first failure is a stalled pack hand-out.**  
   `003:244`, `build/010/trace-17-3004.txt:591,597,625,657,779,1079,1107`, `010/proto.py:47,52`, `010/part3.hpp:308–320`.  
   Ants 6 and 2 copied pack 1 at turns 3,412 and 3,677. Both had met the depot and held plans. They vetoed the reset from 5,120 through 7,936. Ant 5, the fourth selected pusher, never copied its pack. Walking refreshes `me.last`, defeating the 800-turn stalled-plan test. Voting earlier for planless Stage A ants cannot fix this. Give hand-out an absolute deadline independent of walking, replace missing recipients or abort coherently, and require all four actual acknowledgments.

2. **Critical — A missing usher prevents dissolution even after successful pushing.**  
   `010/part2.hpp:509–515`, `010/part3.hpp:322–334`, `build/010/trace-17-3004.txt:1746,1837–1841,2001,2070–2075`.  
   The second attempt selects ant 12 as usher. At departure it is already outside the host's view. The host waits indefinitely to copy back the parking map. The advertised 160-turn timeout starts only *after* that copy. All crates are home by 13,607, but the depot remains standing until the crew aborts at 14,166. Pin the usher to a reachable, visible seat with the keeper movement constraint. Require its presence before departure and bound the copy-back wait.

3. **High — Reset eligibility can still be vetoed indefinitely.**  
   `010/proto.py:47–53,67–68`, `010/part3.hpp:388–395,421–425`, `src/actions.hpp:58–73,97–105`, `003:242–243`.  
   The maze 19 and 20 traces support the wall-signature diagnosis (`build/010/trace-19-3004.txt:945,2569`, `build/010/trace-20-3003.txt:823,1170,1201`). However, a bearer stuck before its final leg never joins any window. Host movement also refreshes apparent progress. Separate movement, actual depot progress and hand-out deadlines. Give every stalled role bounded reset eligibility. Test longer preludes against healthy multi-pack crews, since moving a live bearer can destroy a rendezvous.

4. **High — The switch misses a map that fits before planning.**  
   `src/gather.hpp:124–129,163–168,178–184`, `src/world.hpp:98,229–232`, `010/proto.py:89–90`.  
   `makePlan()` combines route failure and insufficient serialized crew memory into one `false`. The caller broadcasts `NO_ROUTE`, which suppresses the overflow transition and ordinary reset participation. A finished map can therefore strand an otherwise solvable maze. Return distinct failure reasons and enter B on confirmed plan-storage overflow. Exclude pack-bearing `EXPLORE` neighbours from ordinary map sharing (`src/world.hpp:185–204`).

5. **High — Hidden geometry still exposes deterministic stalls.**  
   `010/part2.hpp:177–185,250–276,298–311,364–378,408–416`, `010/part3.hpp:335–360`.  
   Site selection does not require sufficient usable seats or access lanes. The split checks encoding but permits empty halves because `store()` accepts empty maps. A rejected 48-leg trip can retain its truncated route when the next candidate search returns no target. Hand-out never preflights enough free recipients for all packs. Validate these conditions, clear rejected routes, support intermediate destinations, and fail over to another depot promptly. Test synthetic narrow sites, long winding corridors and varied attendance.

6. **High — The regression gate overstates coverage.**  
   `010/family.py:12–23`, `010/sim.cpp:40,62,93–98`, `010/run.py:20–27`, `003:224`.  
   Native family checks remove piano pieces and replace ARC with empty floor. I verified the ten actual engine comparisons match across 30,010 frames, but they cover only 3,000 turns each. The final native result hashes are all the unchanged initializer because hashing was disabled. Forced resets bypass voting, and the keeper-loss checker stops at readiness. Make hashing mandatory, compare actual family representations, exercise failed votes and record hand-out invariants through dissolution.

7. **Medium — The compact planner introduces a different capacity cliff.**  
   `010/proto.py:24–35`, `003:169–179`, `src/shapes.hpp:41–60`.  
   At 16,384 states, 4,097 reachable positions yield zero stand groups. The reported development maximum of 3,825 leaves only 271 positions. Test more open synthetic boards and provide a bounded fallback. Keep explicit unsupported limits for IDs ≥30 and more than ten crates. A halted ant permanently prevents joint completion. Avoid extending those limits globally for Piano.

8. **Medium — The untouched maze 12 sample contains repeats.**  
   `010/run.py:21–22`, `010/results/dev12.jsonl:33`, `010/results/final12.jsonl:1`.  
   Reconstructing the six-ant permutations gives 245 distinct layouts across 300 games. The final hundred contain 93 distinct layouts, only 68 unseen in the first two sets. Deduplicate permutations before applying the 95/100 gate. Exhausting all 720 assignments is practical.

## Answers to the design's three questions

1. **Accept step 0 separately**, subject to the full Stage A fault and synthetic suites. Investigate maze 9 seed 1's new turn-2,048 reset. All 24 memory/action hashes change with the fix, although only two completion times change. Establish a reviewed new baseline.
2. **Play the fixes in the prototype first.** The 51/54 result justifies continued investment. Correct the maze 17 diagnosis and replay all three failures, plus multi-pack resets and unsuccessful votes.
3. **Target 27,000 bytes during the rewrite.** Measure the actual incremental minified cost, including hooks and compact indexing. Preserve exact-upload equivalence tests. The regex minifier still needs token-boundary checks beyond accidental comments (`010/small.py:9–15`, `009/minify.py:10–25`).

## What must be fixed before coding vs. what can wait

**Before porting the depot:** resolve both maze 17 deadlocks, establish bounded reset participation and progress clocks, distinguish plan overflow, and specify recipient capacity, shared-memory boundaries and enforceable source budgets. Step 0 and build tooling can proceed independently.

**Can wait:** full arena migration, larger team and crate support, specialized family planners and further compression beyond budget. Require new-wall testing, final compact-build engine parity and cross-family safety checks before treating Stage B as a submission candidate.