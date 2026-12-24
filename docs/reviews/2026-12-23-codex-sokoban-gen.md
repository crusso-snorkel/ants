# Code review of the Sokoban generalization diff (Codex)

## Verdict

**Needs another pass**

The generalization is promising, and the keyword aliases look compatible with the current kit. I found two correctness blockers in search reconstruction and reset recovery, plus a risk of prematurely declaring success when a crate split is wrong. I would address these before spending a blind check.

This was a read-only static review of the working-tree diff, relevant surrounding code, synthetic tests, existing minified output and kit implementation. I did not build, execute tests or inspect held-out tasks.

## Findings

1. **High — Different crates can share a bounding-box corner, corrupting reconstructed pushes.**  
   `src/sokosearch.hpp:259-272`, `src/sokosearch.hpp:328-334`

   The previous implementation identified the moved crate after sorting by comparing both its position and its shape kind. The new implementation compares only `at[i] == to` and adds **every** matching index into `from`.

   Two non-overlapping irregular crates can have identical bounding-box origins. For example, a square can occupy the upper-left recess of an L-shaped crate whose occupied tiles run along the bottom and right edges. A push into that configuration can encode the wrong crate index, or even an index beyond `moving`. Reconstruction then indexes `who` and runs an unbounded search for the corresponding crate.

   **Fix** — Restore the kind comparison using `kind[who[i]] == kind[who[moved]]`, stop after the unique match, and bound the reconstruction loop by `crates`. Add a regression with nested bounding boxes and a non-contiguous moving group.

2. **High — A full map can strand an ant permanently in `SOKO/MEET`.**  
   `src/main.cpp:137-154`, `src/actions.hpp:80-81`, `src/world.hpp:265-269`, `src/warehouse.hpp:124-127`

   The new `makeRoom()` guard correctly prevents the maze-specific map reduction from running during Sokoban. However, a failed map update now leaves the ant in `SOKO` with `MAP_FULL`. Without a useful new map offer, subsequent updates fail immediately.

   The new 4,000-turn voting rule applies exclusively to `EXPLORE`. Meanwhile, a `MEET` ant votes only when `me.T - soko.since < 3`. An ant that stops reaching `meet()` no longer refreshes `since`, so it can miss every subsequent reset window. The other three ants cannot reset without it.

   **Fix** — Transition an unrecoverable `SOKO/MAP_FULL` ant to `REST`, or explicitly include that condition in the Sokoban voting branch independently of `since`. Exercise this through complete turns after a partially completed plan.

3. **High — A successful final push can produce a false unanimous `done()`.**  
   `src/sokosearch.hpp:141-149`, `src/warehouse.hpp:85-110`, `src/warehouse.hpp:113-127`, `src/crew.hpp:72-77`

   The generalized splitting intentionally accepts ambiguous interpretations. However, `warehouse()` skips `asExpected()` once the final leg has completed. It rebuilds occupancy from the assumed shapes and planned displacement, then may immediately set `SOLVED`.

   Consider a solid 8×4 bar interpreted as two squares, with one apparent square already home and the other requiring a single perpendicular push. All four ants can successfully push the actual bar. The model moves only one half. The resulting discrepancy can be visible to the pushers, yet the terminal path never checks it.

   This vulnerability predates parts of the diff, but the broader speculative splitting makes it particularly relevant. Unanimous `done()` consumes the only solution check under `kit_ants_v0.15.0/instruction.md:36`.

   **Fix** — Validate the final observed occupancy against the reconstructed board before accepting `SOLVED`. Route contradictions into recovery. Add an ambiguous-shape fixture where the model predicts completion after a successful push that moved additional tiles.

4. **Medium — The search budget leaves substantial wall-clock work unbounded.**  
   `src/sokosearch.hpp:30-50`, `src/sokosearch.hpp:54-81`, `src/sokosearch.hpp:90-112`, `src/sokosearch.hpp:207-231`, `src/sokosearch.hpp:345-354`, `src/warehouse.hpp:18-28`

   `looks` counts completed split candidates. Failed partial coverings and recursive `cutGoals()` calls consume no allowance. `addPairs()` enumerates pairs of translations and can perform millions of iterations for large patches. `warehouse()` also repeats `tellApart()` on every pushing turn.

   Separately, `MOST_TRIES` rises from 40 to 300. Each group attempt can construct reverse-distance tables for every goal before checking the expansion budget. The successive `with()` calls replenish the budget, allowing approximately 1.25 million expansions per ant for an early unsuccessful planning cycle, excluding preprocessing.

   **Fix** — Charge recursive cutting, pair enumeration and group preprocessing against explicit budgets. Stop group attempts when their expansion budget expires. Measure worst-case WASM runtime on synthetic unsolvable boards with touching irregular pieces.

5. **Medium — New scratch and flood-fill accesses rely on undefined C++17 behavior.**  
   `src/sokosearch.hpp:16-19`, `src/sokosearch.hpp:284-291`, `src/codec.hpp:23-26`

   The size assertion establishes that `Parts` fits, and scratch alignment appears sufficient. Casting the address of the existing union to `Parts*` does not establish a `Parts` object lifetime. Separately, indexing a pointer obtained from `seen[0]` beyond that first row crosses its array bounds under C++17, even with contiguous underlying storage. The same applies to `solid` and `crateNow`.

   **Fix** — Make `Parts` an actual scratch-union member with appropriate lifetime management. Use genuinely flat array storage or retain two-dimensional indexing for the flood fill.

6. **Low — The build guard still permits exceeding the requested project budgets.**  
   `tools/build.py:17`, `tools/build.py:179-182`

   The build accepts 100,000 source bytes and 13 start pages. Those checks would allow regressions past the stated 73,779-byte and 12-page targets. The existing minified file is indeed 70,646 bytes. The reported 12 initial pages plus 224 growth pages remain within the kit’s 256-page maximum.

   **Fix** — Enforce the tighter project budgets in the normal validation path.

## tools/build.py aliases

**Compatible with the current kit, with some hardening opportunities.** The kit includes `ants.hpp` before the submitted program and compiles it as C++17 (`kit_ants_v0.15.0/services/engine/engine/cpp/compile.js:8-22`). Its instructions impose no prohibition on object-like macros. The generated definitions follow `<initializer_list>`, so neither header is rewritten.

The global reservation of alias names at `tools/build.py:127-145` correctly prevents reuse by renamed locals. The definitions are constructed separately from the renamed token stream at lines 151-156. The inspected output contains distinct, unambiguous definitions, including the two-token `unsigned char` replacement.

The existing body-level `#` guard survives. It checks emitted, preprocessed code, and does not prohibit directives in raw `src/` files. Existing source directives demonstrate that distinction.

Remaining limitations include the regex comment stripper at lines 47-48, incomplete handling of C++ alternative tokens and digraphs at lines 19-22 and 102-108, and the use of `_` as a generated macro name. I found no demonstrated collision in the current output. Add a preprocessing-equivalence test covering literals, ordinary identifiers, member access, macro arguments and token boundaries.

## Tests

`tests/warehouses.py:68-110` adds useful reverse-generated boards and named cases covering ambiguous bars, touching goals, hidden targets and reset-dependent discovery. The new unit tests at `tests/unit/units.cpp:633-720` also meaningfully improve coverage.

The important missing regressions are simultaneous bounding-box origins, persistent `SOKO/MAP_FULL`, and incorrect final-push predictions. Additionally, the randomized serialization test at `tests/unit/units.cpp:284-299` leaves `plans` zero. Exercise nonzero values through 25 and all four job states. Add a subprocess timeout to `tests/test_units.py:73-76` so pathological searches cannot hang the suite.

## Blockers vs. minor items

**Blockers:** Findings 1–3. Resolve reconstruction, guaranteed reset participation and terminal occupancy verification before blind-checking.

**Before release:** Bound expensive search preprocessing and remove the new undefined-behavior assumptions. The 8-turn recovery delay, alternating map retention, 24-plan counter, cost saturation and compact moving-state keys otherwise look internally consistent. I found no direct new Piano Movers or ARC storage overlap. Confirmed mazes retain their separate planning path, although four-ant roster assumptions still warrant late-fifth-ant regression coverage.

**Minor:** Tighten build-budget enforcement and add alias-specific tests.