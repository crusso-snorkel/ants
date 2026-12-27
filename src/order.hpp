// Which crate goes where, in what order; and where everyone else waits meanwhile.
#pragma once
#include "route.hpp"
#include "spots.hpp"

constexpr int MOST_SEARCHES = 1000;
static int nowX[MAX_CRATES], nowY[MAX_CRATES];    // corners of the crates while planning
static int goalCount[MAX_CRATES];
static Route route;                               // the last route found

// Walls, unknown tiles and all crates but one.
inline void layObstacles(int except) {
  each([](int x, int y) { solid[y][x] = !floorAt(x, y); });
  for (int c : upTo{crates}) if (c != except) stamp(solid, c, nowX[c], nowY[c], true);
}
inline void layParked(Rect &b, Plan &p) {
  for (int i : upTo{p.parks}) solid[b.atY(p.park[i])][b.atX(p.park[i])] = true;
}

// Every place where all tiles of a crate would lie on goal tiles. Goal areas that touch each other can
// allow more places than are right; the order search only accepts places that do not overlap.
inline bool findGoals(Rect &b) {
  int tiles = 0, needed = 0;
  for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) tiles += (grid[y][x] & GOAL) != 0;
  for (int c : upTo{crates}) {
    Shape &s = shapes[c];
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

// Depth-first search over the order, nearest crate first. All other crates are obstacles.
struct Order {
  Rect &b;
  Plan &p;
  int searches = 0, known = 0;
  static constexpr int MOST_KNOWN = 1000;
  static inline unsigned dead[MOST_KNOWN];        // arrangements from which nothing works
  bool go(int hx, int hy, int left) {
    if (!left) return true;
    layObstacles(-1);
    int reached = reach(hx, hy, [&](int x, int y) { return !solid[y][x]; });
    // Only the arrangement matters, not how it came about. Crates of one shape are interchangeable. The
    // crew counts by the area it can walk in: a crate may close a passage behind it or ahead of it.
    unsigned h = S * S;
    for (int i : upTo{reached}) if (order[i] < h) h = order[i];
    for (int c : upTo{crates}) {
      int kind = 0;
      while (!sameShape(shapes[kind], shapes[c])) kind++;
      unsigned one = 2166136261;
      for (int v : {nowX[c], nowY[c], left >> c & 1, kind}) one = mix(one, v);
      h += one ^ one >> 15;
    }
    for (int i : upTo{known}) if (dead[i] == h) return false;
    int far[MAX_CRATES];
    for (int c : upTo{crates}) {
      far[c] = 9999;
      if (left >> c & 1) for (int i : upTo{shapes[c].n}) for (int k : upTo{4}) {
        int x = nowX[c] + shapes[c].x[i] + DX[k], y = nowY[c] + shapes[c].y[i] + DY[k];
        if (seen[y][x] && dist[y][x] < far[c]) far[c] = dist[y][x];
      }
    }
    int tried = 0;
    while (true) {
      int c = -1;
      for (int i : upTo{crates}) if (!(tried >> i & 1) && far[i] < 9999 && (c < 0 || far[i] < far[c])) c = i;
      if (c < 0) break;
      tried |= 1 << c;
      int open[MOST_GOALS][2], count = 0;
      for (int g : upTo{goalCount[c]}) {
        if (!hits(goalTaken, c, goals[c][g][0], goals[c][g][1])) { copy(open[count], goals[c][g]); count++; }
      }
      while (count) {
        if (++searches > MOST_SEARCHES) return false;
        layObstacles(c);
        if (!planRoute(shapes[c], nowX[c], nowY[c], open, count, hx, hy, route)) break;
        int ex = route.endX, ey = route.endY, ox = nowX[c], oy = nowY[c], last = route.stand[route.legs - 1];
        const int *end = shapes[c].group(last)[1];
        p.crate[p.crates] = c; p.goal[p.crates++] = b.number(ex, ey);
        nowX[c] = ex; nowY[c] = ey; stamp(goalTaken, c, ex, ey, true);
        if (go(ex + end[0], ey + end[1], left & ~(1 << c))) return true;
        p.crates--; nowX[c] = ox; nowY[c] = oy; stamp(goalTaken, c, ex, ey, false);
        for (int i = 0; i < count; i++) if (open[i][0] == ex && open[i][1] == ey) {
          if (i != --count) copy(open[i], open[count]);
        }
      }
    }
    if (known < MOST_KNOWN && searches <= MOST_SEARCHES) dead[known++] = h;
    return false;
  }
};

// Reconstruct the board after k deliveries, also for the crew and pack bearers.
inline void afterCrates(Rect &b, Plan &p, int k) {
  copy(nowX, homeX); copy(nowY, homeY);
  for (int i : upTo{k}) { nowX[p.crate[i]] = b.atX(p.goal[i]); nowY[p.crate[i]] = b.atY(p.goal[i]); }
}
inline bool planStep(Rect &b, Plan &p, int k, int hx, int hy) {
  afterCrates(b, p, k);
  int c = p.crate[k], goal[1][2] = {{b.atX(p.goal[k]), b.atY(p.goal[k])}};
  layObstacles(c);
  layParked(b, p);
  return planRoute(shapes[c], nowX[c], nowY[c], goal, 1, hx, hy, route);
}

// Mark every tile needed by the current route and return the crew's next starting place.
inline void markRoute(Tiles &to, int c, int margin, int &hx, int &hy) {
  Shape &s = shapes[c];
  int x = nowX[c], y = nowY[c];
  auto sweep = [&] { for (int i : upTo{s.n}) room(to, x + s.x[i], y + s.y[i], margin); };
  sweep();
  for (int l : upTo{route.legs}) {
    int d = pushDir(route.stand[l] / 4);
    if (l && route.stand[l] != route.stand[l - 1] && rehearse(s, x, y, s.group(route.stand[l - 1]), s.group(route.stand[l])))
      for (int i : upTo{4}) for (int t = 0; t <= dance.length; t++) on(to, dance.at[i][t]) = true;
    for (int j = route.len[l]; j--;) { x += DX[d]; y += DY[d]; sweep(); }
  }
  const int *end = s.group(route.stand[route.legs - 1])[1];
  hx = x + end[0]; hy = y + end[1];
}

// Plans everything: the order, and n parking places off all routes that leave every route possible.
inline bool planAll(Rect &b, Plan &p, int hx, int hy, int n, int *legs) {
  p.crates = p.parks = 0;
  p.home = b.number(hx, hy);
  wipe(goalTaken);
  afterCrates(b, p, 0);
  int left = (1 << crates) - 1;
  for (int c : upTo{crates}) {
    for (int g : upTo{goalCount[c]}) if (goals[c][g][0] == homeX[c] && goals[c][g][1] == homeY[c]) {
      left &= ~(1 << c); stamp(goalTaken, c, homeX[c], homeY[c], true); break;
    }
  }
  if (!Order{b, p}.go(hx, hy, left)) return false;
  static int place[IDS][2];
  for (int margin = 1; margin <= 3; margin++) {
    avoidNothing();
    p.parks = 0; *legs = 0;
    int x0 = hx, y0 = hy;
    for (int k : upTo{p.crates}) {
      if (!planStep(b, p, k, x0, y0)) return false;
      if (route.legs > *legs) *legs = route.legs;
      markRoute(avoid, p.crate[k], margin, x0, y0);
    }
    if (!p.crates || n <= 0) return true;
    // Best where nobody has to cross the crew's way to get there: two streams in a narrow lane would jam.
    const int from[2] = {hx, hy};
    if (pick(p.crate[0], n, false, place, from) < n && pick(p.crate[0], n, false, place) < n) return false;
    for (int i : upTo{n}) p.park[i] = b.number(place[i][0], place[i][1]);
    p.parks = n;
    // Parked ants must not cut anything off, also once the crates have moved.
    bool good = true;
    x0 = hx; y0 = hy;
    for (int k = 0; k < p.crates && good; k++) {
      good = planStep(b, p, k, x0, y0);
      if (!good) break;
      if (route.legs > *legs) *legs = route.legs;
      const int *end = shapes[p.crate[k]].group(route.stand[route.legs - 1])[1];
      x0 = route.endX + end[0]; y0 = route.endY + end[1];
    }
    if (good) return true;
  }
  return false;
}
