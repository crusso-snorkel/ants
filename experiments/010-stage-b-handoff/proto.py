#!/usr/bin/env python3
"""Builds the whole prototype: a patched copy of the committed src/ (never changed on disk) with stage B put in.

  proto.py [-DNAME[=V]]... [--stage-a] [--no-fix]     writes build/010/program.cpp; --stage-a: only the committed solver
"""
import pathlib, re, sys
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parents[1]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests"), str(ROOT / "experiments/009-stage-b-protocol")]
import build
OUT = ROOT / "build/010"

def patch(s, fix=True, depot=True, compact=0):
    def swap(old, new, n=1):
        nonlocal s
        assert s.count(old) == n, (s.count(old), old); s = s.replace(old, new)
    if fix:  # the jam: remember which places are taken, also when they are out of sight (acks is idle while pushing)
        swap("if (takenBy(me.slot)) for (int r = 3; r >= 0; r--) {\nint i = me.fill >> (2 * r) & 3;\nif (!takenBy(i)) { me.slot = i; break; }\n}",
             "for (int i = 0; i < 4; i++) if (inView(me.cx + slot[i][0], me.cy + slot[i][1])) me.acks = takenBy(i) ? me.acks | 1 << i : me.acks & ~(1 << i);\n"
             "if (me.T > me.last && (me.T - me.last) % 12 == 0) me.acks |= 1 << me.slot;  // out of reach, whatever the reason: try another\n"
             "if ((me.acks & 15) == 15) me.acks = 0;\n"
             "if (me.acks >> me.slot & 1) for (int r = 3; r >= 0; r--) {\nint i = me.fill >> (2 * r) & 3;\nif (!(me.acks >> i & 1)) { me.slot = i; break; }\n}")
        swap("me.leg = me.pushed = me.begun = 0; me.legs = route.legs;", "me.leg = me.pushed = me.begun = me.acks = 0; me.legs = route.legs;")
    swap("inline Action giveUp() { me.abort = 1; return wait(); }\n", "inline Action giveUp() { me.abort = 1; return wait(); }\n#ifdef TRACE\nstatic int abortLine;\n#define giveUp() (abortLine = __LINE__, giveUp())\n#endif\n")
    if compact:  # number only the places that the crate can reach, row by row, so that ties fall as before. Uses dist and order, which fillOrder() needs only before and after.
        swap("constexpr int PLAN_STATES = 62400;", f"constexpr int PLAN_STATES = {compact};")
        swap("int wide = b.w * b.h, groups = PLAN_STATES / (wide * 4);\nif (!groups) return false;\nif (groups > STANDS) groups = STANDS;\nint per = groups * 4, n = wide * per;\n",
             "#ifdef SAME_GROUPS\nint groups = 62400 / (b.w * b.h * 4);\n#else\nint groups = PLAN_STATES / (reachable(s, cx, cy) * 4);\n#endif\nif (!groups) return false;\nif (groups > STANDS) groups = STANDS;\nint per = groups * 4, n = 0;\n")
        swap("inline bool planRoute(", """inline int reachable(const Shape &s, int cx, int cy) {
auto fit = [&](int x, int y) { if (!inside(x, y) || !inside(x + s.w - 1, y + s.h - 1)) return false; for (int i = 0; i < s.n; i++) if (solid[y + s.y[i]][x + s.x[i]]) return false; return true; };
return -1 - search(cx, cy, fit, nowhere);
}
inline bool planRoute(""")
        swap("auto id = [&](int x, int y, int stand) { return ((y - b.y) * b.w + x - b.x) * per + stand; };", "auto id = [&](int x, int y, int stand) { return dist[y][x] * per + stand; };")
        swap("static struct { int state, stand; } bans[MOST_BANS];", "static struct { int state, stand; } bans[MOST_BANS];")
        swap("int size = 0;\nfor (int i = 0; i < n; i++)", "int size = 0;\nn = reachable(s, cx, cy); if (n * per > PLAN_STATES) return false;\nn = 0;\nfor (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (seen[y][x]) { dist[y][x] = n; order[n++] = y * S + x; }\nn *= per;\nfor (int i = 0; i < n; i++)")
        swap("out.legs = 0; out.endX", "for (int i = 0; i * per < n; i++) m.where[i] = order[i];  // the rehearsals below search, but leave this end of scratch alone\nout.legs = 0; out.endX")
        swap("x = b.x + at / per % b.w, y = b.y + at / per / b.w;", "x = order[at / per] % S, y = order[at / per] / S;")
        swap("out.endX = b.x + goal / per % b.w; out.endY = b.y + goal / per / b.w;", "out.endX = order[goal / per] % S; out.endY = order[goal / per] / S;")
        swap("int x = b.x + chain[i] / per % b.w, y = b.y + chain[i] / per / b.w;", "int x = m.where[chain[i] / per] % S, y = m.where[chain[i] / per] / S;")
    if not depot: return s
    swap("HALT, LOST };", "HALT, LOST, DEPOT };")
    swap("int parks, park[IDS];", "int parks, park[IDS];\nint pack, packs, meet;")
    swap("io(p.parks, 5);\n", "int form = p.pack ? 31 : p.parks;\nio(form, 5);\nif (form == 31) { io(p.pack, 4); io(p.packs, 4); io(p.meet, 15); form = 0; }\np.parks = form;\n")
    part = lambda n: "\n".join(build.clean((HERE / n).read_text().splitlines(), []))
    swap("static State me;\n", part("part1.hpp") + "\nstatic State me;\ninline bool healthy();\ninline Action nextPack();\ninline Action goTo(int gx, int gy, int close = 0);\ninline Action toPack();\n")
    swap("fields(r, n.s);\n", "fields(r, n.s);\nnx[nears - 1] = Extra{};\nif (n.s.phase == DEPOT) extra(r, nx[nears - 1]);\n")
    swap("if (me.phase == EXPLORE) me.last = me.T;", "if (me.phase == EXPLORE || me.phase == DEPOT) me.last = me.T;")
    # A joint reset: the crates are back, and every ant is at its start, whose place in the frame it knows. Memory stays, so roles, pieces and packs must go.
    swap("if (me.errors) { me.sx = me.sy = MID;", "bool shared = me.phase == DEPOT || me.plan.pack || (me.phase == SPARE && !me.plan.crates);\ndrop = drop || shared;\nif (me.frame >= 32 || me.sx < 8) me.errors = 1;  // its start is not known in this frame\nif (me.errors) { me.sx = me.sy = MID;")
    swap("me.trail = me.present = me.acks = me.abort = 0;\nme.plan = Plan{};\n", "me.trail = me.present = me.acks = me.abort = 0;\nme.plan = Plan{};\nif (shared) { me.phase = DEPOT; ex = Extra{}; ex.role = me.frame ? 1 : HOME; ex.since = me.T; }\n")
    # Resets: every depot ant takes part from turn STALL_FROM on, in every window, unless it is or sees a healthy host.
    swap("bool stalled = me.phase == EXPLORE && me.plan.hash && !me.plan.go && me.T - me.last > 64;", "if (me.phase == DEPOT) return ex.role == CARRY ? ex.at == ex.legs : end >= STALL_FROM && !healthy();  // a healthy crew blocks what the bearers call\nbool stalled = me.phase == EXPLORE && me.plan.hash && !me.plan.go && me.T - me.last > (me.plan.pack ? 800 : 64);  // the others may have a long way to the depot")
    swap("constexpr int LONG_PRELUDE", "#ifndef STALL_FROM\n#define STALL_FROM 4096\n#endif\nconstexpr int LONG_PRELUDE")
    # finishMap() without its last part, for the host: it may not touch the host's own memory.
    swap("inline bool finishMap() {\n", "inline void fillGrid() {\n")
    swap("if (!keepMap()) return false;\nme.whole = 1;\n", "}\ninline bool finishMap() {\nfillGrid();\nif (!keepMap()) return false;\nme.whole = 1;\n")
    swap("if (o.phase != EXPLORE || o.frame != me.frame || o.epoch != me.epoch) continue;\nif (!p.hash && !o.plan.hash)",
         "if (o.phase == DEPOT && p.hash && o.plan.hash == p.hash && o.epoch == me.epoch) { me.acks |= o.acks; if (o.plan.go) p.go = o.plan.go; }\nif (o.phase != EXPLORE || o.frame != me.frame || o.epoch != me.epoch) continue;\nif (!p.hash && !o.plan.hash)")
    swap("(view[v][u] == Object::BlockA) != crateNow[y][x]", "((view[v][u] == Object::BlockA) != crateNow[y][x] && (!p.pack || floorAt(x, y)))")
    swap("if (me.leg || me.pushed) return on(me.slot)", "if (p.pack && !floorAt(me.x, me.y)) return toPack();\nif (me.leg || me.pushed) return on(me.slot)")
    swap("if (me.turn == p.crates) {\n", "if (me.turn == p.crates && p.pack < p.packs) return nextPack();\nif (me.turn == p.crates) {\n")
    swap("if (p.hash && host && !p.go", "if (p.hash && host && !p.pack && !p.go")
    swap("if (me.phase == EXPLORE && isMaze() && !me.plan.go) late", "if (me.plan.pack && !me.plan.go) for (int i = 0; i < nears; i++) if (near[i].s.phase == CREW && near[i].s.plan.hash == me.plan.hash) me.plan.go = me.T;  // missed the word\nif (me.phase == EXPLORE && isMaze() && !me.plan.go) late")
    # A lost ant that meets a depot ant can be told where it is.
    swap("me.phase = LOST; me.why = CONFLICT;\n", "me.phase = LOST; me.why = CONFLICT;\nfor (int i = 0; i < nears; i++) if (near[i].s.phase == DEPOT && near[i].s.epoch == me.epoch) { me.phase = DEPOT; me.why = NONE; relocate(); return finish(wait()); }\n")
    # On a pack's map the walls are not the real ones, so it does not tell where the view differs from the start.
    swap("if (me.phase != LOST && openMap()) {", "if (me.phase != LOST && !(me.plan.pack || (me.plan.parks && !me.plan.crates)) && openMap()) {")
    swap("if (spread) return wait();\nfor", "if (spread && !(me.plan.pack || (me.plan.parks && !me.plan.crates))) return wait();\nfor")
    # A parked ant still on its way, before a crate: it backs off, or four pushers wait behind that crate for it to go.
    swap("Action a = walkTo(parkX(me.slot), parkY(me.slot), startCrate,", "if (!p.crates) { Action b = yield(); if (me.act == WALK) return b; }\nAction a = walkTo(parkX(me.slot), parkY(me.slot), startCrate,")
    swap("inline Action spare() {", """inline Action yield() {
auto far = [&](int x, int y) { for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (view[v][u] == Object::BlockA) { int a = me.x + u - 2 - x, b = me.y + v - 2 - y; if (a < 4 && a > -4 && b < 4 && b > -4) return false; } return true; };
if (far(me.x, me.y)) return wait();
int at = search(me.x, me.y, [](int x, int y) { return floorAt(x, y) && !crateAt(x, y) && !antAt(x, y); }, far);
return at >= 0 ? walk(way[at / S][at % S]) : wait();
}
inline Action spare() {""")
    # Pushers with their pack come right up to the host, so that the ways in stay free.
    swap("if (me.present) return finish(agree());", "if (me.present) { Action a = agree(); if (me.phase == EXPLORE && me.plan.pack && !me.plan.go && openMap()) a = toPack(); return finish(a); }")
    # An ant whose way to its place is barred for good agrees every fourth turn. That is enough, for the crew and the parked ants always do.
    swap("if (me.phase == SPARE) return finish(parked() ? done()", "if (me.phase == SPARE) return finish(parked() || (!me.plan.crates && me.T > me.last + 400 && !(me.T & 3)) ? done()")
    swap("Action finish(Action action) {\n", part("part2.hpp") + "\n" + part("part3.hpp") + "\nAction finish(Action action) {\nif (me.phase == DEPOT) trimDepot();\n")
    swap("Writer w;\nfields(w, me);\n", "Writer w;\nfields(w, me);\nif (me.phase == DEPOT) extra(w, ex);\n")
    swap("fields(r, me);\nif (me.phase == HALT) return wait();\n", "fields(r, me);\nif (me.phase == DEPOT) extra(r, ex);\nif (me.phase == HALT) return wait();\n")
    # From the depot, which lies on the crew's way, places are looked for across that way: the crew is gone by then.
    swap("return open_[y][x] && !avoid[y][x]; }, nowhere);", "return open_[y][x] && (!avoid[y][x] || (x - from[0] <= across && from[0] - x <= across && y - from[1] <= across && from[1] - y <= across && across)); }, nowhere);")
    swap("static bool avoid[S][S], open_[S][S];", "static bool avoid[S][S], open_[S][S];\nstatic int across;")
    # The switch. By contact: any depot ant of this attempt. By storage: only when stage A would give up, and only on a maze.
    swap("compareFrames();\nif (windowTurn()) adopt = me.frame;", "if (me.phase == DEPOT) return finish(depot());\nif (!me.plan.hash && me.T > 1) for (int i = 0; i < nears; i++) if (near[i].s.phase == DEPOT && near[i].s.epoch == me.epoch) { enterDepot(); return finish(wait()); }\ncompareFrames();\nif (windowTurn()) adopt = me.frame;")
    swap("if (!fits) me.why = me.why ? me.why : MAP_FULL;", "if (!fits && isMaze() && (!me.why || me.why == MAP_FULL)) { enterDepot(); return finish(wait()); }\nif (!fits && !me.why && me.family <= SOLIDS && opened) { makeRoom(); fits = true; }\nif (!fits) me.why = me.why ? me.why : MAP_FULL;")
    return s

def program(defines=(), fix=True, depot=True, raw=False):
    s = "\n".join(build.clean(build.inline(ROOT / "src/main.cpp", set()), [d.partition("=")[0] for d in defines])) + "\n"
    if not raw: s = patch(s, fix, depot, next((int(d.split('=')[1]) for d in defines if d.startswith('COMPACT=')), 0))
    s = s.replace('#include <initializer_list>\n', '')
    return "#include <initializer_list>\n" + "".join(f"#define {d.replace('=', ' ')}\n" for d in defines) + s

if __name__ == "__main__":
    d = [a[2:] for a in sys.argv[1:] if a.startswith("-D")]
    OUT.mkdir(parents=True, exist_ok=True); s = program(d, "--no-fix" not in sys.argv, "--stage-a" not in sys.argv, "--stage-a" in sys.argv)
    (OUT / "program.cpp").write_text(s); print(len(s.encode()), "bytes")
