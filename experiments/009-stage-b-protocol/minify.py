#!/usr/bin/env python3
"""How much would renaming and dropping spaces save? Shortens stage A and the depot probe and checks that they compile."""
import collections, itertools, keyword, string
from boards import *
def shorten(src, extra=""):
    api = set(re.findall(r"[A-Za-z_]\w*", (ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp/ants.hpp").read_text() + extra))
    fixed = api | set("""alignas auto bool break case char class const constexpr continue default delete do double else enum explicit extern false float for friend goto if inline int long mutable namespace
        new nullptr operator private protected public return short signed sizeof static static_assert struct switch template this throw true typedef typename union unsigned using virtual void volatile while
        or and not xor bitor bitand compl asm wchar_t char16_t char32_t register noexcept decltype step std include define ifdef ifndef endif initializer_list main begin end size""".split())
    token = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.\']*|\s+|<<=|>>=|\+\+|--|&&|\|\||->|::|[-+*/%&|^<>=!]=|<<|.', re.S); out = []
    lines = src.splitlines(); body = [(l, l.startswith("#")) for l in lines]
    count = collections.Counter(t for l, pre in body for t in token.findall(l) if re.match(r"[A-Za-z_]", t) and t not in fixed and not t.startswith("__"))
    used = set(count) | fixed; names = (a + b for n in (0, 1) for a in string.ascii_letters for b in ([""] if n == 0 else string.ascii_letters + string.digits))
    new = {t: t for t in used}
    fresh = (n for n in names if n not in fixed)
    new.update({t: next(fresh) for t, _ in count.most_common()})
    for l, pre in body:
        q = [new.get(t, t) for t in token.findall(l)]
        if pre: out.append("\n" + "".join(q) + "\n"); continue
        q = [t for t in q if not t.isspace()]; s = ""
        for t in q:
            if s and ((re.match(r"\w", t) and re.match(r"[\w]", s[-1])) or (t[0] in "+-&" and s[-1] == t[0])): s += " "
            s += t
        out.append(s if not out or out[-1].endswith("\n") or not re.match(r"\w", s) or not re.match(r"\w", out[-1][-1:]) else " " + s)
    return re.sub(r"\n+", "\n", "".join(out)).strip() + "\n"
if __name__ == "__main__":
    a = "\n".join(build.clean(build.inline(ROOT / "src/main.cpp", set()), [])) + "\n"; b = single("depot.cpp")
    seen = set(); x = build.clean(build.inline(ROOT / "src/main.cpp", seen), []); y = build.clean(build.inline(HERE / "depot.cpp", seen), [])
    whole = "\n".join(x).replace("Action step() {", "Action stepA() {") + "\n" + "\n".join(y).replace("Action step() {", "Action stepB() {") + '\nAction step() { return memory["0"] & 1 << 30 ? stepB() : stepA(); }\n'
    res = {}
    for name, s in (("stage_a", a), ("depot_probe", b), ("both", whole)):
        m = shorten(s); f = OUT / f"min-{name}.cpp"; f.write_text('#include <ants.hpp>\nAction step();\n' + m); (OUT / f"min-{name}-upload.cpp").write_text(m)
        r = subprocess.run(["clang++", "-std=c++17", "-w", "-fsyntax-only", "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", f], capture_output=True, text=True)
        res[name] = {"bytes": len(s.encode()), "short": len(m.encode()), "compiles": r.returncode == 0}
        if r.returncode: print(name, r.stderr[:900])
    # The shortened stage A, played by the native game of tests/unit/game.cpp, must end like the long one.
    game = (ROOT / "tests/unit/game.cpp").read_text().replace('#include "../../src/main.cpp"', "#include SOLVER\n")
    head = game.index("struct Crate {"); ends = []
    if res["stage_a"]["compiles"]:
        b1 = [board(t) if t >= 12 else json.loads((ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{t:03}.json").read_text()) for t in MAZE["development"] if t in (1, 3, 4, 8)]
        feed = f"{len(b1)}\n"
        for q in b1:
            g = replay.tiles(q); feed += f"m {len(g[0])} {len(g)} {len(q['fixedStarts'])} 20000\n" + "\n".join("".join(chr(97 + v) for v in r) for r in g) + "\n" + "\n".join(f"{u} {v}" for u, v in q["fixedStarts"]) + "\n"
        for name, s in (("long", a), ("short", shorten(a, game[head:] + " ".join(re.findall(r"[A-Za-z_]\w*", game))))):
            (OUT / f"game-{name}.hpp").write_text(s); (OUT / "game.cpp").write_text(game)
            subprocess.run(["clang++", "-std=c++17", "-w", "-O2", f'-DSOLVER="{OUT}/game-{name}.hpp"', "-I", ROOT / "tests/unit", "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", OUT / "game.cpp", "-o", OUT / f"game-{name}"], check=True)
            ends.append([" ".join(l.split()[:-1]) for l in subprocess.run([OUT / f"game-{name}"], input=feed, text=True, capture_output=True).stdout.splitlines()])
        res["games_equal"] = ends[0] == ends[1]; res["games"] = ends[1]
    print(json.dumps(res))
