#!/usr/bin/env python3
"""Runs measure.cpp on the development boards and writes measure.jsonl. The coder's output buffer is enlarged for measuring only."""
import concurrent.futures
from boards import *
exe = native("measure.cpp", "measure", room=4000)
with concurrent.futures.ThreadPoolExecutor(8) as p: rows = list(p.map(lambda t: subprocess.run([exe], input=text(t, board(t)), text=True, capture_output=True, check=True).stdout, DEV))
(HERE / "measure.jsonl").write_text("".join(rows)); print("".join(rows), end="")
