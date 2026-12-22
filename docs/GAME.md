# How Ants works

Ants is a programming contest. You write one C++17 program that controls every ant. That program is then run on a sequence of hidden puzzles. The score is how many of those puzzles it solves in a row from the start.

This note is drawn from `kit_ants_v0.15.0/instruction.md`, the practice tasks, and the engine sources.

## Object of the game

Each puzzle is a grid. Ants walk, push objects, and paint tiles. A puzzle is solved only when the board meets that puzzle’s goal **and** every ant returns `done()` on the same turn.

You get **one solution check**. If the ants call `done()` too early, or 20,000 turns pass without a joint `done()`, the task fails.

Verification runs **563 hidden tasks in order** and stops at the first failure. `solved` is the length of that opening streak. Source size only breaks ties:

```
score = 100001 * solved + (100000 - bytes)
```

One extra solved task is worth more than shrinking the whole program. The best score before the deadline counts. Practice has 683 tasks; the hidden set is a different 563.

## How a turn works

Every ant runs the same `Action step()`. Each call starts with fresh C++ state. The only thing that survives is that ant’s `memory`: signed 32-bit integers under string keys, at most **1,024 bytes** of compact JSON.

Ants act at the same time, using the board as it stood at the start of the turn. Paint happens first, then movement.

| Action | Effect |
|---|---|
| `move('N'/'E'/'S'/'W')` | Step one tile |
| `paint(0..9)` | Color the tile underfoot |
| `wait()` | Stay put |
| `reset()` | Only if **every** ant resets together: ants and movable objects go back to the start; paint stays. A second joint reset on the next turn also restores original colors |
| `done()` | Joint claim that the puzzle is solved |

Sensing is local. `sense(dx, dy)` looks at a **5×5 window** centered on the ant. Each tile reports:

- **role:** floor, target, or an ARC panel (`Input`, `Output`, `Test`, `Answer`)
- **object:** empty, player, wall, or a block (`BlockA` crate, `BlockB` free piano piece, `BlockC` pinned piece)
- **paint:** `0`–`9`, or `-1` if unpainted
- **memory:** a read-only snapshot of whoever is standing there

Outside the board looks like a wall. An ant cannot step onto a wall, a crate, or a tile that held another ant at the start of the turn, so two ants cannot swap places in one move.

When an ant sees another ant, it can read that ant’s memory. That is the main built-in radio.

## The five puzzle families

Practice tasks are grouped. Hidden tasks may be ordered differently, but these are the kinds of boards in the kit.

**Group A, mazes (practice 1–20).** Push square 4×4 crates onto matching 4×4 pads. A crate moves one tile only when **four ants push it the same way** in one turn. Mazes give extra ants: 6 ants for one crate, up to 20 for many crates. Some maps are open rooms; later ones are cave mazes.

**Group B, Sokoban (21–35).** Same push rule, but always **4 ants**, so the whole team is the pushing crew. Crates start as 4×4 squares and later become irregular polyominoes. Later warehouses have several crates. A crate can be shoved into a dead end and become unrecoverable without `reset()`.

**Group C, Piano Movers (36–50).** Pieces can **slide or rotate 15 degrees**. Two or more ants can turn a piece; sliding a free piece still wants four ants pushing near its center line. Pushing off-center turns it. Some pieces are pinned and only rotate, like gates. Some boards are packing puzzles: fill a region exactly. Most boards have 4 ants; one packing board has 48, and one board has 5.

**Group D and E, ARC-AGI-1 and ARC-AGI-2 (51–683).** The board shows training pairs: input grids next to their outputs. Test inputs sit beside blank answer panels. Each ARC cell is a **4×4 block of tiles**, and every tile in that block must be painted the right color, including `0` for black. The ants must infer the rule from the examples, paint every answer, then call `done()`. Fifty practice ARC tasks have extra test cases that must also be correct. ARC-AGI-2 is the harder edition.

On crate and piano boards, the goal is geometric: every pad covered by a matching piece. On ARC, the goal is the painted answer grids. The program is never given the solution; it only sees tiles through `sense()`.

## Constraints that shape play

- **20,000 turns** per task. Wandering without a plan burns the budget.
- **1,024 bytes of memory** per ant. A full map of a large board will not fit, so the board itself has to carry information.
- **Paint is shared, durable state.** Reset keeps paint unless you reset twice. That makes paint useful as a map, a mailbox, or a scratch grid.
- **C++ locals die every turn.** Position, phase, and plans have to live in `memory` or on the painted board.
- **One program for every family.** The same `step()` has to recognize a maze, a warehouse, a piano, or an ARC board from what it can see.
- Invalid actions, memory overflow, timeouts, and runtime errors fail the task immediately.

## Potential strategies

**1. Detect the family first.**
If any nearby tile has role `Input` / `Output` / `Test` / `Answer`, it is ARC. `BlockB` or `BlockC` means Piano Movers. `BlockA` plus target pads means maze or Sokoban. Ant count and crate shape can split those two. Branch into a specialist after a short scout.

**2. Treat paint as external memory.**
Use a few colors as visited marks, wall marks, crate outlines, or “this ant has a job.” On ARC, the answer panels are already a paint canvas; spare floor can hold a copied grid or a decoded rule. Keep ant `memory` for compact state: coordinates, phase, role, a few counters.

**3. Give ants roles.**
Player IDs are stable. A simple split is scout, pusher, painter, coordinator. On mazes, four ants can form a push crew while extras map the corridors. On Sokoban there are only four ants, so everyone both explores and pushes. On ARC, four painters can divide the answer panels.

**4. Explore, then commit.**
A 5×5 view is not enough to plan a crate path. Map walls and pads first, store a compact route, then execute. `reset()` is a safety valve: it restores crate positions without wiping paint, so a failed push plan can be retried after the map is already drawn.

**5. Push with a protocol, not hope.**
A crate ignores one, two, or three ants. The four pushers need to meet on the same face, agree on a direction, and step together. If two groups of four push opposite ways, the crate stays put. Leave space in front of the crate; a crate cannot move onto a tile occupied by an ant.

**6. Plan Sokoban backward from the pads.**
Irregular crates and narrow rooms create deadlocks. Prefer pulls in spirit: decide where a crate must stand one step before the goal, and keep that tile reachable. If a push would trap a crate against a wall with no way to get behind it, do not make it.

**7. Separate slide from turn on piano boards.**
To slide, push near the center line with enough ants. To rotate, push off-center. Pinned gates have to be turned out of the way before a free piece can pass. After a move, re-sense: a rotating piece can sweep tiles that were empty a moment ago.

**8. Solve ARC as a reader, then a painter.**
Walk the training inputs and outputs and record the grids. Search a library of transformations: recolor, crop, tile, gravity, symmetry, object extraction, counting. Check the candidate rule on every training pair, including extra tests if they are on the board. Only then paint the answer panels, filling each 4×4 cell completely. Call `done()` only after a local check that the painted answers match the predicted grids.

**9. Agree on `done()` without guessing.**
Because there is one check, ants need a shared “solved” signal: a painted flag, a memory bit passed ant-to-ant, or a rendezvous. A premature `done()` throws the task away.

**10. Spend source bytes on general solvers.**
The 100,000-byte cap is large. A compact family detector plus reusable explorers, push protocols, and an ARC rule library will beat a pile of special cases for practice task IDs. Size only matters after the solved streak is already as long as it can be.

A practical first program is a family detector, a wall-following explorer that paints a trail, a four-ant push loop for the early mazes, and a cautious `done()` handshake. That can clear the opening maze streak. Sokoban, piano rotation, and ARC are the later walls, and they need the mapping, planning, and rule-inference pieces above.
