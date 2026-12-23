// Can today's crew walk an offline plan? Every journey goes through planRoute() of src/ (stands, side changes step by step), on the whole map with true shapes.
// stdin: "name W H N journeys", rows, per crate n x y pairs, crew x y, per journey crate x y. LEGS: compiled with a longer limit.
#include "fake_engine.hpp"
#include "ants.hpp"
#include "main.cpp"
int main() {
  char name[64], line[512]; int w, h, n, j;
  while (scanf("%63s %d %d %d %d", name, &w, &h, &n, &j) == 5) {
    wipe(grid); int ox = (S - w) / 2, oy = (S - h) / 2; crates = n;
    for (int y = 0; y < h; y++) { scanf("%511s", line); for (int x = 0; x < w; x++) grid[oy + y][ox + x] = line[x] == '#' ? WALL : FLOOR; }
    for (int c = 0; c < n; c++) { Shape &s = shapes[c]; s = Shape{}; int x, y; scanf("%d %d %d", &s.n, &x, &y); nowX[c] = ox + x; nowY[c] = oy + y;
      for (int i = 0; i < s.n; i++) { scanf("%d %d", &s.x[i], &s.y[i]); s.on[s.y[i]][s.x[i]] = true; if (s.x[i] >= s.w) s.w = s.x[i] + 1; if (s.y[i] >= s.h) s.h = s.y[i] + 1; } findStands(s); }
    int hx, hy, most = 0, turns = 0, legs = 0, bad = 0, firstBad = -1; scanf("%d %d", &hx, &hy); hx += ox; hy += oy;
    for (int i = 0; i < j; i++) { int c, goal[1][2]; scanf("%d %d %d", &c, &goal[0][0], &goal[0][1]); goal[0][0] += ox; goal[0][1] += oy; layObstacles(c);
      if (!planRoute(shapes[c], nowX[c], nowY[c], goal, 1, hx, hy, route)) { bad++; if (firstBad < 0) firstBad = i; if (solid[hy][hx]) { hx = hx; } }
      else { turns += route.turns; legs += route.legs; if (route.legs > most) most = route.legs; const int *e = shapes[c].slot[route.stand[route.legs - 1] / 4][route.stand[route.legs - 1] % 4][1]; hx = route.endX + e[0]; hy = route.endY + e[1]; }
      nowX[c] = goal[0][0]; nowY[c] = goal[0][1]; }
    printf("{\"task\": \"%s\", \"journeys\": %d, \"refused\": %d, \"first_refused\": %d, \"legs\": %d, \"most_legs\": %d, \"turns\": %d}\n", name, j, bad, firstBad, legs, most, turns); fflush(stdout);
  }
}
