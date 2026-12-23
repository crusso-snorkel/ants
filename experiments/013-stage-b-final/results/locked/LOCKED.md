# Locked Stage B depot build

Locked Dec 23, 2026, 2:27 PM ET. This is the second freeze of version 5.

- Program: `experiments/013-stage-b-final/results/locked/program.cpp`, the same bytes as `build/013/final.cpp`.
- Readable source: `experiments/013-stage-b-final/results/locked/solver/`, the same as `experiments/013-stage-b-final/solver/`.
- SHA-256: `2962b475d6c5d2dacb333aeb07d68aba26194e54daf4961bae6defd7e50f1e28`
- 63,762 minified bytes. Stage B's share is 28,363 of 29,000. 12 start pages.

## Acceptance bar

Stage B is done when all 14 development mazes solve in the real engine, the Stage A mazes do not regress, and Stage B stays under 29,000 bytes. Made-up mazes are a stress test. They are not edited after this lock.

## Evidence

Engine, the 14 development mazes on their own layouts: 14 of 14 solved (`engine-dev.txt`). Mazes 1, 3, 4, 8, 9 and 10 take the same turns as version 4.

| Made-up set | Version 4 | Locked build |
|---|---|---|
| a, 25 | 24 | 24 |
| b, 40 | 33 | 33 |
| c, 40 | 34 | 36 |
| d, 40 | 38 | 39 |
| e, 40, unseen | 35 | 34 |
| many, 12 | 10 of 10 played | 9 |
| many-e, 12, unseen | not played | 9 |

Sanitizer: 244 of 244 games clean.

The edit to `packs.hpp` made after this freeze is kept in `results/after-second-freeze/packs.hpp` and is not part of the locked build.

The depot is still in the prototype. `src/` has steps 1 and 2 only. The next step is one integration of this depot into `src/`.
