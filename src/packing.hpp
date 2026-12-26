// Large-team unit-grid Piano packing (Stage 5a: general reconstruction + crew setup).
#pragma once
#include "haul.hpp"

struct PackPiece { unsigned char n, ox, oy, w, h; signed char x[16], y[16]; };
struct PackBoard {
  int u, k, np, goals, crates;
  Rect gbox;
  PackPiece p[64];
  unsigned char m[S][S];
  bool unit(int x, int y, int id) const {
    if (!inside(x, y) || !inside(x + u - 1, y + u - 1)) return false;
    for (int v : upTo{u}) for (int a : upTo{u}) if (m[y + v][x + a] != id) return false;
    return true;
  }
};

inline bool splitUnit(PackBoard &pb, int id, const Rect &rb, int rem, int &bud) {
  if (!rem) return true;
  const int u = pb.u, k = pb.k;
  if (rem < k * u * u || pb.np >= 64 || --bud < 0) return false;
  int x0 = -1, y0 = 0;
  for (int y = rb.y; y < rb.y + rb.h && x0 < 0; y++)
    for (int x = rb.x; x < rb.x + rb.w && x0 < 0; x++)
      if (pb.m[y][x] == id) { x0 = x; y0 = y; }
  if (x0 < 0 || !pb.unit(x0, y0, id)) return false;
  unsigned char cx[32], cy[32];
  unsigned adj[32] = {};
  int nc = 1;
  cx[0] = x0; cy[0] = y0;
  for (int i = 0; i < nc; i++) for (int d : upTo{4}) {
    int a = cx[i] + DX[d] * u, b = cy[i] + DY[d] * u, j = 0;
    if (!pb.unit(a, b, id)) continue;
    while (j < nc && (cx[j] != a || cy[j] != b)) j++;
    if (j == nc && nc < 32) { cx[nc] = a; cy[nc++] = b; }
    if (j < nc) { adj[i] |= 1u << j; adj[j] |= 1u << i; }
  }
  if (nc < k) return false;
  auto paint = [&](unsigned mask, int val) {
    for (int i : upTo{nc}) if (mask >> i & 1) for (int v : upTo{u}) for (int a : upTo{u}) pb.m[cy[i] + v][cx[i] + a] = val;
  };
  auto dfs = [&](auto &self, unsigned ch, unsigned ban, int n) -> bool {
    if (bud < 0) return false;
    if (n == k) {
      PackPiece &pc = pb.p[pb.np++];
      Rect r{};
      for (int i : upTo{nc}) if (ch >> i & 1) r.add(cx[i], cy[i]);
      paint(ch, 0);
      pc.n = 0; pc.ox = r.x; pc.oy = r.y; pc.w = (r.w - 1) / u + 1; pc.h = (r.h - 1) / u + 1;
      for (int i : upTo{nc}) if (ch >> i & 1) { pc.x[pc.n] = (cx[i] - r.x) / u; pc.y[pc.n++] = (cy[i] - r.y) / u; }
      if (splitUnit(pb, id, rb, rem - k * u * u, bud)) return true;
      pb.np--; paint(ch, id);
      return false;
    }
    unsigned f = 0;
    for (int i : upTo{nc}) if (ch >> i & 1) f |= adj[i];
    for (f &= ~(ch | ban); f; ) {
      int j = __builtin_ctz(f); f &= f - 1;
      if (self(self, ch | 1u << j, ban, n + 1)) return true;
      ban |= 1u << j;
    }
    return false;
  };
  return dfs(dfs, nc == k ? (1u << k) - 1 : 1u, 0u, nc == k ? k : 1);
}

inline PackBoard *parsePacking() {
  heap = added; heapSize = addedSize; heapUsed = 0;
  if (!need(sizeof(PackBoard), true)) return nullptr;
  PackBoard *pb = (PackBoard *)heap;
  wipe(*pb);
  bool bad = false;
  each([&](int x, int y) {
    int t = all_[y][x];
    bad |= (t & PIN) != 0;
    if (t & GOAL) { pb->goals++; pb->gbox.add(x, y); }
    pb->crates += (t & CRATE) != 0;
  });
  if (bad || !pb->crates || !pb->goals) return nullptr;
  Rect cb[64];
  int ca[64], nc = 0, lo = S * S;
  each([&](int x, int y) {
    if (!(all_[y][x] & CRATE) || pb->m[y][x]) return;
    if (nc >= 64) { bad = true; return; }
    int n = reach(x, y, [](int a, int b) { return (all_[b][a] & CRATE) != 0; });
    Rect rb{};
    for (int i : upTo{n}) { int a = order[i] % S, b = order[i] / S; pb->m[b][a] = nc + 1; rb.add(a, b); }
    cb[nc] = rb; ca[nc++] = n;
    if (n < lo) lo = n;
  });
  if (bad || !nc) return nullptr;
  copy(spare_, pb->m);
  for (pb->u = 4; pb->u; pb->u--) {
    int uu = pb->u * pb->u, bud = 4000;
    if (lo % uu) continue;
    pb->k = lo / uu;
    if (!pb->k || pb->k > 16) continue;
    pb->np = 0;
    bool ok = true;
    for (int i = 0; i < nc && ok; i++) ok = splitUnit(*pb, i + 1, cb[i], ca[i], bud);
    if (ok && pb->np * pb->k * uu == pb->crates) return pb;
    copy(pb->m, spare_);
  }
  return nullptr;
}

inline Action pianoHost() {
  if (ex.step) { me.last = me.T; return wait(); }
  collect();
  if (parsePacking()) {
    me.last = me.T;
    int n = 0;
    for (int id = 0; id < LIMITS[PIANO].ids && n < 4; id++) if (int i = find(id); i >= 0 && nx[i].role == FREE) ex.outId[n++] = id;
    if (n == 4) ex.step = 1;
  }
  return wait();
}
