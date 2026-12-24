// Crates of any shape: finding them on a finished map, and the places from which four ants can push.
#pragma once
#include "grid.hpp"
#include "soko.hpp"

// Large tables for mazes and Sokoban. Another family can lay its own over them. look() runs before the family is known and touches none.
constexpr int MOST_GOALS = 48;
static union {
  struct {
    bool solid[S][S];                             // walls, unknown tiles, other crates, parked ants
    bool crateNow[S][S];                          // where crates are believed to stand this turn
    Shape shapes[MAX_CRATES];
    unsigned char spare_[S][S];
    unsigned char tileCrate[S][S];                // 1 + crate at the start, 0: none
    bool avoid[S][S], open_[S][S], goalTaken[S][S];
    int goals[MAX_CRATES][MOST_GOALS][2];
  };
};
static int forms;                                 // Sokoban: how many shapes a crate may have, see sokosearch.hpp. Mazes: 0
static int crates, homeX[MAX_CRATES], homeY[MAX_CRATES];  // corners at the start

// The tiles of crate c with its corner at (x, y): sets them on a map; is one of them set?
inline void stamp(bool (&map)[S][S], int c, int x, int y, bool on) { for (int i : upTo{shapes[c].n}) map[y + shapes[c].y[i]][x + shapes[c].x[i]] = on; }
inline bool hits(const bool (&map)[S][S], int c, int x, int y) {
  for (int i : upTo{shapes[c].n}) if (map[y + shapes[c].y[i]][x + shapes[c].x[i]]) return true;
  return false;
}

inline int pushDir(int side) { return (side + 2) & 3; }

// The places beside a crate from which an ant pushes in direction d, in order along the side, in groups
// of four neighbours in that order. A place in a gap one tile deep is no use: the crate would run over it.
// Sokoban: the outermost place of every row first and then those with crate behind them, which may be in a hole; and the groups reach
// from end to end. Among 5 or 6 places, some groups leave one out.
inline void findStands(Shape &s) {
  for (int side : upTo{4}) {
    int d = pushDir(side), n = 0, px[MOST_TILES], py[MOST_TILES];
    for (int deep : upTo{1 + !!forms}) for (int a = -1; a <= REACH; a++) for (int b = -1; b <= REACH; b++) {
      int u = DX[d] ? b : a, v = DX[d] ? a : b;    // a runs along the side
      if (s.has(u, v) || !s.has(u + DX[d], v + DY[d]) || s.has(u - DX[d], v - DY[d])) continue;
      bool in = false;
      for (int k = 2; forms && k <= REACH; k++) in |= s.has(u - k * DX[d], v - k * DY[d]);
      if (in == deep && n < MOST_TILES) { px[n] = u; py[n++] = v; }
    }
    int groups = n < 4 ? 0 : n - 3 < STANDS ? n - 3 : STANDS;
    if (forms && n > 4) groups = STANDS;
    s.stands[side] = groups;
    for (int g : upTo{groups}) {
      // Middle group first, so that a planner with room for only one takes the balanced one.
      const int skip = g >= n - 3 ? g - 1 : 4;
      int first = skip < 4 ? 0 : n < 8 ? ((n - 4) / 2 + g) % (n - 3) : forms ? (n - 4) * ((g + 1) % STANDS) / 3 : ((n - 4) * (2 * ((g + 1) % STANDS) + 1)) / (2 * STANDS);
      for (int i : upTo{4}) { s.slot[side][g][i][0] = px[first + i + (i >= skip)]; s.slot[side][g][i][1] = py[first + i + (i >= skip)]; }
    }
  }
}

// Reads the crates from the grid. Returns false if there is something the solver cannot handle.
// b: map box. The order is the reading order of the map, so equal maps give equal numbers.
// For Sokoban: patches of any mark, behind the first shapes, which stay. One that is too large is left out.
inline bool findCrates(const Rect &b, int bit = CRATE, int first = 0) {
  crates = first;
  bool good = true;
  wipe(tileCrate);
  for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) {
    if (!(grid[y][x] & bit) || tileCrate[y][x]) continue;
    if (crates == MAX_CRATES) return false;
    Rect r{};
    int tail = 0;
    unsigned short *part = order;                 // no search is running
    part[tail++] = y * S + x; tileCrate[y][x] = crates + 1;
    for (int head = 0; head < tail; head++) {
      int a = part[head] % S, c = part[head] / S;
      r.add(a, c);
      for (int k : upTo{4}) {
        int u = a + DX[k], v = c + DY[k];
        if (!inside(u, v) || !(grid[v][u] & bit) || tileCrate[v][u]) continue;
        tileCrate[v][u] = crates + 1; part[tail++] = v * S + u;
      }
    }
    if (tail > MOST_TILES || r.w > REACH || r.h > REACH) { good = false; continue; }
    Shape &s = shapes[crates];
    wipe(s.on);
    s.n = tail; s.w = r.w; s.h = r.h;
    for (int i : upTo{tail}) {
      s.x[i] = part[i] % S - r.x; s.y[i] = part[i] / S - r.y;
      s.on[s.y[i]][s.x[i]] = true;
    }
    findStands(s);
    homeX[crates] = r.x; homeY[crates++] = r.y;
  }
  return good && crates;
}
inline bool sameShape(const Shape &a, const Shape &b) {
  if (a.n != b.n || a.w != b.w || a.h != b.h) return false;
  for (int i : upTo{a.n}) if (!b.on[a.y[i]][a.x[i]]) return false;
  return true;
}
