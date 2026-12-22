// The ant's map: 0 unknown, 1 floor (also under crates), 2 wall. Stored as a dense box around the
// known floor plus one tile, 18 base-3 digits per value, so a value has at most 9 decimal digits.
#pragma once
#include <initializer_list>
#include "state.hpp"

constexpr int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};  // N E S W
constexpr int S = 160, MID = 80, EDGE = 4;
constexpr int SLOTS = 47, PER_SLOT = 18;
static const char MAP_KEYS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstu";
static_assert(sizeof MAP_KEYS == SLOTS + 1, "one key per slot");
// { } + map entries "A":999999999, + reserved entries "0":2147483647, less the last comma.
static_assert(2 + SLOTS * 14 + META_KEYS * 15 - 1 <= 1024, "memory limit");

// Large arrays are static: they live in linear memory, not on the 64 KiB stack.
static unsigned char grid[S][S], other[S][S];

inline bool inside(int x, int y) { return x >= EDGE && y >= EDGE && x < S - EDGE && y < S - EDGE; }
inline bool floorAt(int x, int y) { return x >= 0 && y >= 0 && x < S && y < S && grid[y][x] == 1; }
// Is the whole rectangle, with this many tiles around it, where floor may be stored?
inline bool holds(const Rect &r, int margin) {
  return r.x - margin >= EDGE && r.y - margin >= EDGE && r.x + r.w + margin <= S - EDGE && r.y + r.h + margin <= S - EDGE;
}

template <class M> void unpack(const M &m, const Rect &b, unsigned char (*g)[S]) {
  int n = 0, v = 0;
  for (int y = b.y; y < b.y + b.h; y++)
    for (int x = b.x; x < b.x + b.w; x++, n++) {
      if (n % PER_SLOT == 0) { char k[2] = {MAP_KEYS[n / PER_SLOT], 0}; v = m[k]; }
      if (x >= 0 && y >= 0 && x < S && y < S) g[y][x] = v % 3;
      v /= 3;
    }
}
inline Rect floorBox() {
  Rect r{};
  for (int y = 1; y < S - 1; y++)
    for (int x = 1; x < S - 1; x++)
      if (grid[y][x] == 1) r.add(x, y);
  return r.w ? Rect{r.x - 1, r.y - 1, r.w + 2, r.h + 2} : r;
}
inline bool fits(const Rect &b) { return b.w < 128 && b.h < 128 && b.w * b.h <= SLOTS * PER_SLOT; }
// A map box reaches one tile past the floor on every side, so both of its corners are checked.
inline bool validBox(const Rect &b) { return b.w >= 3 && b.h >= 3 && fits(b) && holds(b, -1); }
inline void pack(const Rect &b) {
  int size = b.w * b.h;
  for (int n = 0; n < size; n += PER_SLOT) {
    int v = 0;
    for (int i = n + PER_SLOT - 1; i >= n; i--) v = v * 3 + (i < size ? grid[b.y + i / b.w][b.x + i % b.w] : 0);
    char k[2] = {MAP_KEYS[n / PER_SLOT], 0};
    memory[k] = v;
  }
}

// Breadth-first search from one tile. After it, seen[y][x] is true for reached tiles, order[] holds
// them nearest first, dist[][] the distance and way[][] the first step towards them.
static bool seen[S][S];
static short dist[S][S];
static unsigned char way[S][S];
static int order[S * S];
template <class Open, class Goal> int search(int x, int y, Open open, Goal goal) {
  for (auto &row : seen) for (bool &b : row) b = false;
  int head = 0, tail = 0;
  order[tail++] = y * S + x; seen[y][x] = true; dist[y][x] = 0; way[y][x] = 4;
  while (head < tail) {
    int at = order[head++], a = at % S, b = at / S;
    if (goal(a, b)) return at;
    for (int k = 0; k < 4; k++) {
      int c = a + DX[k], d = b + DY[k];
      if (!inside(c, d) || seen[d][c] || !open(c, d)) continue;
      seen[d][c] = true; dist[d][c] = dist[b][a] + 1; way[d][c] = way[b][a] == 4 ? k : way[b][a];
      order[tail++] = d * S + c;
    }
  }
  return -1 - tail;  // not found; -1 - result tiles were reached
}
