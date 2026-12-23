#!/usr/bin/env python3
"""Play any practice tasks through the kit's engine and keep going after a failure.

  tools/run_tasks.py PROGRAM.cpp TASKS... --change "what this run tests"

TASKS are numbers and ranges (1 3 10-20 or 1,3,10-20), and/or --family / --split.
Start the engine first:  cd kit_ants_v0.15.0 && docker compose up -d engine

Prints one line per task and a summary, writes per-task results to build/runs/<id>.jsonl and
appends one line to experiments/log.jsonl. Held-out tasks need --allow-held-out.
Exit code: 0 the run completed (tasks may have failed), 1 it could not run or finish.
"""
import argparse
import collections
import datetime
import hashlib
import json
import pathlib
import subprocess
import sys
import time
import urllib.error
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
FAMILIES = {"Group A": "maze", "Group B": "sokoban", "Group C": "piano",
            "Group D": "arc1", "Group E": "arc2"}
FATAL = ("invalid_action", "memory_overflow", "runtime_error", "timeout", "engine_error")


class Rejected(Exception):
    """The engine answered with an error."""


class Unreachable(Exception):
    """No usable answer from the engine."""


def request(base, route, data=None, silence=90):
    """Call the engine. POSTs stream a line every second, so `silence` bounds a dead engine."""
    body = None if data is None else json.dumps(data).encode()
    url = f"{base}/api/{route}" + ("" if data is None else "?progress=1")
    call = urllib.request.Request(url, body, {"Content-Type": "application/json"} if body else {})
    result = None
    try:
        try:
            response = urllib.request.urlopen(call, timeout=silence)
        except urllib.error.HTTPError as error:
            response = error
        with response:
            for line in response:
                if line.strip():
                    value = json.loads(line)
                    if "progress" not in value:
                        result = value
    except (OSError, ValueError) as error:
        raise Unreachable(str(error) or type(error).__name__) from None
    if result is None:
        raise Unreachable("the engine closed the connection without a result")
    if "error" in result:
        raise Rejected(result["error"])
    return result


def wait_healthy(base, seconds):
    end = time.monotonic() + seconds
    while True:
        try:
            with urllib.request.urlopen(base + "/health", timeout=5) as response:
                if response.status == 200:
                    return True
        except OSError:
            pass
        if time.monotonic() >= end:
            return False
        time.sleep(1)


def classify(reason):
    """Map the engine's reason text to a stable category."""
    if reason == "Solved":
        return "solved"
    if reason == "Goal not met":
        return "goal_not_met"
    if reason == "Turn limit":
        return "turn_limit"
    if "timed out" in reason or "time limit" in reason:
        return "timeout"
    if "Memory holds" in reason:
        return "memory_overflow"
    if "Invalid action" in reason:
        return "invalid_action"
    return "runtime_error"


def parse_tasks(words):
    tasks = []
    for word in ",".join(words).split(","):
        if not word:
            continue
        first, dash, last = word.partition("-")
        try:
            low, high = int(first), int(last if dash else first)
        except ValueError:
            sys.exit(f"Error: {word} is not a task number or range")
        if low > high:
            sys.exit(f"Error: {word} is an empty range")
        tasks.extend(range(low, high + 1))
    return tasks


def git_state():
    def git(*args):
        return subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, text=True).stdout.strip()
    return git("rev-parse", "--short", "HEAD") + ("+dirty" if git("status", "--porcelain") else "")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("program", type=pathlib.Path)
    p.add_argument("tasks", nargs="*")
    p.add_argument("--family", action="append", choices=list(FAMILIES.values()))
    p.add_argument("--split", choices=["development", "held_out"])
    p.add_argument("--allow-held-out", action="store_true", help="for finalists only")
    p.add_argument("--change", required=True, help="one line for the log: what this run tests")
    p.add_argument("--parent", help="id of the run this is compared with")
    p.add_argument("--author", default="claude")
    p.add_argument("--max-turns", type=int, default=20000)
    p.add_argument("--timeout", type=float, default=7200, help="play seconds per task (default 7200)")
    p.add_argument("--replay", type=pathlib.Path, metavar="DIR", help="save each task's full replay here")
    p.add_argument("--engine", default="http://localhost:8080")
    p.add_argument("--splits", type=pathlib.Path, default=ROOT / "experiments/splits.json")
    p.add_argument("--log", type=pathlib.Path, default=ROOT / "experiments/log.jsonl")
    p.add_argument("--out", type=pathlib.Path, default=ROOT / "build/runs", metavar="DIR")
    # Lets options sit between task numbers.
    a = p.parse_intermixed_args()

    held, dev = set(), set()
    for part in json.loads(a.splits.read_text())["families"].values():
        held.update(part["held_out"])
        dev.update(part["development"])
    try:
        source = a.program.read_bytes()
        text = source.decode("utf-8")
    except (OSError, UnicodeDecodeError) as error:
        sys.exit(f"Error: {error}")
    if not wait_healthy(a.engine, 5):
        sys.exit(f"Error: no Ants engine at {a.engine}")
    family = {t["task"]: FAMILIES.get(t["kind"], t["kind"]) for t in request(a.engine, "tasks")["tasks"]}

    if not (a.tasks or a.family or a.split):
        sys.exit("Error: choose task numbers, --family or --split")
    chosen = parse_tasks(a.tasks) if a.tasks else sorted(family)
    unknown = [t for t in chosen if t not in family]
    if unknown:
        sys.exit(f"Error: unknown practice tasks {unknown}")
    chosen = [t for t in dict.fromkeys(chosen)
              if (not a.family or family[t] in a.family)
              and (not a.split or t in (held if a.split == "held_out" else dev))]
    if not chosen:
        sys.exit("Error: no task matches")
    blocked = [t for t in chosen if t in held]
    if blocked and not a.allow_held_out:
        sys.exit(f"Error: {len(blocked)} held-out tasks chosen, such as {blocked[0]}. "
                 "Add --split development, or --allow-held-out for a finalist.")

    # Compile once up front. The engine keeps the binary, so task times exclude compilation.
    try:
        size = request(a.engine, "check", {"language": "cpp", "source": text}, silence=330)["bytes"]
    except (Rejected, Unreachable) as error:
        sys.exit(f"Error: the program was not accepted: {error}")

    now = datetime.datetime.now(datetime.timezone.utc)
    digest = hashlib.sha256(source).hexdigest()
    run_id = f"{now:%Y%m%dT%H%M%SZ}-{digest[:8]}"
    a.out.mkdir(parents=True, exist_ok=True)
    if a.replay:
        a.replay.mkdir(parents=True, exist_ok=True)
    # Runs that start in the same second must not share a file, so the first one to create it owns it.
    base, n = run_id, 1
    while True:
        detail = a.out / f"{run_id}.jsonl"
        try:
            detail.touch(exist_ok=False)
            break
        except FileExistsError:
            n += 1
            run_id = f"{base}-{n}"
    results, stopped, began = [], None, time.monotonic()
    print(f"{'task':>4}  {'family':<8}{'result':<8}{'turns':>7}{'seconds':>10}  reason", flush=True)
    with detail.open("w") as out:
        for task in chosen:
            data = {"language": "cpp", "source": text, "task": task,
                    "maxTurns": a.max_turns, "timeout": a.timeout}
            if a.replay:
                data["replay"] = True
            start = time.monotonic()
            try:
                run = request(a.engine, "simulate", data)
                row = {"solved": run["passed"], "kind": classify(run["reason"]), "reason": run["reason"],
                       # On a timeout the last turn was never confirmed, as in "ants train".
                       "turns": run["ticks"] - ("timed out" in run["reason"])}
                if a.replay:
                    (a.replay / f"{run_id}-{task:03}.json").write_text(json.dumps(run))
            except Rejected as error:
                row = {"solved": False, "kind": "engine_error", "reason": str(error), "turns": None}
            except Unreachable as error:
                row = {"solved": False, "kind": "engine_error", "reason": f"no answer: {error}", "turns": None}
                if not wait_healthy(a.engine, 60):
                    stopped = f"the engine went away on task {task}"
            row = {"task": task, "family": family[task], **row, "seconds": round(time.monotonic() - start, 3)}
            results.append(row)
            out.write(json.dumps(row) + "\n")
            out.flush()
            turns = "-" if row["turns"] is None else row["turns"]
            print(f"{task:>4}  {row['family']:<8}{'solved' if row['solved'] else 'FAILED':<8}{turns:>7}"
                  f"{row['seconds']:>10.3f}  {row['reason']}", flush=True)
            if stopped:
                break

    played = collections.Counter(r["family"] for r in results)
    solved = collections.Counter(r["family"] for r in results if r["solved"])
    kinds = collections.Counter(r["kind"] for r in results)
    ordered = sorted(results, key=lambda r: r["task"])
    streak = 0
    for want, row in enumerate(ordered, 1):
        if row["task"] != want or not row["solved"]:
            break
        streak = want
    used = {("held_out" if r["task"] in held else "development") for r in results}
    record = {
        "id": run_id, "time": now.isoformat(timespec="seconds"), "author": a.author, "parent": a.parent,
        "change": a.change, "tool": "run_tasks.py",
        "program": str(a.program), "sha256": digest, "bytes": size, "git": git_state(),
        "split": "+".join(sorted(used)), "held_out_tasks": sum(r["task"] in held for r in results),
        "tasks": len(results), "not_run": len(chosen) - len(results),
        "solved": sum(solved.values()),
        "passes_by_family": {f: [solved[f], played[f]] for f in played},
        "results_by_kind": dict(kinds),
        # Lowest-numbered failure among the tasks played, and the opening streak from task 1.
        "first_failure": next((r["task"] for r in ordered if not r["solved"]), None), "streak": streak,
        "max_turns": a.max_turns, "timeout": a.timeout, "seconds": round(time.monotonic() - began, 1),
        "decision": None, "platform_score": None,
    }
    if len(results) <= 20:
        record["results"] = {str(r["task"]): [r["reason"], r["turns"]] for r in results}
    if stopped:
        record["stopped"] = stopped
    with a.log.open("a") as log:
        log.write(json.dumps(record) + "\n")

    print(f"\nSolved {record['solved']} of {len(results)}: "
          + ", ".join(f"{f} {s}/{n}" for f, (s, n) in record["passes_by_family"].items()))
    print("Results: " + ", ".join(f"{k} {n}" for k, n in kinds.most_common()))
    print(f"Lowest failing task: {record['first_failure']} · streak from task 1: {streak} · "
          f"{size} bytes · {record['seconds']} s")
    if any(kinds[k] for k in FATAL):
        print("Fatal errors: " + ", ".join(f"task {r['task']} {r['kind']}" for r in results if r["kind"] in FATAL))
    print(f"Details: {detail}")
    if stopped:
        sys.exit(f"Error: {stopped}; {record['not_run']} tasks not run")


if __name__ == "__main__":
    main()
