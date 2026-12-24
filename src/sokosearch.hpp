// Sokoban: which crates and goals there are, and the search for the pushes that bring all of them home.
#pragma once
#include "packs.hpp"

static int startX[MAX_CRATES], startY[MAX_CRATES],  // where the crates stand when a search begins
    kind[MAX_CRATES], goalX[MAX_CRATES], goalY[MAX_CRATES],  // the first crate of the same shape; the goal of this shape
    group[MAX_CRATES],                             // the crates that have to be moved together with this one, as bits. 0: not known yet
    tries, heapUsed, heapSize, addedSize;          // searches for one group; bytes

// Crates that touch look like one, and nobody has seen all of their tiles. If squares of 4 x 4 cover a patch, tiles never seen allowed,
// then that is what it is, with as few squares as possible, and one for every four tiles in sight at most. Covers the rest of patch c, up to so many crates in all.
inline bool cover(int c, int most) {
  const Shape &s = shapes[c];
  int i = 0, x, y;
  while (i < s.w * s.h && (x = homeX[c] + i % s.w, y = homeY[c] + i / s.w, !s.on[i / s.w][i % s.w] || goalTaken[y][x])) i++;
  if (i == s.w * s.h) return true;
  if (crates == most) return false;
  for (i = 0; i < 16; i++) {                      // the first tile left is this one of its square
    Shape &q = shapes[crates];
    const int a = homeX[crates] = x - i % 4, b = homeY[crates] = y - i / 4;
    bool good = holds({a, b, 4, 4});
    wipe(q); q.n = 16; q.w = q.h = 4;
    for (int j : upTo{16}) {
      int u = q.x[j] = j % 4, v = q.y[j] = j / 4;
      q.on[v][u] = true;
      good = good && !goalTaken[b + v][a + u] && (!grid[b + v][a + u] || startCrate(a + u, b + v));
    }
    if (!good) continue;
    findStands(q);
    stamp(goalTaken, crates++, a, b, true);
    if (cover(c, most)) return true;
    stamp(goalTaken, --crates, a, b, false);
  }
  return false;
}
inline bool tellApart() {
  if (!findCrates(me.box)) return false;
  for (int c = 0, patches = crates; c < patches; c++) {
    const int had = crates;
    wipe(goalTaken);
    for (int most = had; crates == had && ++most <= MAX_CRATES && 4 * (most - had) < shapes[c].n + 4;) cover(c, most);
    if (crates == had) continue;                  // a shape of its own
    bool filled = false;
    each([&](int x, int y) { if (goalTaken[y][x]) { filled |= !grid[y][x]; grid[y][x] |= FLOOR | CRATE; } });
    if (filled) return tellApart();               // hidden tiles can split a patch in two
    shapes[c] = shapes[--crates]; homeX[c] = homeX[crates]; homeY[c] = homeY[crates];
  }
  for (int c : upTo{crates}) for (kind[c] = 0; !sameShape(shapes[kind[c]], shapes[c]);) kind[c]++;
  return true;
}
// Cuts all goal tiles into the shapes of the crates: some crate not in used must begin at the first tile that is left.
inline bool cutGoals(int used) {
  int at = 0, failed = 0, a, y;                    // failed: kinds
  while (at < S * S && (a = at % S, y = at / S, !(grid[y][a] & GOAL) || goalTaken[y][a])) at++;
  if (at == S * S) return used == (1 << crates) - 1;
  for (int c : upTo{crates}) {
    const Shape &s = shapes[c];
    const int x = a - s.x[0];
    bool good = !(used >> c & 1) && !(failed >> kind[c] & 1) && me.box.has(x, y) && me.box.has(x + s.w - 1, y + s.h - 1) && !hits(goalTaken, c, x, y);
    for (int i = 0; good && i < s.n; i++) good = grid[y + s.y[i]][x + s.x[i]] & GOAL;
    if (!good) continue;
    stamp(goalTaken, c, x, y, true);
    goalX[c] = x; goalY[c] = y;
    if (cutGoals(used | 1 << c)) return true;
    stamp(goalTaken, c, x, y, false);
    failed |= 1 << kind[c];
  }
  return false;
}

// ---- The search ----
// One state is where the crates stand, crates of one shape in reading order, and the first tile of the area that the crew can walk in.
struct Node { unsigned from, next, twin; unsigned short cost, at[]; } __attribute__((__packed__));  // from: 256 * parent + 16 * crate + 4 * direction + group
constexpr int QUEUES = 4096, MOST_OPENED = 400000, HEAP = 12 << 20, DEAD = 65535, MOST_TRIES = 40;
static unsigned char *heap, *added;
// In scratch at first; grown: in memory that the engine adds, 2 MiB at a time. All searches of a turn use the same.
inline bool need(int bytes, bool grown) {
  heapUsed += bytes;
  while (heapUsed > heapSize) {
    long page;
    if (!grown || heapSize == HEAP || (page = __builtin_wasm_memory_grow(0, 32)) == -1) return false;
    if (!addedSize) heap = added = (unsigned char *)(page << 16);
    heapSize = addedSize += 2 << 20;
  }
  return true;
}
// From startX, startY, for a crew at (hx, hy), to the crates mine at home, the others standing still; or, to look for more, to the first
// place from which the crew can walk up to something it has not seen. Then a crate may go where nobody has looked yet, but no ant.
// Appends the legs, and leaves the start where they end. False: there is no way, or no room or patience to find it.
// While the groups are not known, it only finds those.
inline bool solve(int &hx, int &hy, int mine, bool more, bool grown = false) {
  const Rect b = knownBox();                      // with what tellApart() has filled in
  const int cells = b.w * b.h, key = 2 * crates + 2, length = sizeof(Node) + key, rows = grown ? 1 << 16 : 1 << 12;
  heap = grown ? added : (unsigned char *)&scratch; heapSize = grown ? addedSize : sizeof scratch; heapUsed = 0;
  auto larger = [&] { return !grown && solve(hx, hy, mine, more, true); };
  if (!need(4 * (rows + QUEUES) + 2 * cells * crates, grown)) return larger();
  unsigned *row = (unsigned *)heap, *queue = row + rows;
  unsigned short *far = (unsigned short *)(queue + QUEUES);
  __builtin_memset(heap, 0, 4 * (rows + QUEUES));
  auto node = [&](int i) -> Node & { return *(Node *)((unsigned char *)(far + cells * crates) + (i - 1) * length); };
  int states = 0, low = 0, found = 0;
  auto rewind = [] { copy(nowX, startX); copy(nowY, startY); };
  rewind();
  auto put = [&](int c, bool on) { stamp(crateNow, c, nowX[c], nowY[c], on); };
  auto blocked = [&](int c, int x, int y) {
    for (int i : upTo{shapes[c].n}) if (int u = x + shapes[c].x[i], v = y + shapes[c].y[i]; !inside(u, v) || crateNow[v][u] || (grid[v][u] ? !floorAt(u, v) : !more)) return true;
    return false;
  };
  // Are the places of group g for pushing crate c in direction d all on this map?
  auto places = [&](int c, int x, int y, int d, int g, const bool (&map)[S][S]) {
    const int side = (d + 2) & 3;
    if (g >= shapes[c].stands[side]) return false;
    for (auto &q : shapes[c].slot[side][g]) if (!map[y + q[1]][x + q[0]]) return false;
    return true;
  };
  auto load = [&](bool on) { for (int c : upTo{crates}) put(c, on); };
  wipe(crateNow);
  each([](int x, int y) { open_[y][x] = floorAt(x, y); });
  // How many pushes a crate alone needs from everywhere to goal c: pulls it away from there.
  if (!more) for (int c : upTo{crates}) {
    int a, e;
    search(goalX[c], goalY[c], [&](int x, int y) {
      if (!blocked(c, x, y)) for (int i : upTo{4 * STANDS}) if (x + DX[i & 3] == a && y + DY[i & 3] == e && places(c, x, y, i & 3, i / 4, open_)) return true;
      return false;
    }, [&](int x, int y) { a = x; e = y; return false; });
    for (int i : upTo{cells}) far[c * cells + i] = seen[b.atY(i)][b.atX(i)] ? dist[b.atY(i)][b.atX(i)] : DEAD;
  }
  // The cheapest way to share out the goals. DEAD or more: some crate cannot get home.
  static int best[1 << MAX_CRATES];
  const int all = (1 << crates) - 1;
  auto price = [&](int c, int g) -> int { return kind[c] != kind[g] ? DEAD : mine >> c & 1 ? far[g * cells + b.number(nowX[c], nowY[c])] : 0; };
  auto guess = [&]() -> int {
    if (more) return 1;
    for (int z : upTo{all}) best[z + 1] = 1 << 20;
    for (int z : upTo{all}) for (int c = count(z), g = 0; g < crates; g++) {
      int v = best[z] + price(c, g);
      if (!(z >> g & 1) && v < best[z | 1 << g]) best[z | 1 << g] = v;
    }
    return best[all];
  };
  if (!more && !group[0]) {
    // Every crate gets its goal in the cheapest sharing. Two belong together if they touch, or if the shortest way of one, alone on
    // the board, leads over the start or the goal of the other; and so do all who belong to them.
    if (guess() >= DEAD) return false;
    int goal[MAX_CRATES];
    for (int c = crates, z = all; c--; z ^= 1 << goal[c]) for (int g : upTo{crates}) if (z >> g & 1 && best[z ^ 1 << g] + price(c, g) == best[z]) goal[c] = g;
    for (int c : upTo{crates}) group[c] = 1 << c;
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
    unsigned short at[MAX_CRATES + 1];
    for (int c : upTo{crates}) at[c] = nowY[c] * S + nowX[c];
    const int to = at[moved];
    for (int i : upTo{crates}) for (int j : upTo{i}) if (kind[i] == kind[j] && mine >> i & mine >> j & 1 && at[i] < at[j]) { auto t = at[i]; at[i] = at[j]; at[j] = t; }
    at[crates] = DEAD;
    for (int i : upTo{tiles}) {
      if (order[i] < at[crates]) at[crates] = order[i];
      if (more && edge(grid, order[i] % S, order[i] / S)) worth = 0;
    }
    unsigned h = 0;
    for (int i : upTo{crates + 1}) h = mix(h, at[i]);
    h = (h ^ h >> 15) % rows;
    for (int i = row[h]; i; i = node(i).twin) if (!__builtin_memcmp(node(i).at, at, key)) return true;
    if (!need(length, grown)) return false;
    for (int c : upTo{crates}) if (at[c] == to && kind[c] == kind[moved]) from += c << 4;
    int q = (cost + "\10\3\24"[me.epoch % 3] * worth) / 4;  // near enough to the shortest, and much faster. After a reset: another way
    if (q >= QUEUES) q = QUEUES - 1;
    if (q < low) low = q;
    Node &n = node(++states);
    n.from = from; n.cost = cost; n.next = queue[q]; n.twin = row[h];
    __builtin_memcpy(n.at, at, key);
    row[h] = queue[q] = states;
    if (!worth) found = states;
    return true;
  };
  auto area = [&](int x, int y) { return reach(x, y, [](int u, int v) { return !crateNow[v][u] && floorAt(u, v); }); };
  load(true);
  if (!add(area(hx, hy), 0, 0, 0, guess())) return larger();
  load(false);
  for (int opened = 0; !found; opened++) {
    while (low < QUEUES && !queue[low]) low++;
    if (low == QUEUES) return false;
    if (opened == MOST_OPENED) return larger();
    const unsigned id = queue[low];
    const Node &n = node(id);
    queue[low] = n.next;
    for (int c : upTo{crates}) { nowX[c] = n.at[c] % S; nowY[c] = n.at[c] / S; }
    load(true);
    area(n.at[crates] % S, n.at[crates] / S);
    copy(open_, seen);
    for (int j = 0; j < 16 * crates && !found; j++) {  // after a reset in another order, for a look that did no good last time
      const int i = (j + 5 * me.epoch) % (16 * crates), c = i / 16, d = i / 4 % 4, g = i % 4, x = nowX[c], y = nowY[c];
      if (!(mine >> c & 1) || !places(c, x, y, d, g, open_)) continue;
      put(c, false);
      nowX[c] += DX[d]; nowY[c] += DY[d];
      if (!blocked(c, nowX[c], nowY[c])) {
        put(c, true);
        const int *first = shapes[c].slot[(d + 2) & 3][g][0];
        // Changing to another crate costs a walk. Afterwards all four must be in one area.
        if (int v = guess(); v < DEAD) if (int tiles = area(nowX[c] + first[0], nowY[c] + first[1]); places(c, nowX[c], nowY[c], d, g, seen))
          if (!add(tiles, id << 8 | d << 2 | g, c, n.cost + 1 + (id > 1 && c != (n.from >> 4 & 15) ? 20 : 0), v)) return larger();
        put(c, false);
      }
      nowX[c] = x; nowY[c] = y;
      put(c, true);
    }
    load(false);
  }
  // Back to the start, and then forwards with the crates themselves instead of places in reading order.
  rewind();
  for (int i = found, up; i > 1; i = up) { up = node(i).from >> 8; node(up).next = i; }
  for (int i = 1; i != found;) {
    i = node(i).next;
    const int push = node(i).from & 255, d = push >> 2 & 3, to = node(i).at[push >> 4];
    int c = 0;
    while (kind[c] != kind[push >> 4] || (nowY[c] + DY[d]) * S + nowX[c] + DX[d] != to) c++;
    nowX[c] += DX[d]; nowY[c] += DY[d];
    const int stand = c << 4 | ((d + 2) & 3) << 2 | (push & 3), last = me.legs - 1;
    auto &q = shapes[c].group(stand & 15)[0];
    hx = nowX[c] + q[0]; hy = nowY[c] + q[1];
    if (last >= 0 && soko.stand[last] == stand && soko.len[last] < 63) { soko.len[last]++; continue; }
    if (me.legs < MOST_LEGS) { soko.stand[me.legs] = stand; soko.len[me.legs++] = 1; }
  }
  copy(startX, nowX); copy(startY, nowY);
  return true;
}
// One group after the other, in any order that works. Many groups have far too many orders to try them all.
inline bool solveGroups(int left, int hx, int hy) {
  if (!left) return true;
  int oldX[MAX_CRATES], oldY[MAX_CRATES];
  copy(oldX, startX); copy(oldY, startY);
  const int legs = me.legs;
  for (int c : upTo{crates}) if (const int m = group[c]; left >> c & 1 && !(m & ((1 << c) - 1)) && tries++ < MOST_TRIES) {
    int x = hx, y = hy;
    if (solve(x, y, m, false) && solveGroups(left & ~m, x, y)) return true;
    copy(startX, oldX); copy(startY, oldY); me.legs = legs;
  }
  return false;
}
