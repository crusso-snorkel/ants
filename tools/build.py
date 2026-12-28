#!/usr/bin/env python3
"""Turns src/main.cpp and its headers into build/program.cpp, the single upload file, made as short as it goes.

  tools/build.py [--out FILE] [--source DIR] [--define NAME[=VALUE]]... [--readable] [--no-macros] [--no-pages]

Prints the bytes of every module (measured, they add up to the total) and checks two limits: the size of the source, and
the memory pages that the program starts with, compiled by the kit's own compiler in a container that is removed again.
More than MOST_PAGES pages, or a program that does not compile, is an error and writes nothing.

The short form drops comments and spaces and renames everything that is not part of C++ or of ants.hpp. Two names may get
the same short name if they never occur in the same top-level declaration and are not both global. Frequent keywords get
short names, too, with #define lines; see ALIASES. So do runs of tokens that come again and again; see squeeze(). There the
preprocessor has to prove that it gets the same tokens back. Local variables lose their const, and get the letters that make
most runs the same; see fit(). In all forms constants and variables share a type, members of the state have a name of their own,
see direct(), and all but step() is in a namespace without a name. --readable keeps the names, and --no-macros leaves out the runs,
keeps const and does not choose letters again: the compiled program must be the same, byte by byte.
--define is for the failure tests in tests/check_solver.py; the default build has none, and TEST_ blocks are left out of it.
"""
import argparse, collections, functools, heapq, json, pathlib, re, string, subprocess, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
LIMIT, BUDGET, MOST_PAGES = 100_000, 100_000, 12    # the kit's; ours for mazes, Sokoban and Piano, to be raised for the next family. Beyond 16 pages the kit's engine leaves its fast path
LONGEST = 48                                       # tokens in one run that gets a name, see squeeze()
RARE = 40                                          # see counted()
NAMED, OFTEN = {}, 6                               # see direct()
LETTERS = 4                                        # of the names with one letter: for runs
CPP, IMAGE = ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "kit_ants_v0150-engine"
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_$][\w$]*|\.?\d(?:[\w.\']|(?<=[eEpP])[+-])*|\s+|<<=|>>=|\+\+|--|&&|\|\||->|::|[-+*/%&|^<>=!]=|<<|>>|.', re.S)
FIXED = set("""alignas alignof auto bool break case char class const constexpr continue default delete do double else enum explicit extern false float for friend goto if inline int long mutable namespace new nullptr
    operator private protected public return short signed sizeof static static_assert struct switch template this throw true typedef typename union unsigned using virtual void volatile while and or not xor bitor bitand
    compl asm register noexcept decltype std initializer_list main begin end size offsetof step player_id""".split())
API = set(re.findall(r"[A-Za-z_]\w*", re.sub(r"//.*", "", (CPP / "ants.hpp").read_text())))
WORD = re.compile(r"[A-Za-z_$][\w$]*$")
# Long words of C++ that the short form gives a short name with #define, if that saves bytes. The compiled program stays the same.
ALIASES = ("return", "unsigned char", "unsigned", "static", "const", "constexpr", "template", "struct", "bool", "auto", "int", "for", "const int")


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
    if "enum" in chunk[:1] or ["union", "{"] in (chunk[:2], chunk[1:3]): return {t for t in chunk if WORD.match(t)}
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
    return bool(a and ((re.match(r"[\w$]", b) and re.match(r"[\w$]", a)) or (a + b in ("++", "--", "+-", "-+", "&&", "||", "<<", ">>", "::", "//", "/*", "->", "<:", "%:", "<%")) or
                  (a in "+-*/%&|^<>=!" and b == "=") or (b in "'\"" and last in ("u", "U", "L", "R", "u8")) or (re.match(r"[\d.]", last) and b == ".") or (a == "." and re.match(r"[\d.]", b)) or (a == "-" and b == ">") or
                 (a in "'\"" and re.match(r"[\w$]", b))))       # or it would be a suffix of the literal

def joined(tokens):
    out, last = [], ""
    for t in tokens:
        if apart(last, t): out.append(" ")
        out.append(t); last = t
    return "".join(out)

def def_sep(body):                                 # C++17 needs no space after the macro name before non-'(' punctuation
    return "" if body and not re.match(r"[\w$(]", body[0]) else " "

def reparse(long_parts, table):
    """Exact DP optimal tiling of each part and macro body using the macro dictionary, followed by dead-macro pruning."""
    tmap = {n: list(r) for n, r in table}
    flat = {}
    def expand_one(n):
        if n in flat: return flat[n]
        out = []
        for t in tmap[n]:
            if t in tmap: out.extend(expand_one(t))
            else: out.append(t)
        flat[n] = tuple(out)
        return flat[n]
    for n, _ in table: expand_one(n)

    def tile_seq(seq, by_first, max_len=10**9):
        N = len(seq); INF = 10**9
        dp0 = [INF] * (N + 1); dp1 = [INF] * (N + 1)
        tok0 = [""] * (N + 1); tok1 = [""] * (N + 1)
        bt0 = [None] * (N + 1); bt1 = [None] * (N + 1)
        dp0[0] = 0
        for i in range(N):
            cands = [(1, seq[i])]
            t0 = seq[i]
            if t0 in by_first:
                for ft, nm in by_first[t0]:
                    L = len(ft)
                    if L < max_len and i + L <= N and tuple(seq[i:i + L]) == ft:
                        cands.append((L, nm))
            for st, dp_arr, tok_arr in ((0, dp0, tok0), (1, dp1, tok1)):
                base = dp_arr[i]
                if base >= INF: continue
                prev = tok_arr[i]
                for L, em in cands:
                    cost = base + len(em) + (1 if apart(prev, em) else 0)
                    nst = 1 if (em[-1].isalnum() or em[-1] in "_$") else 0
                    ndp = dp1 if nst else dp0
                    if cost < ndp[i + L]:
                        ndp[i + L] = cost
                        (tok1 if nst else tok0)[i + L] = em
                        (bt1 if nst else bt0)[i + L] = (i, st, em)
        st = 1 if dp1[N] < dp0[N] else 0
        out, pos = [], N
        while pos > 0:
            ppos, pst, em = (bt1 if st else bt0)[pos]
            out.append(em); pos, st = ppos, pst
        out.reverse()
        return out

    active = list(table)
    for _round in range(2):
        by_first = collections.defaultdict(list)
        for n, _ in active:
            ft = flat[n]
            if ft: by_first[ft[0]].append((ft, n))
        new_parts = [tile_seq(p, by_first) for p in long_parts]
        new_table = [(n, tile_seq(list(flat[n]), by_first, max_len=len(flat[n]))) for n, _ in active]
        while new_table:
            all_rows = new_parts + [r for _, r in new_table]
            best_worst, worst_i = 1, -1
            occs = collections.defaultdict(list)
            for ri, row in enumerate(all_rows):
                for ci, tok in enumerate(row):
                    if tok in flat: occs[tok].append((ri, ci))
            for idx, (n, r) in enumerate(new_table):
                r_str = joined(r)
                first, last, inner = r[0], r[-1], len(r_str)
                sav = -inner - len(n) - 9 - bool(def_sep(first))
                for ri, ci in occs[n]:
                    row = all_rows[ri]
                    a = row[ci - 1] if ci > 0 else ""
                    b = row[ci + 1] if ci + 1 < len(row) else ""
                    sav += inner - len(n) + (apart(a, first) - apart(a, n) if a else 0) + (apart(last, b) - apart(n, b) if b else 0)
                if sav < best_worst:
                    best_worst, worst_i = sav, idx
            if best_worst > 0: break
            dn, dr = new_table.pop(worst_i)
            del flat[dn]
            new_parts = [[x for t in p for x in (dr if t == dn else (t,))] for p in new_parts]
            new_table = [(n, [x for t in r for x in (dr if t == dn else (t,))]) for n, r in new_table]
        active = new_table
        if _round == 1:
            return new_parts, active
    return new_parts, active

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
        first, last, inner, at = word[run[0]], word[run[-1]], length(run), text.find(run); total = -inner - len(name) - 9 - bool(def_sep(first))
        while at >= 0:
            a, b = text[at - 1:at], text[at + len(run):at + len(run) + 1]
            a, b = word.get(a, ""), word.get(b, "")
            total += inner - len(name) + (apart(a, first) - apart(a, name) if a else 0) + (apart(last, b) - apart(name, b) if b else 0)
            at = text.find(run, at + len(run))
        return total
    def saving_of(text, c, run):                   # what this name saves as things are now
        first, last, inner, name, at = word[run[0]], word[run[-1]], length(run), word[c], text.find(c); total = -inner - len(name) - 9 - bool(def_sep(first))
        while at >= 0:
            a, b = word.get(text[at - 1:at], ""), word.get(text[at + 1:at + 2], "")
            total += inner - len(name) + (apart(a, first) - apart(a, name) if a else 0) + (apart(last, b) - apart(name, b) if b else 0)
            at = text.find(c, at + 1)
        return total
    pool = []                                      # (at most so many bytes, run). That number only falls when others are replaced
    def add(run, n):                               # n times, or fewer; each time it may also save the spaces around it
        if n > 1 and "\n" not in run and (most := n * length(run) - length(run) - 12) > 0: heapq.heappush(pool, (-most, run))
    for run, n in collections.Counter(text[i:i + n] for n in range(1, LONGEST + 1) for i in range(len(text) - n + 1)).items(): add(run, n)
    for name in list(letters) + list(names):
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
    pass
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

def counted(parts):                                # small numbers with a name: the number itself is no longer, and needs no declaration
    value, uses, out = {}, collections.Counter(t for _, c in parts for i, t in enumerate(c) if c[i - 1] != "::"), []
    small = lambda t, v: t.isupper() and (len(v) == 1 or (len(v) == 2 and uses[t] <= RARE))
    for m, c in parts:
        if c[0] == "enum" and uses[c[1]] == 1:
            rows = [r.split() for r in " ".join(c[c.index("{") + 1:c.index("}")]).split(" , ")]; rows = {r[0]: r[2] if len(r) == 3 else str(i) for i, r in enumerate(rows)}
            if all(v.isdigit() and (small(t, v) or "=" in c) for t, v in rows.items()):
                value.update({t: [v] for t, v in rows.items() if small(t, v)}); rest = {t: v for t, v in rows.items() if t not in value}
                if not rest: continue
                c = ["constexpr", "int", *[q for t, v in rest.items() for q in (",", t, "=", v)][1:], ";"]
        if c[:2] == ["constexpr", "int"] and "(" not in c[:4] and "{" not in c:
            rows, now, depth = [], [], 0
            for t in c[2:]:
                depth += (t in "([") - (t in ")]")
                if t in ",;" and not depth: rows.append(now); now = []
                else: now.append(t)
            keep = []
            for q in rows:
                if len(q) == 3 and q[1] == "=" and (q[2] in value or q[2].isdigit()) and small(q[0], "".join(value.get(q[2], [q[2]]))): value[q[0]] = value.get(q[2], [q[2]])
                else: keep += [","] + q
            if not keep: continue
            c = c[:2] + keep[1:] + [";"]
        out.append((m, c))
    return [(m, [q for i, t in enumerate(c) for q in (value[t] if t in value and c[i - 1] not in ("::", ".", "->") else [t])]) for m, c in out]

def gathered(parts):                               # constants that need nothing of what stands in between, and variables one after the other, share one type
    out, last = [], {}
    for m, c in parts:
        own = 2 if c[:2] == ["constexpr", "int"] else c[0] in ("int", "bool"); kind = tuple(c[:own])
        if own and c[-1] == ";" and "(" not in (c[:c.index("=")] if "=" in c else c):
            i = last.get(kind, -1)
            if i >= 0 and (i == len(out) - 1 if own == 1 else not set(c[own:]) & {t for _, d in out[i + 1:] for t in globals_of(d) - FIXED}):
                out[i] = out[i][0], out[i][1][:-1] + [","] + c[own:]; continue
            last[kind] = len(out)
        out.append((m, c))
    return out

def direct(parts):
    """The members of what is there only once get a name of their own, where that is shorter: a reference that the compiler sees through."""
    kinds, out = {}, []                            # {struct: {member: type}}
    for _, c in parts:
        if c[0] != "struct" and c[:2] != ["static", "struct"]: continue
        c = c[c.index("struct"):]
        if "{" not in c: continue
        own = kinds.setdefault(c[1], dict(kinds.get(c[3], {})) if c[2] == ":" else {}); depth = 0; now = []
        for t in c[c.index("{") + 1:]:
            depth += (t in "([{") - (t in ")]}")
            if depth < 0: break
            now.append(t)
            if t == ";" and not depth:
                if "(" not in now and WORD.match(now[0]) and now[0] not in ("static", "unsigned", "constexpr", "const"):
                    for i in range(1, len(now) - 1):
                        if now[i - 1] in (now[0], ",") and WORD.match(now[i]) and now[i + 1] in ",;": own[now[i]] = now[0]
                now = []
            elif t == "}" and not depth: now = []
    count = collections.Counter(tuple(c[i:i + 3]) for _, c in parts for i in range(len(c) - 2) if c[i + 1] == "." and c[i - 1] not in (".", "->", "::"))
    for m, c in parts:
        things = {t: kinds[c[0]] for t in sorted(globals_of(c)) if t != c[0] and c[c.index(t) + 1] in ",;"} if c[-1] == ";" and c[0] in kinds else {c[-2]: kinds[c[1]]} if c[0] == "struct" and WORD.match(c[-2]) and c[1] in kinds else {}
        out.append((m, [])); i = 0
        while i < len(c):
            if (*c[i:i + 3],) in NAMED and c[i - 1] not in (".", "->", "::"): out[-1][1].append(NAMED[(*c[i:i + 3],)]); i += 3
            else: out[-1][1].append(c[i]); i += 1
        for t, own in things.items():
            kind = collections.defaultdict(list)
            for x, k in own.items():
                if count[t, ".", x] >= OFTEN: NAMED[t, ".", x] = f"{t}_{x}"; kind[k].append(x)
            for k, xs in kind.items(): out.append((m, [k] + [q for x in xs for q in (",", "&", f"{t}_{x}", "=", t, ".", x)][1:] + [";"]))
    return out

BASIC = {"int", "bool", "char", "auto", "unsigned", "short", "long"}
def scopes(c, types):
    """The scopes of a function: [first token, last one, the scope that it is the body of, or itself], and what is declared right in each: {(scope, name): token}. What is overlooked here
    does no harm: then a name counts for the next scope around it."""
    pair, stack = {}, []
    for i, t in enumerate(c):
        if t in "([{": stack.append(i)
        elif t in ")]}": pair[stack.pop()] = i
    def end(i):                                    # the last token of the statement that begins here
        if c[i] == "{": return pair[i]
        if c[i] in ("if", "for", "while", "switch"):
            j = i + 1 + (c[i + 1] == "constexpr"); j = end(pair[j] + 1)
            return end(j + 2) if c[i] == "if" and c[j + 1] == "else" else j
        if c[i] == "do": i = end(i + 1) + 1
        while c[i] != ";": i = pair.get(i, i) + 1
        return i
    found = [[0, len(c) - 1, 0]]
    for i, t in enumerate(c):
        if t in ("if", "for", "while", "switch") and c[i - 1] != "}" * (t == "while" and any(c[j] == "do" and end(j + 1) == i - 1 for j in range(i))): found.append([i, end(i), None])
        elif t == "(" and c[i - 1] == "]" and c[pair[i] + 1] in ("{", "mutable", "->"): found.append([i, pair[c.index("{", pair[i])], None])
        elif t == "{": found.append([i, pair[i], None])
    found.sort(key=lambda s: (s[0], -s[1])); inner = [0] * len(c)
    for k, (a, b, _) in enumerate(found):
        if found[k][2] is None: up = inner[a]; found[k][2] = found[up][2] if c[a] == "{" and found[up][1] == b or c[a] == "{" and up and c[found[up][0]] == "if" and c[a - 1] in (")", "else") else k
        inner[a:b + 1] = [k] * (b + 1 - a)
    where = {}
    def note(i):
        if WORD.match(c[i]): where.setdefault((inner[i], c[i]), i)
    for i, t in enumerate(c):
        if t not in types or c[i - 1] in (".", "->", "::", "struct"): continue
        j = i + 1
        while c[j] in ("&", "*", "const") or c[j] in types: j += 1
        if c[j] == "[" and t == "auto":
            for k in range(j + 1, pair[j]): note(k)
        if not WORD.match(c[j]) or c[j + 1] not in ("=", ";", ",", ")", ":", "[", "{", "("): continue
        note(j); up = max((a for a in pair if a < i <= pair[a]), default=-1)
        if up < 0 or (c[up] == "(" and c[up - 1] not in ("for", "if", "while", "switch")) or c[up] == "[": continue
        while j < len(c) and c[j] not in (";", ":", ")", "}"):  # and what else is declared with it
            j = pair.get(j, j) + 1
            if c[j] == "," and c[j + 1] in ("&", "*"): j += 1
            if c[j - (c[j] in ("&", "*"))] == ",": note(j + 1)
    return found, inner, where

def statements(c, i, stop):                        # [first, last] of the simple statements from i on, or None if there is anything else
    found, first, depth = [], i, 0
    while i < stop:
        depth += (c[i] in "([{") - (c[i] in ")]}")
        if c[i] == ";":
            if depth: return None                  # a lambda, or the head of a loop
            found.append((first, i)); first = i + 1
        i += 1
    return found if first == stop else None

def past(c, i):                                    # where the statement that begins here ends, and the next one begins
    depth = 0
    if c[i] in ("if", "for", "while"):
        i += 1 + (c[i + 1] == "constexpr")
        while True:
            depth += (c[i] == "(") - (c[i] == ")"); i += 1
            if not depth: break
        i = past(c, i)
        return past(c, i + 1) if c[i] == "else" else i
    block = c[i] == "{"
    while True:
        depth += (c[i] in "([{") - (c[i] in ")]}"); i += 1
        if not depth and c[i - 1] == "};"[not block]: return i

BINDS = {"*": 10, "/": 10, "%": 10, "+": 9, "-": 9, "<<": 8, ">>": 8, "<": 7, ">": 7, "<=": 7, ">=": 7, "==": 6, "!=": 6, "&": 5, "^": 4, "|": 3, "&&": 2, "||": 1}
SETS = ("=", "+=", "-=", "|=", "&=", "^=", "*=", "<<=", ">>=", "return", "(", "[", ";", ",", "?", ":", "{")

def unbracketed(c):
    """(a && b) || c without the brackets, wherever the operators bind that way without them, and if (a) return b; return d; as return a ? b : d;"""
    out, i = list(c), 1
    while i < len(out):
        left = out[i - 1]
        if out[i] == "(" and (left in BINDS or left in SETS) and not (left in "-&*+" and (out[i - 2] in BINDS or out[i - 2] in SETS)):
            j, depth, inside = i, 0, []
            while True:
                depth += (out[j] in "([{") - (out[j] in ")]}")
                if not depth: break
                if depth == 1 and j > i:
                    if out[j] in SETS[:9] + ("?", ",", ";", "{"): inside.append(-1)
                    elif out[j] in BINDS and out[j - 1] not in BINDS and out[j - 1] != "(": inside.append(BINDS[out[j]])
                j += 1
            right = out[j + 1]
            if inside and min(inside) > BINDS.get(left, 0) and min(inside) >= BINDS.get(right, 0) and (right in BINDS or right in (")", "]", "}", ";", ",", "?", ":")) and out[j - 1] != "*":
                del out[j], out[i]; continue
        i += 1
    i = 1
    while i < len(out):
        if out[i] == "if" and out[i + 1] == "(" and out[i - 1] in ";{}":
            j, depth = i + 1, 0
            while True:
                depth += (out[j] in "([{") - (out[j] in ")]}")
                if not depth: break
                j += 1
            head = out[i + 2:j]
            if out[j + 1] == "return" and not (set(SETS[:9]) | {";", ","}) & set(head):
                a = past(out, j + 1); b = past(out, a) if out[a] == "return" else 0
                one, two = out[j + 2:a - 1], out[a + 1:b - 1]
                if b and one and two and one[0] != "{" and two[0] != "{" and not {",", "?"} & set(one[:1]) and "[" not in one[:1] + two[:1] and not any(q in (",", "=") and not one[:k].count("(") - one[:k].count(")") for k, q in enumerate(one)) and not any(q == "," and not sum((z in "([{") - (z in ")]}") for z in two[:k]) for k, q in enumerate(two)):
                    cond = ["("] + head + [")"] if any(q == "?" and not sum((z in "([{") - (z in ")]}") for z in head[:k]) for k, q in enumerate(head)) else head
                    out[i:b] = ["return"] + cond + ["?"] + one + [":"] + two + [";"]
        i += 1
    return out

def unequal(c):
    """a != b as a ^ b where it only matters if that is zero: beside && or ||, or alone after if. a >= 5 as a > 4, a == 0 as !a, and a = 0; b = 0; as a = b = 0;"""
    out, i = list(c), 0
    for i in range(len(out) - 2, 0, -1):
        n, after = out[i + 1], out[i + 2:i + 3]
        if out[i] in (">=", "<=") and re.fullmatch(r"[1-9]\d*", n) and after and after[0] in (")", "&&", "||", ";", "?", ",", ":", "]") and len(m := str(int(n) + (1 if out[i] == "<=" else -1))) <= len(n): out[i:i + 2] = [out[i][0], m]
        elif out[i] == "==" and n == "0" and after and after[0] in (")", "&&", "||", ";", "?", ",", ":", "]"):
            a, depth = i - 1, 0                    # a name, with whatever is in brackets behind it
            while True:
                while out[a] in ")]":
                    while True:
                        depth += (out[a] in ")]") - (out[a] in "(["); a -= 1
                        if not depth: break
                if out[a - 1] not in (".", "->"): break
                a -= 2
            if WORD.match(out[a]) and out[a - 1] in ("(", "&&", "||", ",", "=", "return", ";", "?"): out[a:i + 2] = ["!"] + out[a:i]
    def subs(s):
        d, r = 0, set()
        for t in s:
            if t == "[": d += 1
            elif t == "]": d -= 1
            elif d > 0 and WORD.match(t): r.add(t)
        return r
    again = True
    while again:
        again, first, last, prev = False, 1, None, None  # last: where such a statement ends
        for i in range(1, len(out)):
            if out[i] in ";{}":
                own = out[first:i]
                zero = out[i] == ";" and len(own) > 2 and own[-2] == "=" and own[-1] in ("0", "1", "true", "false") and WORD.match(own[0]) and own[0] not in FIXED and own[1] in (".", "[", "=") and not {",", "(", "->", "++", "--"} & set(own)
                if zero and last == first - 1 and out[last - 1] == own[-1] and own.count("=") == 1:
                    pw = {prev[0]} | {prev[k + 1] for k, t in enumerate(prev[:-2]) if t == "="}
                    if not (pw & subs(own) or {own[0]} & subs(prev)):
                        del out[last - 1:last + 1]; again = True; break
                last, prev = (i, own) if zero else (None, None); first = i + 1
    ends, weak = {"&&", "||"}, set("=<>&|^?:,!;{}") | {"==", "!=", "<=", ">=", "<<", ">>", "+=", "-=", "|=", "&=", "^=", "return", "true", "false"}
    for i in range(len(out) - 2, 0, -1):
        if out[i] != "!=": continue
        a, depth = i - 1, 0                        # the left side begins after a
        while a >= 0:
            depth += (out[a] in ")]") - (out[a] in "([")
            if depth < 0 or not depth and (out[a] in weak or out[a] in ends): break
            a -= 1
        b, depth = i + 1, 0
        while True:
            if not depth and (out[b] in weak or out[b] in ends or out[b] in ")+-%*/"): break
            depth += (out[b] in "([") - (out[b] in ")]"); b += 1
        if out[b] not in ends and out[b] != ")": continue
        alone = out[a] == "(" and out[a - 1] == "if" and out[b] == ")"
        if not (alone or out[b] in ends or out[a] in ends) or not (out[a] in ends or out[a] == "(") or "::" in out[a:b] or a == i - 1: continue
        if out[a] == "(" and out[b] not in ends and not alone: continue
        if out[b] == ")" and out[a] not in ends and not alone: continue
        out[i:i + 1 + (out[b - 1] == "0" and b == i + 2)] = ["^"][out[b - 1] == "0" and b == i + 2:]
    return out

def unbraced(c, types):
    """{a; b;} after if, for, while or else as a, b; Declarations of the same type, one after the other, as one. All that compiles to the same."""
    starts = types | {"if", "for", "while", "do", "switch", "break", "continue", "goto", "case", "default", "return", "static", "auto", "const", "constexpr", "struct", "using", "typedef", "const int"}
    out, opened, i = list(c), [], 0
    while i < len(out):
        if out[i] == "{": opened.append(i)
        elif out[i] == "}" and opened:
            o = opened.pop(); j = o - 1
            if o and out[j] == ")":
                depth = 1
                while depth: j -= 1; depth += (out[j] == ")") - (out[j] == "(")
                j -= 1
                if out[j] == "constexpr": j -= 1
            body = statements(out, o + 1, i) if o and out[j] in ("if", "for", "while", "else") else None
            if body:
                if all(a < b and out[a] not in starts and not (WORD.match(out[a]) and WORD.match(out[a + 1])) for a, b in body):
                    new = []
                    for a, b in body: new += out[a:b] + [","]
                    new[-1] = ";"
                    out[o:i + 1] = new; i = o + len(new); continue
            # a block with one statement in it, if no else can get to the wrong if
            if o and out[j] in ("if", "for", "while", "else") and out[o + 1] in ("if", "for", "while") and past(out, o + 1) == i and (out[i + 1] != "else" or "if" not in out[o:i]):
                del out[i], out[o]; i -= 1; continue
        i += 1
    i = depth = 0
    last = None                                    # (type, where its statement ends)
    while i < len(out):
        depth += (out[i] in "([") - (out[i] in ")]")
        if i and not depth and out[i] in types - {"auto"} and out[i - 1] in ";{}" and (WORD.match(out[i + 1]) or out[i + 1] == "*") and (out[i + 2] in "=;,[" or out[i + 1] == "*"):
            j, inside = i, 0
            while out[j] != ";" or inside: inside += (out[j] in "([{") - (out[j] in ")]}"); j += 1
            kind = out[i]
            if last == (kind, i): out[i - 1:i + 1] = [","]; j -= 1
            last = (kind, j + 1); i = j + 1; continue
        i += 1
    return out

def plain_bools(c, back):
    """true and false as 1 and 0, which compile to the same. Only a lambda that returns something else, too, has to know that they are bool.
    So no two functions of the same name may differ by a bool where the other one has an int."""
    inner, stack, mixed, spots, first = [], [-1], set(), set(), 0  # the lambda that each token is in
    for i, t in enumerate(c):
        if t == "}" and len(stack) > 1: stack.pop()
        inner.append(stack[-1])
        if t == "{":
            j = i - 1
            if c[j] == ")":
                depth = 1
                while depth: j -= 1; depth += (c[j] == ")") - (c[j] == "(")
                j -= 1
            stack.append(i if c[j] == "]" else stack[-1])
        if t in ";{}":
            if t == ";" and back in c[first:i - 1]:
                if c[i - 1] in ("true", "false") and c[i - 2] in (back, ","): spots.add(i - 1)
                else: mixed.add(stack[-1])
            first = i + 1
    return [u for i, t in enumerate(c) for u in ((("!", "10"[t == "true"]) if i in spots and inner[i] in mixed - {-1} else ("01"[t == "true"],)) if t in ("true", "false") else (t,))]

def fit(parts, rows, fixed, letters):
    """Chooses the single letters of local names again, scope by scope, so that more runs of tokens are the same as in other functions. rows: the short names so far, and then the new ones."""
    types = BASIC | {c[i + 1] for _, c in parts for i, t in enumerate(c[:-1]) if t in ("struct", "enum") and WORD.match(c[i + 1])}
    ids, sizes = {}, (3, 4, 5, 7, 9)
    code = lambda t: ids.setdefault(t, chr(0x4E00 + len(ids)))
    text = ["".join(map(code, r)) for r in rows]; letters = [code(f) for f in letters]; long_ = {c for t, c in ids.items() if len(t) > 1}
    grams = lambda r: [r[i:i + n] for n in sizes for i in range(len(r) - n + 1)]
    seen = collections.Counter(g for r in text for g in grams(r)); worth = (0, .1, 1, 2, 3, 4, 5, 6, 7)
    jobs = []
    for i, (_, c) in enumerate(parts):
        if c[-1] != "}" or {"struct", "union", "enum"} & set(c): continue
        found, inner, where = scopes(c, types); names = collections.defaultdict(list); parent = lambda k: inner[found[k][0] - 1] if k else -1
        # A parameter or local can share its original spelling with a global.
        # Reassign only uses bound to a declaration here. Scope zero also
        # contains the function name, which must keep its global spelling.
        params = c.index("(")
        for j, t in enumerate(c):
            if not WORD.match(t): continue
            if t in fixed or t.startswith("__") or c[j - 1] in (".", "->", "::"): names[t, -1].append(j); continue
            k = inner[j]
            while k and where.get((k, t), len(c)) > j: k = parent(k)
            if not k and where.get((0, t), -1) <= params: k = -1
            names[t, k].append(j)
        jobs.append((i, [(at, k >= 0, *found[found[k][2] if k >= 0 else 0][:2]) for (_, k), at in names.items()]))
    for i, own in sorted(jobs * 5, key=lambda j: len(rows[j[0]])):
        r = list(text[i]); seen.subtract(grams(text[i])); own.sort(key=lambda o: -len(o[0]))
        def clash(o, f, but=None):                 # who has this letter where it would be in the way
            return [u for u in own if u is not o and u is not but and r[u[0][0]] == f and (any(o[2] <= j <= o[3] for j in u[0]) or (u[1] and any(u[2] <= j <= u[3] for j in o[0])))]
        def score(spots):
            row, v = "".join(r), 0
            for n in sizes:
                done = -1
                for p in spots:
                    last = min(p, len(row) - n)
                    for q in range(max(p - n, done, -1) + 1, last + 1): v += worth[min(seen[row[q:q + n]], len(worth) - 1)]
                    done = max(done, last)
            return 2 * v
        for o in own:
            if not o[1]: continue
            a = r[o[0][0]]; best, most = None, 0
            for f in letters:
                if f == a: continue
                others = clash(o, f)
                if len(others) > 1 or (others and (not others[0][1] or (a in long_ and len(others[0][0]) >= len(o[0])))): continue
                u = others[0] if others else None
                if u and clash(u, a, o): continue
                spots = sorted(o[0] + u[0]) if u else o[0]; was = score(spots)
                for j in o[0]: r[j] = f
                for j in u[0] if u else (): r[j] = a
                gain = score(spots) - was + (4 * (len(o[0]) - (len(u[0]) if u else 0)) if a in long_ else 0)
                for j in o[0]: r[j] = a
                for j in u[0] if u else (): r[j] = f
                if gain > most: best, most = (f, u), gain
            if best:
                for j in o[0]: r[j] = best[0]
                for j in best[1][0] if best[1] else (): r[j] = a
        text[i] = "".join(r); seen.update(grams(text[i]))
    back = {c: t for t, c in ids.items()}
    for r, t in zip(rows, text): r[:] = [back[c] for c in t]

def shorten(source=ROOT / "src", defines=(), macros=True, readable=False):       # the short program, and {module: bytes}. shorten.names: what became of every name
    text = "".join(f"#define {d.partition('=')[0]} {d.partition('=')[2] or 1}\n" for d in defines); names = [d.partition("=")[0] for d in defines]
    for name, lines in modules(source): text += f"struct Module_{name};\n" + "\n".join(clean([l for l in lines if not l.startswith("#include")], names)) + "\n"
    text = subprocess.run(["clang++", "-E", "-P", "-x", "c++", "-"], input=text, text=True, capture_output=True, check=True).stdout
    module, parts = "", []
    for c in chunks([t for t in TOKEN.findall(text) if not t.isspace()]):
        if c[0] == "struct" and c[1].startswith("Module_"): module = c[1][7:]; continue
        # One translation unit: the word does nothing, except before a static member of a struct. All but step() gets into a namespace without a name, where static says nothing.
        while "static_assert" in c:                # the tests compile the sources, and that is where these count
            i = c.index("static_assert"); del c[i:c.index(";", i) + 1]
        if not c: continue
        c = [t for i, t in enumerate(c) if t != "inline" or c[i + 1:i + 2] == ["static"] or c[i - 1:i] == ["static"]]
        parts.append((module, c[c[0] == "static":]))
    NAMED.clear()
    parts = direct(gathered(counted(parts)))
    for _, c in parts if macros else ():           # const says nothing to the compiler about a local variable that it cannot see for itself. Without it more runs are the same
        depth = 0
        for i in range(len(c) - 1, -1, -1):
            depth += (c[i] == "}") - (c[i] == "{")
            if (depth or c[-1] == "}") and c[0] != "struct" and c[i] == "const" and c[i - 1] != "static" and WORD.match(c[i + 1]) and WORD.match(c[i + 2]): del c[i]
    if not readable:                               # from here on a keyword with an alias is a name like any other
        for _, c in parts:
            for i in range(len(c) - 2, -1, -1):
                if f"{c[i]} {c[i + 1]}" in ALIASES: c[i:i + 2] = [f"{c[i]} {c[i + 1]}"]
        types = BASIC | {"unsigned char"} | {c[i + 1] for _, c in parts for i, t in enumerate(c[:-1]) if t in ("struct", "enum") and WORD.match(c[i + 1])}
        parts = [(m, c if {"struct", "union", "enum"} & set(c) or c[-1] != "}" else unequal(unbracketed(unbraced(c, types)))) for m, c in parts]
        seen = collections.Counter(t for _, c in parts for t in c)
        aliases = {t for t in ALIASES if seen[t] * (len(t) - 2) > len(t) + 12}
    else: aliases = set()
    kept = (FIXED | API) - set(aliases)
    count, where, world = collections.Counter(), collections.defaultdict(set), set()
    struct_at, inherits = {}, []
    for i, (_, c) in enumerate(parts):
        if c[0] == "struct" and "{" in c:
            struct_at[c[1]] = i
            if len(c) > 3 and c[2] == ":": inherits.append((i, c[3]))
    for i, (_, c) in enumerate(parts):
        for j, t in enumerate(c):
            if t in aliases or (WORD.match(t) and t not in kept and not t.startswith("__")):
                count[t] += 1
                if j == 0 or c[j - 1] not in (".", "->"): where[t].add(i)
        world |= globals_of(c)
    for child_i, base_name in inherits:
        base_i = struct_at.get(base_name)
        if base_i is not None:
            for t, s_set in where.items():
                if base_i in s_set: s_set.add(child_i)
    world |= aliases
    for t in aliases: where[t] = set(range(len(parts)))  # a macro holds everywhere, so no local name may be the same
    single = {t for t in FIXED | {t for _, c in parts for t in c if t in API} if len(t) == 1}
    fresh = [a for a in string.ascii_letters if a not in single]
    letters = [fresh.pop() for _ in range(LETTERS * macros)]
    fresh += "_$"                                  # clang takes a dollar for a letter, too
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
    short = [[new.get(t, t) for t in c] for _, c in parts]
    if macros: fit(parts, short, kept | aliases, [f for f in fresh if len(f) == 1 and f not in {new[t] for t in aliases}])
    if readable: short = [[t for t in c] for _, c in parts]
    last = next(i for i, (_, c) in enumerate(parts) if c[-1] == "}" and "step" in c[:c.index("{")]); short[last].insert(0, "}"); short[0][:0] = ["namespace", "{"]
    if readable: return s + re.sub(r"(?<=[;{}]) ", "\n", " ".join(t for c in short for t in c).replace(". *", ".*")) + "\n", {}
    short = [plain_bools(c, new.get("return", "return")) for c in short]
    whole = s + "".join(map(joined, short)) + "\n"  # without the #define lines: nothing in the sources may bring a directive here
    bare = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', "''", whole.split("\n", 1)[1])
    assert "/*" not in bare and "//" not in bare and "#" not in bare
    lines = [f"#define {new[t]} {t}\n" for t in ALIASES if t in aliases]
    assert all(re.fullmatch(r"#define [\w$]{1,2} [a-z]+( [a-z]+)?\n", l) for l in lines)
    if macros:
        used = {t for c in short for t in c} | kept | set(users)
        names, long_form = [f for f in fresh if f not in used], short
        short, table = squeeze(short, names, letters)
        trade = ranked(short + [[l.split()[1]] for l in lines], table, new, {n for n, _ in table}); traded = lambda p: [trade.get(t, t) for t in p]
        short, table, new, long_form = [traded(p) for p in short], [(trade.get(n, n), traded(r)) for n, r in table], {t: trade.get(f, f) for t, f in new.items()}, [traded(p) for p in long_form]
        short, table = reparse(long_form, table)
        lines = [f"#define {new[t]} {t}\n" for t in ALIASES if t in aliases]
        trade = ranked(short + [[l.split()[1]] for l in lines], table, new, {n for n, _ in table}); traded = lambda p: [trade.get(t, t) for t in p]
        short, table, new, long_form = [traded(p) for p in short], [(trade.get(n, n), traded(r)) for n, r in table], {t: trade.get(f, f) for t, f in new.items()}, [traded(p) for p in long_form]
        lines = [f"#define {new[t]} {t}\n" for t in ALIASES if t in aliases]
        plain = s + "".join(lines) + "".join(map(joined, long_form)) + "\n"
        lines += [f"#define {n}{def_sep(r)}{r}\n" for n, run in table for r in (joined(run),)]
        assert len({re.match(r"#define ([\w$]+)", l).group(1) for l in lines}) == len(lines) and not any("#" in l[1:] or "\\" in l for l in lines)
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
    text, sizes = shorten(a.source, a.define, not (a.no_macros or a.readable), a.readable)
    size = len(text.encode())
    if size > BUDGET and not (a.readable or a.no_macros): sys.exit(f"Error: {size} bytes, over the {BUDGET} limit")  # the other forms are only there to be compared
    wasm, pages = (None, None) if a.no_pages else compiled(text)
    if pages and pages > MOST_PAGES: sys.exit(f"Error: starts with {pages} pages, over the limit of {MOST_PAGES}")
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(text)
    if not a.readable: print("  ".join(f"{n} {b}" for n, b in sizes.items()))
    print(f"{a.out}: {size} bytes, {LIMIT - size} left; " + (f"{wasm} bytes of WebAssembly, {pages} start pages" if pages else "start pages not checked"))
