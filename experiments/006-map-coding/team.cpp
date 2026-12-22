// A whole team explores with merging on sight and no memory limit, to see when a memory of B bits would overflow, who has met by then, and
// into how many separately coded districts of at most B bits the finished map splits. Ants pass through each other, not through crates.
// stdin: "W H N", rows of tiles, N lines "x y". argv: B values.
#include "codec.hpp"
#include <cstdlib>
#include <vector>
static uint8_t what[M][M];                   // as in codec.hpp
static uint8_t map_[24][M][M];
static int bw, bh;
static int size(uint8_t (*g)[M], int x0, int y0, int x1, int y1) {  // coded size of a window, cropped to what is known
  int a = 999, b = 999, c = -1, d = -1;
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (g[y][x]) { a = x < a ? x : a; b = y < b ? y : b; c = x > c ? x : c; d = y > d ? y : d; }
  if (c < 0) return 0;
  W = c - a + 1; H = d - b + 1;
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) in[y][x] = g[y + b][x + a];
  Coder e(true); run(e, in); return e.finish();
}
static void split(uint8_t (*g)[M], int x0, int y0, int x1, int y1, int B, int &n, int &sum) {
  int s = size(g, x0, y0, x1, y1);
  if (s <= B) { n += s > 0; sum += s; return; }
  bool wide = x1 - x0 > y1 - y0; int lo = wide ? x0 : y0, hi = wide ? x1 : y1, cut = (lo + hi) / 2;
  int parts = (s + B - 1) / B;                      // leave one side a whole number of full districts
  int want = s * ((parts + 1) / 2) / parts;
  for (int i = 0; i < 7; i++) { int mid = (lo + hi) / 2; cut = mid; (wide ? size(g, x0, y0, mid, y1) : size(g, x0, y0, x1, mid)) < want ? lo = mid : hi = mid; }
  if (wide) split(g, x0, y0, cut, y1, B, n, sum), split(g, cut, y0, x1, y1, B, n, sum);
  else split(g, x0, y0, x1, cut, B, n, sum), split(g, x0, cut, x1, y1, B, n, sum);
}
int main(int argc, char **argv) {
  int n; char line[256]; if (scanf("%d %d %d", &bw, &bh, &n) != 3) return 1;
  for (int y = 0; y < bh; y++) { if (scanf("%255s", line) != 1) return 1; for (int x = 0; x < bw; x++) what[y][x] = line[x] - 'a'; }
  int px[24], py[24]; uint32_t met[24];
  for (int i = 0; i < n; i++) { if (scanf("%d %d", px + i, py + i) != 2) return 1; met[i] = 1u << i; }
  auto groups = [&] { int c = 0; for (int i = 0; i < n; i++) { bool first = true; for (int j = 0; j < i; j++) if (met[i] >> j & 1) first = false; c += first; } return c; };
  auto biggest = [&] { int m = 0; for (int i = 0; i < n; i++) m = __builtin_popcount(met[i]) > m ? __builtin_popcount(met[i]) : m; return m; };
  int B = atoi(argv[1]), full = 0, fullMet = 0, fullGroups = 0, everyone = 0, complete = 0, tiles0 = 0, peak = 0;
  for (int t = 1; t < 6000 && !(complete && everyone); t++) {
    for (int i = 0; i < n; i++) for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
      int x = px[i] + u, y = py[i] + v; if (x >= 0 && y >= 0 && x < bw && y < bh) map_[i][y][x] = what[y][x];
    }
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (i != j && abs(px[i] - px[j]) <= 2 && abs(py[i] - py[j]) <= 2) {
      for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) map_[i][y][x] |= map_[j][y][x];
      met[i] |= met[j];
    }
    if (!everyone && biggest() == n) everyone = t;
    if (t % 10 == 0) for (int i = 0; i < n; i++) {
      int s = size(map_[i], 0, 0, bw, bh); if (s > peak) peak = s;
      if (!full && s > B) { full = t; fullMet = biggest(); fullGroups = groups(); for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) tiles0 += map_[i][y][x] > 0; }
    }
    for (int i = 0; i < n; i++) {                   // one step towards the nearest tile beside an unknown one
      static int q[M * M], from[M * M]; memset(from, -1, sizeof from);
      int head = 0, tail = 0, s = py[i] * M + px[i], hit = -1; q[tail++] = s; from[s] = s;
      while (head < tail && hit < 0) {
        int c = q[head++], x = c % M, y = c / M;
        for (int d = 0; d < 4; d++) {
          int k = (d + i) & 3, a = x + (k == 1) - (k == 3), b = y + (k == 2) - (k == 0);
          if (a < 0 || b < 0 || a >= bw || b >= bh) continue;
          if (!map_[i][b][a]) { hit = c; break; }
          if ((map_[i][b][a] & 7) == 1 && from[b * M + a] < 0) from[b * M + a] = c, q[tail++] = b * M + a;
        }
      }
      if (hit < 0) { if (!complete) complete = t; continue; }
      while (hit != s && from[hit] != s) hit = from[hit];
      px[i] = hit % M; py[i] = hit / M;
    }
  }
  static uint8_t all[M][M];
  for (int i = 0; i < n; i++) for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) all[y][x] |= map_[i][y][x];
  printf("{\"first_ant_complete\": %d, \"everyone_heard_of\": %d, \"peak_bits\": %d, \"budget\": %d, \"first_overflow_turn\": %d, \"tiles_known_then\": %d, \"largest_group_then\": %d, \"groups_then\": %d, \"districts\": {",
         complete, everyone, peak, B, full, tiles0, fullMet, fullGroups);
  for (int k = 1; k < argc; k++) { int c = 0, sum = 0; split(all, 0, 0, bw, bh, atoi(argv[k]), c, sum); printf("%s\"%s\": [%d, %d]", k > 1 ? ", " : "", argv[k], c, sum); }
  puts("}}");
}
