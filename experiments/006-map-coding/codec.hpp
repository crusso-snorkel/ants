#pragma once
// Real integer version of coding.py: adaptive counts, three contexts, carry-less 32-bit range coder, whole 31-bit values out.
// stdin: lines "W H" then H rows of 0/1/2. Prints the bits used and checks that decoding gives the same map.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
constexpr int M = 160;
static uint8_t in[M][M], out[M][M];          // 0 unknown, 1 floor, 2 wall; +4 crate, +8 goal (both only on floor)
static uint16_t counts[3][1 << 14][2][2];   // context, is it known?, is it wall?
static uint16_t things[2][256][2];           // is it crate?, is it goal?
static uint8_t bytes[1 << 14];
static int W, H;
struct Coder {
  uint32_t low = 0, range = 0xFFFFFFFF, code = 0; int at = 0; bool enc;
  explicit Coder(bool e) : enc(e) { if (!e) for (int i = 0; i < 4; i++) code = code << 8 | bytes[at++]; }
  int bit(int b, uint32_t p1) {             // p1: chance of a 1, out of 65536
    uint32_t mid = (range >> 16) * p1;
    if (!enc) b = code - low < mid;
    if (b) range = mid; else { low += mid; range -= mid; }
    while ((low ^ (low + range)) < (1u << 24) || (range < (1u << 16) && ((range = -low & 0xFFFF), true))) {
      if (enc) bytes[at++] = low >> 24; else code = code << 8 | bytes[at++];
      low <<= 8; range <<= 8;
    }
    return b;
  }
  int finish() {                            // two bytes are enough if the reader sees zeros after the end
    uint32_t v = low + 0xFFFF; bytes[at++] = v >> 24; bytes[at++] = v >> 16;
    memset(bytes + at, 0, 8); return at * 8;
  }
};
static void run(Coder &c, uint8_t (*g)[M]) {
  memset(counts, 0, sizeof counts); memset(things, 0, sizeof things);
  int weight[2][3] = {{1000, 1000, 1000}, {1000, 1000, 1000}};
  auto get = [&](int x, int y) { return x < 0 || y < 0 || x >= W || y >= H ? 3 : g[y][x] & 3; };
  auto thing = [&](int x, int y) { return x < 0 || y < 0 || x >= W || y >= H ? 0 : g[y][x] >> 2; };
  for (int y = 0; y < H; y++) {
    static uint8_t down[M]; int left = 0;
    if (!y) memset(down, 0, sizeof down);
    for (int x = 0; x < W; x++) {
      if (y > 1) down[x] = (g[y - 1][x] & 3) == (g[y - 2][x] & 3) ? (down[x] < 7 ? down[x] + 1 : 7) : 0;
      if (x > 1) left = (g[y][x - 1] & 3) == (g[y][x - 2] & 3) ? (left < 7 ? left + 1 : 7) : 0; else left = 0;
      int small = get(x - 1, y) | get(x, y - 1) << 2 | get(x - 1, y - 1) << 4 | get(x + 1, y - 1) << 6;
      int ctx[3] = {small, small | get(x + 2, y - 1) << 8 | get(x, y - 2) << 10 | get(x - 2, y) << 12, small | left << 8 | down[x] << 11};
      int v = c.enc ? g[y][x] : 0;
      for (int q = 0; q < 2; q++) {         // known? then wall?
        int b = q ? (v & 3) == 2 : v > 0; uint32_t p[3], sum = 0; uint64_t mix = 0;
        for (int i = 0; i < 3; i++) {
          uint16_t *n = counts[i][ctx[i]][q];
          p[i] = (uint32_t)(((n[1] * 20 + 1) << 15) / ((n[0] + n[1]) * 10 + 1));
          mix += (uint64_t)p[i] * weight[q][i]; sum += weight[q][i];
        }
        uint32_t pr = (uint32_t)(mix / sum); if (pr < 40) pr = 40; if (pr > 65496) pr = 65496;
        b = c.bit(b, pr);
        for (int i = 0; i < 3; i++) {
          uint16_t *n = counts[i][ctx[i]][q];
          if (++n[b] > 250) n[0] >>= 1, n[1] >>= 1;
          uint32_t hit = b ? p[i] : 65536 - p[i], all = b ? pr : 65536 - pr;
          int w = (int)((uint64_t)weight[q][i] * hit / all); weight[q][i] = w < 60 ? 60 : w > 30000 ? 30000 : w;
        }
        if (!q && !b) { v = 0; break; }
        if (!c.enc) v = q && b ? 2 : 1;
      }
      if ((v & 3) == 1) {
        int near = thing(x - 1, y) | thing(x, y - 1) << 2 | thing(x - 1, y - 1) << 4 | thing(x + 1, y - 1) << 6;
        for (int q = 0; q < 2; q++) {
          uint16_t *n = things[q][near];
          // Crates and goals are rare: away from them, start from 1 in 200 instead of an even chance.
          int one = near ? 2 : 1, zero = near ? 2 : 200;
          uint32_t pr = (uint32_t)(((n[1] * 4 + one) << 16) / ((n[0] + n[1]) * 4 + one + zero)); if (pr < 40) pr = 40; if (pr > 65496) pr = 65496;
          int b = c.bit(v >> (2 + q) & 1, pr);
          if (++n[b] > 2000) n[0] >>= 1, n[1] >>= 1;
          if (!c.enc) v |= b << (2 + q);
        }
      }
      g[y][x] = v;
    }
  }
}
