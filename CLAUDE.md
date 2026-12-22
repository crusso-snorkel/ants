# Ants

We are writing one C++17 program that solves as many hidden puzzles in a row as possible. Read these before starting:

1. `docs/STATUS.md` for where things stand and what is next
2. `docs/GAME.md` for how the game plays
3. `docs/WORKFLOW.md` for how we test, review and upload
4. `kit_ants_v0.15.0/instruction.md` for the official rules, which win if a note disagrees

## Rules

- Never edit `kit_ants_v0.15.0/`.
- Never print, copy or commit `.env` or its keys.
- Never upload a submission. Chuck does every upload.
- Public material is inspiration only. Do not copy it directly.
- Never force-push, hard reset, or rewrite pushed commits.
- Only one Claude session builds at a time across wild and beelink. Pull before starting. Commit and push before switching machines.
- Do not call a candidate better on your own say. Record the numbers and leave the verdict to a reviewer.
- Do not write solver code that recognizes specific practice tasks.

## Where things go

| Path | What belongs there |
|---|---|
| `src/` | The solver, split by puzzle type |
| `tools/` | The script that builds the single upload file, and test runners |
| `tests/` | Small checks for the solver |
| `scripts/` | Launchers such as `claude.sh` |
| `docs/STATUS.md` | The one current handoff. Rewrite it, do not add dated copies |
| `docs/ideas/NNN-name.md` | One file per idea, with its plan, kill rule and result |
| `docs/reviews/YYYY-MM-DD-reviewer-topic.md` | Feedback from Codex, agy and Grok |
| `experiments/log.jsonl` | One line per run |
| `experiments/splits.json` | Which practice tasks are for development and which are held out |
| `experiments/NNN-name/` | Files worth keeping from a run |
| `submissions/YYYYMMDD_HHMM_chuckN/` | The program, the upload JSON and the score. Created by `scripts/package_submission.sh` |
| `build/program.cpp` | The single-file solver that `tools/` builds and the packaging script reads |
| `build/` | Generated files, not in git |
| `scratch/` | Throwaway work, not in git and not synced between machines |

Do not add new files at the top level, including `submission.json`.
