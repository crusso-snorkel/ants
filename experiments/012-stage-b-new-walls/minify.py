#!/usr/bin/env python3
"""One C++ file from solver/, made as short as it goes, and the bytes of every module in it (measured, they add up to the total).

  minify.py [--source DIR] [-DNAME[=V]]...     writes build/012/small.cpp and prints the sizes

Two names may get the same short name if they never occur in the same top-level declaration and are not both global.
"""
import bisect, collections, json, pathlib, re, string, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parents[1]; OUT = ROOT / "build/012"
sys.path.insert(0, str(ROOT / "tools"))
import build
CPP = ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp"
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\.?\d(?:[\w.\']|(?<=[eEpP])[+-])*|\s+|<<=|>>=|\+\+|--|&&|\|\||->|::|[-+*/%&|^<>=!]=|<<|>>|.', re.S)
FIXED = set("""alignas alignof auto bool break case char class const constexpr continue default delete do double else enum explicit extern false float for friend goto if inline int long mutable namespace new nullptr
    operator private protected public return short signed sizeof static static_assert struct switch template this throw true typedef typename union unsigned using virtual void volatile while and or not xor bitor bitand
    compl asm register noexcept decltype std initializer_list main begin end size offsetof step player_id""".split())
API = set(re.findall(r"[A-Za-z_]\w*", re.sub(r"//.*", "", (CPP / "ants.hpp").read_text())))
WORD = re.compile(r"[A-Za-z_]\w*$")

def files(source):                                 # (module, text) in the order of inclusion
    done, out = set(), []
    def walk(path):
        path = path.resolve()
        if path in done: return
        done.add(path); own = []
        for line in path.read_text().splitlines():
            m = re.match(r'\s*#include "(.+)"', line)
            if m: walk(path.parent / m[1])
            else: own.append(line)
        out.append((path.stem, own))
    walk(pathlib.Path(source) / "main.cpp"); return out

def plain(source, defines=()):                     # readable, one file, as tools/build.py makes it
    names = [d.partition("=")[0] for d in defines]
    return "".join(f"#define {d.partition('=')[0]} {d.partition('=')[2] or 1}\n" for d in defines) + "\n".join(build.clean(build.inline(pathlib.Path(source) / "main.cpp", set()), names)) + "\n"

def chunks(tokens):                                # top-level declarations
    out, now, depth, paren = [], [], 0, 0
    for i, t in enumerate(tokens):
        now.append(t)
        if t in "([": paren += 1
        elif t in ")]": paren -= 1
        elif t == "{": depth += 1
        elif t == "}": depth -= 1
        if depth or paren: continue
        if t == ";": out.append(now); now = []
        elif t == "}":
            head, level, plainly = now[:now.index("{")], 0, True
            for q in head:
                level += (q in "([") - (q in ")]")
                if q == "=" and not level: plainly = False
            if "(" in head and plainly: out.append(now); now = []
    assert not now, now[:20]
    return out

def globals_of(chunk):                             # names that the declaration puts at namespace scope (or more)
    if "enum" in chunk[:1]: return {t for t in chunk if WORD.match(t)}
    out, depth, paren, body = set(), 0, 0, chunk[-1] == "}"
    for t in chunk:
        if t in "([": paren += 1
        elif t in ")]": paren -= 1
        elif t == "{": depth += 1
        elif t == "}": depth -= 1
        elif not depth and not (paren and body) and WORD.match(t): out.add(t)
    return out

def joined(tokens):
    s = last = ""
    for t in tokens:
        a = s[-1:]; b = t[0]
        if a and ((re.match(r"\w", b) and re.match(r"\w", a)) or (a + b in ("++", "--", "+-", "-+", "&&", "||", "<<", ">>", "::", "//", "/*", "->", "<:", "%:", "<%")) or
                  (a in "+-*/%&|^<>=!" and b == "=") or (b in "'\"" and last in ("u", "U", "L", "R", "u8")) or (re.match(r"[\d.]", last) and b == ".") or (a == "." and re.match(r"[\d.]", b)) or (a == "-" and b == ">")): s += " "
        s += t; last = t
    return s

def shorten(source, defines=(), extra=""):
    text = "".join(f"#define {d.partition('=')[0]} {d.partition('=')[2] or 1}\n" for d in defines); names = [d.partition("=")[0] for d in defines]
    for name, lines in files(source): text += f"struct Module_{name};\n" + "\n".join(build.clean([l for l in lines if not l.startswith("#include")], names)) + "\n"
    text = subprocess.run(["clang++", "-E", "-P", "-x", "c++", "-"], input=text, text=True, capture_output=True, check=True).stdout
    module, parts = "", []
    for c in chunks([t for t in TOKEN.findall(text) if not t.isspace()]):
        if c[0] == "struct" and c[1].startswith("Module_"): module = c[1][7:]; continue
        # One translation unit: the word does nothing, except before a static member of a struct.
        parts.append((module, [t for i, t in enumerate(c) if t != "inline" or c[i + 1:i + 2] == ["static"] or c[i - 1:i] == ["static"]]))
    kept = FIXED | API | set(re.findall(r"[A-Za-z_]\w*", extra))
    count, where, world = collections.Counter(), collections.defaultdict(set), set()
    for i, (_, c) in enumerate(parts):
        for t in c:
            if WORD.match(t) and t not in kept and not t.startswith("__"): count[t] += 1; where[t].add(i)
        world |= globals_of(c)
    single = {t for t in FIXED | {t for _, c in parts for t in c if t in API} | set(re.findall(r"[A-Za-z_]\w*", extra)) if len(t) == 1}
    fresh = [a for a in string.ascii_letters + "_" if a not in single]
    fresh += [b for a in string.ascii_letters for b in (a + c for c in string.ascii_letters + string.digits + "_") if b not in kept and b not in ("do", "if", "or")]
    users, owner, new = collections.defaultdict(set), {}, {}
    for t, _ in count.most_common():
        for f in fresh:
            if users[f] & where[t] or (t in world and f in owner): continue
            break
        else: raise SystemExit("out of names")
        users[f] |= where[t]; new[t] = f
        if t in world: owner[f] = t
    sizes, out = collections.OrderedDict(), []
    s = "#include <initializer_list>\n"; sizes["include"] = len(s)
    before = s[-1]
    for name, c in parts:
        q = joined([new.get(t, t) for t in c for t in ({"true": ("!", "0"), "false": ("!", "1")}.get(t, (t,)))]); out.append(q); sizes[name] = sizes.get(name, 0) + len(q.encode())
    whole = s + "".join(out) + "\n"
    bare = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', "''", whole.split("\n", 1)[1])
    assert "/*" not in bare and "//" not in bare and "#" not in bare
    assert sum(sizes.values()) + 1 == len(whole.encode())
    return whole, dict(sizes)

if __name__ == "__main__":
    a = sys.argv[1:]; source = a[a.index("--source") + 1] if "--source" in a else HERE / "solver"; d = [x[2:] for x in a if x.startswith("-D")]
    OUT.mkdir(parents=True, exist_ok=True); long = plain(source, d); short, sizes = shorten(source, d); (OUT / "small.cpp").write_text(short)
    f = OUT / "small-check.cpp"; f.write_text("#include <ants.hpp>\nAction step();\n" + short)
    ok = not subprocess.run(["clang++", "-std=c++17", "-w", "-O2", "-c", "-I", CPP, f, "-o", OUT / "small-check.o"]).returncode
    ok = ok and not re.findall(r"__Z(?!NK?St|St|[Nn][wa]|d[la])\w+", subprocess.run(["nm", "-u", OUT / "small-check.o"], text=True, capture_output=True, check=True).stdout)  # nothing of its own is missing
    print(json.dumps({"readable": len(long.encode()), "minified": len(short.encode()), "left": 100000 - len(short.encode()), "compiles": ok, "modules": sizes}))
