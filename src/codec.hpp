// Packs a map into few bits. Every tile is predicted from the tiles above and to the left, with counts
// that start empty for each map, and an arithmetic coder stores only the surprise. Nothing about any
// particular maze is built in; a map with ragged walls simply costs more.
#pragma once
#include "state.hpp"

// 0 unknown, 1 floor, 2 wall; floor may also have CRATE (a crate stood there at the start) and GOAL.
// Piano: PIN is where a pinned piece was at the start, and with NOW it is the hinge for sure. That is all that the map keeps. While the ants look
// at it, CRATE is where the pieces are now, and NOW is where a gate has been turned to; see turnPins().
// No tile is both FLOOR and WALL.
enum Mark { FLOOR = 1, WALL = 2, CRATE = 4, GOAL = 8, PIN = 64, NOW = 128 };
constexpr int S = 160;
static unsigned char cells[S][S];                 // the map being coded, from its box corner
template <class T> T &on(T (&map)[S][S], int spot) { return map[spot / S][spot % S]; }
static unsigned char code[MAP_BYTES + 16];
static int codeSize;                              // bytes, or -1: too big

constexpr int NEAR = 256, WIDE = 1 << 14, MOST = 250;
struct Counts {
  unsigned char tile[NEAR + 2 * WIDE][2][2];      // context, known? or wall?, no or yes
  unsigned short thing[4][256][2];                // crate? or goal? Piano: pinned? a hinge?
};
#ifndef PLAN_STATES
#define PLAN_STATES 24576                         // tiles that a crate's corner can reach, times 4 to 16 ways to stand
#endif
constexpr int MOST_TILES = 100, REACH = 24;       // largest crate, in tiles and across
constexpr int STANDS = 4;                         // different groups of four places on one side
struct Shape {
  int n, w, h, x[MOST_TILES], y[MOST_TILES];      // tiles, from the corner of the bounding box
  bool on[REACH][REACH];
  int stands[4], slot[4][STANDS][4][2];           // side, group, place: from the corner
  auto &group(int stand) const { return slot[stand / 4][stand % 4]; }  // stand = 4 * side + group
  bool has(int u, int v) const { return (unsigned)u < w && (unsigned)v < h && on[v][u]; }
};
// Sokoban: what a crate can look like; tiles of the patch of crate at this place. See sokosearch.hpp.
constexpr int MOST_FORMS = 84;
struct Parts { Shape form[MOST_FORMS]; unsigned char size[S][S]; short steps[4 * REACH * REACH], fits[4 * REACH * REACH]; };
// The planner and the coder never run at the same time.
struct Search {
  unsigned short cost[PLAN_STATES], back[PLAN_STATES], heap[PLAN_STATES], where[PLAN_STATES];
};
static int addedSize;
static unsigned char *added;
inline bool growAdded() {
  long p;
  if (addedSize == (14 << 20) || (p = __builtin_wasm_memory_grow(0, 32)) == -1) return false;
  if (!addedSize) added = (unsigned char *)(p << 16);
  addedSize += 2 << 20;
  return true;
}
alignas(8) static union { Counts counts; Search plan; unsigned char steps[49][1024]; Parts parts; } scratch;

struct Shares {
  unsigned of[MOST + 2];                          // 2^31 / (10 n + 1)
  constexpr Shares() : of() { for (int n : upTo{MOST + 2}) of[n] = 0x80000000 / (n * 10 + 1); }
};
static constexpr Shares SHARE;

struct Coder {
  unsigned low = 0, range = ~0, value = 0;
  int at = 0;
  bool encoding, full = false;
  Coder(bool e) : encoding(e) { if (!e) for (int i = 4; i--;) value = value << 8 | next(); }
  unsigned next() { return at < codeSize ? code[at++] : 0; }
  void put(unsigned b) { if (at < MAP_BYTES) code[at++] = b; else full = true; }
  int bit(int b, unsigned one) {                  // one: the chance of a 1, out of 65536
    unsigned mid = (range >> 16) * one;
    if (!encoding) b = value - low < mid;
    if (b) range = mid; else { low += mid; range -= mid; }
    while (true) {
      if ((low ^ (low + range)) >= (1 << 24)) { if (range >= (1 << 16)) break; range = -low & 0xFFFF; }
      if (encoding) put(low >> 24); else value = value << 8 | next();
      low <<= 8; range <<= 8;
    }
    return b;
  }
  void finish() { unsigned v = low + 0xFFFF; put(v >> 24); put(v >> 16); while (at && !code[at - 1]) at--; }
};

inline void runCoder(Coder &c, int w, int h) {
  Counts &n = scratch.counts;
  wipe(n);
  unsigned weight[2][3] = {1000, 1000, 1000, 1000, 1000, 1000};
  unsigned char down[S] = {};
  auto get = [&](int x, int y) { return x < 0 || y < 0 || x >= w ? 3 : cells[y][x] & 3; };
  auto thing = [&](int x, int y) { return x < 0 || y < 0 || x >= w ? 0 : cells[y][x] >> 2 & 3; };
  auto pin = [&](int x, int y) { return x < 0 || y < 0 ? 0 : cells[y][x] >> 6; };
  for (int y = 0; y < h && !c.full; y++) {
    int left = 0;
    for (int x : upTo{w}) {
      // How long the tile above and the tile to the left have been the same: walls repeat.
      if (y > 1) down[x] = get(x, y - 1) == get(x, y - 2) ? down[x] + (down[x] < 7) : 0;
      left = x > 1 && get(x - 1, y) == get(x - 2, y) ? left + (left < 7) : 0;
      int close = get(x - 1, y) | get(x, y - 1) << 2 | get(x - 1, y - 1) << 4 | get(x + 1, y - 1) << 6;
      unsigned char(*use[3])[2] = {n.tile[close], n.tile[NEAR + (close | get(x + 2, y - 1) << 8 | get(x, y - 2) << 10 | get(x - 2, y) << 12)],
                                   n.tile[NEAR + WIDE + (close | left << 8 | down[x] << 11)]};
      int v = c.encoding ? cells[y][x] : 0;
      for (int q : upTo{2}) {               // known? then wall?
        unsigned p[3], sum = 0;
        unsigned long long mix = 0;
        for (int i : upTo{3}) {
          unsigned char *k = use[i][q];
          p[i] = (unsigned)((unsigned long long)(k[1] * 20 + 1) * SHARE.of[k[0] + k[1]] >> 16);
          mix += (unsigned long long)p[i] * weight[q][i]; sum += weight[q][i];
        }
        unsigned one = (unsigned)mix / sum;       // three weights of at most 21,000: no overflow
        one = one < 40 ? 40 : one > 65496 ? 65496 : one;
        int b = c.bit(q ? v >> 1 & 1 : v > 0, one);
        unsigned scale = (1 << 24) / (b ? one : 65536 - one);
        for (int i : upTo{3}) {
          unsigned char *k = use[i][q];
          if (++k[b] + k[!b] > MOST) { k[0] >>= 1; k[1] >>= 1; }
          unsigned long long g = (unsigned long long)weight[q][i] * (b ? p[i] : 65536 - p[i]) * scale >> 24;
          weight[q][i] = g < 60 ? 60 : g > 21000 ? 21000 : (unsigned)g;
        }
        if (!q && !b) { v = 0; break; }
        if (!c.encoding) v = q && b ? WALL : FLOOR;
      }
      if (v & FLOOR) {
        int around = thing(x - 1, y) | thing(x, y - 1) << 2 | thing(x - 1, y - 1) << 4 | thing(x + 1, y - 1) << 6;
        for (int q = 0; q < (me.family == PIANO && v & CRATE ? 4 : 2); q++) {
          const int bit = q < 2 ? 2 + q : 4 + q;
          if (q > 1) around = 1 + (pin(x - 1, y) | pin(x, y - 1) << 2);
          unsigned short *k = n.thing[q][around];
          unsigned yes = around ? 2 : 1, no = around ? 2 : 200;  // crates and goals are rare
          unsigned one = ((k[1] * 4 + yes) << 16) / ((k[0] + k[1]) * 4 + yes + no);
          one = one < 40 ? 40 : one > 65496 ? 65496 : one;
          int b = c.bit(v >> bit & 1, one);
          if (++k[b] > 2000) { k[0] >>= 1; k[1] >>= 1; }
          if (!c.encoding) v |= b << bit;
        }
      }
      cells[y][x] = v;
    }
  }
}
// A rough map: what touches no floor is all the same, seen or not. For the coder it is wall, for everybody else it is unknown.
inline void plain(int to) {
  if (me.rough && !isMaze()) for (int i : upTo{S * S}) {
    int any = on(cells, i);
    for (int d : {1, -1, S, -S}) if ((unsigned)(i + d) < S * S) any |= on(cells, i + d);
    if (!(any & FLOOR)) on(cells, i) = to;
  }
}
inline void encode(int w, int h) { plain(WALL); Coder c(true); runCoder(c, w, h); c.finish(); codeSize = c.full ? -1 : c.at; }
inline void decode(int w, int h) { wipe(cells); Coder c(false); runCoder(c, w, h); plain(0); }
