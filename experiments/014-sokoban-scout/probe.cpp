// What does today's maze code make of a finished Sokoban map? Coded size, crates found, order found. Reads boards only; no game is played.
// stdin: per board "name W H", rows (a + map code), crew "x y". Uses src/ as it is.
#include "fake_engine.hpp"
#include "ants.hpp"
#include "main.cpp"
#include <chrono>
int main() {
  char name[64], line[512]; int w, h, x0, y0;
  while (scanf("%63s %d %d", name, &w, &h) == 3) {
    me = State{}; wipe(grid); int ox = (S - w) / 2, oy = (S - h) / 2;
    for (int y = 0; y < h; y++) { if (scanf("%511s", line) != 1) return 1; for (int x = 0; x < w; x++) grid[oy + y][ox + x] = line[x] - 'a'; }
    if (scanf("%d %d", &x0, &y0) != 2) return 1;
    me.x = ox + x0; me.y = oy + y0; me.roster = 15; me.family = SOLIDS;
    bool fits = finishMap(); Rect b = fits ? me.box : knownBox();
    bool found = findCrates(b); int n = crates; bool pads = found && findGoals(b);
    int legs = 0; auto t = std::chrono::steady_clock::now();
    bool plan = pads && planAll(b, me.plan, me.x, me.y, 0, &legs);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    printf("{\"task\": \"%s\", \"fits\": %d, \"map_bytes\": %d, \"room\": %d, \"crates_found\": %d, \"pads_ok\": %d, \"plan\": %d, \"legs\": %d, \"ms\": %.0f}\n", name, fits, me.size, MAP_BYTES, n, pads, plan, legs, ms); fflush(stdout);
  }
}
