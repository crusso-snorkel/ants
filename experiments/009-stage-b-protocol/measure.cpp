// Probe 1. Map sizes with the committed coder (only its output buffer is larger), and the size of mission maps.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fake_engine.hpp>
#define player_id kit_player_id
#include <ants.hpp>
#undef player_id
#define player_id current
#include "../../src/gather.hpp"
#include <vector>
static unsigned char truth[S][S], keep[S][S];
static int bitsOf(const Rect &r) {                 // coded size of the part of the grid inside r
  Rect k{};
  for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) if (grid[y][x]) k.add(x, y);
  if (!k.w) return 0;
  encodeGrid(k); return codeSize * 8;
}
static void split(const Rect &r, int cap, int &n, int &sum) {   // greedy median cuts, like a depot that splits a full keeper
  int s = bitsOf(r);
  if (s <= cap) { n += s > 0; sum += s; return; }
  bool wide = r.w > r.h; int tiles = 0, half = 0, cut = 1;
  for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) tiles += grid[y][x] > 0;
  for (cut = 1; cut < (wide ? r.w : r.h) - 1; cut++) {
    if (wide) for (int y = r.y; y < r.y + r.h; y++) half += grid[y][r.x + cut - 1] > 0;
    else for (int x = r.x; x < r.x + r.w; x++) half += grid[r.y + cut - 1][x] > 0;
    if (half * 2 >= tiles) break;
  }
  Rect a = r, b = r;
  if (wide) { a.w = cut; b.x += cut; b.w -= cut; } else { a.h = cut; b.y += cut; b.h -= cut; }
  split(a, cap, n, sum); split(b, cap, n, sum);
}
int main() {
  int t, w, h, n; char line[256];
  while (scanf("%d %d %d %d", &t, &w, &h, &n) == 4) {
    memset(truth, 0, sizeof truth);
    int ox = (S - w) / 2, oy = (S - h) / 2, floor = 0;
    for (int y = 0; y < h; y++) { if (scanf("%255s", line) != 1) return 1; for (int x = 0; x < w; x++) truth[oy + y][ox + x] = line[x] - 'a'; }
    std::vector<std::pair<int, int>> at(n); for (auto &p : at) { if (scanf("%d %d", &p.first, &p.second) != 2) return 1; p.first += ox; p.second += oy; }
    memcpy(grid, truth, sizeof grid);
    const Rect all{ox, oy, w, h};
    search(at[0].first, at[0].second, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y); }, nowhere);
    static bool reach[S][S]; memcpy(reach, seen, sizeof reach);
    for (auto &r : reach) for (bool b : r) floor += b;
    auto beside = [&](int x, int y) { for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) { int a = x + u, b = y + v; if (a >= 0 && b >= 0 && a < S && b < S && (reach[b][a] || (truth[b][a] & CRATE))) return true; } return false; };
    // seen: what a 5x5 view shows from any reachable tile. skin: reachable floor, crates and the walls touching them.
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
      bool s = false; for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) if (y + v >= 0 && x + u >= 0 && y + v < S && x + u < S) s |= reach[y + v][x + u];
      if (!s && !(grid[y][x] & CRATE)) grid[y][x] = 0;
    }
    int raw = bitsOf(all), tiles[4] = {}, d[4], sum[4], caps[4] = {1300, 1500, 1600, 1700};
    printf("{\"task\": %d, \"w\": %d, \"h\": %d, \"board_tiles\": %d, \"floor\": %d, \"ants\": %d, \"bits_seen\": %d", t, w, h, w * h, floor, n, raw);
    for (int i = 0; i < 4; i++) { d[i] = sum[i] = 0; split(all, caps[i], d[i], sum[i]); }
    printf(", \"keepers_seen\": {\"1300\": [%d, %d], \"1500\": [%d, %d], \"1600\": [%d, %d], \"1700\": [%d, %d]}", d[0], sum[0], d[1], sum[1], d[2], sum[2], d[3], sum[3]);
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (!reach[y][x] && !(grid[y][x] & CRATE)) grid[y][x] = beside(x, y) ? WALL : 0;
    int skin = bitsOf(all);
    for (int i = 0; i < 4; i++) { d[i] = sum[i] = 0; split(all, caps[i], d[i], sum[i]); }
    printf(", \"bits_skin\": %d, \"keepers_skin\": {\"1300\": [%d, %d], \"1500\": [%d, %d], \"1600\": [%d, %d], \"1700\": [%d, %d]}", skin, d[0], sum[0], d[1], sum[1], d[2], sum[2], d[3], sum[3]);
    // Stage A's own finished form: everything unreachable is wall.
    memcpy(grid, truth, sizeof grid); me = State{}; me.id = 0; me.x = at[0].first; me.y = at[0].second;
    baseX = baseY = 0; opened = true;
    if (!finishMap()) return 2;
    printf(", \"bits_filled\": %d, \"why\": %d, \"crates\": %d, \"shapes\": [", me.size * 8, me.why, crates);
    findCrates(me.box);
    for (int c = 0; c < crates; c++) printf("%s[%d, %d, %d]", c ? ", " : "", shapes[c].n, shapes[c].w, shapes[c].h);
    // Open 5x5 squares near ant 0's start: walking distance to the nearest centre with 25, 23, 20 free tiles.
    search(at[0].first, at[0].second, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y); }, nowhere);
    auto openAt = [&](int x, int y) { int k = 0; for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) k += seen[y + v][x + u]; return k; };
    printf("], \"open_at_start\": %d, \"site_distance\": [", openAt(at[0].first, at[0].second));
    int need[3] = {25, 23, 20};
    for (int j = 0; j < 3; j++) { int best = 999; for (int y = 3; y < S - 3; y++) for (int x = 3; x < S - 3; x++) if (seen[y][x] && dist[y][x] < best && openAt(x, y) >= need[j]) best = dist[y][x]; printf("%s%d", j ? ", " : "", best); }
    int far = 0, legs = 0;                         // farthest tile, and straight legs of a shortest path to every start
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (seen[y][x] && dist[y][x] > far) far = dist[y][x];
    printf("], \"farthest\": %d", far);
    // Missions: plan everything once, then keep per crate only what its crew touches; the rest becomes wall.
    static Plan p; int most = 0; Rect b = me.box;
    findGoals(b);
    int hx = at[0].first, hy = at[0].second;
    bool ok = planAll(b, p, hx, hy, n - 4, &most);
    printf(", \"planned\": %d", ok);
    if (ok) {
      static unsigned char full[S][S]; memcpy(full, grid, sizeof full);
      printf(", \"most_legs\": %d, \"missions\": [", most);
      int x0 = hx, y0 = hy, together = 0; static bool any[S][S]; memset(any, 0, sizeof any);
      for (int k = 0; k <= p.crates; k++) {
        bool last = k == p.crates;                 // the extra round: one map for all crates together
        memset(keep, 0, sizeof keep);
        int c = last ? -1 : p.crate[k];
        if (!last) {
          findCrates(b);
          if (!planStep(b, p, k, x0, y0)) return 3;
          const Shape &s = shapes[c]; int x = nowX[c], y = nowY[c], turns = route.turns; legs = route.legs;
          const int *q = s.slot[route.stand[0] / 4][route.stand[0] % 4][1];
          int tx = x + q[0], ty = y + q[1];
          // the walk to the crate, two tiles wide on each side
          search(tx, ty, [&](int a, int e) { return !solid[e][a] && !s.has(a - x, e - y); }, nowhere);
          for (int a = x0, e = y0; dist[e][a] > 0;) {
            for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) keep[e + v][a + u] = true;
            bool moved_ = false;
            for (int g = 0; g < 4 && !moved_; g++) if (seen[e + DY[g]][a + DX[g]] && dist[e + DY[g]][a + DX[g]] == dist[e][a] - 1) { a += DX[g]; e += DY[g]; moved_ = true; }
            if (!moved_) break;
          }
          auto sweep = [&] { for (int i = 0; i < s.n; i++) for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) keep[y + s.y[i] + v][x + s.x[i] + u] = true; };
          auto places_ = [&](int stand) { return s.slot[stand / 4][stand % 4]; };
          sweep();
          for (int l = 0; l < route.legs; l++) {
            int dd = pushDir(route.stand[l] / 4);
            if (l && route.stand[l] != route.stand[l - 1] && rehearse(s, x, y, places_(route.stand[l - 1]), places_(route.stand[l])))
              for (int i = 0; i < 4; i++) for (int j = 0; j <= dance.length; j++) keep[dance.at[i][j] / S][dance.at[i][j] % S] = true;
            for (int j = 0; j < route.len[l]; j++) { x += DX[dd]; y += DY[dd]; sweep(); }
          }
          const int *e = places_(route.stand[route.legs - 1])[1]; x0 = x + e[0]; y0 = y + e[1];
          for (int yy = 0; yy < S; yy++) for (int xx = 0; xx < S; xx++) any[yy][xx] |= keep[yy][xx];
          int gx = b.x + p.goal[k] % b.w, gy = b.y + p.goal[k] / b.w;
          for (int yy = 0; yy < S; yy++) for (int xx = 0; xx < S; xx++) {
            int v = full[yy][xx]; bool mine = s.has(xx - homeX[c], yy - homeY[c]), goal = s.has(xx - gx, yy - gy);
            grid[yy][xx] = !b.has(xx, yy) ? 0 : keep[yy][xx] && (v & 3) == FLOOR && (mine || !solid[yy][xx]) ? FLOOR | (mine ? CRATE : 0) | (goal ? GOAL : 0) : WALL;
          }
          Rect r{}; for (int yy = 0; yy < S; yy++) for (int xx = 0; xx < S; xx++) if ((grid[yy][xx] & 3) == FLOOR) r.add(xx, yy);
          r = {r.x - 1, r.y - 1, r.w + 2, r.h + 2};
          encodeGrid(r); int m = codeSize * 8;
          // The same mission planned again from its own map must give a route.
          for (int yy = 0; yy < S; yy++) for (int xx = 0; xx < S; xx++) if (!r.has(xx, yy)) grid[yy][xx] = 0;
          bool same = findCrates(r) && crates == 1 && findGoals(r) && goalCount[0] == 1; Route was = route;
          if (same) { Plan one{}; one.crates = 1; one.crate[0] = 0; one.goal[0] = (goals[0][0][1] - r.y) * r.w + goals[0][0][0] - r.x;
            int hx0 = 0, hy0 = 0; const int *z = shapes[0].slot[was.stand[0] / 4][was.stand[0] % 4][1]; hx0 = homeX[0] + z[0]; hy0 = homeY[0] + z[1];
            same = planStep(r, one, 0, hx0, hy0); }
          printf("%s{\"bits\": %d, \"legs\": %d, \"turns\": %d, \"replans\": %s}", k ? ", " : "", m, legs, turns, same ? "true" : "false");
          memcpy(grid, full, sizeof grid);
        } else {
          for (int yy = 0; yy < S; yy++) for (int xx = 0; xx < S; xx++) if (b.has(xx, yy) && !any[yy][xx] && !(full[yy][xx] & (CRATE | GOAL))) grid[yy][xx] = WALL;
          encodeGrid(b); together = codeSize * 8;
        }
      }
      printf("], \"bits_all_missions\": %d", together);
    }
    (void)tiles; printf("}\n"); fflush(stdout);
  }
}
