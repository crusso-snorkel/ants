#!/usr/bin/env python3
"""Turns src/main.cpp and its headers into build/program.cpp, the single upload file, made as short as it goes.

  tools/build.py [--out FILE] [--source DIR] [--define NAME[=VALUE]]... [--readable] [--no-macros] [--no-pages]

Prints the bytes of every module (measured, they add up to the total) and checks two limits: the size of the source, and
the memory pages that the program starts with, compiled by the kit's own compiler in a container that is removed again.
More than MOST_PAGES pages, or a program that does not compile, is an error and writes nothing.

The short form drops comments and spaces and renames everything that is not part of C++ or of ants.hpp. Two names may get
the same short name if they never occur in the same top-level declaration and are not both global. Frequent keywords get
short names, too, with #define lines; see ALIASES. So do runs of tokens that come again and again; see squeeze(). There the
preprocessor has to prove that it gets the same tokens back. Local variables lose their const. --readable keeps the names, and
--no-macros leaves out the runs and keeps const: the compiled program must be the same, byte by byte.
--define is for the failure tests in tests/check_solver.py; the default build has none, and TEST_ blocks are left out of it.
"""
import argparse, collections, functools, heapq, json, pathlib, re, string, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
LIMIT, BUDGET, MOST_PAGES = 100_000, 88_779, 12    # the kit's; ours for mazes, Sokoban and Piano, to be raised for the next family. Beyond 16 pages the kit's engine leaves its fast path
LONGEST = 48                                       # tokens in one run that gets a name, see squeeze()
LETTERS = 6                                        # of the names with one letter: for runs
CPP, IMAGE = ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "kit_ants_v0150-engine"
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\.?\d(?:[\w.\']|(?<=[eEpP])[+-])*|\s+|<<=|>>=|\+\+|--|&&|\|\||->|::|[-+*/%&|^<>=!]=|<<|>>|.', re.S)
FIXED = set("""alignas alignof auto bool break case char class const constexpr continue default delete do double else enum explicit extern false float for friend goto if inline int long mutable namespace new nullptr
    operator private protected public return short signed sizeof static static_assert struct switch template this throw true typedef typename union unsigned using virtual void volatile while and or not xor bitor bitand
    compl asm register noexcept decltype std initializer_list main begin end size offsetof step player_id""".split())
API = set(re.findall(r"[A-Za-z_]\w*", re.sub(r"//.*", "", (CPP / "ants.hpp").read_text())))
WORD = re.compile(r"[A-Za-z_]\w*$")
# Long words of C++ that the short form gives a short name with #define, if that saves bytes. The compiled program stays the same.
ALIASES = ("return", "unsigned char", "unsigned", "static", "const", "constexpr", "template", "struct", "bool", "auto", "int", "for", "const int")


def inline(path, done):
    path = path.resolve()
    if path in done: return []
    done.add(path)
    out = []
    for line in path.read_text().splitlines():
        m = re.match(r'\s*#include "(.+)"', line)
        out += inline(path.parent / m[1], done) if m else [line]
    return out

def clean(lines, defines):
    out, keep, inside_test = [], True, False
    for line in lines:
        text = line.strip()
        test = re.match(r"#ifdef (TEST_\w+)", text)
        if test: keep, inside_test = test[1] in defines, True; continue        # TEST_ blocks are never nested
        if inside_test and re.match(r"#endif\b", text): keep, inside_test = True, False; continue
        if not keep or text.startswith("#pragma once"): continue
        # The sources have no "//" inside string literals.
        text = re.sub(r"\s*//.*$", "", text)
        if text: out.append(text)
    return out

def build(defines=(), source=ROOT / "src"):        # readable, one file
    names = [d.partition("=")[0] for d in defines]
    head = [f"#define {n} {v or 1}" for n, _, v in (d.partition("=") for d in defines)]
    return "\n".join(head + clean(inline(pathlib.Path(source) / "main.cpp", set()), names)) + "\n"

# ---- The short form ----
def modules(source):                                 # (module, text) in the order of inclusion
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
    # The members of a union without a name are globals, too.
    if "enum" in chunk[:1] or chunk[:3] == ["static", "union", "{"]: return {t for t in chunk if WORD.match(t)}
    out, depth, paren, body = set(), 0, 0, chunk[-1] == "}"
    for t in chunk:
        if t in "([": paren += 1
        elif t in ")]": paren -= 1
        elif t == "{": depth += 1
        elif t == "}": depth -= 1
        elif not depth and not (paren and body) and WORD.match(t): out.add(t)
    return out

@functools.lru_cache(None)
def apart(last, t):                                # must there be a space between these two tokens?
    a, b = last[-1:], t[0]
    return bool(a and ((re.match(r"\w", b) and re.match(r"\w", a)) or (a + b in ("++", "--", "+-", "-+", "&&", "||", "<<", ">>", "::", "//", "/*", "->", "<:", "%:", "<%")) or
                  (a in "+-*/%&|^<>=!" and b == "=") or (b in "'\"" and last in ("u", "U", "L", "R", "u8")) or (re.match(r"[\d.]", last) and b == ".") or (a == "." and re.match(r"[\d.]", b)) or (a == "-" and b == ">") or
                 (a in "'\"" and re.match(r"\w", b))))       # or it would be a suffix of the literal

def joined(tokens):
    out, last = [], ""
    for t in tokens:
        if apart(last, t): out.append(" ")
        out.append(t); last = t
    return "".join(out)

def squeeze(parts, names, letters):
    """Gives runs of tokens that come again and again a short name with #define, as long as that saves bytes: always the run that saves
    most. The names that are used most get the letters in the end. Returns the parts, and [(name, tokens)]; what a name stands for may have such names in it. Nothing depends on the order of a set."""
    ids = {}                                       # every token is one character here, so that str.count() and str.replace() do the work
    text = "\n".join("".join(ids.setdefault(t, chr(0x4E00 + len(ids))) for t in p) for p in parts)
    word = {c: t for t, c in ids.items()}
    assert len(ids) < 20000
    known, table = {}, []
    def length(run):
        if run not in known: known[run] = len(joined([word[c] for c in run]))
        return known[run]
    def saving(run, name):                         # exact, but for runs that touch each other
        first, last, inner, total, at = word[run[0]], word[run[-1]], length(run), -length(run) - len(name) - 10, text.find(run)
        while at >= 0:
            a, b = text[at - 1:at], text[at + len(run):at + len(run) + 1]
            a, b = word.get(a, ""), word.get(b, "")
            total += inner - len(name) + (apart(a, first) - apart(a, name) if a else 0) + (apart(last, b) - apart(name, b) if b else 0)
            at = text.find(run, at + len(run))
        return total
    def saving_of(text, c, run):                   # what this name saves as things are now
        first, last, inner, name, at = word[run[0]], word[run[-1]], length(run), word[c], text.find(c); total = -inner - len(name) - 10
        while at >= 0:
            a, b = word.get(text[at - 1:at], ""), word.get(text[at + 1:at + 2], "")
            total += inner - len(name) + (apart(a, first) - apart(a, name) if a else 0) + (apart(last, b) - apart(name, b) if b else 0)
            at = text.find(c, at + 1)
        return total
    pool = []                                      # (at most so many bytes, run). That number only falls when others are replaced
    def add(run, n):                               # n times, or fewer; each time it may also save the spaces around it
        if n > 1 and "\n" not in run and (most := n * length(run) - length(run) - 12) > 0: heapq.heappush(pool, (-most, run))
    for run, n in collections.Counter(text[i:i + n] for n in range(1, LONGEST + 1) for i in range(len(text) - n + 1)).items(): add(run, n)
    for name in names:
        best, most, seen = None, 0, []
        while pool and -pool[0][0] > most:
            _, r = heapq.heappop(pool); now = saving(r, name)
            if now > 0: seen.append((-now, r))
            if now > most: best, most = r, now
        if not best: break
        for q in seen:
            if q[1] != best: heapq.heappush(pool, q)
        c = chr(0x4E00 + len(word)); word[c] = name; table.append((name, best))
        text = text.replace(best, c) + "\n" + best
        near = collections.Counter()               # new runs: those with the new name in them
        at = text.find(c)
        while at >= 0:
            for i in range(max(0, at - LONGEST + 1), at + 1):
                for j in range(at + 1, min(len(text), i + LONGEST) + 1): near[text[i:j]] += 1
            at = text.find(c, at + 1)
        for r, n in near.items():
            if len(r) > 1: add(r, n)
    named = {name: c for c, name in word.items() if name in dict(table)}
    often = sorted(named.values(), key=lambda c: (-text.count(c), c))
    for c, letter in zip(often, letters): word[c] = letter
    rows = text.split("\n"); runs = [(named[name], row) for (name, _), row in zip(table, rows[len(parts):])]; rows = rows[:len(parts)]
    while True:                                    # later names have taken most of what some of the first ones were for: those go, the worst one first
        text = "\n".join(rows + [r for _, r in runs]); known.clear()
        worst, i = min((saving_of(text, c, r), i) for i, (c, r) in enumerate(runs))
        if worst > 0: break
        c, r = runs.pop(i); rows = [p.replace(c, r) for p in rows]; runs = [(d, p.replace(c, r)) for d, p in runs]
    return [[word[c] for c in p] for p in rows], [(word[c], [word[q] for q in r]) for c, r in runs]

def ranked(parts, table, new, macros):
    """Gives the shortest names to what is used most in the end, by trading names in the whole program, so that no two that differ become one. Returns the trades."""
    count = collections.Counter(t for p in parts for t in p) + collections.Counter(t for _, r in table for t in r)
    pool = set(new.values()) | macros; trade = {}
    short_ = sorted((t for t in pool if len(t) == 1 and t != "_"), key=lambda t: (count[t], t))
    long_ = sorted((t for t in pool if len(t) == 2), key=lambda t: (-count[t], t))
    for a, b in zip(short_, long_):
        if count[b] > count[a]: trade[a] = b; trade[b] = a
    return trade

def expanded(text):                                # the tokens after the preprocessor, but for the header
    text = subprocess.run(["clang++", "-E", "-P", "-x", "c++", "-"], input=text.split("\n", 1)[1], text=True, capture_output=True, check=True).stdout
    return [t for t in TOKEN.findall(text) if not t.isspace()]

def shorten(source=ROOT / "src", defines=(), aliases=True, macros=True):       # the short program, and {module: bytes}. shorten.names: what became of every name
    text = "".join(f"#define {d.partition('=')[0]} {d.partition('=')[2] or 1}\n" for d in defines); names = [d.partition("=")[0] for d in defines]
    for name, lines in modules(source): text += f"struct Module_{name};\n" + "\n".join(clean([l for l in lines if not l.startswith("#include")], names)) + "\n"
    text = subprocess.run(["clang++", "-E", "-P", "-x", "c++", "-"], input=text, text=True, capture_output=True, check=True).stdout
    module, parts = "", []
    for c in chunks([t for t in TOKEN.findall(text) if not t.isspace()]):
        if c[0] == "struct" and c[1].startswith("Module_"): module = c[1][7:]; continue
        # One translation unit: the word does nothing, except before a static member of a struct.
        parts.append((module, [t for i, t in enumerate(c) if t != "inline" or c[i + 1:i + 2] == ["static"] or c[i - 1:i] == ["static"]]))
    for _, c in parts if macros else ():           # const says nothing to the compiler about a local variable that it cannot see for itself. Without it more runs are the same
        depth = 0
        for i in range(len(c) - 1, -1, -1):
            depth += (c[i] == "}") - (c[i] == "{")
            if depth and c[0] != "struct" and c[i] == "const" and c[i - 1] != "static" and WORD.match(c[i + 1]) and WORD.match(c[i + 2]): del c[i]
    if aliases:                                    # from here on a keyword with an alias is a name like any other
        for _, c in parts:
            for i in range(len(c) - 2, -1, -1):
                if f"{c[i]} {c[i + 1]}" in ALIASES: c[i:i + 2] = [f"{c[i]} {c[i + 1]}"]
        seen = collections.Counter(t for _, c in parts for t in c)
        aliases = {t for t in ALIASES if seen[t] * (len(t) - 2) > len(t) + 12}
    else: aliases = set()
    kept = (FIXED | API) - set(aliases)
    count, where, world = collections.Counter(), collections.defaultdict(set), set()
    for i, (_, c) in enumerate(parts):
        for t in c:
            if t in aliases or (WORD.match(t) and t not in kept and not t.startswith("__")): count[t] += 1; where[t].add(i)
        world |= globals_of(c)
    world |= aliases
    for t in aliases: where[t] = set(range(len(parts)))  # a macro holds everywhere, so no local name may be the same
    single = {t for t in FIXED | {t for _, c in parts for t in c if t in API} if len(t) == 1}
    fresh = [a for a in string.ascii_letters if a not in single]
    letters = [fresh.pop() for _ in range(LETTERS * macros)]
    fresh.append("_")
    fresh += [b for a in string.ascii_letters for b in (a + c for c in string.ascii_letters + string.digits + "_") if b not in kept and b not in ("do", "if", "or")]
    users, owner, new = collections.defaultdict(set), {}, {}
    for t, _ in count.most_common():
        for f in fresh:
            if users[f] & where[t] or (t in world and f in owner) or (t in aliases and f == "_"): continue
            break
        else: raise SystemExit("out of names")
        users[f] |= where[t]; new[t] = f
        if t in world: owner[f] = t
    sizes, out = collections.OrderedDict(), []
    s = "#include <initializer_list>\n"; sizes["include"] = len(s)
    short = [[new.get(t, t) for t in c for t in ({"true": ("!", "0"), "false": ("!", "1")}.get(t, (t,)))] for _, c in parts]
    whole = s + "".join(map(joined, short)) + "\n"  # without the #define lines: nothing in the sources may bring a directive here
    bare = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', "''", whole.split("\n", 1)[1])
    assert "/*" not in bare and "//" not in bare and "#" not in bare
    lines = [f"#define {new[t]} {t}\n" for t in ALIASES if t in aliases]
    assert all(re.fullmatch(r"#define \w{1,2} [a-z]+( [a-z]+)?\n", l) for l in lines)
    if macros:
        used = {t for c in short for t in c} | kept | set(users)
        names, long_form = [f for f in fresh if f not in used], short
        short, table = squeeze(short, names, letters)
        trade = ranked(short + [[l.split()[1]] for l in lines], table, new, {n for n, _ in table}); traded = lambda p: [trade.get(t, t) for t in p]
        short, table, new = [traded(p) for p in short], [(trade.get(n, n), traded(r)) for n, r in table], {t: trade.get(f, f) for t, f in new.items()}
        lines = [f"#define {new[t]} {t}\n" for t in ALIASES if t in aliases]
        plain = s + "".join(lines) + "".join(map(joined, map(traded, long_form))) + "\n"
        lines += [f"#define {n} {joined(run)}\n" for n, run in table]
        assert len({l.split()[1] for l in lines}) == len(lines) and not any("#" in l[1:] or "\\" in l for l in lines)
    last = ""
    for (name, _), c in zip(parts, short):
        q = " " * apart(last, c[0]) + joined(c); last = c[-1]
        out.append(q); sizes[name] = sizes.get(name, 0) + len(q.encode())
    sizes["aliases"] = len("".join(lines).encode()); whole = s + "".join(lines) + "".join(out) + "\n"
    # The proof: the preprocessor makes the same tokens of it as of the program without the runs.
    if macros: assert expanded(whole) == expanded(plain)
    assert sum(sizes.values()) + 1 == len(whole.encode())
    shorten.names = new
    return whole, dict(sizes)

def compiled(text):
    """(bytes of WebAssembly, start pages), by the kit's compiler. Needs Docker, but no running engine."""
    script = ("node engine/cpp/compile.js > /tmp/a.wasm && node --input-type=module -e \"import fs from 'node:fs';"
              "import {initialPages} from '/srv/engine/cpp/linear-memory.js';const b=fs.readFileSync('/tmp/a.wasm');console.log(b.length,initialPages(b))\"")
    r = subprocess.run(["docker", "run", "--rm", "-i", "--network", "none", "--entrypoint", "sh", IMAGE, "-c", script], input=text.encode(), capture_output=True)
    if r.returncode: sys.exit("Error: does not compile, or Docker is not running (--no-pages skips this check)\n" + r.stderr.decode()[-1500:])
    return tuple(map(int, r.stdout.split()))

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--out", type=pathlib.Path, default=ROOT / "build/program.cpp")
    p.add_argument("--source", type=pathlib.Path, default=ROOT / "src")
    p.add_argument("--define", action="append", default=[])
    p.add_argument("--readable", action="store_true")
    p.add_argument("--no-pages", action="store_true")
    p.add_argument("--no-macros", action="store_true")
    a = p.parse_args()
    text, sizes = shorten(a.source, a.define, macros=not a.no_macros)
    if a.readable: text = build(a.define, a.source)
    size = len(text.encode())
    if size > (LIMIT if a.readable or a.no_macros else BUDGET): sys.exit(f"Error: {size} bytes, over the {LIMIT if a.readable or a.no_macros else BUDGET} limit")
    wasm, pages = (None, None) if a.no_pages else compiled(text)
    if pages and pages > MOST_PAGES: sys.exit(f"Error: starts with {pages} pages, over the limit of {MOST_PAGES}")
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(text)
    if not a.readable: print("  ".join(f"{n} {b}" for n, b in sizes.items()))
    print(f"{a.out}: {size} bytes, {LIMIT - size} left; " + (f"{wasm} bytes of WebAssembly, {pages} start pages" if pages else "start pages not checked"))
