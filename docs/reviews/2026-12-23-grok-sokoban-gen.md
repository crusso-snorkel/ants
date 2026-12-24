I’ll finish the remaining read-only checks with file reads and greps, then write the review.

# Code review of the Sokoban generalization diff (Grok)

## Verdict

**Needs another pass**

The alias emitter looks legal and mostly hygienic, and the Sokoban recovery paths are more complete than at `e87768e`. The tree is not ready for commit and a blind check: `tellApart()` now runs a bounded but heavy cut on every pushing turn, `planLegs()` can stack several large searches on one turn, and a few control-flow and parsing holes can still stall or mis-cut a board. Tests were not re-run in this review.

## Findings

1. **High.** `src/warehouse.hpp:87`, `src/warehouse.hpp:67`, `src/sokosearch.hpp:133-152`, `src/sokosearch.hpp:90-111`, `src/warehouse.hpp:18-28`, `src/sokosearch.hpp:158`, `src/sokosearch.hpp:350`  
   Every pushing turn calls `tellApart()`, which can run `split()` with `looks = 200`, then `addPairs()` over nested offset pairs. A planning turn can then run the one-crate pass, group search, a full search, a second full search, and a look-for-more search. `MOST_TRIES` rose from 40 to 300, `MOST_OPENED` is still 400000, and all four ants repeat the same work. Epoch only halves the budget every two resets (`src/warehouse.hpp:18`). Hard or unsolvable boards can burn the per-turn clock.  
   **Fix:** cache a successful cut for the attempt; keep `tellApart()` cheap while `PUSHING`; cap planning work per turn; measure the slowest development and synthetic boards before a blind check.

2. **High.** `src/sokosearch.hpp:123-127`, `src/shapes.hpp:68-82`  
   `tellApart()` ignores the `findCrates()` result for both goals and crates. An oversized patch (`MOST_TILES` 100 or `REACH` 24) or an 12th patch now returns false and is skipped, while crate tiles stay on the grid. `split()` can still see those tiles, but `patches`, `p.size`, and form lists no longer match the board. That can yield a wrong cut or a later out-of-range shape walk.  
   **Fix:** if either `findCrates()` call fails, return false from `tellApart()` and let the team reset or look for more.

3. **Medium.** `src/warehouse.hpp:86`, `src/actions.hpp:80`, `src/main.cpp:86`  
   A `SOLVED` ant returns `done()` every turn. After 600 turns it also votes for reset. Reset still needs all four ants. Ants that are still `PUSHING` never join that window, and Sokoban has no maze fallback vote. One false `allHome()` can leave the team calling mixed `done()`/`wait()` until the turn limit.  
   **Fix:** `SOLVED` ants should wait, not `done()`, until all four publish `SOLVED`; if that handshake fails, every job including `PUSHING` should be able to vote.

4. **Medium.** `src/sokosearch.hpp:41`, `src/sokosearch.hpp:76-83`  
   `cutGoals()` treats any `HIDDEN` tile as a goal stand-in. `HIDDEN` marks unseen crate tiles, including interiors of a crate that is not on a goal. A placement can cover visible goal tiles plus those crate interiors and still pass. `planLegs()` then searches toward a false home.  
   **Fix:** allow `HIDDEN` only on tiles that are unknown and adjacent to a seen goal of the same cut, or only when the crate started on that goal.

5. **Medium.** `src/sokosearch.hpp:134`, `src/sokosearch.hpp:151-152`  
   `looks = 200` can exhaust before the right cut. `tellApart()` then falls through to `match = false`, which can accept crate shapes the goals do not support. `planLegs()` may fail `cutGoals()` and spend a look-for-more search, or follow a bad numbering until reset.  
   **Fix:** if a matching cut is required and `looks` runs out, fail the match path instead of accepting an unmatched cut as success.

6. **Medium.** `src/sokosearch.hpp:224-229`, `src/sokosearch.hpp:238`  
   `guess()` now returns `least` for `moving` crates, but the group-building walk still reconstructs from `best[all]` and crate index `c`. That is safe only when `mine` is the full set, which is true for the current `!group[0]` call. A later subset call with `group[0] == 0` would read the wrong DP table. The `who[i]` read is also safe only while masks with more than `moving` bits stay at `1 << 20`.  
   **Fix:** reconstruct with `who[i]` and stop at `moving`; assert `moving == crates` in the group-finding block.

7. **Low.** `src/sokosearch.hpp:285-291`  
   `area()` indexes `done[to]`, `wall[to]`, and `crate[to]` with no bounds check. It stays inside the arrays only while the start tile is interior and the `EDGE` border is solid. A bad crew tile is undefined behaviour.  
   **Fix:** reject a start that is not `inside()`, and skip `to` outside `0 .. S*S-1`.

8. **Low.** `src/world.hpp:88-92`  
   Keep-map runs `openMap()` before `me.x/me.y` are restored to the start. The surroundings box is the old vote position plus the stored map. If that box is wide, `openMap()` fails and the kept walls and goals are dropped. Not a crash, but the every-other-reset memory can silently vanish.  
   **Fix:** restore the start pose, then open and recode the map.

9. **Low.** `src/sokosearch.hpp:273-274`, `src/sokosearch.hpp:277`  
   Path cost is clamped only when stored. `n.cost + 1 + 20` is computed in `int`, so the `DEAD` clamp is enough for `unsigned short`. Queue index uses `worth` up to `1 << 20`. This is safe today; keep the clamp if costs change.  
   **Fix:** none required if the clamp stays.

10. **Low.** `tests/test_units.py:67`  
    `warehouses.random_board(...)[0]` crashes if a seed returns `None`.  
    **Fix:** assert the board exists, or skip with a clear failure.

## tools/build.py aliases

The emitter is compatible with the kit. `compile.js` includes `ants.hpp` first, then `program.cpp`. Aliases sit after `#include <initializer_list>` (`tools/build.py:147-156`), so the API header and that include are not rewritten. The challenge asks for one C++17 file; `#define` is ordinary C++ and the kit compiles with `clang++ -std=c++17`.

Hygiene is mostly sound. Aliases run only after `clang++ -E`, so source `#define`s are already gone. Strings and character literals stay single tokens (`tools/build.py:19`). `static_assert` and `constexpr` stay whole words. `unsigned char` is merged before renaming (`tools/build.py:121-123`). Alias names are global, and no other identifier may reuse them (`tools/build.py:133-134`). Short names skip `do` / `if` / `or`. The emitted lines are checked as `#define` plus a 1–2 character name and a keyword (`tools/build.py:154-155`). `src/` still has no `#` except includes, pragmas, and `TEST_` guards; the old body check still runs before aliases are inserted (`tools/build.py:151-153`). `src/` has no `class` keyword and no token pasting.

Residual risks are small: a future 1–2 character API name could collide if it were dropped from `kept`; digraphs are unused; `KEYS` still contains `#` inside a string, which the body check already strips. The “no `#` in `src/`” rule is preserved. The alias lines themselves are unambiguous.

Start-page and size numbers from the prompt were not rebuilt here. New statics (`forms`, `looks`, `budget`, `soko.plans`) are small. `HEAP = 14 << 20` is grown memory, not start pages. Fake-engine growth now matches 224 pages (`tests/unit/fake_engine.hpp:9-11`). `sizeof(Parts) <= sizeof scratch` is asserted; `Search` is 196608 bytes and `Parts` is about 140 KiB, so the overlay fits. Piano and ARC still leave through `otherFamily()` before Sokoban planning, so the shapes union and `scratch` overlay stay isolated. Group A mazes keep roster bit 4, so the new `roster == 15` votes and keep-map path do not apply. `makeRoom()` is skipped in phase `SOKO` (`src/main.cpp:141`).

Fixed-crate omission stores only moving corners plus the crew tile (`src/sokosearch.hpp:177`, `src/sokosearch.hpp:258-278`). Reconstruction maps the stored slot back through `who[]` (`src/sokosearch.hpp:333`). `holds()` guards `split()` and `cutGoals()` grid indexes. `keepMap()` still has a default on the declaration (`src/world.hpp:61`).

## Tests

`tests/unit/units.cpp` adds useful cut, standing-crate, keep-map, vote, and 24-plan checks (`manyShapes`, `standingStill`, `goalsRemembered`). `tests/test_units.py` now plays the named warehouses and 11 made-up boards under sanitizers.

`tests/warehouses.py` builds reverse-pull boards, including touching crates, touching goals, a solid 5×5, an 8×4 bar, and goals hidden under crates. Encoding matches `tests/unit/game.cpp` (`A + 2*i`, goal bit). Gaps: standalone runs are `-O2` without sanitizers; the default 60 s cap can hide a slow solver; `random_board()` can return `None`; `test_units.py` does not check that. Named boards are not practice-task IDs, which is good. Development Sokoban IDs in `test_units.py` stay on the development split.

## Blockers vs. minor items

**Blockers:** findings 1 and 2. Per-turn cut cost and ignored `findCrates()` failure can fail a blind check by timeout or a bad parse.

**Should fix before commit:** findings 3–5.

**Minor:** findings 6–10, alias nits, and the `tests/warehouses.py` runner gaps.

**Needs another pass**
