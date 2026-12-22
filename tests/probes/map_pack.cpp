// Probe, not a solver: exact map encoding, stationary frame sync and merging.
// Ants explore, merge on sight and then wait. Nothing is pushed or painted.
// tests/check_protocol.py decodes every memory in the replay and compares it with the board.
//
// Map: a dense box around the known floor plus one tile. Row-major base-3 digits, 0 unknown,
// 1 floor (also under crates), 2 wall. 18 digits per value (at most 9 decimal digits), one-letter keys.
#ifndef PAD
#define PAD 20  // metadata values in total; unused ones hold a ten-digit filler
#endif
constexpr int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
constexpr int S = 160, MID = 80, SLOTS = 47;
// Large arrays are static: they live in linear memory, not on the 64 KiB stack.
static unsigned char grid[S][S], other[S][S];
static short from[S * S], fifo[S * S];
static const char KEYS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstu";
static const char META[] = "0123456789!#$%&()*+,-./:";
static_assert(sizeof KEYS == SLOTS + 1, "one key per slot");
struct Box { int x, y, w, h; };
struct Bits { int v; int take(int n) { int r = v & ((1 << n) - 1); v >>= n; return r; } };
template <class M> Box unpack(const M &m, unsigned char (*g)[S]) {
  Bits b{m["2"]};
  Box k{b.take(8), b.take(8), b.take(7), b.take(7)};
  int n = 0, v = 0;
  for (int y = 0; y < k.h; y++)
    for (int x = 0; x < k.w; x++, n++) {
      if (n % 18 == 0) { char key[2] = {KEYS[n / 18], 0}; v = m[key]; }
      g[k.y + y][k.x + x] = v % 3; v /= 3;
    }
  return k;
}
Action step() {
  // 0: position, last move, frame, ID   1: rivals, sync wait   2: box   3: crate box   4: clock, errors
  Bits p{memory["0"]}, r{memory["1"]}, c{memory["3"]}, q{memory["4"]};
  int x = p.take(8), y = p.take(8), d = p.take(3), f = p.take(6), T = q.take(15), bad = q.take(8);
  int rivals = r.take(24), sync = r.take(3);
  int cx0 = c.take(7), cy0 = c.take(7), cx1 = c.take(7), cy1 = c.take(7);
  if (T++ == 0) { x = y = MID; f = player_id; }
  if (d) {  // settle last turn's walk
    Tile t = sense(DX[d - 1], DY[d - 1]);
    bool lost = false;
    if (t.object == Object::Player) {
      Bits o{t.memory["0"]}; o.take(16);
      int e = o.take(3); o.take(6); int id = o.take(6);
      lost = e && id < player_id && ((rivals >> (6 * ((e + 1) & 3))) & 63) == id + 1;
    }
    if (!lost) x += DX[d - 1], y += DY[d - 1];
  }
  unpack(memory, grid);
  auto mark = [&](int a, int b, int v) { if (v && grid[b][a] != 1) grid[b][a] = v; };
  auto crate = [&](int a0, int b0, int a1, int b1) {
    if (!cx1) { cx0 = a0; cy0 = b0; cx1 = a1; cy1 = b1; return; }
    if (a0 < cx0) cx0 = a0; if (b0 < cy0) cy0 = b0;
    if (a1 > cx1) cx1 = a1; if (b1 > cy1) cy1 = b1;
  };
  // Merge. A walking neighbour's position is one move old, so its frame can be related to ours
  // only if it stood still last turn. In the same frame the map can be read at any time.
  int low = f, sx = 0, sy = 0;
  bool stranger = false;
  for (int v = -2; v <= 2; v++)
    for (int u = -2; u <= 2; u++) {
      Tile t = sense(u, v);
      if ((!u && !v) || t.object != Object::Player || !t.memory.has("0")) continue;
      Bits o{t.memory["0"]};
      int ox = o.take(8), oy = o.take(8), od = o.take(3), of = o.take(6);
#ifdef NO_SYNC  // control: trust a walking neighbour's published position
      od = 0;
#endif
      int ax = 0, ay = 0;  // ours = theirs + a
      if (!od) {
        ax = x + u - ox; ay = y + v - oy;
        if (of == f && (ax || ay)) bad++;
        if (of == f) ax = ay = 0;
      }
      if (of != f) { stranger = true; if (od) continue; }
      Box k = unpack(t.memory, other);
      for (int b = k.y; b < k.y + k.h; b++) for (int a = k.x; a < k.x + k.w; a++) mark(a + ax, b + ay, other[b][a]);
      Bits oc{t.memory["3"]};
      int a0 = oc.take(7), b0 = oc.take(7), a1 = oc.take(7), b1 = oc.take(7);
      if (a1) crate(a0 + ax, b0 + ay, a1 + ax, b1 + ay);
      if (of < low) { low = of; sx = -ax; sy = -ay; }
    }
  bool block = false;
  for (int v = -2; v <= 2; v++)
    for (int u = -2; u <= 2; u++) {
      Object o = sense(u, v).object;
      mark(x + u, y + v, o == Object::Wall ? 2 : 1);
      if (o == Object::BlockA) crate(x + u, y + v, x + u, y + v);
    }
  // Walk to the nearest floor tile with an unknown neighbour.
  sync = stranger ? sync + 1 : 0;
  int step = 0;
  rivals = 0;
  if (T > 1 && !(sync == 1 || sync == 2)) {
    if (sync > 6) sync = 3;
    auto solid = [&](int a, int b) { return cx1 && a >= cx0 && a <= cx1 && b >= cy0 && b <= cy1; };
    for (auto &z : from) z = -1;
    int head = 0, tail = 0, goal = -1;
    fifo[tail++] = y * S + x; from[y * S + x] = 4;
    while (head < tail && goal < 0) {
      int at = fifo[head++], a = at % S, b = at / S;
      if (!grid[b - 1][a] || !grid[b + 1][a] || !grid[b][a - 1] || !grid[b][a + 1]) { goal = at; break; }
      for (int k = 0; k < 4; k++) {
        int a2 = a + DX[k], b2 = b + DY[k], to = b2 * S + a2, u = a2 - x, v = b2 - y;
        if (grid[b2][a2] != 1 || from[to] >= 0 || solid(a2, b2)) continue;
        if (u >= -2 && u <= 2 && v >= -2 && v <= 2 && sense(u, v).object != Object::Empty) continue;
        from[to] = k; fifo[tail++] = to;
      }
    }
    if (goal >= 0 && goal != y * S + x) {
      int at = goal, k = 0;
      while (from[at] != 4) { k = from[at]; at -= DY[k] * S + DX[k]; }
      step = k + 1;
      for (int j = 0; j < 4; j++) {
        int u = DX[k] + DX[j], v = DY[k] + DY[j];
        if (!u && !v) continue;
        Tile t = sense(u, v);
        if (t.object == Object::Player) { Bits o{t.memory["0"]}; o.take(25); rivals |= (o.take(6) + 1) << (6 * j); }
      }
    }
  }
  // Move everything to the lowest frame at once: position, crate and map.
  int minx = S, miny = S, maxx = 0, maxy = 0;
  for (int b = 1; b < S - 1; b++) for (int a = 1; a < S - 1; a++) if (grid[b][a] == 1) {
    if (a < minx) minx = a; if (a > maxx) maxx = a; if (b < miny) miny = b; if (b > maxy) maxy = b;
  }
  Box k{minx - 1, miny - 1, maxx - minx + 3, maxy - miny + 3};
  if ((k.w * k.h + 17) / 18 > SLOTS) return -1;  // would need shared storage
  for (int n = 0; n < k.w * k.h; n += 18) {
    int v = 0;
    for (int j = 17; j >= 0; j--) { int m = n + j; v = v * 3 + (m < k.w * k.h ? grid[k.y + m / k.w][k.x + m % k.w] : 0); }
    char key[2] = {KEYS[n / 18], 0};
    memory[key] = v;
  }
  if (cx1) { cx0 += sx; cy0 += sy; cx1 += sx; cy1 += sy; }
  x += sx; y += sy;
  memory["0"] = x | y << 8 | step << 16 | low << 19 | player_id << 25;
  memory["1"] = rivals | sync << 24;
  memory["2"] = (k.x + sx) | (k.y + sy) << 8 | k.w << 16 | k.h << 23;
  memory["3"] = cx0 | cy0 << 7 | cx1 << 14 | cy1 << 21;
  memory["4"] = T | (bad > 255 ? 255 : bad) << 15;
  for (int i = 5; i < PAD; i++) { char key[2] = {META[i], 0}; memory[key] = 2147483647; }
  return step ? move("NESW"[step - 1]) : wait();
}
