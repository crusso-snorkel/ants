// Crates of any shape: finding them on a finished map, and the places from which four ants can push.
#pragma once
#include "grid.hpp"
#include "soko.hpp"

// Large tables for mazes and Sokoban. Another family can lay its own over them. look() runs before the family is known and touches none.
constexpr int MOST_GOALS = 48;
constexpr int ANGLES = 24, MOST_AREA = 800, MOST_CHAIN = 4096;
struct Mask { int n; short at[MOST_AREA]; };      // Piano: tiles, as y * S + x from the pivot
constexpr int MOST_WIDE = 32;
struct Body {                                     // the diagram of a piece
  int w, h, listed;                               // where the lists of its tiles are, see seekGroup(). 0: there are none
  unsigned char bits[MOST_WIDE * MOST_WIDE / 8];
  bool on(int i) const { return bits[i / 8] >> i % 8 & 1; }
  void add(int i) { bits[i / 8] |= 1 << i % 8; }
};
constexpr int MOST_GATES = 2;                     // that a search may turn, see pins.hpp
struct Gate {
  int n, now, all, by;                            // how many states, the one at hand, the pieces that move, as bits, and the one that drives
  bool ring;                                      // after the last state comes the first
  unsigned char angle[ANGLES][MOST_PIECES];       // of each piece in each state; from one to the next the driver turns clockwise
};
struct List { int from, n; };                     // in the grown memory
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
  struct {                                        // Piano, behind the first two; see piano.hpp
    bool both_[2][S][S], ran[S][S];               // both_: keeps ran and news behind solid and crateNow, as in Stage 5a
    unsigned char news[S][S];                     // what there is to see; or 1 + the piece that lies there, or 0
    Mask masks[2 * ANGLES];
    unsigned char chain[MOST_CHAIN], kept[MOST_CHAIN];  // the moves of a plan; and of another one, while a search goes on
    Body part[MOST_PIECES], body;                 // the last one is at hand
    Gate gate[MOST_GATES];
    Rect bar[MOST_PIECES];                        // the tiles of a pinned bar at the start, or nothing
    List lists[MOST_GATES][ANGLES][4];            // for each state: the tiles; what the turn to the next one runs over; places to push from for that, and
                                                  // for the turn to the one before: tile + direction << 15 + (piece * 8 + move) << 17
    Shape nobody;                                 // no tiles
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

// The places beside a crate from which an ant pushes in direction d, in order along the side. A place in a gap one tile deep is no
// use: the crate would run over it. Sokoban: the outermost place of every row first and then those with crate behind them, which
// may be in a hole.
inline int beside(Shape &s, int d, int (&at)[MOST_TILES][2]) {
  int n = 0;
  for (int deep : upTo{1 + !!forms}) for (int a = -1; a <= (DX[d] ? s.h : s.w); a++) for (int b = -1; b <= (DX[d] ? s.w : s.h); b++) {
    int u = DX[d] ? b : a, v = DX[d] ? a : b;      // a runs along the side
    if (s.has(u, v) || !s.has(u + DX[d], v + DY[d]) || s.has(u - DX[d], v - DY[d])) continue;
    bool in = false;
    for (int k = 2; forms && k <= REACH; k++) in |= s.has(u - k * DX[d], v - k * DY[d]);
    if (in == deep && n < MOST_TILES) { at[n][0] = u; at[n++][1] = v; }
  }
  return n;
}
// Groups of four neighbours in that order. Sokoban: they reach from end to end, and the last number is for any other four; see useLeg().
inline void findStands(Shape &s) {
  for (int side : upTo{4}) {
    int at[MOST_TILES][2];
    const int n = beside(s, pushDir(side), at), most = STANDS - !!forms;
    const int groups = s.stands[side] = n < 4 ? 0 : n - 3 < most ? n - 3 : most;
    for (int g : upTo{groups}) {
      // Middle group first, so that a planner with room for only one takes the balanced one.
      int first = groups == n - 3 ? ((n - 4) / 2 + g) % groups : forms ? (n - 4) * ((g + 1) % most) / 2 : ((n - 4) * (2 * ((g + 1) % STANDS) + 1)) / (2 * STANDS);
      for (int i : upTo{4}) copy(s.slot[side][g][i], at[first + i]);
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
inline bool sameShape(Shape &a, Shape &b) {
  if (a.n != b.n || a.w != b.w || a.h != b.h) return false;
  for (int i : upTo{a.n}) if (!b.on[a.y[i]][a.x[i]]) return false;
  return true;
}
