// Round trip, real sizes and decoding time. Run by codec.py.
#include "codec.hpp"
int main() {
  char line[256]; int maps = 0, worst = 0, last = 0, bad = 0; double tiles = 0, ns = 0;
  while (scanf("%d %d", &W, &H) == 2) {
    for (int y = 0; y < H; y++) { scanf("%255s", line); for (int x = 0; x < W; x++) in[y][x] = line[x] - 'a'; }
    Coder e(true); run(e, in); last = e.finish(); if (last > worst) worst = last;
    memset(out, 0, sizeof out);
    auto t = std::chrono::steady_clock::now();
    Coder d(false); run(d, out);
    ns += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t).count(); tiles += W * H;
    for (int y = 0; y < H; y++) bad += memcmp(in[y], out[y], W) != 0;
    maps++;
  }
  printf("{\"maps\": %d, \"rows_wrong\": %d, \"full_bits\": %d, \"peak_bits\": %d, \"decode_ns_per_tile\": %.1f}\n", maps, bad, last, worst, ns / tiles);
}
