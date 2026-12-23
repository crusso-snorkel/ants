# Ants workflow

Written Dec 22, 2026, before any solver work started. See GAME.md for how the game plays.

## What Ants is

From kit_ants_v0.15.0/instruction.md and README.md:

- We submit one C++17 source file that defines Action step(). The submission is a JSON file with title, language "cpp" and the program text, made with ants submission program.cpp "TITLE".
- Each step() call starts with fresh C++ state. Only the per-player memory persists, and it must fit in 1,024 bytes of compact JSON. Each player sees a 5 by 5 window through sense(dx, dy).
- Limits are 100,000 UTF-8 bytes of source, 300 seconds to compile, a 2 MiB WebAssembly module, a 64 KiB stack and 16 MiB of linear memory. Each task allows 20,000 turns. A timeout, runtime error, invalid action or memory overflow fails the task, and there is only one solution check per task.
- Verification runs 563 hidden tasks in order and stops at the first failure. solved counts consecutive passes from the start. The score is 100001 * solved + (100000 - bytes), or zero if the program is over the size limit, fails to compile or solves nothing. One extra task solved is worth more than the whole byte term, so size only breaks ties. Verification returns only the score.
- The best score before the deadline counts. README.md allows up to 50 uploads, and instruction.md says to submit early and often.
- The deadline is Sat Jan 2, 2027 at 1:53 PM ET (18:53 UTC), from the session page. It takes one JSON file of at most 4 MB at a time, up to 50 times.
- Anything public may be used as inspiration, not copied directly (from Chuck).

Practice data: environment/tasks/train holds 683 tasks numbered 1 to 683. They fall in Group A (1 to 20, mazes), Group B (21 to 35, Sokoban), Group C (36 to 50, Piano Movers), Group D (51 to 450, ARC-AGI-1) and Group E (451 to 683, ARC-AGI-2). The family names come from services/engine/engine/tasks.js. The engine's practice folder holds the same tasks in a different encoding. On the ARC tasks the ants must paint the answer grid, and 50 of them have extra test cases that must also be right.

Local scorer: ants train PROGRAM plays the practice catalog in order, stops at the first failure and prints the same score formula. So the scoring rule is the same as the platform's, but the task set is not. The practice set has 683 tasks and the hidden set has 563.

What the kit does not state:
- How the 563 hidden tasks relate to the 683 practice tasks, including order, families and difficulty.
- Whether the platform allows the 7,200 second per-task practice timeout. The engine code mentions one absolute deadline for a whole evaluation, with no value given.
- Whether runs are deterministic. I found no randomness in the engine source, but timing limits depend on the machine.
- Whether a failed upload still uses up one of the 50.

## Proposed workflow for Ants

First day:
1. Ask the organizers, or check the session page, for the platform time limits and whether failed uploads count.
2. Build the kit containers and get a trivial program through ants train. Record a baseline score, source bytes and runtime.
3. Check the local scorer. Confirm that ants train counts consecutive passes and uses the platform formula. Then run the same program twice to check determinism.
4. Upload one simple baseline early, if Chuck agrees. It shows the platform works, and its score tells us where the hidden order first fails. In Ants the score reveals the index of the first failure.

Held-out data:
- Split the 683 practice tasks by family into a development set and a held-out set, for example about 70 and 30 percent, fixed by a seeded shuffle and written once to experiments/splits.json.
- Develop on the development set. Run the held-out set only for finalists, and count how often it is used.
- Keep in mind that the hidden order is unknown. A program that fails early in the practice order scores badly whatever it does later, so track the first failure index, not just total passes.
- Passing practice tasks says nothing certain about hidden ones. Treat the practice score as a guide until platform scores show how the two relate.

Experiments:
- Write each idea down before running it, with the hypothesis, the change, the check and a kill rule.
- Screen on the development set. Promote only if the first-failure index improves or total passes rise clearly. Kill it if it fails a family it used to pass.
- Validate finalists once on the held-out set. A finalist that loses there is dead.
- Change one thing at a time when measuring, and keep a twin of the parent for comparison.
- Prefer fixing bugs and general solvers over tuning constants for specific practice tasks.
- After each edit, run only a short smoke set (the layouts that failed before, plus a few representative development mazes), and let native games stop early once they make no progress. Run the full vote suite and layout sweeps once, on the frozen build, with all 20,000 turns, because some layouts solve late.

Who does what:
- Chuck decides uploads, sets priorities and talks to the organizers.
- Claude, started with scripts/claude.sh, does all the building. It is set up on wild (/Users/chuck/src/ants) and beelink (/home/chuck/snorkel/ants).
- Codex (ASTRA 6.3), agy (NEON) and Grok Build through the agent CLI (Grok 4.7, not fast) review plans, ideas, bugs and code. They do not build for now.
- Only one Claude session builds at a time. Pull before starting and push before switching machines.
- beelink runs batch evaluations, one job at a time unless timing is shown not to matter.
- Whoever builds a candidate does not judge it.
- I keep the log honest, check counts and claims against the files, and flag stalls. I do not upload.

One shared experiment log, experiments/log.jsonl, with one line per run: id, author, parent, change, data split, first-failure index, passes by family, bytes, runtime, decision and platform score if uploaded. Platform results go in the same log next to the lab prediction made before the upload.

Upload policy:
- Chuck uploads by hand. Nothing is uploaded without his go-ahead.
- Upload early and at each real milestone, such as a family newly solved from start to finish. Each score gives the exact number of hidden tasks passed before the first failure.
- Before each upload, write down the expected solved count. A large miss is the signal to stop and work out why.
- Do not upload near-identical variants. Keep some uploads in reserve for the last day.
- Keep a packaged, VM-checked copy of the best candidate ready well before the deadline.

Time checkpoints:
- Tue Dec 22: baseline running locally, data split fixed, log started.
- Mon Dec 28: decide which puzzle families we can solve reliably, and put the remaining time there.
- Fri Jan 1, noon ET: stop new approaches and finish validation.
- Fri Jan 1, 8 PM ET: best candidate uploaded. Saturday morning is only for fixing a problem.

## Open decisions for Chuck

1. Should we upload a baseline on day 1 to learn where the hidden order fails?
2. Is a 70/30 split of the practice tasks right, by family?
3. How many uploads should be kept in reserve for the last day?
