
# Design review of Stage B (Grok)

## Overall verdict

**Ready with changes.** The depot mapping protocol is the right approach and is largely backed by the probes: 80/80 fresh native games, engine match on 361,768 states, 0 lost or wrong kept tiles. It is **not ready to build as written**. The Stage A→B switch rules would fire on mazes 1–10, the reset probe does not match engine reset semantics, Stage A fallbacks at 8,192 would smash a live depot, and steps 3, 4 and 6 (hand-out, dissolve, copy) are still unplayed. Write those protocol gaps down and fix the switch/reset/budget holes before any `src/` work.

## Findings

1. **Critical — Stage B switch would rewrite Stage A games.** [`docs/ideas/003-stage-b-design.md:41`](docs/ideas/003-stage-b-design.md) switches when the map no longer fits, **or** at 1,300 bits, **or** after 400 turns. Maze 10 peaks at **1,320 map bits** ([`docs/ideas/002-shared-maps-design.md:249`](docs/ideas/002-shared-maps-design.md)). Maze 1 already takes 495 turns; mazes 3–10 take 861–3,019. A 400-turn or 1,300-bit trigger starts a depot on boards Stage A already solves, violating kill rule [`003:240`](docs/ideas/003-stage-b-design.md). Stage A today waits on overflow ([`src/main.cpp:94`](src/main.cpp)). **Fix:** enter Stage B only on a maze (`isMaze()`, [`src/world.hpp:24`](src/world.hpp)) whose coded map does not fit, or after meeting a Stage B ant of frame 0. Do not use 1,300 bits or 400 turns as a global switch. 1,300 stays a wander-load cap ([`depot.cpp:8`](experiments/009-stage-b-protocol/depot.cpp), [`budget.json`](experiments/009-stage-b-protocol/budget.json)).

2. **Critical — Reset probe wipes memory; the engine does not.** [`kit_ants_v0.15.0/instruction.md:34`](kit_ants_v0.15.0/instruction.md): reset keeps each ant’s memory. The 24/24 test ([`depot.cpp:609-619`](experiments/009-stage-b-protocol/depot.cpp), [`sim-TEST_RESET1500.jsonl`](experiments/009-stage-b-protocol/sim-TEST_RESET1500.jsonl)) zeros `State` and `Extra`. After a real reset, keepers would still believe they sit at the depot while standing on start tiles. Design [`003:95`](docs/ideas/003-stage-b-design.md) says rebuild from scratch, but does not say how every ant detects the reset and drops role, cell and map. **Fix:** on Stage A’s wall-signature reset ([`src/world.hpp:70-82`](src/world.hpp)), clear depot roles and maps, then remap. Replay a real joint reset in the engine, including during hand-out and pushing.

3. **Critical — Stage A emergency resets still fire during mapping.** [`src/actions.hpp:52-69`](src/actions.hpp) joins fallbacks at 8,192 and 14,336. Depot ants stay in `EXPLORE` ([`depot.cpp:156`](experiments/009-stage-b-protocol/depot.cpp)). Maze 19 seed 105 is ready only at **11,862** ([`sim-fresh.jsonl:47`](experiments/009-stage-b-protocol/sim-fresh.jsonl)). The mapping probe never calls `joinsWindow()`. Design [`003:97`](docs/ideas/003-stage-b-design.md) notes this, but the 80/80 numbers assume those resets are already gone. **Fix:** Stage B ants skip 8,192 and 14,336 until the design’s replacement is specified and tested. Do not treat mapping success as evidence until that skip is in the probe.

4. **High — Pack hand-out, parking, dissolve and later-pack copy are unspecified and unplayed.** [`003:12`](docs/ideas/003-stage-b-design.md), [`003:109-118`](docs/ideas/003-stage-b-design.md). [`push.cpp:4-5`](experiments/009-stage-b-protocol/push.cpp) teleports packs onto four ants, parks the rest at the start, and treats parked ants as floor ([`push.cpp:166`](experiments/009-stage-b-protocol/push.cpp)). It also rewrites pusher IDs to 0–3 ([`push.cpp:144`](experiments/009-stage-b-protocol/push.cpp)). `done()` needs every ant ([`instruction.md:35`](kit_ants_v0.15.0/instruction.md)); the probe only plays four ([`003:116`](docs/ideas/003-stage-b-design.md)). Keepers left standing yield a seated plan in **23 of 80** fresh games (`plan_seated` in [`sim-fresh.jsonl`](experiments/009-stage-b-protocol/sim-fresh.jsonl)), so dissolve is required, not optional. **Fix:** specify who holds each pack, how two copies are verified before keepers forget, how non-pushers walk off every crate way, how the four agree on pack *k+1*, and how all ants call `done()`. Probe that on maze 12 before claiming Stage B works.

5. **High — Turn budget after a reset or failed push is overstated.** Slowest fresh map+push is **13,751** (11,862+1,889, [`003:167`](docs/ideas/003-stage-b-design.md), [`push.jsonl:47`](experiments/009-stage-b-protocol/push.jsonl)). A reset at 12,288 leaves 7,712 turns; that outlier remap alone needs 11,862. After a first solve attempt at 13,751, only 6,249 turns remain, so “one restart in the usual case” ([`003:123`](docs/ideas/003-stage-b-design.md)) fails on the slow layouts. [`003:97`](docs/ideas/003-stage-b-design.md) claims 7,700 turns cover 158 of 160 games “by estimate”; that estimate is not in the jsonl. **Fix:** skip a mapping reset if the map can still finish; if a reset is required, fire it early enough that the slowest measured remap plus push still fits in 20,000. Measure, do not estimate.

6. **High — Design prose disagrees with the played host.** [`003:67-68`](docs/ideas/003-stage-b-design.md): host memory “stays empty”. The probe host stores up to 960 bits, holds a cell, and on `GO` stores a route plus a clip ([`depot.cpp:235-245`](experiments/009-stage-b-protocol/depot.cpp), [`depot.cpp:434-443`](experiments/009-stage-b-protocol/depot.cpp), [`budget.json`](experiments/009-stage-b-protocol/budget.json) `host_order_go` 1,025 state bits). [`003:68`](docs/ideas/003-stage-b-design.md) also says keepers never move; [`depot.cpp:448-459`](experiments/009-stage-b-protocol/depot.cpp) walks them onto seats. **Fix:** make the design match `depot.cpp`. Build from the probe, not the empty-host sketch.

7. **High — Source, pages and pack bits are already tight.** Stage A + depot probe is **88,911** bytes; minified **56,176** ([`minify.json`](experiments/009-stage-b-protocol/minify.json)). Unplayed steps are guessed at 4–6 KB ([`003:184`](docs/ideas/003-stage-b-design.md)). A 4,096-byte pad already needs **17 pages** ([`size.json`](experiments/009-stage-b-protocol/size.json)); the fast path dies above 16 ([`instance.js:102`](kit_ants_v0.15.0/services/engine/engine/cpp/instance.js)). Peak ant memory **990/1,024** ([`engine-vs-sim.jsonl:8`](experiments/009-stage-b-protocol/engine-vs-sim.jsonl)). Maze 18 seed 105 pack 0 is **2,108 bits**, the full capacity ([`push.jsonl:46`](experiments/009-stage-b-protocol/push.jsonl)), using Stage A crew state only. **Fix:** page-check every build; overlay new tables; leave spare bits on every pack for Stage B fields; minify only after mazes 1, 3, 4, 8, 9 and 10 and the fault checks match.

8. **Medium — Host plans on the ready turn and can stall WASM.** [`003:211`](docs/ideas/003-stage-b-design.md) admits the probe planned every turn after ready. Current [`sim.cpp:26`](experiments/009-stage-b-protocol/sim.cpp) stops at ready, but the ready turn still plans, including a second seated plan ([`depot.cpp:408-426`](experiments/009-stage-b-protocol/depot.cpp)). Slowest native call **824.7 ms** ([`sim-fresh.jsonl:47`](experiments/009-stage-b-protocol/sim-fresh.jsonl)), **1,944.6 ms** under sanitizers ([`sim-sanitize.jsonl:7`](experiments/009-stage-b-protocol/sim-sanitize.jsonl)). **Fix:** plan once, store that it is done, never replan every turn.

9. **Medium — `crew()` jam and ragged-side finish check.** [`003:169-173`](docs/ideas/003-stage-b-design.md), [`src/crew.hpp:111-133`](src/crew.hpp), one abort in 48 ([`push.jsonl:46`](experiments/009-stage-b-protocol/push.jsonl)). The two `crew()` patches in [`push.py:14-15`](experiments/009-stage-b-protocol/push.py) are required for pack maps that paint other crates as wall. **Fix:** repair the jam and land those two patches with Stage A checks before maze 12.

10. **Medium — Frozen ant 3 can stall mapping; ant 0 freeze is untested.** [`003:147`](docs/ideas/003-stage-b-design.md), 18/24 in [`sim-TEST_LOST600.jsonl`](experiments/009-stage-b-protocol/sim-TEST_LOST600.jsonl). Host is always ant 0 ([`depot.cpp:478-483`](experiments/009-stage-b-protocol/depot.cpp)). The engine cannot freeze an ant, but a blocked host or a keeper off the 5×5 stops `collect()` ([`depot.cpp:248-252`](experiments/009-stage-b-protocol/depot.cpp)). Seats: 14 entries ([`depot.cpp:203-211`](experiments/009-stage-b-protocol/depot.cpp)); live holders reached 11. **Fix:** keep the last-two-scouts rule; add a stall path if ant 0 never hosts; require the chosen 5×5 to have enough free seats.

11. **Medium — Completeness and drops.** Completeness is “no open edge” ([`003:91`](docs/ideas/003-stage-b-design.md), [`depot.cpp:254-256`](experiments/009-stage-b-protocol/depot.cpp)). Loads may be dropped after 24 waits ([`003:87`](docs/ideas/003-stage-b-design.md), [`depot.cpp:361`](experiments/009-stage-b-protocol/depot.cpp)); every fresh game dropped 1–12 loads and still finished. `finishB` can shed an unseated map ([`depot.cpp:579-580`](experiments/009-stage-b-protocol/depot.cpp)); maze 19 shed twice. That is safe only while keepers never drop. **Fix:** keep the “keepers never shed” rule; count drops in the every-turn checker.

12. **Low — Hidden-board cliffs already listed.** IDs ≥ 30 halt ([`src/main.cpp:46`](src/main.cpp), [`003:207`](docs/ideas/003-stage-b-design.md)). Grid span 154 ([`src/grid.hpp:8`](src/grid.hpp), [`003:208`](docs/ideas/003-stage-b-design.md)). Planner groups hit 0 above 15,600 tiles ([`src/route.hpp:137`](src/route.hpp), [`src/codec.hpp:19`](src/codec.hpp)); maze 20 is 15,576. `MAX_LEGS = 30` ([`src/state.hpp:12`](src/state.hpp)); measure `most_legs` is 12 on maze 20. Stage B must not start on Sokoban (4 ants), Piano or ARC.

13. **Low — Minifier evidence is thin.** [`minify.json`](experiments/009-stage-b-protocol/minify.json) replays only mazes 1, 3, 4 and 8. [`003:185`](docs/ideas/003-stage-b-design.md) proposes adding it to `tools/build.py`.

## Answers to the design's four questions

1. **Dissolve, two ants per pack.** Dissolve. Leaving keepers seated fails planning in 57 of 80 fresh games. Two copies are the right redundancy, but only after both copies are read back. Do not keep keepers through the first crate: they block ways, and a reset would scatter shards.

2. **One emergency reset at 12,288.** Not as written. First disable 8,192 and 14,336 for Stage B. A reset at 12,288 is too late for a remap that can take 11,862 turns. Prefer no timed mapping reset unless the map is stalled; if a timed reset stays, put it early enough for the slowest measured remap plus push.

3. **Upload minified source.** No rules objection: the limit is 100,000 UTF-8 bytes ([`instruction.md:40`](kit_ants_v0.15.0/instruction.md)), and size only breaks ties. Keep readable `src/`. Replay every Stage A maze, including 9 and 10, plus faults, before any upload. Chuck still does the upload.

4. **Boards over 15,600 tiles.** Only if a hidden maze stops the streak. Maze 20 has 24 tiles of slack. Raising `PLAN_STATES` spends static memory the 16-page path cannot spare.

## What must be fixed before coding vs. what can wait

**Before coding**

- Rewrite the Stage A→B switch so mazes 1–10 cannot enter Stage B.
- Specify real-reset handling (memory survives) and skip Stage A fallbacks during Stage B.
- Align the design with `depot.cpp` (host storage, walking keepers, drop/shed rules).
- Write the unplayed protocol: pack copies, parking, dissolve, pack *k+1*, joint `done()`.
- Recast the 12,288 / restart turn budget from measured outliers.
- Keep the page check, 1 MiB overlay rule, and pack-bit headroom in the design.
- Fix `crew()` jam and the two pack-map patches as step 1 of [`003:216`](docs/ideas/003-stage-b-design.md).

**Can wait**

- IDs ≥ 30, boards wider than 154, boards over 15,600 tiles.
- Minifier in the upload path, after full Stage A replay.
- Two crews at once; moving crates out of the way.
- Frozen-ant recovery beyond “one missing scout can stall mapping”.
