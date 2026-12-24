// Sokoban: which crates and goals there are, and the search for the pushes that bring all of them home.
#pragma once
#include "packs.hpp"

static int startX[MAX_CRATES], startY[MAX_CRATES];  // where the crates stand when a search begins
static int kind[MAX_CRATES], goalX[MAX_CRATES], goalY[MAX_CRATES];  // the first crate of the same shape; the goal of this shape

// Crates that touch look like one, and nobody has seen all of their tiles. If squares of 4 x 4 cover a patch, tiles never seen allowed,
// then that is what it is, with as few squares as possible. Covers the rest of patch c, up to so many crates in all.
inline bool cover(int c, int most) {
  const Shape &s = shapes[c];
  int i = 0, x, y;
  while (i < s.w * s.h && (x = homeX[c] + i % s.w, y = homeY[c] + i / s.w, !s.on[i / s.w][i % s.w] || goalTaken[y][x])) i++;
  if (i == s.w * s.h) return true;
  if (crates == most) return false;
  for (i = 0; i < 16; i++) {                      // the first tile left is this one of its square
    Shape &q = shapes[crates];
    const int a = homeX[crates] = x - i % 4, b = homeY[crates] = y - i / 4;
    bool good = true;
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
    for (int most = had; crates == had && ++most <= MAX_CRATES;) cover(c, most);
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
    bool good = !(used >> c & 1) && !(failed >> kind[c] & 1) && !hits(goalTaken, c, x, y);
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
constexpr int QUEUES = 4096, MOST_OPENED = 400000, HEAP = 12 << 20, DEAD = 65535;
static unsigned char *heap;
static int heapUsed, heapSize;
// In scratch at first; grown: in memory that the engine adds, 2 MiB at a time.
inline bool need(int bytes, bool grown) {
  heapUsed += bytes;
  while (heapUsed > heapSize) {
    long page;
    if (!grown || heapSize == HEAP || (page = __builtin_wasm_memory_grow(0, 32)) == -1) return false;
    if (!heapSize) heap = (unsigned char *)(page << 16);
    heapSize += 2 << 20;
  }
  return true;
}
// From startX, startY, for a crew at (hx, hy), to all of them at home; or, to look for more, to the first place from which the crew
// can walk up to something it has not seen. Then a crate may go where nobody has looked yet, but no ant. Writes at most most legs.
// 1: done. 0: there is no way. -1: out of room or patience.
inline int solve(int hx, int hy, int most, bool more, bool grown) {
  const Rect &b = me.box;
  const int cells = b.w * b.h, key = 2 * crates + 2, length = sizeof(Node) + key, rows = grown ? 1 << 16 : 1 << 12;
  heap = (unsigned char *)&scratch; heapSize = grown ? 0 : sizeof scratch; heapUsed = 0;
  if (!need(4 * (rows + QUEUES) + 2 * cells * crates, grown)) return -1;
  unsigned *row = (unsigned *)heap, *queue = row + rows;
  unsigned short *far = (unsigned short *)(queue + QUEUES);
  __builtin_memset(heap, 0, 4 * (rows + QUEUES));
  auto node = [&](int i) -> Node & { return *(Node *)((unsigned char *)(far + cells * crates) + (i - 1) * length); };
  int states = 0, low = 0, found = 0;
  auto rewind = [] { copy(nowX, startX); copy(nowY, startY); };
  rewind();
  auto put = [&](int c, bool on) { for (int i : upTo{shapes[c].n}) { int x = nowX[c] + shapes[c].x[i], y = nowY[c] + shapes[c].y[i]; solid[y][x] = on || !grid[y][x]; } };
  auto blocked = [&](int c, int x, int y) {
    for (int i : upTo{shapes[c].n}) if (int u = x + shapes[c].x[i], v = y + shapes[c].y[i]; solid[v][u] && (!more || grid[v][u])) return true;
    return false;
  };
  // Are the places of group g for pushing crate c in direction d as told on this map?
  auto places = [&](int c, int x, int y, int d, int g, const bool (&map)[S][S], bool told) {
    const int side = (d + 2) & 3;
    if (g >= shapes[c].stands[side]) return false;
    for (auto &q : shapes[c].slot[side][g]) if (map[y + q[1]][x + q[0]] != told) return false;
    return true;
  };
  auto load = [&](bool on) { for (int c : upTo{crates}) put(c, on); };
  layObstacles(-1);
  load(false);
  // How many pushes a crate alone needs from everywhere to goal c: pulls it away from there.
  if (!more) for (int c : upTo{crates}) {
    int a, e;
    search(goalX[c], goalY[c], [&](int x, int y) {
      if (!blocked(c, x, y)) for (int i : upTo{4 * STANDS}) if (x + DX[i & 3] == a && y + DY[i & 3] == e && places(c, x, y, i & 3, i / 4, solid, false)) return true;
      return false;
    }, [&](int x, int y) { a = x; e = y; return false; });
    for (int i : upTo{cells}) far[c * cells + i] = seen[b.atY(i)][b.atX(i)] ? dist[b.atY(i)][b.atX(i)] : DEAD;
  }
  // The cheapest way to share out the goals. DEAD or more: some crate cannot get home.
  auto guess = [&]() -> int {
    if (more) return 1;
    static int best[1 << MAX_CRATES];
    const int all = (1 << crates) - 1;
    for (int z : upTo{all}) best[z + 1] = 1 << 20;
    for (int z : upTo{all}) for (int c = count(z), g = 0; g < crates; g++) {
      int v = best[z] + (kind[c] == kind[g] ? far[g * cells + b.number(nowX[c], nowY[c])] : DEAD);
      if (!(z >> g & 1) && v < best[z | 1 << g]) best[z | 1 << g] = v;
    }
    return best[all];
  };
  // Adds the state at hand if it is new. The crew walks in the area searched last, of so many tiles. Returns false if there is no room.
  auto add = [&](int tiles, unsigned from, int moved, int cost, int worth) {
    unsigned short at[MAX_CRATES + 1];
    for (int c : upTo{crates}) at[c] = nowY[c] * S + nowX[c];
    const int to = at[moved];
    for (int i : upTo{crates}) for (int j : upTo{i}) if (kind[i] == kind[j] && at[i] < at[j]) { auto t = at[i]; at[i] = at[j]; at[j] = t; }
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
    int q = (cost + 8 * worth) / 4;               // near enough to the shortest, and much faster
    if (q >= QUEUES) q = QUEUES - 1;
    if (q < low) low = q;
    Node &n = node(++states);
    n.from = from; n.cost = cost; n.next = queue[q]; n.twin = row[h];
    __builtin_memcpy(n.at, at, key);
    row[h] = queue[q] = states;
    if (!worth) found = states;
    return true;
  };
  auto area = [&](int x, int y) { return reach(x, y, [](int u, int v) { return !solid[v][u]; }); };
  load(true);
  if (!add(area(hx, hy), 0, 0, 0, guess())) return -1;
  load(false);
  for (int opened = 0; !found; opened++) {
    while (low < QUEUES && !queue[low]) low++;
    if (low == QUEUES) return 0;
    if (opened == MOST_OPENED) return -1;
    const unsigned id = queue[low];
    const Node &n = node(id);
    queue[low] = n.next;
    for (int c : upTo{crates}) { nowX[c] = n.at[c] % S; nowY[c] = n.at[c] / S; }
    load(true);
    area(n.at[crates] % S, n.at[crates] / S);
    copy(open_, seen);
    for (int i = 0; i < 16 * crates && !found; i++) {
      const int c = i / 16, d = i / 4 % 4, g = i % 4, x = nowX[c], y = nowY[c];
      if (!places(c, x, y, d, g, open_, true)) continue;
      put(c, false);
      nowX[c] += DX[d]; nowY[c] += DY[d];
      if (!blocked(c, nowX[c], nowY[c])) {
        put(c, true);
        const int *first = shapes[c].slot[(d + 2) & 3][g][0];
        // Changing to another crate costs a walk. Afterwards all four must be in one area.
        if (int v = guess(); v < DEAD) if (int tiles = area(nowX[c] + first[0], nowY[c] + first[1]); places(c, nowX[c], nowY[c], d, g, seen, true))
          if (!add(tiles, id << 8 | d << 2 | g, c, n.cost + 1 + (id > 1 && c != (n.from >> 4 & 15) ? 20 : 0), v)) return -1;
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
    if (last >= 0 && soko.stand[last] == stand && soko.len[last] < 63) { soko.len[last]++; continue; }
    if (me.legs == most) break;                   // the rest is planned later
    soko.stand[me.legs] = stand; soko.len[me.legs++] = 1;
  }
  rewind();
  return 1;
}
