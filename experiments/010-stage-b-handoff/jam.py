#!/usr/bin/env python3
"""Step 0: replays push.py of experiment 009 with the crew() fix put into its copy of stage A.   jam.py SEEDS --first N --tasks T"""
import runpy, sys
import proto, build
plain = build.clean
def clean(lines, names):
    s = "\n".join(plain(lines, names))
    return (proto.patch(s, True, False) if "if (takenBy(me.slot)) for" in s else s).split("\n")
build.clean = clean
runpy.run_path(str(proto.ROOT / "experiments/009-stage-b-protocol/push.py"), run_name="__main__")
