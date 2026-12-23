// Plans whole boards with the solver's planner, then replays every push on the board.
// stdin: number of boards; per board "name W H N", H rows of tiles (a + code of src/codec.hpp), N starts.
#include "fake_engine.hpp"
#include "ants.hpp"
#include "../../src/main.cpp"
#include <chrono>
#include <vector>
#define CHECK(x) do { if (!(x)) { printf("FAILED %s line %d: %s\n", name, __LINE__, #x); bad = true; goto next; } } while (0)
int main() {
  int boards; bool failed = false;
  if (scanf("%d", &boards) != 1) return 1;
  while (boards--) {
    static char name[256], line[4096];
    int w, h, n; bool bad = false;
    if (scanf("%255s %d %d %d", name, &w, &h, &n) != 4) return 1;
    me = State{}; __builtin_memset(grid, 0, sizeof grid);
    int ox = (S - w) / 2, oy = (S - h) / 2;
    for (int y = 0; y < h; y++) { if (scanf("%4095s", line) != 1) return 1; for (int x = 0; x < w; x++) grid[oy + y][ox + x] = line[x] - 'a'; }
    for (int i = 0; i < n; i++) { int x, y; if (scanf("%d %d", &x, &y) != 2) return 1; if (!i) { me.x = ox + x; me.y = oy + y; } }
    me.id = 0; me.roster = (1 << n) - 1; me.family = SOLIDS;
    {
      bool fits = finishMap();
      Rect b = fits ? me.box : knownBox();
      if (!fits) { search(me.x, me.y, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y); }, nowhere); for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (!seen[y][x] && !startCrate(x, y) && b.has(x, y)) grid[y][x] = WALL; me.box = b; }
      CHECK(findCrates(b)); CHECK(findGoals(b));
      Plan &p = me.plan;
      int legs = 0, found = findPlaces(n), pushes = 0, turns = 0;
      CHECK(found == n);
      auto t0 = std::chrono::steady_clock::now();
      CHECK(planAll(b, p, places[0][0], places[0][1], n - 4, &legs));
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      int hx = places[0][0], hy = places[0][1], cx[MAX_CRATES], cy[MAX_CRATES];
      for (int c = 0; c < crates; c++) { cx[c] = homeX[c]; cy[c] = homeY[c]; }
      for (int k = 0; k < p.crates; k++) {
        int c = p.crate[k]; const Shape &s = shapes[c];
        CHECK(planStep(b, p, k, hx, hy));
        turns += route.turns;
        Route r = route;
        int x = cx[c], y = cy[c];
        auto free = [&](int a, int e) {
          if (!floorAt(a, e)) return false;
          for (int o = 0; o < crates; o++) if (o != c && shapes[o].has(a - cx[o], e - cy[o])) return false;
          for (int i = 0; i < p.parks; i++) if (a == b.x + p.park[i] % b.w && e == b.y + p.park[i] / b.w) return false;
          return true;
        };
        auto group = [&](int stand) { return s.slot[stand / 4][stand % 4]; };
        for (int l = 0; l < r.legs; l++) {
          CHECK(r.len[l] > 0);                      // the crew would skip such a leg without walking it
          if (l && r.stand[l] != r.stand[l - 1]) {
            CHECK(rehearse(s, x, y, group(r.stand[l - 1]), group(r.stand[l])));
            for (int t = 0; t <= dance.length; t++) for (int i = 0; i < 4; i++) {   // the engine's rules for walking
              int at = dance.at[i][t]; CHECK(free(at % S, at / S) && !s.has(at % S - x, at / S - y));
              for (int j = 0; j < 4; j++) if (i != j) { CHECK(at != dance.at[j][t]); if (t) CHECK(at != dance.at[j][t - 1]); }
            }
          }
          int d = pushDir(r.stand[l] / 4);
          for (int i = 0; i < r.len[l]; i++) {
            for (int j = 0; j < 4; j++) {
              int a = group(r.stand[l])[j][0], e = group(r.stand[l])[j][1];
              CHECK(free(x + a, y + e) && s.has(a + DX[d], e + DY[d]) && !s.has(a, e));
            }
            x += DX[d]; y += DY[d]; pushes++;
            for (int j = 0; j < s.n; j++) CHECK(free(x + s.x[j], y + s.y[j]));
          }
        }
        cx[c] = x; cy[c] = y; CHECK(x == b.x + p.goal[k] % b.w && y == b.y + p.goal[k] / b.w);
        const int *end = group(r.stand[r.legs - 1])[1]; hx = x + end[0]; hy = y + end[1];
      }
      for (int c = 0; c < crates; c++) for (int j = 0; j < shapes[c].n; j++) CHECK(grid[cy[c] + shapes[c].y[j]][cx[c] + shapes[c].x[j]] & GOAL);
      printf("%s: %d crates, %d pushes, %d turns, at most %d legs, %d parked, planned in %.0f ms, map %d bits\n", name, crates, pushes, turns, legs, p.parks, ms, fits ? me.size * 8 : -1);
    }
  next: failed |= bad; fflush(stdout);
  }
  return failed;
}
