"""Development boards and tool building shared by the probes. Refuses held-out tasks."""
import json, pathlib, re, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path[:0] = [str(ROOT / "tests"), str(ROOT / "tools")]
import replay, build
MAZE = json.loads((ROOT / "experiments/splits.json").read_text())["families"]["maze"]
DEV = [t for t in MAZE["development"] if t >= 12]
OUT = ROOT / "build/009"

def board(t):
    assert t in MAZE["development"] and t not in MAZE["held_out"], f"task {t} is held out"
    return json.loads((ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{t:03}.json").read_text())

def text(t, b, *more):
    g = replay.tiles(b); s = b["fixedStarts"]
    return "\n".join([" ".join(map(str, (t, len(g[0]), len(g), len(s), *more)))] + ["".join(chr(97 + v) for v in r) for r in g] + [f"{x} {y}" for x, y in s]) + "\n"

def single(source, defines=(), room=None):
    """One file from a probe and the committed src/ headers. room: enlarge the coder's output, for measuring only."""
    lines = build.clean(build.inline(HERE / source, set()), [d.partition("=")[0] for d in defines])
    out = "\n".join([f"#define {d.replace('=', ' ')}" for d in defines] + lines) + "\n"
    if room:
        new = re.sub(r"constexpr int MAP_BYTES = .*?;", f"constexpr int MAP_BYTES = {room};", out)
        assert new != out; out = new
    return out

def native(source, name, defines=(), room=None, flags=("-O2",)):
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / f"{name}.cpp").write_text(single(source, defines, room))
    subprocess.run(["clang++", "-std=c++17", "-Wno-unknown-attributes", "-Wno-ignored-attributes", "-Wno-unused-function", *flags,
                    "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "-I", ROOT / "tests/unit", OUT / f"{name}.cpp", "-o", OUT / name], check=True)
    return OUT / name
