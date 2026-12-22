# Code review of the maze 1 solver (Grok)

## Overall verdict

The maze 1 solver is coherent with the v2 design and with the recorded runs: maze 1 solved in 493 turns, peak 882 of 1,024 bytes, five forced-failure recoveries, and 570 of 570 made-up single-crate mazes. Large arrays sit in static storage, map packing stays under the JSON ceiling on the worst-case count in `src/grid.hpp`, and non-maze boards in the logged sweeps hit the turn limit with no paint and no `done()`. I did not find a maze 1 path that issues an illegal action. The remaining problems are edge-case desyncs, a few design gaps that matter once boards grow, and a core that is still specialized to one 4×4 crate in one ant’s memory.

## Correctness bugs and edge cases

**Medium.** `src/world.hpp` `settle()` treats every `WALK` as successful unless a lower-ID rival is visible one tile ahead. `src/actions.hpp` `walk()` only checks that the destination is empty now. `kit_ants_v0.15.0/services/engine/engine/solids.js` also refuses a walk onto a tile a crate will occupy after this turn’s push. A crew ant in `CREW` may step beside the crate on an even turn (`walk()` skips the odd-turn guard for crew). If that step lands on the crate’s destination while the other four push, the engine leaves the walker behind and `settle()` still advances `x,y`. Maze 1 and the 570 made-up boards did not show this; it is still a real rule hole.

**Medium.** `src/world.hpp` `settle()` after `RESET` trusts `foot != ownColour()`. `ownColour()` is `3 + id % 7` in the same file. Maze 1 IDs 0–5 are unique; maze 4 already has 8 ants, so IDs 0 and 7 share colour 3. A successful reset onto a start tile painted by the other same-colour ant looks like a refused reset, and pose desyncs. Design §4 already called this untested.

**Medium.** `src/world.hpp` `observe()` marks `CRATE_SHAPE` when the stored start box is partly empty and partly still `BlockA`. After the first 1–3 pushes, a late explorer who sees that overlap can set `why = CRATE_SHAPE` and also grow `crate` past 4×4. `src/gather.hpp` `agree()` then refuses to plan. Fallback reset at turn 8,192 recovered the logged late-ant case, but a wake-up during the first pushes is a different path.

**Low.** `src/crew.hpp` `crew()` does `while (me.crew[rank] != me.id) rank++;` with no bound. A missing ID walks off `crew[4]` into later `State` fields.

**Low.** `src/grid.hpp` `floorAt()` indexes `grid[y][x]` with no `inside()` check. `src/route.hpp` `ringFree()`, `fit()`, and `planRoute()` can call it for ring or crate tiles near the box edge. Maze 1 stays well inside `S = 160`; a bad coordinate is undefined behaviour, not a clean halt.

**Low.** `src/state.hpp` stores `x,y,sx,sy,box,crate,goal,cx,cy` in 8 bits. Values above 255 wrap on save. `src/main.cpp` usually halts first via `inside()`, but the 8-bit fields are still a silent truncation path.

**Low.** Design §2 says the program checks JSON size before each write. `save()` / `pack()` never measure the 1,024-byte cap. The compile-time bound `2 + 47*14 + 17*15 - 1 = 914` and the maze 1 peak of 882 make overflow unlikely on this board, not impossible if leftover map keys survive a box change.

**Low.** `src/world.hpp` `look()` records a neighbour only if `memory.has(META[0])`. That is true after the first `save()`, including `halt()`. A future halt path that returns before `save()` would make that ant invisible.

Walk contests, the odd/even crate rule, paint-checked pushes, sync-before-merge, and reset colouring otherwise match `solids.js` and `world.js`. Engine restore of WASM memory each `step()` makes the static grids safe. Stack use is dominated by those static arrays, not by 64 KiB locals.

## Divergence from the design and safety on non-maze boards

Documented in the design Result, and confirmed in code: 17 metadata keys rather than 20; all four pushers change side in one direction (`src/route.hpp` / `src/crew.hpp`); finish uses a local 5×5 check in `finish()` rather than a four-ant comparison; maze identity is `isMaze()` = solids + crate seen + some ID ≥ 4 (`src/world.hpp`); unsupported boards halt or wait. Tunnel yield, shared maps, irregular crates, and multi-crate search are absent.

Other gaps versus v2:

- `src/spots.hpp` `keepsFloor()` is a 3×3 ring test, not “remaining floor stays connected.”
- `avoidRoute()` reserves crate footprints plus a 1-tile ring, not the full sweep, approaches, and rehearsal in §3.
- `agree()` publishes `go = T + 8`, a fixed delay, rather than “as many turns as the chain is long.”
- `standsFirm()` uses a cycle of 8. That is longer than maze 1’s six ants, and not longer than teams of 8 or more.
- Abort uses `STUCK = 64`, but departure sets `last = T + 64`, so the first push has about 128 turns.
- The §2 map hash is not stored; `planHash()` covers the floor box instead.

Non-maze safety is the strong part of this build. ARC and piano halt in `main.cpp` on positive evidence, and neighbours copy the higher family value. Until then, `windowAction()` refuses reset paint unless `isMaze()`. Sokoban with four ants never sets `roster >> 4`, so it explores and waits: task 21 ran 20,000 turns with 0 paint. Logged sweeps: 443 development ARC tasks for 1,000 turns, and 36 maze/Sokoban/piano development boards for 6,000 turns, all turn-limit except maze 1. `experiments/004-maze-solver/safety.jsonl` only replays tasks 21, 36, and 51 for the full 20,000. Halted ants `wait()` forever and freeze `T`, which is safe only while every ant eventually halts or none of them needs a joint `done()`.

Residual non-maze risks: a hidden 4-ant maze never becomes `isMaze()`; a hidden 5-ant Sokoban board does; a piano ant that has not yet seen `BlockB`/`BlockC` keeps walking; `done()` from spares and late ants is safe only because a partial joint `done()` is ignored. I saw no ARC paint path in the current control flow.

## Structural obstacles for maze 3+ and later families

`src/grid.hpp` stores one dense box, 47 slots, 846 tiles, origin near `MID = 80` on a 160×160 grid. Maze 3 is 43×43 and already exceeds that; maze 20 is 132×132, which also escapes the 8-bit coordinates and the `inside()` margin. Shared 5×6 pieces, two-letter keys, and carry-without-drop are unimplemented.

The planner, ring, spots, and finish check all assume one 4×4 `BlockA` and `SIDE = 4`. `crate.w/h` and `goal.w/h` are 3-bit fields. A second crate becomes `CRATE_SHAPE` and the ants wait. Irregular crates cannot use `ringTile()`.

`State` is a maze-1 packet: one crate pose, 15 legs, crew of four, 24-bit ID sets. Sokoban needs four crew, no spares, deadlock-aware planning, and resets that every ant joins. Piano motion is a different model; the paint check does not apply to turns. ARC needs a painter and per-panel finish checks. The reusable pieces today are clock, pose, frames, and the 256-turn window, and even those sit behind `isMaze()` and maze phases.

`tools/build.py` is adequate for one upload file. It assumes no `//` inside strings and no nested `#ifdef TEST_*`.

## Fix now vs. defer

**Fix now**

1. In `settle()`, confirm a walk by the live view or by treating a still-visible destination occupant as failure, and extend the even-turn crate guard so a walker cannot step onto a crate destination during a push.
2. Bound the `crew()` rank scan; halt or abort if `me.id` is not in `crew[4]`.
3. Make `floorAt()` / `ringFree()` / `fit()` reject out-of-range tiles instead of indexing `grid`.
4. Add the missing runtime 1,024-byte check before `step()` returns, or `memory.clear()` unused map keys when the packed box changes.
5. Treat a partial start-box sighting after the crate has moved as “crate gone” only when the live crate is elsewhere; do not set `CRATE_SHAPE` from that overlap alone.
6. Replace `id % 7` reset colours before any 8-ant board, or keep parking off every start that shares a colour.
7. Re-run safety on tasks 21, 36, and 51 for 20,000 turns after those fixes; keep the 1,000 / 6,000 sweeps as legality checks, not as full-horizon proofs.

**Defer to maze 3+**

1. Shared piece maps, two-letter keys, and a grid/coordinate range that fits 60–132 tile boards.
2. Multi-crate state, shape matching, and a planner that treats other crates as obstacles.
3. Irregular-crate sides, hidden crate tiles, and tunnels.
4. Sokoban: drop the ID ≥ 4 maze test, make all four ants crew, add deadlock-aware resets.
5. Piano motion, including turns that the paint check cannot score.
6. ARC painting, but keep the current rule: no paint, reset, or `done()` until a panel is seen or heard.
7. `go` delay from chain length, `standsFirm()` longer than team size, full connectivity for spots, and the unbuilt §5 yield rule.
