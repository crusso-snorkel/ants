// Which crate goes where, in what order; and where everyone else waits meanwhile.
#pragma once
#include "route.hpp"
#include "spots.hpp"

constexpr int MOST_GOALS = 48, MOST_SEARCHES = 1000;
static int nowX[MAX_CRATES], nowY[MAX_CRATES];    // corners of the crates while planning
static int goals[MAX_CRATES][MOST_GOALS][2], goalCount[MAX_CRATES];
static Route route;                               // the last route found
static bool goalTaken[S][S];

// Walls, unknown tiles and all crates but one.
inline void layObstacles(int except) {
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) solid[y][x] = !floorAt(x, y);
  for (int c = 0; c < crates; c++) if (c != except)
    for (int i = 0; i < shapes[c].n; i++) solid[nowY[c] + shapes[c].y[i]][nowX[c] + shapes[c].x[i]] = true;
}
inline void layParked(const Rect &b, const Plan &p) {
  for (int i = 0; i < p.parks; i++) solid[b.y + p.park[i] / b.w][b.x + p.park[i] % b.w] = true;
}

// Every place where all tiles of a crate would lie on goal tiles. Goal areas that touch each other can
// allow more places than are right; the order search only accepts places that do not overlap.
inline bool findGoals(const Rect &b) {
  int tiles = 0, needed = 0;
  for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) tiles += (grid[y][x] & GOAL) != 0;
  for (int c = 0; c < crates; c++) {
    const Shape &s = shapes[c];
    needed += s.n; goalCount[c] = 0;
    for (int y = b.y; y + s.h <= b.y + b.h; y++) for (int x = b.x; x + s.w <= b.x + b.w; x++) {
      bool all = true;
      for (int i = 0; i < s.n && all; i++) all = grid[y + s.y[i]][x + s.x[i]] & GOAL;
      if (!all) continue;
      if (goalCount[c] == MOST_GOALS) return false;
      goals[c][goalCount[c]][0] = x; goals[c][goalCount[c]++][1] = y;
    }
    if (!goalCount[c]) return false;
  }
  return needed == tiles;
}
inline void takeGoal(int c, int x, int y, bool on) {
  for (int i = 0; i < shapes[c].n; i++) goalTaken[y + shapes[c].y[i]][x + shapes[c].x[i]] = on;
}

// Depth-first search over the order, nearest crate first. All other crates are obstacles.
struct Order {
  const Rect &b;
  Plan &p;
  int searches = 0, known = 0;
  static constexpr int MOST_KNOWN = 1000;
  static inline unsigned dead[MOST_KNOWN];        // arrangements from which nothing works
  bool go(int hx, int hy, int left) {
    if (!left) return true;
    layObstacles(-1);
    int reached = -1 - search(hx, hy, [&](int x, int y) { return !solid[y][x]; }, nowhere);
    // Only the arrangement matters, not how it came about. Crates of one shape are interchangeable. The
    // crew counts by the area it can walk in: a crate may close a passage behind it or ahead of it.
    unsigned h = S * S;
    for (int i = 0; i < reached; i++) if (order[i] < h) h = order[i];
    for (int c = 0; c < crates; c++) {
      int kind = 0;
      while (!sameShape(shapes[kind], shapes[c])) kind++;
      unsigned one = 2166136261u;
      for (int v : {nowX[c], nowY[c], left >> c & 1, kind}) one = (one ^ (unsigned)v) * 16777619u;
      h += one ^ one >> 15;
    }
    for (int i = 0; i < known; i++) if (dead[i] == h) return false;
    int far[MAX_CRATES];
    for (int c = 0; c < crates; c++) {
      far[c] = 9999;
      if (left >> c & 1) for (int i = 0; i < shapes[c].n; i++) for (int k = 0; k < 4; k++) {
        int x = nowX[c] + shapes[c].x[i] + DX[k], y = nowY[c] + shapes[c].y[i] + DY[k];
        if (seen[y][x] && dist[y][x] < far[c]) far[c] = dist[y][x];
      }
    }
    int tried = 0;
    while (true) {
      int c = -1;
      for (int i = 0; i < crates; i++) if (!(tried >> i & 1) && far[i] < 9999 && (c < 0 || far[i] < far[c])) c = i;
      if (c < 0) break;
      tried |= 1 << c;
      int open[MOST_GOALS][2], count = 0;
      for (int g = 0; g < goalCount[c]; g++) {
        bool clear = true;
        for (int i = 0; i < shapes[c].n; i++) clear = clear && !goalTaken[goals[c][g][1] + shapes[c].y[i]][goals[c][g][0] + shapes[c].x[i]];
        if (clear) { open[count][0] = goals[c][g][0]; open[count++][1] = goals[c][g][1]; }
      }
      while (count) {
        if (++searches > MOST_SEARCHES) return false;
        layObstacles(c);
        if (!planRoute(shapes[c], nowX[c], nowY[c], open, count, hx, hy, b, route)) break;
        int ex = route.endX, ey = route.endY, ox = nowX[c], oy = nowY[c], last = route.stand[route.legs - 1];
        const int *end = shapes[c].slot[last / 4][last % 4][1];
        p.crate[p.crates] = c; p.goal[p.crates++] = (ey - b.y) * b.w + ex - b.x;
        nowX[c] = ex; nowY[c] = ey; takeGoal(c, ex, ey, true);
        if (go(ex + end[0], ey + end[1], left & ~(1 << c))) return true;
        p.crates--; nowX[c] = ox; nowY[c] = oy; takeGoal(c, ex, ey, false);
        for (int i = 0; i < count; i++) if (open[i][0] == ex && open[i][1] == ey) {
          open[i][0] = open[count - 1][0]; open[i][1] = open[count - 1][1]; count--;
        }
      }
    }
    if (known < MOST_KNOWN && searches <= MOST_SEARCHES) dead[known++] = h;
    return false;
  }
};

// The route for step k of a plan, with all crates and parked ants where they will be by then.
// The crew comes from (hx, hy). Every pusher works this out for itself, and gets the same answer.
inline bool planStep(const Rect &b, const Plan &p, int k, int hx, int hy) {
  for (int c = 0; c < crates; c++) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
  for (int i = 0; i < k; i++) { nowX[p.crate[i]] = b.x + p.goal[i] % b.w; nowY[p.crate[i]] = b.y + p.goal[i] / b.w; }
  int c = p.crate[k], goal[1][2] = {{b.x + p.goal[k] % b.w, b.y + p.goal[k] / b.w}};
  layObstacles(c);
  layParked(b, p);
  return planRoute(shapes[c], nowX[c], nowY[c], goal, 1, hx, hy, b, route);
}

// Orders four ants over the places of a route's first leg so that their walks add up to the least.
// from: tiles where they stand. who[slot] = index into from.
inline void assignSlots(const Shape &s, int cx, int cy, int stand, const int (*from)[2], int *who) {
  int walk[4][4], best = 1 << 30;
  for (int i = 0; i < 4; i++) {
    search(from[i][0], from[i][1], [&](int x, int y) { return !solid[y][x] && !s.has(x - cx, y - cy); }, nowhere);
    for (int j = 0; j < 4; j++) {
      const int *q = s.slot[stand / 4][stand % 4][j];
      walk[i][j] = seen[cy + q[1]][cx + q[0]] ? dist[cy + q[1]][cx + q[0]] : 999;
    }
  }
  for (int code = 0; code < 256; code++) {
    int r[4] = {code & 3, code >> 2 & 3, code >> 4 & 3, code >> 6}, used = 0, sum = 0;
    for (int i = 0; i < 4; i++) { used |= 1 << r[i]; sum += walk[i][r[i]] * walk[i][r[i]]; }  // squares favour equal walks
    if (used == 15 && sum < best) { best = sum; for (int i = 0; i < 4; i++) who[r[i]] = i; }
  }
}

// Plans everything: the order, and n parking places off all routes that leave every route possible.
inline bool planAll(const Rect &b, Plan &p, int hx, int hy, int n, int *legs) {
  p.crates = p.parks = 0;
  p.home = (hy - b.y) * b.w + hx - b.x;
  __builtin_memset(goalTaken, 0, sizeof goalTaken);
  int left = (1 << crates) - 1;
  for (int c = 0; c < crates; c++) {
    nowX[c] = homeX[c]; nowY[c] = homeY[c];
    for (int g = 0; g < goalCount[c]; g++) if (goals[c][g][0] == homeX[c] && goals[c][g][1] == homeY[c]) {
      left &= ~(1 << c); takeGoal(c, homeX[c], homeY[c], true); break;
    }
  }
  if (!Order{b, p}.go(hx, hy, left)) return false;
  static int place[IDS][2];
  for (int margin = 1; margin <= 3; margin++) {
    avoidNothing();
    p.parks = 0; *legs = 0;
    int x0 = hx, y0 = hy;
    for (int k = 0; k < p.crates; k++) {
      const Shape &s = shapes[p.crate[k]];
      if (!planStep(b, p, k, x0, y0)) return false;
      if (route.legs > *legs) *legs = route.legs;
      int x = nowX[p.crate[k]], y = nowY[p.crate[k]];
      auto sweep = [&] { for (int i = 0; i < s.n; i++) avoidTile(x + s.x[i], y + s.y[i], margin); };
      auto places = [&](int stand) { return s.slot[stand / 4][stand % 4]; };
      sweep();
      for (int l = 0; l < route.legs; l++) {
        int d = pushDir(route.stand[l] / 4);
        if (l && route.stand[l] != route.stand[l - 1] && rehearse(s, x, y, places(route.stand[l - 1]), places(route.stand[l])))
          for (int i = 0; i < 4; i++) for (int t = 0; t <= dance.length; t++) avoidTile(dance.at[i][t] % S, dance.at[i][t] / S, 0);
        for (int j = 0; j < route.len[l]; j++) { x += DX[d]; y += DY[d]; sweep(); }
      }
      const int *end = places(route.stand[route.legs - 1])[1];
      x0 = x + end[0]; y0 = y + end[1];
    }
    if (!p.crates || n <= 0) return true;
    // Best where nobody has to cross the crew's way to get there: two streams in a narrow lane would jam.
    const int from[2] = {hx, hy};
    if (pick(p.crate[0], n, false, place, from) < n && pick(p.crate[0], n, false, place) < n) return false;
    for (int i = 0; i < n; i++) p.park[i] = (place[i][1] - b.y) * b.w + place[i][0] - b.x;
    p.parks = n;
    // Parked ants must not cut anything off, also once the crates have moved.
    bool good = true;
    x0 = hx; y0 = hy;
    for (int k = 0; k < p.crates && good; k++) {
      good = planStep(b, p, k, x0, y0);
      if (!good) break;
      if (route.legs > *legs) *legs = route.legs;
      const int *end = shapes[p.crate[k]].slot[route.stand[route.legs - 1] / 4][route.stand[route.legs - 1] % 4][1];
      x0 = route.endX + end[0]; y0 = route.endY + end[1];
    }
    if (good) return true;
  }
  return false;
}
