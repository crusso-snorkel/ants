// The ring of 20 tiles around a 4x4 crate, and the shortest pushing route.
// Ring tiles are numbered clockwise from the top-left corner. Side s (N E S W) has tiles 5s+1..5s+4.
// Changing side moves all four pushers the same number of ring steps, so they never pass each other.
#pragma once
#include "grid.hpp"

constexpr int SIDE = 4, RING = 20;
inline void ringTile(int i, int cx, int cy, int &x, int &y) {
  i = (i % RING + RING) % RING;
  int s = i / 5, k = i % 5 - 1;  // k == -1: the corner before side s
  if (s == 0) { x = cx + k; y = cy - 1; }
  else if (s == 1) { x = cx + SIDE; y = cy + k; }
  else if (s == 2) { x = cx + SIDE - 1 - k; y = cy + SIDE; }
  else { x = cx - 1; y = cy + SIDE - 1 - k; }
}
inline int ringIndex(int x, int y, int cx, int cy) {
  for (int i = 0; i < RING; i++) { int a, b; ringTile(i, cx, cy, a, b); if (a == x && b == y) return i; }
  return -1;
}
inline bool ringFree(int from, int to, int cx, int cy) {
  for (int i = from; i <= to; i++) { int x, y; ringTile(i, cx, cy, x, y); if (!floorAt(x, y)) return false; }
  return true;
}
inline int pushDir(int side) { return (side + 2) & 3; }

constexpr int PLAN_TILES = 2048;  // independent of how much map one ant can store
constexpr int STATES = PLAN_TILES * 4;
static int cost[STATES], back[STATES];
static bool closed[STATES];
static int trail[STATES];

// Dijkstra over (crate corner, pushing side). hx, hy: where the crew starts from. Fills the legs.
inline bool planRoute(State &s, int hx, int hy) {
  const Rect &b = s.box;
  auto id = [&](int x, int y, int side) { return ((y - b.y) * b.w + x - b.x) * 4 + side; };
  auto fit = [&](int x, int y) {
    for (int v = 0; v < SIDE; v++) for (int u = 0; u < SIDE; u++) if (!floorAt(x + u, y + v)) return false;
    return true;
  };
  int n = b.w * b.h * 4;
  if (n > STATES) return false;
  for (int i = 0; i < n; i++) { cost[i] = 1 << 28; back[i] = -1; closed[i] = false; }
  s.legs = 0;
  if (s.crate.x == s.goal.x && s.crate.y == s.goal.y) return true;
  // First side: every slot must be reachable while the other three are taken.
  for (int side = 0; side < 4; side++) {
    if (!ringFree(5 * side + 1, 5 * side + 4, s.crate.x, s.crate.y)) continue;
    int far = 0;
    for (int i = 0; i < 4 && far >= 0; i++) {
      int gx, gy;
      ringTile(5 * side + 1 + i, s.crate.x, s.crate.y, gx, gy);
      int at = search(hx, hy, [&](int x, int y) {
        if (x == gx && y == gy) return true;
        if (!floorAt(x, y) || s.crate.has(x, y)) return false;
        int r = ringIndex(x, y, s.crate.x, s.crate.y);
        return !(r > 5 * side && r < 5 * side + 5);
      }, [&](int x, int y) { return x == gx && y == gy; });
      if (at < 0) far = -1;
      else if (dist[gy][gx] > far) far = dist[gy][gx];
    }
    if (far >= 0) cost[id(s.crate.x, s.crate.y, side)] = far + 4;
  }
  int goal = -1;
  while (true) {
    int at = -1;
    for (int i = 0; i < n; i++) if (!closed[i] && cost[i] < 1 << 28 && (at < 0 || cost[i] < cost[at])) at = i;
    if (at < 0) return false;
    closed[at] = true;
    int side = at & 3, x = b.x + (at >> 2) % b.w, y = b.y + (at >> 2) / b.w;
    if (x == s.goal.x && y == s.goal.y) { goal = at; break; }
    auto relax = [&](int to, int c) { if (cost[at] + c < cost[to]) { cost[to] = cost[at] + c; back[to] = at; } };
    int d = pushDir(side), nx = x + DX[d], ny = y + DY[d];
    if (fit(nx, ny)) relax(id(nx, ny, side), 2);
    for (int k = 1; k < 4; k++) {
      if (ringFree(5 * side + 1, 5 * (side + k) + 4, x, y)) relax(id(x, y, (side + k) & 3), 5 * k + 4);
      if (ringFree(5 * (side - k) + 1, 5 * side + 4, x, y)) relax(id(x, y, (side - k) & 3), 5 * k + 4);
    }
  }
  int m = 0;
  for (int at = goal; at >= 0; at = back[at]) trail[m++] = at;
  for (int i = m - 1, prev = -1; i >= 0; prev = trail[i--]) {
    int side = trail[i] & 3;
    bool turned = prev < 0 || side != (prev & 3);
    if (turned || s.len[s.legs - 1] == 63) {
      if (s.legs == MAX_LEGS) return false;
      int l = s.legs++;
      s.side[l] = side; s.len[l] = 0; s.ccw[l] = 0;
      if (prev >= 0 && turned) {
        int from = prev & 3, k = (side - from) & 3, x = b.x + (prev >> 2) % b.w, y = b.y + (prev >> 2) / b.w;
        bool cw = ringFree(5 * from + 1, 5 * (from + k) + 4, x, y);
        bool cc = ringFree(5 * (from - (4 - k)) + 1, 5 * from + 4, x, y);
        s.ccw[l] = cc && (!cw || 4 - k < k);
      }
    }
    if (prev >= 0 && !turned) s.len[s.legs - 1]++;
  }
  return true;
}
// Calls visit(x, y) for every crate position along the route.
template <class V> void alongRoute(const State &s, V visit) {
  int x = s.crate.x, y = s.crate.y;
  visit(x, y);
  for (int i = 0; i < s.legs; i++)
    for (int j = 0; j < s.len[i]; j++) { int d = pushDir(s.side[i]); x += DX[d]; y += DY[d]; visit(x, y); }
}
// Hash of everything the crew must agree on. Uses unpacked tiles, never the JSON text.
inline int planHash(const State &s) {
  unsigned h = 2166136261u;
  auto add = [&](int v) { h = (h ^ (unsigned)v) * 16777619u; };
  for (const Rect *r : {&s.box, &s.crate, &s.goal}) { add(r->x); add(r->y); add(r->w); add(r->h); }
  for (int y = s.box.y; y < s.box.y + s.box.h; y++) for (int x = s.box.x; x < s.box.x + s.box.w; x++) add(floorAt(x, y));
  for (int c : s.crew) add(c);
  add(s.legs); add(s.present); add(s.epoch); add(s.frame);
  for (int i = 0; i < s.legs; i++) { add(s.side[i]); add(s.len[i]); add(s.ccw[i]); }
  h ^= h >> 15;
  return (h & 0x3fffffff) | 1;  // never zero: zero means no plan
}
