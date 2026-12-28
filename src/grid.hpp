// The working map and searches on it. The grid is a window on the shared frame: every turn it is laid
// so that the map box is in the middle. Positions in memory count in the frame, positions in the code
// count in the grid.
#pragma once
#include "codec.hpp"

constexpr int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};  // N E S W
constexpr int EDGE = 3, SPAN = S - 2 * EDGE;                  // an ant starts at (MID, MID) in its own frame

// Large arrays are static: they live in linear memory, not on the 64 KiB stack.
static unsigned char grid[S][S];
template <class T> T &on(T (&map)[S][S], int spot) { return map[spot / S][spot % S]; }

inline bool inside(int x, int y) { return x >= EDGE && y >= EDGE && x < S - EDGE && y < S - EDGE; }
inline bool floorAt(int x, int y) { return (unsigned)x < S && (unsigned)y < S && grid[y][x] & FLOOR; }
inline bool by(int x, int y, int gx, int gy, int r) { return x - gx <= r && gx - x <= r && y - gy <= r && gy - y <= r; }
inline bool startCrate(int x, int y) { return grid[y][x] & CRATE; }
inline bool freeFloor(int x, int y) { return floorAt(x, y) && !startCrate(x, y); }
inline bool holds(const Rect &r) { return r.x >= EDGE && r.y >= EDGE && r.x + r.w <= S - EDGE && r.y + r.h <= S - EDGE; }

template <class F> void each(F f) { for (int y : upTo{S}) for (int x : upTo{S}) f(x, y); }
inline int steps(int x, int y) { return (x < 0 ? -x : x) + (y < 0 ? -y : y); }
inline unsigned roll(int v) { return (unsigned)v * 2654435761u; }  // looks random
inline unsigned mix(unsigned h, int v) { return (h ^ (unsigned)v) * 16777619u; }  // one step of a hash
// Does a known tile touch one that is not known?
inline bool edge(const unsigned char (&map)[S][S], int x, int y) { return !map[y - 1][x] || !map[y + 1][x] || !map[y][x - 1] || !map[y][x + 1]; }
inline Rect knownBox() {
  Rect r{};
  each([&](int x, int y) { if (grid[y][x]) r.add(x, y); });
  return r;
}
// Codes the part of the grid inside b. codeSize is -1 if it does not fit in an exploring ant's memory.
inline void encodeGrid(Rect &b) {
  for (int y : upTo{b.h + 1}) for (int x : upTo{b.w + 1}) cells[y][x] = grid[b.y + y][b.x + x];  // and nothing around it, for plain()
  encode(b.w, b.h);
}
// Hash of the tiles themselves and where they lie in the frame, never of the coded bits.
inline int hashGrid(Rect &b, int baseX, int baseY) {
  unsigned h = 1;
  for (int v : {b.x + baseX, b.y + baseY, b.w, b.h}) h = mix(h, v);
  for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) h = mix(h, grid[y][x]);
  h ^= h >> 15;
  return (h & 0xFFFFF) | 1;
}

// Breadth-first search from one tile. After it, seen[y][x] is true for reached tiles, order[] holds
// them nearest first, dist[][] the distance and way[][] the first step towards them.
static bool seen[S][S];
static short dist[S][S];
static unsigned char way[S][S];
static unsigned short order[S * S];
template <class Open, class Goal> int search(int x, int y, Open open, Goal goal) {
  wipe(seen);
  int head = 0, tail = 0;
  order[tail++] = y * S + x; seen[y][x] = true; dist[y][x] = 0; way[y][x] = 4;
  while (head < tail) {
    int at = order[head++], a = at % S, b = at / S;
    if (goal(a, b)) return at;
    for (int k : upTo{4}) {
      int c = a + DX[k], d = b + DY[k];
      if (!inside(c, d) || seen[d][c] || !open(c, d)) continue;
      seen[d][c] = true; dist[d][c] = dist[b][a] + 1; way[d][c] = way[b][a] == 4 ? k : way[b][a];
      order[tail++] = d * S + c;
    }
  }
  return -1 - tail;  // not found; -1 - result tiles were reached
}
inline bool nowhere(int, int) { return false; }
template <class Open> int reach(int x, int y, Open open) { return -1 - search(x, y, open, nowhere); }  // all tiles; how many
