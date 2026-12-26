// Large-team unit-grid Piano packing (Stage 5b).
#pragma once
#include "haul.hpp"

struct PackPiece {
  unsigned char w, h, rot, gx, gy, sx, sy, srot;
  signed char x[16], y[16];
};
struct PackBoard {
  int u, k, np, tx0, ty0, tw, th, ncell;
  Rect gbox;
  PackPiece p[64];
  unsigned char m[S][S];
  short cellAt[64][64];
};

inline void rotCell(PackPiece &p, int r, int j, int &a, int &b) {
  a = p.x[j]; b = p.y[j]; int w = p.w, h = p.h;
  while (r--) { int t = h - 1 - b; b = a; a = t; t = w; w = h; h = t; }
}
template <class F> void pieceTiles(PackPiece &p, int ox, int oy, int r, F f) {
  PackBoard &pb = *(PackBoard *)added;
  for (int j : upTo{pb.k}) { int a, b; rotCell(p, r, j, a, b); for (int v : upTo{pb.u}) for (int c : upTo{pb.u}) f(ox + a * pb.u + c, oy + b * pb.u + v); }
}
inline void paintP(unsigned char (&m)[S][S], PackPiece &p, int ox, int oy, int r, int v, bool orIt = false) {
  PackBoard &pb = *(PackBoard *)added;
  pieceTiles(p, ox, oy, r, [&](int x, int y) { if (inside(x, y)) m[y][x] = orIt ? m[y][x] | v : v; });
}
inline bool bit64(const unsigned char *b, int i) { return b[i >> 3] >> (i & 7) & 1; }
inline void setBit64(unsigned char *b, int i) { b[i >> 3] |= 1 << (i & 7); }

inline bool splitUnit(int id, int rem, int &bud) {
  PackBoard &pb = *(PackBoard *)added;
  if (!rem) return true;
  int u = pb.u, k = pb.k, x0 = -1, y0 = 0, nc = 1;
  if (rem < k * u * u || pb.np >= 64 || --bud < 0) return false;
  auto unit = [&](int x, int y) {
    for (int v : upTo{u}) for (int a : upTo{u}) if (!inside(x + a, y + v) || pb.m[y + v][x + a] != id) return false;
    return true;
  };
  each([&](int x, int y) { if (x0 < 0 && pb.m[y][x] == id) { x0 = x; y0 = y; } });
  if (x0 < 0 || !unit(x0, y0)) return false;
  unsigned char cx[32] = {(unsigned char)x0}, cy[32] = {(unsigned char)y0};
  unsigned adj[32] = {};
  for (int i = 0; i < nc; i++) for (int d : upTo{4}) {
    int a = cx[i] + DX[d] * u, b = cy[i] + DY[d] * u, j = 0;
    if (!unit(a, b)) continue;
    while (j < nc && (cx[j] != a || cy[j] != b)) j++;
    if (j == nc && nc < 32) { cx[nc] = a; cy[nc++] = b; }
    if (j < nc) { adj[i] |= 1 << j; adj[j] |= 1 << i; }
  }
  auto dfs = [&](auto &self, unsigned ch, unsigned ban, int n) -> bool {
    if (n == k) {
      PackPiece &pc = pb.p[pb.np++];
      Rect r{};
      for (int i : upTo{nc}) if (ch >> i & 1) r.add(cx[i], cy[i]);
      pc.sx = r.x; pc.sy = r.y; pc.w = (r.w - 1) / u + 1; pc.h = (r.h - 1) / u + 1;
      for (int i = 0, t = 0; i < nc; i++) if (ch >> i & 1) { pc.x[t] = (cx[i] - r.x) / u; pc.y[t++] = (cy[i] - r.y) / u; }
      paintP(pb.m, pc, pc.sx, pc.sy, 0, 0);
      if (splitUnit(id, rem - k * u * u, bud)) return true;
      pb.np--; paintP(pb.m, pc, pc.sx, pc.sy, 0, id); return false;
    }
    unsigned f = 0;
    for (int i : upTo{nc}) if (ch >> i & 1) f |= adj[i];
    for (f &= ~(ch | ban); f; ) {
      int j = __builtin_ctz(f); f &= f - 1;
      if (self(self, ch | 1 << j, ban, n + 1)) return true;
      ban |= 1 << j;
    }
    return false;
  };
  return dfs(dfs, 1, 0, 1);
}

inline PackBoard *parsePacking() {
  heap = added; heapSize = addedSize; heapUsed = 0;
  if (!need(sizeof(PackBoard), true)) return 0;
  PackBoard *pb = (PackBoard *)heap;
  PackBoard &bb = *pb;
  wipe(bb);
  int bad = 0, goals = 0, crates = 0, ca[64], nc = 0, lo = S * S;
  each([&](int x, int y) {
    int t = all_[y][x];
    bad |= t & PIN;
    if (t & GOAL) { goals++; bb.gbox.add(x, y); }
    if (t & CRATE) {
      crates++;
      if (!bb.m[y][x]) {
        if (nc >= 64) { bad = 1; return; }
        int n = reach(x, y, [](int a, int b) { return (all_[b][a] & CRATE) != 0; });
        for (int i : upTo{n}) bb.m[order[i] / S][order[i] % S] = nc + 1;
        ca[nc++] = n; if (n < lo) lo = n;
      }
    }
  });
  if (bad || !crates || goals != crates || !nc) return 0;
  copy(spare_, bb.m);
  for (bb.u = 4; bb.u; bb.u--) {
    int u = bb.u, uu = u * u, bud = 4000, ok = 1;
    if (lo % uu || !(bb.k = lo / uu) || bb.k > 16) continue;
    bb.np = 0;
    for (int i = 0; i < nc && ok; i++) ok = splitUnit(i + 1, ca[i], bud);
    if (ok && bb.np * bb.k * uu == crates && !(bb.gbox.w % u) && !(bb.gbox.h % u)) {
      bb.tx0 = bb.gbox.x; bb.ty0 = bb.gbox.y; bb.tw = bb.gbox.w / u; bb.th = bb.gbox.h / u; bb.ncell = 0;
      if (bb.tw <= 64 && bb.th <= 64) {
        for (int gy : upTo{bb.th}) for (int gx : upTo{bb.tw}) {
          int full = bb.ncell < 512;
          for (int v : upTo{u}) for (int a : upTo{u}) full &= (all_[bb.ty0 + gy * u + v][bb.tx0 + gx * u + a] & GOAL) != 0;
          bb.cellAt[gy][gx] = full ? bb.ncell++ : -1;
        }
        if (bb.ncell * uu == goals) return pb;
      }
    }
    copy(bb.m, spare_);
  }
  return 0;
}

inline int solveCover(int wantIter) {
  PackBoard &pb = *(PackBoard *)added;
  int ncell = pb.ncell, k = pb.k, base = (heapUsed + 7) & ~7, pi = 0;
  heapUsed = base;
  if (!need((24000 * (k + 1) + 512) * 4 + (24000 * k + 32768) * 2, true)) return 0;
  int *pl = (int *)(heap + base), *head = pl + 24000, *nxt = head + 512;
  unsigned short *plC = (unsigned short *)(nxt + 24000 * k), *cands = plC + 24000 * k;
  for (int c : upTo{ncell}) head[c] = -1;
  for (int i : upTo{pb.np}) {
    PackPiece &pc = pb.p[i];
    for (int r : upTo{4}) {
      int rw = r & 1 ? pc.h : pc.w, rh = r & 1 ? pc.w : pc.h;
      for (int oy = 0; oy + rh <= pb.th; oy++) for (int ox = 0; ox + rw <= pb.tw; ox++) {
        int cs[16], ok = pi < 24000;
        for (int j = 0; j < k && ok; j++) { int a, b; rotCell(pc, r, j, a, b); ok = (cs[j] = pb.cellAt[oy + b][ox + a]) >= 0; }
        if (!ok) continue;
        pl[pi] = i << 14 | r << 12 | oy << 6 | ox;
        for (int j : upTo{k}) { int e = pi * k + j; plC[e] = cs[j]; nxt[e] = head[cs[j]]; head[cs[j]] = e; }
        pi++;
      }
    }
  }
  unsigned char uP[64] = {};
  int mk[512] = {}, gen = 0, stop = 0, nodes = 0, bud = 0, total = 0;
  unsigned rng = 1;
  auto valid = [&](int p) {
    if (uP[pl[p] >> 14]) return false;
    for (int j : upTo{k}) if (mk[plC[p * k + j]] < 0) return false;
    return true;
  };
  auto setP = [&](int p, int v) { uP[pl[p] >> 14] = v < 0; for (int t : upTo{k}) mk[plC[p * k + t]] = v; };
  auto rec = [&](auto &self, int rem) -> bool {
    if (++nodes > bud) return !(stop = 1);
    if (!rem) return true;
    int best = -1, bs = 1 << 30, cn = 0; unsigned short *cand = cands + (rem / k - 1) * 512;
    for (int c : upTo{ncell}) if (mk[c] >= 0) {
      int cnt = 0;
      for (int e = head[c]; e >= 0; e = nxt[e]) if (valid(e / k) && ++cnt >= bs) break;
      if (!cnt) return false;
      if (cnt < bs) { bs = cnt; best = c; if (bs == 1) break; }
    }
    for (int e = head[best]; e >= 0 && cn < 512; e = nxt[e]) if (int p = e / k; valid(p)) cand[cn++] = p;
    for (int i = cn; i-- && !stop; ) {
      rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
      int j = rng % (i + 1), p = cand[j], ok = 1;
      cand[j] = cand[i];
      setP(p, -1); gen++;
      for (int gy : upTo{pb.th}) for (int gx : upTo{pb.tw}) if (int c = pb.cellAt[gy][gx]; ok && c >= 0 && mk[c] >= 0 && mk[c] != gen) {
        int sp = 0, cnt = 0;
        order[sp++] = gy << 6 | gx; mk[c] = gen;
        while (sp) {
          int q = order[--sp]; cnt++;
          for (int d : upTo{4}) {
            int a = (q & 63) + DX[d], b = (q >> 6) + DY[d];
            if ((unsigned)a < (unsigned)pb.tw && (unsigned)b < (unsigned)pb.th)
              if (int o = pb.cellAt[b][a]; o >= 0 && mk[o] >= 0 && mk[o] != gen) { mk[o] = gen; order[sp++] = b << 6 | a; }
          }
        }
        if (cnt % k) ok = 0;
      }
      if (ok && self(self, rem - k)) { int q = pl[p]; PackPiece &pc = pb.p[q >> 14]; pc.rot = q >> 12 & 3; pc.gy = q >> 6 & 63; pc.gx = q & 63; return true; }
      setP(p, 0);
    }
    return false;
  };
  for (int iter = wantIter ?: 1; iter <= (wantIter ?: 65535) && total < 3000000; iter++) {
    rng = roll(iter) | 1;
    nodes = stop = 0; bud = 64 << __builtin_ctz(iter);
    if (rec(rec, ncell)) return iter;
    total += nodes;
  }
  return 0;
}

inline bool findStage(int p, int &sx, int &sy) {
  PackBoard &pb = *(PackBoard *)added;
  PackPiece &pc = pb.p[p];
  int best = 1 << 30;
  Rect gb{pb.gbox.x - 2, pb.gbox.y - 2, pb.gbox.w + 4, pb.gbox.h + 4};
  each([&](int x, int y) {
    int d = steps(x - pc.sx, y - pc.sy), ok = d < best;
    if (!ok) return;
    pieceTiles(pc, x, y, 0, [&](int a, int b) {
      if (!ok || by(a, b, me.x, me.y, 4) || gb.has(a, b)) { ok = 0; return; }
      for (int i : upTo{9}) { int u = a + i % 3 - 1, v = b + i / 3 - 1; ok &= inside(u, v) && !pb.m[v][u]; }
    });
    if (ok) { best = d; sx = x; sy = y; }
  });
  return best < 1 << 30;
}

inline bool buildMiniPack(int p, int dstX, int dstY, int dstRot) {
  PackBoard &pb = *(PackBoard *)added;
  each([&](int x, int y) { int t = all_[y][x]; grid[y][x] = !t ? 0 : (t & 3) == WALL ? WALL : FLOOR; });
  for (int i : upTo{pb.np}) if (i != p) paintP(grid, pb.p[i], pb.p[i].sx, pb.p[i].sy, pb.p[i].srot, WALL);
  grid[me.y][me.x] = WALL;
  for (int i : upTo{nears}) if (keeps(i)) grid[me.y + near[i].v][me.x + near[i].u] = WALL;
  int fi = find(ex.outId[0]), ant = fi < 0 ? me.y * S + me.x : (me.y + near[fi].v) * S + me.x + near[fi].u;
  paintP(grid, pb.p[p], pb.p[p].sx, pb.p[p].sy, pb.p[p].srot, FLOOR | CRATE);
  paintP(grid, pb.p[p], dstX, dstY, dstRot, GOAL, true);
  if (!findPieces(0) || !findSlots()) return false;
  hand = bans = 0; budget = MOST_OPENED; setDown(0);
  int n = findWay(pose[0], ant), q = pose[0];
  if (n < 0) return false;
  wipe(pb.m);
  auto mr = [&](int x, int y, int r) { for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) if (inside(x + u, y + v)) pb.m[y + v][x + u] = 1; };
  for (int i = 0; i <= n; i++) {
    body = part[0]; tilesOf(0, q, [&](int t) { mr(t % S, t / S, 3); });
    if (i < n) {
      int m = chain[i] & 7;
      if (!i || m != (chain[i - 1] & 7) || m >= TURN) {
        setDown(0); lay(q, true); walkFrom(ant);
        if (takePlaces(q, m, true, false) != NONE_BEST) {
          for (int k : upTo{4}) if (on(seen, to[k])) for (int t = to[k], d = 0; mr(t % S, t / S, 1), (d = lastStep(t % S, t / S)) < 4; t -= stepTo(d));
          ant = to[0];
        }
      }
      if (m < TURN) ant += stepTo(m);
      q = afterMove(q, m);
    }
  }
  mr(me.x, me.y, 3);
  each([&](int x, int y) {
    if (pb.m[y][x]) return;
    for (int d : upTo{4}) if (inside(x + DX[d], y + DY[d]) && pb.m[y + DY[d]][x + DX[d]]) { grid[y][x] = WALL; return; }
    grid[y][x] = 0;
  });
  me.whole = 1;
  return store(188 * 8);
}

inline Action pianoHost() {
  me.last = me.T;
  if (ex.step == 2) return done();
  auto setOrd = [&](int o) { ex.order = o; ex.gone = 0; ex.since = me.T; };
  if (ex.order == POST) {
    for (int k : upTo{4}) for (int i : upTo{nears}) if (near[i].s.id == ex.outId[k] && near[i].s.phase == SOKO && near[i].s.hash == me.hash) ex.gone |= 1 << k;
    if (ex.gone == 15 || waited() > 80) { dropMap(); if (ex.gone < 15) setBit64(ex.outX + 8, ex.packs); setOrd(ex.gone == 15 ? MAIL : NO_ORDER); }
    return wait();
  }
  if (ex.step) {
    int back = 0, ok = 1, any = 0;
    for (int k : upTo{4}) if (int i = find(ex.outId[k]); i >= 0 && near[i].s.phase == DEPOT && nx[i].role == FREE && near[i].s.act == STAY) { back++; ok &= near[i].s.trail != 0; }
    if (ex.order == MAIL) {
      if (back == 4 && waited() > 4) { setBit64(ok ? (ex.crew ? ex.outX : ex.outY) : ex.outX + 8, ex.packs); setOrd(NO_ORDER); }
      return wait();
    }
    for (int i : upTo{16}) any |= ex.outX[i] | (i < 8 ? ex.outY[i] : 0);
    if (back < 4 || (!any && waited() < 900)) return wait();
  }
  collect();
  PackBoard *pb = parsePacking();
  if (!pb) return wait();
  PackBoard &bb = *pb;
  if (!ex.step) {
    int n = 0;
    for (int id = 0; id < LIMITS[PIANO].ids && n < 4; id++) if (int i = find(id); i >= 0 && nx[i].role == FREE) ex.outId[n++] = id;
    if (n < 4) return wait();
    if (!(ex.team = solveCover(0))) { me.why = NO_ROUTE; return wait(); }
    ex.step = 1; setOrd(NO_ORDER);
    return wait();
  }
  if (!solveCover(ex.team)) return wait();
  each([&](int x, int y) { bb.m[y][x] = (all_[y][x] & 3) != FLOOR; });
  auto markP = [&](int i, int v) { paintP(bb.m, bb.p[i], bb.p[i].sx, bb.p[i].sy, bb.p[i].srot, v); };
  for (int i : upTo{bb.np}) markP(i, 2);
  auto gx = [&](int i) { return bb.tx0 + bb.p[i].gx * bb.u; };
  auto gy = [&](int i) { return bb.ty0 + bb.p[i].gy * bb.u; };
  for (int i : upTo{bb.np}) if (bit64(ex.outY, i) || bit64(ex.outX, i)) {
    markP(i, 0);
    if (bit64(ex.outX, i)) { bb.p[i].sx = gx(i); bb.p[i].sy = gy(i); bb.p[i].srot = bb.p[i].rot; }
    else if (int sx, sy; findStage(i, sx, sy)) { bb.p[i].sx = sx; bb.p[i].sy = sy; bb.p[i].srot = 0; }
    markP(i, 2);
  }
  auto post = [&](int p, int mode, int dx, int dy, int dr) {
    if (buildMiniPack(p, dx, dy, dr)) { ex.packs = p; ex.crew = mode; setOrd(POST); }
    else setBit64(ex.outX + 8, p);
    return wait();
  };
  for (int p : upTo{bb.np}) if (!bit64(ex.outX, p) && !bit64(ex.outY, p) && !bit64(ex.outX + 8, p)) {
    int ov = 0, sx, sy;
    pieceTiles(bb.p[p], bb.p[p].sx, bb.p[p].sy, bb.p[p].srot, [&](int x, int y) { ov |= bb.gbox.has(x, y); });
    if (!ov) continue;
    markP(p, 0);
    return findStage(p, sx, sy) ? post(p, 0, sx, sy, 0) : (setBit64(ex.outX + 8, p), wait());
  }
  int bp = -1, bd = -1;
  for (int p : upTo{bb.np}) if (!bit64(ex.outX, p) && !bit64(ex.outX + 8, p))
    if (int d = steps(gx(p) - me.x, gy(p) - me.y); d > bd) { bd = d; bp = p; }
  if (bp >= 0) return post(bp, 1, gx(bp), gy(bp), bb.p[bp].rot);
  ex.step = 2;
  return wait();
}
