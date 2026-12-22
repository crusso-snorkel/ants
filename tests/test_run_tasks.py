#!/usr/bin/env python3
"""Checks tools/run_tasks.py. The fake-engine test always runs; the rest need the real engine on
port 8080 and are skipped without it. Logs go to a temporary folder, not experiments/log.jsonl."""
import http.server
import json
import pathlib
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
ENGINE = "http://localhost:8080"


def run(program, *args, engine=ENGINE):
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        done = subprocess.run([sys.executable, ROOT / "tools/run_tasks.py", program, *args, "--change", "test",
                               "--engine", engine, "--log", tmp / "log.jsonl", "--out", tmp / "runs"],
                              capture_output=True, text=True)
        log = tmp / "log.jsonl"
        return done, [json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []


class FakeEngine(http.server.BaseHTTPRequestHandler):
    """Solves task 1, rejects task 3, drops the connection on task 4, solves task 8."""

    def log_message(self, *args):
        pass

    def answer(self, value, status=200):
        self.send_response(status)
        self.end_headers()
        self.wfile.write((json.dumps(value) + "\n").encode())

    def do_GET(self):
        self.answer({"ok": True} if self.path == "/health" else
                    {"tasks": [{"task": n, "kind": "Group A"} for n in range(1, 21)]})

    def do_POST(self):
        data = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if "check" in self.path:
            return self.answer({"bytes": len(data["source"])})
        if data["task"] == 3:
            return self.answer({"error": "some rejection"}, 400)
        if data["task"] == 4:
            return self.connection.close()
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'{"progress":{"ticks":0}}\n')
        self.wfile.write(json.dumps({"passed": True, "reason": "Solved", "ticks": 7}).encode() + b"\n")


class Fake(unittest.TestCase):
    def test_solved_and_engine_errors(self):
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), FakeEngine)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.shutdown)
        done, log = run(ROOT / "tests/faults/early_done.cpp", "1", "3-4", "8",
                        engine=f"http://127.0.0.1:{server.server_port}")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(log[0]["results_by_kind"], {"solved": 2, "engine_error": 2})
        self.assertEqual((log[0]["solved"], log[0]["streak"], log[0]["first_failure"]), (2, 1, 3))
        self.assertEqual(log[0]["results"]["8"], ["Solved", 7])


def engine_up():
    try:
        return urllib.request.urlopen(ENGINE + "/health", timeout=2).status == 200
    except OSError:
        return False


@unittest.skipUnless(engine_up(), "no engine on port 8080")
class Real(unittest.TestCase):
    def check(self, name, kind, turns, *extra):
        done, log = run(ROOT / f"tests/faults/{name}.cpp", "1", "21", *extra)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(log[0]["results_by_kind"], {kind: 2}, done.stdout)
        self.assertEqual([r[1] for r in log[0]["results"].values()], [turns, turns])

    def test_early_done(self):
        self.check("early_done", "goal_not_met", 1)

    def test_invalid_action(self):
        self.check("invalid_action", "invalid_action", 6)

    def test_memory_overflow(self):
        self.check("memory_overflow", "memory_overflow", 1)

    def test_trap(self):
        self.check("trap", "runtime_error", 41)

    def test_hang(self):
        # The engine confirms turns in batches of 32.
        self.check("hang", "timeout", 32, "--timeout", "2")

    def test_no_compile(self):
        done, log = run(ROOT / "tests/faults/no_compile.cpp", "1")
        self.assertEqual((done.returncode, log), (1, []))
        self.assertIn("nope", done.stderr)

    def test_held_out_guard(self):
        done, log = run(ROOT / "tests/faults/early_done.cpp", "1-20")
        self.assertEqual((done.returncode, log), (1, []))
        self.assertIn("held-out", done.stderr)


if __name__ == "__main__":
    unittest.main()
