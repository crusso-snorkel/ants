// Sokoban: which crates and goals there are, and the search for the pushes that bring all of them home.
#pragma once
#include "packs.hpp"

static int startX[MAX_CRATES], startY[MAX_CRATES],  // where the crates stand when a search begins
    kind[MAX_CRATES], goalX[MAX_CRATES], goalY[MAX_CRATES],  // the first crate of the same shape; the goal of this shape
    group[MAX_CRATES],                             // the crates that have to be moved together with this one, as bits. 0: not known yet
    wanted,                                        // if not 0: one of these at home is enough, and the others only have to have a way there
    lap, stuck[64],                                // the round at hand, see nextStep(); who was left where each of the last rounds first got stuck
    total, tries,                                  // for all searches together: how many more states, and steps
    budget, heapUsed, heapSize, reserved;  // reserved: so much at the front stays, see parsePacking(); how many more states to look at; bytes

// ---- What is a crate? ----
// Crates that touch look like one, and nobody may have seen all of their tiles. Goals show what shapes there are. So all crate tiles
// are cut into forms: squares of 4 x 4, patches of goals, patches of crate; and what is left over is a crate of its own shape. A form
// may lie on tiles never seen, but there is at most one for every four in sight. A way to cut counts if the goals can be cut into the
// same crates.
constexpr int HIDDEN = 16, LEFT = 32, SMALLEST = 8;  // marks on the grid, only while Sokoban plans: a crate tile never seen; left over
static_assert(sizeof scratch == sizeof(Search));  // no page more for the forms
static int looks, cuts, pads;                     // how many more ways to look at, and to cut goals; marks that count as goals
inline Parts &parts() { return scratch.parts; }   // no map is coded and nothing is searched meanwhile

inline void addForms(int from) {                  // the shapes from this one on, if they are new
  for (int c = from; c < crates; c++) {
    bool fresh = shapes[c].n >= SMALLEST && forms < MOST_FORMS;
    for (int f : upTo{forms}) fresh &= !sameShape(parts().form[f], shapes[c]);
    if (fresh) parts().form[forms++] = shapes[c];
  }
}
// Cuts all goal tiles into the shapes of the crates: some crate not in used must begin at the first tile that is left. A goal under
// a crate tile that nobody has seen is not known either. After a reset another crate comes first.
inline bool cutGoals(int used) {
  int at = 0, failed = 0, a, y;                    // failed: kinds
  while (at < S * S && (a = at % S, y = at / S, !(grid[y][a] & GOAL) || goalTaken[y][a])) at++;
  if (at == S * S || cuts-- < 0) return used == (1 << crates) - 1 && at == S * S;
  for (int j : upTo{crates}) {
    const int c = (j + me.epoch) % crates;
    Shape &s = shapes[c];
    if (used >> c & 1 || failed >> kind[c] & 1) continue;
    for (int k : upTo{s.n}) {                     // which of its tiles lies here: the first, or one behind others that are hidden
      const int x = a - s.x[k], z = y - s.y[k];
      bool good = holds({x, z, s.w, s.h}) && !hits(goalTaken, c, x, z);
      for (int i = 0; good && i < s.n; i++) { const int t = grid[z + s.y[i]][x + s.x[i]]; good = (t ? t : PIN) & pads; }
      if (!good) continue;
      stamp(goalTaken, c, x, z, true);
      goalX[c] = x; goalY[c] = z;
      if (cutGoals(used | 1 << c)) return true;
      stamp(goalTaken, c, x, z, false);
    }
    failed |= 1 << kind[c];
  }
  return false;
}
// Crates that nobody has seen whole may hide goals, but only where the goals in sight cannot be cut without them.
// guess: PIN, if nothing else is left to try. Then goals may also lie where nobody has ever seen anything, such as in a gap between two crates.
inline bool findHomes(int guess = 0) {
  for (int marks : {0, +HIDDEN}) {
    pads = GOAL | marks | guess; cuts = 2000;
    wipe(goalTaken);
    if (cutGoals(0)) {
      each([](int x, int y) { if (goalTaken[y][x] && !grid[y][x]) grid[y][x] = FLOOR | GOAL; });
      return true;
    }
  }
  return false;
}
// After a reset that kept the goals nobody looks at them again, for they are on the map already. So a crate may stand on any of them, even
// where only a corner of it is in sight. The goals still have to fit all crates, and that rules out what is wrong.
inline bool unseen(int x, int y) { return me.epoch & 1 && grid[y][x] == (FLOOR | GOAL); }
// Goes through the crate tiles from number at on, in reading order. Each is the first in sight of a form, or left over: then it belongs
// to a crate of its own shape, and there may be so many of those. most: crates in all. match: do the goals have to fit?
inline void show(unsigned char &t) { if (t & HIDDEN) t = t & GOAL ? FLOOR | GOAL : 0; }  // takes the mark back
inline bool split(int at, int most, int own, bool match) {
  for (; at < S * S; at++) {
    const int x = at % S, y = at / S;
    if (!startCrate(x, y) || open_[y][x]) continue;
    if (crates < most) for (int f : upTo{forms}) {
      Shape &q = parts().form[(f + me.epoch) % forms];  // after a reset another one comes first
      for (int i : upTo{q.n}) {
        const int a = x - q.x[i], b = y - q.y[i];
        int sight = holds({a, b, q.w, q.h}) ? 0 : -REACH * REACH;
        for (int j = 0; sight >= 0 && j < q.n; j++) if (const int u = a + q.x[j], v = b + q.y[j]; open_[v][u]) sight = -1; else if (grid[v][u] && !unseen(u, v)) sight = startCrate(u, v) && v * S + u >= at ? sight + 1 : -1;
        if (sight < (match ? 4 : 1) || (own && sight == q.n && q.n == parts().size[y][x])) continue;  // a whole patch: the same as left over
        shapes[crates] = q; homeX[crates] = a; homeY[crates] = b;
        stamp(open_, crates++, a, b, true);
        if (split(at + 1, most, own, match)) return true;
        stamp(open_, --crates, a, b, false);
        if (looks < 0) return false;
      }
    }
    if (!own) { looks--; return false; }
  }
  if (looks-- < 0) return false;
  const int had = crates;
  each([](int x, int y) { auto &t = grid[y][x]; if (open_[y][x]) t = t & CRATE ? t : t | FLOOR | CRATE | HIDDEN; else if (t & CRATE) t |= LEFT; });
  bool good = findCrates(me.box, LEFT, had) && crates <= most && crates - had <= own;
  if (good) {
    for (int c : upTo{crates}) for (kind[c] = 0; !sameShape(shapes[kind[c]], shapes[c]);) kind[c]++;
    good = !match || findHomes();
  }
  each([&](int x, int y) { auto &t = grid[y][x]; t &= ~LEFT; if (!good) show(t); });
  if (!good) crates = had;
  return good;
}
// Two crates that touch, with goals that touch as well. Every tile of one patch moves by one of two steps onto a tile of the other. If the
// patches have one size, it is certain which: in reading order, the first of two tiles that could cover a third has to. If the
// other one is larger, all that could go either way go the same way. The two halves are new forms.
inline bool inPieces(unsigned char (&who)[REACH][REACH], Shape &q, int bias) {  // both halves, marked bias and bias + 1, are in one piece
  bool ok = true;
  for (int half : upTo{2}) {
    for (int i : upTo{q.n}) if (who[q.y[i]][q.x[i]] == half + bias) grid[EDGE + q.y[i]][EDGE + q.x[i]] ^= LEFT;
    ok = findCrates({EDGE, EDGE, REACH, REACH}, LEFT, half) && crates == half + 1 && ok;
    for (int i : upTo{q.n}) if (who[q.y[i]][q.x[i]] == half + bias) grid[EDGE + q.y[i]][EDGE + q.x[i]] ^= LEFT;
  }
  return ok;
}
inline void addPairs(Shape &s, Shape &t) {
  const int w = s.w + t.w - 1, h = s.h + t.h - 1;
  if (s.n > t.n || s.n < 2 * SMALLEST) return;
  short *steps = parts().steps, *fits = parts().fits;
  int some = 0;                                    // steps that bring enough tiles onto the other patch, and how many
  for (int a : upTo{w * h}) {
    int n = 0;
    for (int i : upTo{s.n}) n += t.has(s.x[i] + t.w - 1 - a % w, s.y[i] + t.h - 1 - a / w);
    if (n == s.n) return;                          // fits in one shift: same shape or subset, not two rearranged crates
    if (n >= SMALLEST) { steps[some] = a; fits[some++] = n; }
  }
  for (int i : upTo{some}) for (int j : upTo{i}) for (int turn : upTo{1 + (s.n < t.n)}) {
    if (forms == MOST_FORMS) return;
    if (fits[i] + fits[j] < s.n) continue;
    const int a = steps[i], b = steps[j];
    unsigned char used[REACH][REACH] = {}, first[REACH][REACH] = {};
    bool good = true;
    int n = 0;
    for (int i = 0; good && i < s.w * s.h; i++) if (const int x = i % s.w, y = i / s.w; s.on[y][x]) {
      good = false;
      for (int k : upTo{2}) if (const int step = k == turn ? a : b, u = x + t.w - 1 - step % w, v = y + t.h - 1 - step / w; !good && t.has(u, v) && !used[v][u]) {
        good = true;
        n += first[y][x] = step == a;
        used[v][u] = 1 + first[y][x];
      }
    }
    if (!good || n < SMALLEST || s.n - n < SMALLEST || !inPieces(first, s, 0)) continue;
    addForms(0);
    if (t.n - s.n <= 8) {
      for (bool more = true; more;) {
        more = false;
        for (int q : upTo{t.n}) if (const int x = t.x[q], y = t.y[q]; !used[y][x]) {
          int c = 0;
          for (int d : upTo{4}) if (const int u = x + DX[d], v = y + DY[d]; t.has(u, v) && used[v][u]) c |= used[v][u];
          if (c == 1 || c == 2) { used[y][x] = c; more = true; }
        }
      }
      if (inPieces(used, t, 1)) addForms(0);
    }
  }
}
inline void subForm(Shape &s, Shape &t) {
  if (s.n + SMALLEST > t.n || s.w > t.w || s.h > t.h) return;
  for (int dy : upTo{t.h - s.h + 1}) for (int dx : upTo{t.w - s.w + 1}) {
    if (forms == MOST_FORMS) return;
    bool ok = true;
    for (int i = 0; ok && i < s.n; i++) ok = t.on[dy + s.y[i]][dx + s.x[i]];
    if (!ok) continue;
    for (int two : upTo{2}) {
      for (int i : upTo{t.n}) if (!s.has(t.x[i] - dx, t.y[i] - dy)) grid[EDGE + t.y[i]][EDGE + t.x[i]] ^= LEFT;
      if (!two && findCrates({EDGE, EDGE, REACH, REACH}, LEFT, 0) && crates == 1) addForms(0);
    }
  }
}
inline bool tellApart() {
  Parts &p = parts();
  each([](int x, int y) { show(grid[y][x]); });
  // The forms: the square, what the goals look like, what the patches look like.
  Shape &q = p.form[0];
  wipe(q); q.w = q.h = 4;
  for (int &j = q.n; j < 16; j++) q.on[q.y[j] = j / 4][q.x[j] = j % 4] = true;
  findStands(q);
  forms = 1;
  findCrates(me.box, GOAL); addForms(0);
  const int known = forms;
  int goals = 0, tiles = 0, patches = 0;
  each([&](int x, int y) { goals += grid[y][x] / GOAL; tiles += startCrate(x, y); });
  if (!tiles) return false;                       // findCrates() leaves out what is too large, but squares and goals may still cut it
  for (int pass : {0, 1}) {
    findCrates(me.box); addForms(0);
    if (!pass) {
      patches = crates; wipe(p.size);
      for (int c : upTo{crates}) for (int i : upTo{shapes[c].n}) p.size[homeY[c] + shapes[c].y[i]][homeX[c] + shapes[c].x[i]] = shapes[c].n;
      fillGrid(true);
    } else each([](int x, int y) { show(grid[y][x]); });
  }
  const int all = forms;
  // As few crates as possible. A plan at work begins with what has worked for it: the map is the same, and it does so every turn.
  if (soko.job != PUSHING) soko.how = 0;
  auto find = [&](int stage, int count, int own, bool match) {
    forms = count; looks = 200;
    for (int most = patches ? patches : 1; most <= MAX_CRATES && 4 * (most - patches) < tiles && looks >= 0; most++, own || (looks = 200)) {
      const int how = stage << 4 | most;
      if (how < soko.how) continue;
      crates = 0; wipe(open_);
      if (split(0, most, own, match)) { soko.how = how; return true; }
    }
    return false;
  };
  if (2 * goals > tiles) {                        // the goals are known, more or less
    // Only squares, if that will do: two of them side by side look like one long crate. After a reset that comes first.
    if ((!(me.epoch & 1) && find(0, 1, 0, true)) || find(1, all, 0, true)) return true;
    forms = all;
    int sub = all;
    auto pair = [&](int g, int c) { addPairs(p.form[c], p.form[g]); addPairs(p.form[g], p.form[c]); };
    if (soko.how < 48 || soko.how >= 320) {
      for (int d : upTo{6}) for (int g = 1; g < known; g++) for (int c = known; c < all; c++) if (steps(p.form[c].n - p.form[g].n, 0) == d) pair(g, c);
      sub = forms;
      for (int g : upTo{known}) for (int c = known; c < all; c++) { subForm(p.form[g], p.form[c]); subForm(p.form[c], p.form[g]); }
    }
    if (forms > all && find(2, forms, 0, true)) return true;
    if (!soko.how || soko.how >= 320) {
      const int more = forms;
      for (int g = sub; g < more; g++) for (int c = 1; c < all; c++) if (steps(p.form[c].n - p.form[g].n, 0) < 9) pair(g, c);
      if (forms > more && find(20, forms, 0, true)) return true;
      forms = more;
      for (int g = 1; g < known; g++) for (int c = known; c < all; c++) if (steps(p.form[c].n - p.form[g].n, 0) > 5) pair(g, c);
      if (find(21, forms, MAX_CRATES, true)) return true;
    }
  }
  for (int own : upTo{patches + 1}) if (find(3 + own, known, own, false)) return true;
  return find(19, 0, MAX_CRATES, false);
}

inline bool mazeCrates(const Rect &b) {
  if (findCrates(b) && findGoals(b)) return true;
  const Rect old = me.box; const int how = soko.how;
  copy(solid, open_);
  me.box = b; soko.how = 0;
  bool ok = tellApart() && findHomes();
  me.box = old; soko.how = how; forms = 0;
  copy(open_, solid);
  if (ok) {
    for (int c : upTo{crates}) {
      findStands(shapes[c]);
      for (int i : upTo{shapes[c].n}) {
        grid[homeY[c] + shapes[c].y[i]][homeX[c] + shapes[c].x[i]] |= FLOOR | CRATE;
        grid[goalY[c] + shapes[c].y[i]][goalX[c] + shapes[c].x[i]] |= FLOOR | GOAL;
      }
    }
    each([](int x, int y) { grid[y][x] &= ~HIDDEN; });
    ok = findGoals(b);
  } else each([](int x, int y) { show(grid[y][x]); });
  return ok;
}

// ---- The search ----
inline int trial() { return me.epoch + soko.plans / 8; }  // a search that fails counts as eight plans, see meet()
// One state is where the crates that may move stand, crates of one shape in reading order, and the first tile of the area that the crew can walk in.
struct Node { unsigned from, next, twin; unsigned short cost, at[]; } __attribute__((__packed__));  // from: 64 * parent + 4 * place in at + direction
constexpr int QUEUES = 4096, MOST_OPENED = 400000, HEAP = 14 << 20, DEAD = 65535;
static unsigned char *heap;
// In scratch at first; grown: in memory that the engine adds, 2 MiB at a time. All searches of a turn use the same.
inline bool need(int bytes, bool grown) {
  heapUsed += bytes;
  while (heapUsed > heapSize) {
    if (!grown || !growAdded()) return false;
    heap = added + reserved; heapSize = addedSize - reserved;
  }
  return true;
}
inline void openHeap() { heap = added + reserved; heapSize = addedSize - reserved; heapUsed = 0; }
// The four places of a leg: makes sure that group() knows them. Returns crate, side and group.
inline int useLeg(int i) {
  const int stand = soko.stand[i];
  const int side = stand >> 2 & 3;
  Shape &s = shapes[stand >> 4];
  int at[MOST_TILES][2];
  if ((stand & 3) == OWN) {
    beside(s, pushDir(side), at);
    for (int j : upTo{4}) copy(s.slot[side][OWN][j], at[soko.own[i] >> 7 * j & 127]);
  }
  return stand;
}
// From startX, startY, for a crew at tile crew, to the crates mine at home, the others standing still; or, to look for more, to the first
// place from which the crew can walk up to something it has not seen. Then a crate may go where nobody has looked yet, but no ant.
// Appends the legs, and leaves the start and the crew where they end. False: there is no way, or no room or patience to find it, and
// nothing has changed. While the groups are not known, it only finds those.
inline bool solve(int &crew, int mine, bool more, bool grown = false) {
  if (budget < 0) return false;
  const Rect b = knownBox();                      // with what tellApart() has filled in
  const int cells = b.w * b.h, moving = count(mine), key = 2 * moving + 2, length = sizeof(Node) + key, rows = grown ? 1 << 16 : 1 << 12;
  heap = grown ? added : (unsigned char *)&scratch; heapSize = grown ? addedSize : sizeof scratch; heapUsed = 0;
  // No room at all counts as two more states, so that a glance that ends like this ends without patience: see nextStep().
  auto larger = [&] { return grown ? budget -= 2, false : solve(crew, mine, more, true); };
  if (!need(4 * (rows + QUEUES) + 2 * cells * crates, grown)) return larger();
  unsigned *row = (unsigned *)heap, *queue = row + rows;
  unsigned short *far = (unsigned short *)(queue + QUEUES);
  __builtin_memset(heap, 0, 4 * (rows + QUEUES));
  auto node = [&](int i) -> Node & { return *(Node *)((unsigned char *)(far + cells * crates) + (i - 1) * length); };
  int states = 0, low = 0, found = 0;
  auto rewind = [] { copy(nowX, startX); copy(nowY, startY); };
  rewind();
  int who[MAX_CRATES], n = 0;                      // the crates that may move
  for (int c : upTo{crates}) if (mine >> c & 1) who[n++] = c;
  auto put = [&](int c, bool on) { stamp(crateNow, c, nowX[c], nowY[c], on); };
  auto blocked = [&](int c, int x, int y) {
    for (int i : upTo{shapes[c].n}) if (int u = x + shapes[c].x[i], v = y + shapes[c].y[i]; !inside(u, v) || crateNow[v][u] || (grid[v][u] ? !floorAt(u, v) : !more)) return true;
    return false;
  };
  // Every place from which to push crate c in direction d, from its corner, behind how many there are. Any four of them will do.
  auto rim = (short(*)[4][1 + MOST_TILES])&spare_;  // nobody else needs it now
  for (int c : upTo{crates}) for (int d : upTo{4}) {
    int at[MOST_TILES][2];
    const int n = rim[c][d][0] = beside(shapes[c], d, at);
    for (int i : upTo{n}) rim[c][d][i + 1] = at[i][1] * S + at[i][0];
  }
  // Those that are on open_, into spot. How many?
  short spot[MOST_TILES];
  auto places = [&](int c, int x, int y, int d) {
    int n = 0;
    for (int i : upTo{rim[c][d][0]}) if (const int to = y * S + x + rim[c][d][i + 1]; ((bool *)&open_)[to]) spot[n++] = to;
    return n;
  };
  auto load = [&](bool on) { for (int c : upTo{crates}) put(c, on); };
  wipe(crateNow);
  each([](int x, int y) { open_[y][x] = floorAt(x, y); });
  // How many pushes a crate needs from everywhere to goal c, past those that stay: pulls it away from there.
  // In every other attempt, where some only step aside for those that are wanted, the rest does not count: it will move later. Or no crate
  // could wait where one that is not home yet still shuts its way.
  for (int c : upTo{crates}) if (!(mine >> c & 1) && !(trial() & 1 && wanted && mine & ~wanted)) put(c, true);
  int kinds = 0;                                   // only these need a way home
  for (int i : upTo{moving}) kinds |= 1 << kind[who[i]];
  if (!more) for (int c : upTo{crates}) if (kinds >> kind[c] & 1) {
    int a, e;
    search(goalX[c], goalY[c], [&](int x, int y) {
      if (!blocked(c, x, y)) for (int i : upTo{4}) if (x + DX[i] == a && y + DY[i] == e && places(c, x, y, i) > 3) return true;
      return false;
    }, [&](int x, int y) { a = x; e = y; return false; });
    for (int i : upTo{cells}) far[c * cells + i] = seen[b.atY(i)][b.atX(i)] && !blocked(c, goalX[c], goalY[c]) ? dist[b.atY(i)][b.atX(i)] : DEAD;
  }
  wipe(crateNow);
  // The cheapest way to share out the goals. DEAD or more: some crate cannot get home.
  int match[CRATE_SLOTS];
  auto price = [&](int c, int g) { return kind[c] != kind[g] ? DEAD : far[g * cells + b.number(nowX[c], nowY[c])]; };
  auto guess = [&] {
    if (more) return 1;
    if (wanted) {
      int least = DEAD;
      for (int i : upTo{moving}) {
        int v = DEAD;
        for (int g : upTo{crates}) if (int x = price(who[i], g); x < v) v = x;
        if (v == DEAD) return v;
        if (wanted >> who[i] & 1 && v < least) least = v;
      }
      return least;
    }
    int u[CRATE_SLOTS] = {}, v[CRATE_SLOTS] = {}, back[CRATE_SLOTS], low[CRATE_SLOTS];
    wipe(match);
    for (int i = 0; i < moving;) {
      match[0] = ++i;
      int j0 = 0, used = 0;
      for (int &x : low) x = 1 << 30;
      while (match[j0]) {
        used |= 1 << j0;
        int i0 = match[j0], d = 1 << 30, j1 = 0;
        for (int j = 1; j <= crates; j++) if (!(used >> j & 1)) {
          int cur = price(who[i0 - 1], j - 1) - u[i0] - v[j];
          if (cur < low[j]) { low[j] = cur; back[j] = j0; }
          if (low[j] < d) { d = low[j]; j1 = j; }
        }
        for (int j : upTo{crates + 1}) if (used >> j & 1) { u[match[j]] += d; v[j] -= d; } else low[j] -= d;
        j0 = j1;
      }
      for (; j0; j0 = back[j0]) match[j0] = match[back[j0]];
    }
    return -v[0];
  };
  if (!more && !group[0] && moving == crates) {
    // Every crate gets its goal in the cheapest sharing. Two belong together if they touch, or if the shortest way of one, alone on
    // the board, leads over the start or the goal of the other; and so do all who belong to them.
    if (guess() >= DEAD) return false;
    int goal[MAX_CRATES];
    for (int c : upTo{crates}) { goal[match[c + 1] - 1] = c; group[c] = 1 << c; }
    for (int c : upTo{crates}) for (int o : upTo{crates}) if (o != c) {
      const unsigned short *left = far + goal[c] * cells;
      int x = startX[c], y = startY[c];
      wipe(goalTaken);
      stamp(goalTaken, o, startX[o], startY[o], true);
      bool meet = false;
      for (int k : upTo{4}) meet |= hits(goalTaken, c, x + DX[k], y + DY[k]);
      stamp(goalTaken, o, goalX[goal[o]], goalY[goal[o]], true);
      for (int k = 0; k < 4; k++) if (const int u = x + DX[k], v = y + DY[k]; b.has(u, v) && left[b.number(u, v)] + 1 == left[b.number(x, y)]) {
        x = u; y = v; k = -1;
        meet |= hits(goalTaken, c, x, y);
      }
      if (meet) for (int i = 0, m = group[c] | group[o]; i < crates; i++) if (m >> i & 1) group[i] = m;
    }
    return true;
  }
  // Adds the state at hand if it is new. The crew walks in the area searched last, of so many tiles. Returns false if there is no room.
  auto add = [&](int tiles, unsigned from, int moved, int cost, int worth) {
    unsigned short at[CRATE_SLOTS];
    for (int i : upTo{moving}) at[i] = nowY[who[i]] * S + nowX[who[i]];
    const int to = at[moved];
    for (int i : upTo{moving}) for (int j : upTo{i}) if (kind[who[i]] == kind[who[j]] && at[i] < at[j]) { auto t = at[i]; at[i] = at[j]; at[j] = t; }
    at[moving] = DEAD;
    for (int i : upTo{tiles}) {
      if (order[i] < at[moving]) at[moving] = order[i];
      if (more && edge(grid, order[i] % S, order[i] / S)) worth = 0;
    }
    unsigned h = 0;
    for (int i : upTo{moving + 1}) h = mix(h, at[i]);
    h = (h ^ h >> 15) % rows;
    for (int i = row[h]; i; i = node(i).twin) if (!__builtin_memcmp(node(i).at, at, key)) return true;
    if (!need(length, grown)) return false;
    for (int i : upTo{moving}) if (at[i] == to && kind[who[i]] == kind[who[moved]]) from += i << 2;  // two shapes can have the same corner
    int q = (cost + "\10\24\3"[trial() % 3] * worth) / 4;  // near enough to the shortest, and much faster. In the next trial: another way
    if (q >= QUEUES) q = QUEUES - 1;
    if (q < low) low = q;
    Node &n = node(++states);
    n.from = from; n.cost = cost < DEAD ? cost : DEAD; n.next = queue[q]; n.twin = row[h];
    __builtin_memcpy(n.at, at, key);
    row[h] = queue[q] = states;
    if (!worth) found = states;
    return true;
  };
  // All tiles that the crew can walk to from this one, into seen and order, and how many. Most of the time goes here, so it does no more than that.
  each([](int x, int y) { solid[y][x] = !inside(x, y) || !floorAt(x, y); });
  auto area = [&](int from) {
    auto *done = (unsigned char *)&seen, *wall = (unsigned char *)&solid, *crate = (unsigned char *)&crateNow;  // the bytes of the whole grids
    int tail = 1;
    wipe(seen);
    done[order[0] = from] = 1;
    for (int head = 0; head < tail; head++) for (int step : {1, -1, S, -S}) if (const int to = order[head] + step; !done[to] && !wall[to] && !crate[to]) { done[to] = 1; order[tail++] = to; }
    return tail;
  };
  load(true);
  if (!add(area(crew), 0, 0, 0, guess())) return larger();
  load(false);
  for (; !found; budget--) {
    while (low < QUEUES && !queue[low]) low++;
    if (low == QUEUES || budget < 0) return false;
    const unsigned id = queue[low];
    Node &n = node(id);
    queue[low] = n.next;
    for (int i : upTo{moving}) { nowX[who[i]] = n.at[i] % S; nowY[who[i]] = n.at[i] / S; }
    load(true);
    area(n.at[moving]);
    copy(open_, seen);
    for (int j = 0; j < 4 * moving && !found; j++) {  // in another order each trial, for a look that did no good last time
      const int i = (j + 5 * (lap & 63)) % (4 * moving), c = who[i / 4], d = i % 4, x = nowX[c], y = nowY[c];
      int left = places(c, x, y, d);
      const int step = DY[d] * S + DX[d];
      if (left < 4) continue;
      put(c, false);
      nowX[c] += DX[d]; nowY[c] += DY[d];
      if (!blocked(c, nowX[c], nowY[c])) {
        put(c, true);
        // Changing to another crate costs a walk. Afterwards all four must be in one area: where the crate shuts a door, each part of the
        // places counts for itself.
        if (int v = guess(); v < DEAD) while (left > 3) {
          const int tiles = area(spot[0] + step), all = left;
          left = 0;
          for (int k : upTo{all}) if (!((bool *)&seen)[spot[k] + step]) spot[left++] = spot[k];
          if (all - left > 3 && !add(tiles, id << 6 | d, i / 4, n.cost + 1 + (id > 1 && i / 4 != (n.from >> 2 & 15) ? 20 : 0), v)) return larger();
        }
        put(c, false);
      }
      nowX[c] = x; nowY[c] = y;
      put(c, true);
    }
    load(false);
  }
  // Back to the start, and then forwards with the crates themselves instead of places in reading order.
  rewind();
  for (int i = found, up; i > 1; i = up) { up = node(i).from >> 6; node(up).next = i; }
  // A leg goes on for as long as the same four places will do: common are those that have done so far, by number.
  int common[MOST_TILES], some = 0, before = -1, last = 0;
  for (int i = 1; i != found;) {
    auto walk = [&] { load(true); area(node(i).at[moving]); load(false); };
    walk();
    copy(open_, seen);
    i = node(i).next;
    const int push = node(i).from & 63, d = push & 3, step = DY[d] * S + DX[d], to = node(i).at[push >> 2];
    int c = 0;
    while (c < crates - 1 && (kind[c] != kind[who[push >> 2]] || nowY[c] * S + nowX[c] + step != to)) c++;
    const int side = (d + 2) & 3, was = nowY[c] * S + nowX[c], now = c << 4 | side << 2;
    nowX[c] += DX[d]; nowY[c] += DY[d];
    walk();
    auto good = [&](int k) { const int at = was + rim[c][d][k + 1]; return ((bool *)&open_)[at] && ((bool *)&seen)[at + step]; };
    if (before != now) some = 0;                   // these numbers are for one side of one crate
    before = now;
    int still = 0, n = 0;
    for (int k : upTo{some}) still += good(common[k]);
    const bool on = still > 3;
    for (int k : upTo{on ? some : rim[c][d][0]}) if (const int at = on ? common[k] : k; good(at)) common[n++] = at;
    some = n;
    if (!on || soko.len[last] == 63) {
      soko.len[last = me.legs] = 0;                // what is too much goes into a leg that nobody walks
      me.legs += me.legs < MOST_LEGS;
    }
    soko.len[last]++;
    // One of the groups that have a number, or else the four that are closest together.
    int number = OWN, first = 0;
    for (int g = shapes[c].stands[side]; g--;) {
      int found = 0;
      for (auto &q : shapes[c].slot[side][g]) for (int k : upTo{some}) found += rim[c][d][common[k] + 1] == q[1] * S + q[0];
      if (found == 4) number = g;
    }
    for (int k : upTo{some - 3}) if (common[k + 3] - common[k] < common[first + 3] - common[first]) first = k;
    soko.stand[last] = before | number;
    soko.own[last] = 0;
    for (int k : upTo{number == OWN ? 4 : 0}) soko.own[last] |= common[first + k] << 7 * k;
  }
  crew = node(found).at[moving];
  copy(startX, nowX); copy(startY, nowY);
  return true;
}
// The next step for those that are not at home: a few crates, while all others stand still. First one alone; when none can get home
// like this, two together, and so on. One that is home already may step aside and come back. So with every step there are more at
// home. Where that ends, the last step is taken back. Every round goes in another order, and one of three ways:
// 0: up to two get home. 1: of up to four at least one gets home, and the others may stay anywhere, to be out of the way. 2: up to three get home.
// In the first no step may leave one without a way home. -1: only the groups, if they are not large: a search for many hardly ever ends.
// What is easy to bring home can shut out the rest. So stuck keeps who was left at the first dead end of every round, and
// the next steps are for those of the latest such round that are not home yet. In every other attempt 1 also lets those at home leave and stay away.
inline bool nextStep(int crew) {
  const int all = (1 << crates) - 1, way = lap % 3, legs = me.legs;
  int left = all, oldX[MAX_CRATES], oldY[MAX_CRATES];
  for (int c : upTo{crates}) for (int g : upTo{crates}) if (kind[c] == kind[g] && startX[c] == goalX[g] && startY[c] == goalY[g]) left &= ~(1 << c);
  if (!left) return true;
  copy(oldX, startX); copy(oldY, startY);
  int aim = left;                                  // the next step is for one of these
  for (int s : stuck) if (left & s) aim = left & s;
  for (int k = 0; k < (way < 0 ? 1 : 4) * (all + 1) && total > 0 && tries > 0; k++) {
    const int some = (k ^ lap * 37) & all, n = count(some);
    const bool free = way == 1 && (trial() & 1 || !(some & ~left));  // none of them is at home, or it may leave again
    bool fits = way >= 0 && n == (k >> crates) + 1 && n < (free ? 5 : way > 1 ? 4 : 3);
    for (int c : upTo{crates}) fits |= way < 0 && group[c] == some && n < 6 && some != all;  // all together come later
    if (!fits || !(some & aim)) continue;
    int at = crew;
    budget = (38400 >> (crates > 10 ? 10 : crates)) * (lap + 1);
    if (way < 0 || budget > total) budget = total >> 5 * (n > 4);  // five hardly ever get anywhere
    total -= budget + 50;                          // to begin a search takes time, too
    wanted = free * aim;
    bool good = solve(at, some, false);
    wanted = 0;
    total += budget;
    if (good && !way && left & ~some) {
      budget = 1;                                  // a glance: with these where they are now, is there a way home for the rest?
      if (solve(at, left & ~some, false)) return true;
      total += budget - 1;
      good = budget < 0;
    }
    if (good && tries-- && nextStep(at)) return true;
    me.legs = legs; copy(startX, oldX); copy(startY, oldY);
  }
  // In every other attempt a round that brought nobody home leaves no mark: it would hide what earlier ones found out.
  if (int &s = stuck[lap + 1 & 63]; !s && (left != all || !(trial() & 1))) s = left;
  return false;
}
// In round after round, with more patience each time.
inline bool deliver(int crew, int round) {
  total = budget; lap = round; wipe(stuck);
  do {
    tries = crates + 2;                            // few: to begin again in another order does more good than to take back many steps
    if (nextStep(crew)) return true;
  } while (lap++ >= 0 && total > 0);
  return false;
}
