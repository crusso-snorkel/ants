// Large-team unit-grid Piano packing (Stage 5c).
#pragma once
#include "haul.hpp"

struct PackPiece {
  unsigned char w, h, rot, gx, gy, sx, sy, srot;
  signed char x[16], y[16];
};
constexpr int PADDED = 98;                          // units: 64 for the goals, and 17 on each side, see slideOut()
struct PackBoard {
  int u, k, np, tx0, ty0, tw, th, ncell;
  Rect gbox;
  PackPiece p[64];
  unsigned char m[S][S], land[S][S], save[S][S], unit[PADDED][PADDED], been[PADDED][PADDED], near_[PADDED][PADDED];  // land: the board without pieces
  short cellAt[64][64], first[2048];
};
static PackBoard *atHand;                         // in the memory that was added
#define pb (*atHand)

inline void rotCell(PackPiece &p, int r, int j, int &a, int &b) {
  a = p.x[j]; b = p.y[j]; int w = p.w, h = p.h;
  while (r--) { int t = h - 1 - b; b = a; a = t; t = w; w = h; h = t; }
}
template <class F> void pieceTiles(PackPiece &p, int ox, int oy, int r, F f) {
  for (int j : upTo{pb.k}) { int a, b; rotCell(p, r, j, a, b); for (int v : upTo{pb.u}) for (int c : upTo{pb.u}) f(ox + a * pb.u + c, oy + b * pb.u + v); }
}
inline void paintP(unsigned char (&m)[S][S], PackPiece &p, int ox, int oy, int r, int v, bool orIt = false) {
  pieceTiles(p, ox, oy, r, [&](int x, int y) { if (inside(x, y)) m[y][x] = orIt ? m[y][x] | v : v; });
}
inline bool bit64(const unsigned char *b, int i) { return b[i >> 3] >> (i & 7) & 1; }
inline void setBit64(unsigned char *b, int i) { b[i >> 3] |= 1 << (i & 7); }

inline bool splitUnit(int id, int rem, int &bud) {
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
      if (pc.w * u > MOST_WIDE || pc.h * u > MOST_WIDE) { pb.np--; return false; }  // more than a Body can hold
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

inline bool parsePacking() {
  reserved = 0; openHeap();
  if (!need(sizeof(PackBoard), true)) return 0;
  atHand = (PackBoard *)heap;
  wipe(pb);
  int bad = 0, goals = 0, crates = 0, ca[64], nc = 0, lo = S * S;
  each([&](int x, int y) {
    int t = all_[y][x];
    bad |= t & PIN;
    if (t & GOAL) { goals++; pb.gbox.add(x, y); }
    if (t & CRATE) {
      crates++;
      if (!pb.m[y][x]) {
        if (nc >= 64) { bad = 1; return; }
        int n = reach(x, y, [](int a, int b) { return (all_[b][a] & CRATE) != 0; });
        for (int i : upTo{n}) pb.m[order[i] / S][order[i] % S] = nc + 1;
        ca[nc++] = n; if (n < lo) lo = n;
      }
    }
  });
  if (bad || !crates || goals != crates || !nc) return 0;
  copy(spare_, pb.m);
  each([&](int x, int y) { pb.land[y][x] = (all_[y][x] & 3) == FLOOR ? FLOOR : all_[y][x] ? WALL : 0; });
  for (pb.u = 4; pb.u; pb.u--) {
    int u = pb.u, uu = u * u, bud = 4000, ok = 1;
    if (lo % uu || !(pb.k = lo / uu) || pb.k > 16) continue;
    pb.np = 0;
    for (int i = 0; i < nc && ok; i++) ok = splitUnit(i + 1, ca[i], bud);
    if (ok && pb.np * pb.k * uu == crates && !(pb.gbox.w % u) && !(pb.gbox.h % u)) {
      pb.tx0 = pb.gbox.x; pb.ty0 = pb.gbox.y; pb.tw = pb.gbox.w / u; pb.th = pb.gbox.h / u; pb.ncell = 0;
      if (pb.tw <= 64 && pb.th <= 64) {
        for (int gy : upTo{pb.th}) for (int gx : upTo{pb.tw}) {
          int full = pb.ncell < 512;
          for (int v : upTo{u}) for (int a : upTo{u}) full &= (all_[pb.ty0 + gy * u + v][pb.tx0 + gx * u + a] & GOAL) != 0;
          pb.cellAt[gy][gx] = full ? pb.ncell++ : -1;
        }
        if (pb.ncell * uu == goals) return true;
      }
    }
    copy(pb.m, spare_);
  }
  return 0;
}

// How far piece i has to go for place j, at rotation r, more or less in turns.
inline int farFor(int i, int j, int r) {
  const PackPiece &p = pb.p[i], &q = pb.p[j];
  const bool flat = p.srot & 1, lies = r & 1;
  const int x = 2 * p.sx + (flat ? p.h : p.w) * pb.u - 2 * (pb.tx0 + q.gx * pb.u) - (lies ? p.h : p.w) * pb.u, y = 2 * p.sy + (flat ? p.w : p.h) * pb.u - 2 * (pb.ty0 + q.gy * pb.u) - (lies ? p.w : p.h) * pb.u;
  return steps(x, y) + 40 * ((r - p.srot & 3) == 2 ? 2 : (r - p.srot & 3) > 0);
}
// Which rotation of piece i covers the same units as piece j in its place? The one that needs the fewest turns. -1: it has another shape.
inline int likeness(int i, int j) {
  int best = -1;
  for (int r : upTo{4}) {
    int same = 0, a, b, c, d;
    for (int k : upTo{pb.k}) { rotCell(pb.p[i], r, k, a, b); for (int l : upTo{pb.k}) { rotCell(pb.p[j], pb.p[j].rot, l, c, d); same += a == c && b == d; } }
    if (same == pb.k && (best < 0 || farFor(i, j, r) < farFor(i, j, best))) best = r;
  }
  return best;
}
// Pieces of the same shape change places if that is shorter for them.
inline void swapAlike() {
  for (int i : upTo{pb.np}) pb.p[i].rot = likeness(i, i);
  for (bool more = true; more;) {
    more = false;
    for (int j : upTo{pb.np}) for (int i : upTo{j}) if (const int a = likeness(i, j), b = likeness(j, i); a >= 0 && farFor(i, j, a) + farFor(j, i, b) < farFor(i, i, pb.p[i].rot) + farFor(j, j, pb.p[j].rot)) {
      PackPiece &p = pb.p[i], &q = pb.p[j];
      const int x = p.gx, y = p.gy;
      p.gx = q.gx; p.gy = q.gy; p.rot = a; q.gx = x; q.gy = y; q.rot = b;
      more = true;
    }
  }
}

static int coverUsed;                              // which of the many ways to cover the goals
inline int solveCover(int wantIter, int skip = 0) {  // that one, or without a wish the first after so many

  int ncell = pb.ncell, k = pb.k, base = (sizeof pb + 7) & ~7, pi = 0;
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
  for (int iter = wantIter ?: 1 + skip; iter <= (wantIter ?: 65535) && total < 3000000; iter++) {
    rng = roll(iter) | 1;
    nodes = stop = 0; bud = 64 << __builtin_ctz(iter);
    if (rec(rec, ncell)) { swapAlike(); return coverUsed = iter; }
    total += nodes;
  }
  return 0;
}

// ---- The host's plan ----
// The host works the whole plan out again for every trip, from the map as it was at the start: the keepers never change that. What has happened since is in three small
// lists: outX has a bit for each piece that is home and, from byte 8 on, for each that has to wait until something else has moved; leg has the pieces that lie
// somewhere else now: number + quarter turns * 64, and the corner, counted from that of the goals.
constexpr int COVERS = 8;                         // so many ways to cover the goals to choose from
constexpr int DOOR = 9;                           // instead of a haste
constexpr int MOST_MOVED = MOST_ROUTE / 3, MINI_BITS = 188 * 8;
inline int movedAt(int id) { for (int i : upTo{ex.outs}) if ((ex.leg[3 * i] & 63) == id) return i; return -1; }
inline void setMoved(int id, int x, int y, int r) {
  int i = movedAt(id);
  if (i < 0) i = ex.outs++;                       // post() has seen to it that there is room
  ex.leg[3 * i] = id | r << 6; ex.leg[3 * i + 1] = x - pb.tx0 + 128; ex.leg[3 * i + 2] = y - pb.ty0 + 128;
}
// What crews have found out of a piece: which of the four ideas of its middle is true, as it lay at the start, + 4. 0: nothing yet.
inline int pieceIdea(int i) { return ex.outY[i / 2] >> i % 2 * 4 & 7; }
inline void setIdea(int i, int k) { auto &o = ex.outY[i / 2]; o = (o & ~(7 << i % 2 * 4)) | k << i % 2 * 4; }
inline bool atHome(int i) { return bit64(ex.outX, i); }
// Where all pieces are now.
inline void placeAll() {
  for (int i : upTo{pb.np}) {
    PackPiece &p = pb.p[i];
    if (atHome(i)) { p.sx = pb.tx0 + p.gx * pb.u; p.sy = pb.ty0 + p.gy * pb.u; p.srot = p.rot; }
    else if (int m = movedAt(i); m >= 0) { p.srot = ex.leg[3 * m] >> 6; p.sx = ex.leg[3 * m + 1] + pb.tx0 - 128; p.sy = ex.leg[3 * m + 2] + pb.ty0 - 128; }
  }
}
// The cells of piece i with its corner at (x, y), turned as it has to be in the end.
template <class F> void cellsOf(int i, int x, int y, F f) { for (int j : upTo{pb.k}) { int a, b; rotCell(pb.p[i], pb.p[i].rot, j, a, b); f(x + a, y + b); } }
// The idea that most pieces have whose middle is known: whoever made the board had most of them lie the same way.
inline int usual() {
  int votes[4] = {}, k = 0;
  for (int i : upTo{pb.np}) if (const int o = pieceIdea(i); o && !((pb.p[i].w | pb.p[i].h) * pb.u & 1)) votes[o & 3]++;
  for (int i : upTo{4}) if (votes[i] > votes[k]) k = i;
  return k;
}
// The idea to begin with, + 4 if it is known, for piece p as it lies now.
inline int hintFor(int p) {
  const int k = pieceIdea(p) ?: usual();
  return (k + pb.p[p].srot & 3) | (k & 4);
}
// Can piece i slide out of its place on unit[][], on a way that four can push it back in on? In units, with a margin around the goals. The return is where it is out, or -1.
static bool sure;                                 // whatever the idea of its middle is
inline int slideOut(int i) {
  const int M = pb.k + 1, w = pb.tw + 2 * M, h = pb.th + 2 * M;
  PackPiece &q = pb.p[i];
  const int pw = q.rot & 1 ? q.h : q.w, ph = q.rot & 1 ? q.w : q.h, hint = hintFor(i), idea = hint + q.rot - q.srot & 3;
  auto free = [&](int x, int y) { return pb.unit[y][x] == 0 || pb.unit[y][x] == i + 1; };
  wipe(pb.been);
  int head = 0, tail = 0;
  order[tail++] = (q.gy + M) * PADDED + q.gx + M; pb.been[q.gy + M][q.gx + M] = 1;
  while (head < tail) {
    const int x = order[head] % PADDED, y = order[head++] / PADDED;
    if (x + pw <= M || y + ph <= M || x >= M + pb.tw || y >= M + pb.th) return y * PADDED + x;
    for (int d : upTo{4}) {
      const int a = x + DX[d], b = y + DY[d];
      if (a < 1 || b < 1 || a + pw >= w || b + ph >= h || pb.been[b][a]) continue;
      bool good = true;
      unsigned at = 0;                            // the free sides that they can push at to bring it back in, a bit for each row or column of tiles
      cellsOf(i, a, b, [&](int u, int v) { good = good && free(u, v); });
      if (!good) continue;
      // They have to get there, too, from outside and past the piece. near_: 1 for cells from where there is a way, 3 for others, 2 for the piece.
      auto walk = order + PADDED * PADDED;
      wipe(pb.near_);
      cellsOf(i, a, b, [&](int u, int v) { pb.near_[v][u] = 2; });
      auto open = [&](int u, int v) {
        int from = 0, to = 0;
        bool good = false;
        auto step = [&](int u, int v) {
          if (u < 0 || v < 0 || u >= w || v >= h) return;
          auto &t = pb.near_[v][u];
          good |= t == 1;
          if (!t && free(u, v)) { t = 4; walk[to++] = v * PADDED + u; }
        };
        step(u, v);
        while (from < to && !good) {
          const int x = walk[from] % PADDED, y = walk[from++] / PADDED;
          good = x < M || y < M || x >= M + pb.tw || y >= M + pb.th;
          for (int k : upTo{4}) step(x + DX[k], y + DY[k]);
        }
        while (to) { const int t = walk[--to]; pb.near_[t / PADDED][t % PADDED] = good ? 1 : 3; }
        return good;
      };
      cellsOf(i, a, b, [&](int u, int v) { if (open(u + DX[d], v + DY[d])) at |= ((1 << pb.u) - 1) << (DX[d] ? v - b : u - a) * pb.u; });
      if (__builtin_popcount(at) < 4) continue;
      int low = 0, top = 0;                       // the least and the most that four places can add up to
      for (unsigned k = 0, t = at; k < 4; k++, t &= t - 1) low += __builtin_ctz(t);
      for (unsigned k = 0, t = at; k < 4; k++) { const int j = 31 - __builtin_clz(t); top += j; t &= ~(1u << j); }
      // The middle, which may be at the first or at the second of two tiles: four times that, give or take four, is what they need.
      const int size = (DX[d] ? ph : pw) * pb.u, late = 4 * (size / 2), early = 4 * ((size - 1) / 2);
      const bool first = DX[d] ? idea > 1 : idea == 1 || idea == 2, both = sure && hint < 4;
      if (low > (both || first ? early : late) + 4 || top < (both || !first ? late : early) - 4) continue;
      pb.been[b][a] = 1; order[tail++] = b * PADDED + a;
    }
  }
  return -1;
}
// unit[][] gets 255 for whatever is not all floor on this map.
inline void units(unsigned char (&map)[S][S]) {
  const int M = pb.k + 1;
  wipe(pb.unit);
  for (int y : upTo{pb.th + 2 * M}) for (int x : upTo{pb.tw + 2 * M}) for (int i : upTo{pb.u * pb.u}) {
    const int a = pb.tx0 + (x - M) * pb.u + i % pb.u, b = pb.ty0 + (y - M) * pb.u + i / pb.u;
    if (!inside(a, b) || (map[b][a] & 3) != FLOOR) pb.unit[y][x] = 255;
  }
}
// If piece p is home, with all that are there now: can the others still slide in, one after the other? Seen from the end: some piece slides out, and then the next one.
inline bool peels(int p) {
  const int M = pb.k + 1;
  int left = 0;
  bool in[64];
  units(pb.land);
  for (int i : upTo{pb.np}) {
    left += in[i] = i != p && !atHome(i);
    cellsOf(i, pb.p[i].gx + M, pb.p[i].gy + M, [&](int x, int y) { pb.unit[y][x] = i + 1; });
  }
  for (int i = 0, idle = 0; left && idle < pb.np; i = (i + 1) % pb.np, idle++) if (in[i] && slideOut(i) >= 0) {
    cellsOf(i, pb.p[i].gx + M, pb.p[i].gy + M, [&](int x, int y) { pb.unit[y][x] = 0; });
    in[i] = false; left--; idle = -1;
  }
  return !left;
}
// The other pieces, as bits, that lie where piece p has to go now.
inline unsigned long long blockers(int p) {
  unsigned long long out = 0;
  pieceTiles(pb.p[p], pb.tx0 + pb.p[p].gx * pb.u, pb.ty0 + pb.p[p].gy * pb.u, pb.p[p].rot, [&](int x, int y) { if (const int i = pb.save[y][x]; i && i != p + 1) out |= 1ull << (i - 1); });
  return out;
}
inline void showLying() {
  wipe(pb.save);
  for (int i : upTo{pb.np}) if (!atHome(i)) paintP(pb.save, pb.p[i], pb.p[i].sx, pb.p[i].sy, pb.p[i].srot, i + 1);
}
// Lays the board as it is now for the searches: whatever stands still is a wall, and so is the depot. Piece p comes in hand as number i.
inline void layBoard(int p, int q = -1, bool bare = false) {
  copy(grid, pb.land);
  for (int i : upTo{pb.np}) if (i != p && i != q && (!bare || atHome(i))) paintP(grid, pb.p[i], pb.p[i].sx, pb.p[i].sy, pb.p[i].srot, WALL);
  grid[me.y][me.x] = WALL;
  for (int i : upTo{nears}) if (keeps(i)) grid[me.y + near[i].v][me.x + near[i].u] = WALL;
}
// The depot was set up before anybody knew the board. A better place is near the goals, but as far from them, from all walls and from all pieces as the longest piece needs to
// get by. Writes the way there for a depot that is five tiles wide, as legs of up to 63 tiles; ex.outs says how much of leg[] is in use.
inline void newSite() {
  int longest = 0, best = me.y * S + me.x, least = 1 << 30;
  for (int i : upTo{pb.np}) for (int l : {pb.p[i].w * pb.u, pb.p[i].h * pb.u}) if (l > longest) longest = l;
  copy(grid, pb.land);
  for (int i : upTo{pb.np}) paintP(grid, pb.p[i], pb.p[i].sx, pb.p[i].sy, pb.p[i].srot, WALL);
  auto wide_ = [](int x, int y) { for (int i : upTo{25}) if (grid[y - 2 + i / 5][x - 2 + i % 5] != FLOOR) return false; return true; };
  const int n = reach(me.x, me.y, wide_);
  const Rect &g = pb.gbox;
  for (int i : upTo{n}) {
    const int x = order[i] % S, y = order[i] / S;
    auto off = [](int at, int from, int size) { return at < from ? from - at : at >= from + size ? at - from - size + 1 : 0; };
    const int a = off(x, g.x, g.w), b = off(y, g.y, g.h);
    int room = (a > b ? a : b) - 2, cost;
    for (int r = 3; r < room; r++) for (int k = -r; k <= r; k++) if (pb.land[y - r][x + k] != FLOOR || pb.land[y + r][x + k] != FLOOR || pb.land[y + k][x - r] != FLOOR || pb.land[y + k][x + r] != FLOOR) room = r;
    cost = steps(2 * (x - g.x) - g.w, 2 * (y - g.y) - g.h) / 2 + dist[y][x] / 8;
    if (room < longest + 3) cost += 8 * (longest + 3 - room);
    for (int k : upTo{4}) if (!inside(x + 5 * DX[k], y + 5 * DY[k]) || !wide_(x + 3 * DX[k], y + 3 * DY[k])) cost += 8;
    if (cost < least) { least = cost; best = order[i]; }
  }
  int legs = 0, last = 4;
  wipe(ex.leg);
  unsigned char back[MOST_ROUTE] = {};
  for (int x = best % S, y = best / S, d; (d = lastStep(x, y, last & 3)) < 4; x -= DX[d], y -= DY[d]) {
    if (d != last || back[legs - 1] > 247) { if (legs == MOST_ROUTE - 2) return; back[legs++] = d; last = d; }
    back[legs - 1] += 4;
  }
  for (int i : upTo{legs}) ex.leg[i] = back[legs - 1 - i];
  ex.outs = (legs + 2) / 3; ex.at = 0;
}
inline int crewAt() { const int i = find(ex.outId[0]); return i < 0 ? me.y * S + me.x : (me.y + near[i].v) * S + me.x + near[i].u; }
inline void takeUp(int p, int i = 0) {
  paintP(grid, pb.p[p], pb.p[p].sx, pb.p[p].sy, pb.p[p].srot, FLOOR | CRATE | (i ? PIN : 0));
  drawPart(i, CRATE | PIN, CRATE | (i ? PIN : 0), i ? 0 : hintFor(p) & 3);
}
// A place out of the way for piece i, as it lies: the nearest that it can slide to, with room around it, and off the goals and the depot.
inline bool stageFor(int i, int crew) {
  Flags &near_ = keepOff();
  each([&](int x, int y) {
    bool bad = by(x, y, me.x, me.y, 7) || (x > pb.gbox.x - 4 && y > pb.gbox.y - 4 && x < pb.gbox.x + pb.gbox.w + 3 && y < pb.gbox.y + pb.gbox.h + 3);
    for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) bad |= !inside(x + u, y + v) || (grid[y + v][x + u] & 3) != FLOOR || (ex.step == 2 && pb.m[y + v][x + u]);
    near_[y][x] = bad;
  });
  body = part[i]; clearMasks();
  Mask &m = maskOf(pose[i]);
  reach(crew % S, crew / S, floorAt);
  const int from_ = pose[i] / ANGLES;
  int best = -1;
  each([&](int x, int y) {
    const int far = steps(x - from_ % S, y - from_ / S);
    if (!seen[y][x] || (ex.step == 2 && far < 8) || (best >= 0 && far >= steps(best % S - from_ % S, best / S - from_ / S))) return;
    for (int j : upTo{m.n}) if (on(near_, clip(y * S + x + m.at[j]))) return;
    best = y * S + x;
  });
  goal[i] = best * ANGLES + pose[i] % ANGLES;
  return best >= 0;
}
// The map for a trip: only what the piece at hand runs over on the n moves in chain[], with some room, and the ways of the ants. Leave the rest unknown so that a wall inside the map always means a real obstacle.
inline bool cutMap(int n) {
  for (int wide = 7; wide > 1; wide--) {
    wipe(pb.m);
    auto room = [&](int t, int r) { for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) if (inside(t % S + u, t / S + v)) pb.m[t / S + v][t % S + u] = 1; };
    int q = pose[0], ant = crewAt();
    for (int i = 0; i <= n; i++) {
      for (int j : upTo{pieces}) tilesOf(j, j ? pose[j] + (q / ANGLES - pose[0] / ANGLES) * ANGLES : q, [&](int t) { room(t, wide); });
      if (i == n) break;
      const int m = chain[i] & 7;
      if (!i || m != (chain[i - 1] & 7) || m >= TURN) {
        const int was = pose[0];
        pose[0] = q; setDown(0);
        walkFrom(ant);
        if (takePlaces(q, m, true, false) != NONE_BEST) {
          for (int k : upTo{4}) if (on(seen, to[k])) for (int t = to[k], d; room(t, 1), (d = lastStep(t % S, t / S)) < 4;) t -= stepTo(d);
          ant = to[0];
        }
        pose[0] = was;
      }
      if (m < TURN) ant += stepTo(m);
      q = afterMove(q, m);
    }
    room(me.y * S + me.x, 3);
    copy(pb.save, grid);
    each([](int x, int y) { if (!pb.m[y][x]) grid[y][x] = 0; });
    me.whole = 1;
    if (store(MINI_BITS)) return true;
    copy(grid, pb.save);
  }
  return false;
}

// ---- The host: one trip after the other ----
inline Action pianoHost() {
  if (me.why) return wait();
  if (ex.step == 3) { me.last = me.T; return done(); }
  auto setOrd = [&](int o) { ex.order = o; ex.gone = 0; ex.since = me.T; };
  if (ex.order == POST) {
    for (int k : upTo{4}) for (int i : upTo{nears}) if (near[i].s.id == ex.outId[k] && near[i].s.phase == SOKO && near[i].s.hash == me.hash) ex.gone |= 1 << k;
    if (const int all = ex.gone; all == 15 || waited() > 80) { dropMap(); setOrd(MAIL); ex.gone = all; }  // whoever has it brings it back
    return wait();
  }
  if (ex.step == 4) {                              // on the way to the new place, a tile at a time, and all that keep something come along
    int with = 0;
    for (int k : upTo{4}) with += find(ex.outId[k]) >= 0;
    for (int i : upTo{nears}) with += keeps(i) && near[i].s.act == STAY && by(near[i].u, near[i].v, 0, 0, 1 + (waited() > 8));
    unsigned char &leg = ex.leg[ex.at];
    if (!atSite(0) || with < ex.seat + 4) return wait();
    if (ex.at == 3 * ex.outs || !leg) { ex.step = 1; ex.outs = ex.at = 0; return wait(); }
    ex.px += DX[leg & 3]; ex.py += DY[leg & 3];
    if ((leg -= 4) < 4) ex.at++;
    ex.since = me.last = me.T;
    return toSite();
  }
  int back = 0, report = 0, contacts = 0;
  bool good = ex.gone == 15;
  for (int k : upTo{4}) if (int i = find(ex.outId[k]); ex.step && i >= 0 && nx[i].role == FREE && near[i].s.act == STAY) {
    back++; good &= near[i].s.trail != 0;
    if (ex.gone >> k & 1) {
      const int next = near[i].s.wrong;
      if (ex.crew == INSPECT) good &= next == INSPECTION;
      else if (report && ((report ^ next) & 0xFFFFF)) me.why = NO_ROUTE;
      report = next;
      contacts |= near[i].s.noticed >> 1;
    }
  }
  // Keep the crew at the depot once progress expires. A crew on a trip vetoes the joint reset.
  if (ex.step && (back < 4 || waited() < 5 || !healthy())) return wait();
  if ((contacts & ~(contacts >> 4) & 15) || contacts >> 4 == 15) { me.why = NO_ROUTE; return wait(); }
  if (ex.crew == INSPECT) {
    if (good) ex.step = 3; else me.why = NO_ROUTE;
    return wait();
  }
  collect();
  if (!parsePacking()) return wait();
  if (!ex.step) {
    int n = 0;
    for (int id = 0; id < LIMITS[PIANO].ids && n < 4; id++) if (int i = find(id); i >= 0 && nx[i].role == FREE) ex.outId[n++] = id;
    if (n < 4) return wait();
    wipe(ex.outX); wipe(ex.outY); ex.outs = ex.at = ex.team = ex.seat = 0;
    for (int i : upTo{nears}) ex.seat += keeps(i);
    coverUsed = 0;
    if (!(ex.team = solveCover(0))) { me.why = NO_ROUTE; return wait(); }
    placeAll(); newSite();
    ex.step = 4; me.last = me.T; setOrd(NO_ORDER);
    return wait();
  }
  if (!solveCover(ex.team)) return wait();
  if (ex.order == MAIL) {                          // they are back
    const int p = ex.packs, mover = ex.crew == SHOVE ? ex.who : p, x = (report & 1023) - baseX, y = (report >> 10 & 1023) - baseY, was = usual();
    if (report >> 25) setIdea(mover, ((report >> 23 & 3) - ex.seat & 3) + 4);
    else if (!good && ex.crew != SHOVE) setIdea(p, 0);  // they could do nothing with it, so it may be wrong
    if (usual() != was) ex.step = 1;               // then others may be in a pocket than it seemed
    if (good) {
      if (ex.crew != STAGE || ex.step == 1) me.last = me.T;  // nothing else is progress: without any the depot asks for a reset, see healthy()
      if (ex.step == 1 || !(me.T & 12)) for (int i : upTo{8}) ex.outX[8 + i] = 0;  // what had to wait may go now, but not each time: many a trip would be in vain
    } else setBit64(ex.outX + 8, p);
    if (good && ex.crew == DELIVER) {
      if (x != pb.tx0 + pb.p[p].gx * pb.u || y != pb.ty0 + pb.p[p].gy * pb.u) { me.why = NO_ROUTE; return wait(); }
      setBit64(ex.outX, p);
      if (int m = movedAt(p); m >= 0) { ex.outs--; for (int k : upTo{3}) ex.leg[3 * m + k] = ex.leg[3 * ex.outs + k]; }
    } else if (report) {                           // where it is now, and what it has pushed has come as far
      placeAll();
      if (ex.crew == SHOVE) setMoved(p, pb.p[p].sx + x - pb.p[mover].sx, pb.p[p].sy + y - pb.p[mover].sy, pb.p[p].srot);
      setMoved(mover, x, y, (report >> 20 & 3) + ex.seat & 3);
    }
    if (!good || ex.crew == SHOVE) ex.at = 0;
    setOrd(NO_ORDER);
  }
  placeAll();
  reserved = (sizeof(PackBoard) + 4095) & ~4095;  // the searches come behind it
  const int crew = crewAt();
  auto patience = [] { budget = MOST_OPENED; bans = 0; haste = 2; pieces = frees = 1; small = gates = crowd = 0; hand = 0; };
  auto post = [&](int p, int mode, int n) {        // chain[] has n moves of what is in hand
    const int mover = mode == SHOVE ? ex.who : p;
    if (ex.outs + 2 - (mode == DELIVER) * (1 + (movedAt(p) >= 0)) > MOST_MOVED) return false;  // no room to note where they are, and what fails on its way home needs some, too
    int to[2];
    for (int i : upTo{pieces}) to[i] = pose[i];
    for (int i : upTo{n}) { const int was = to[0]; to[0] = afterMove(was, chain[i] & 7); if (pieces > 1) to[1] += (to[0] / ANGLES - was / ANGLES) * ANGLES; }
    tilesOf(pieces - 1, to[pieces - 1], [](int t) { on(grid, t) |= GOAL; });
    if (!cutMap(n)) return false;
    ex.packs = p; ex.crew = mode; ex.seat = pb.p[mover].srot; ex.look = hintFor(mover);
    setOrd(POST);
    return true;
  };
  auto waits = [&](int p) { return bit64(ex.outX + 8, p); };
  auto held = [&](int p) {                         // can piece p not get away on this map?
    patience(); takeUp(p); setDown(0); layPiece(pose[0], false); ends = 0;
    const int home_ = pose[0] / ANGLES;
    return seek(pose[0], crew, [&](const Step &s) { return !by(s.pose / ANGLES % S, s.pose / ANGLES / S, home_ % S, home_ / S, 7); }) < 0 && exhausted;
  };
  if (ex.at) {                                     // the other piece stands ready: now it pushes
    const int p = ex.tx, d = ex.at & 3, n = ex.at >> 2;
    patience();
    layBoard(p, ex.who); takeUp(ex.who); takeUp(p, 1); pieces = frees = 2;
    for (int i : upTo{n}) chain[i] = d;
    if (post(p, SHOVE, n)) return wait();
    ex.at = 0; setBit64(ex.outX + 8, p); return wait();
  }
  if (ex.step == 1) {
    // Pockets first, for later there may be nothing left to push with. Whatever cannot get anywhere, although nothing but walls is there, is in one.
    for (int p : upTo{pb.np}) if (!atHome(p) && !waits(p)) {
      copy(grid, pb.land);
      if (!held(p)) continue;
      unsigned long long used = 0;
      for (int tries = 0; tries < pb.np; tries++) {
        int h = -1;
        for (int i : upTo{pb.np}) if (i != p && !atHome(i) && !(used >> i & 1) && (h < 0 || steps(pb.p[i].sx - pb.p[p].sx, pb.p[i].sy - pb.p[p].sy) < steps(pb.p[h].sx - pb.p[p].sx, pb.p[h].sy - pb.p[p].sy))) h = i;
        if (h < 0) break;
        used |= 1ull << h;
        patience();
        layBoard(p, h); takeUp(h); takeUp(p, 1); pieces = frees = 2;
        // It is out when it can get to where there is room for it, and the other one has to come back from there.
        if (!stageFor(1, crew)) break;
        budget = 8 * MOST_OPENED;
        const int n = pushOut(1, crew);
        if (n < pushes || n < 1) continue;
        const int d = chain[n - 1] & 7;
        if (n == pushes) { ex.tx = p; ex.who = h; ex.at = d | pushes << 2; return wait(); }  // it is there already
        pieces = frees = 1;
        on(grid, 0) = 0; each([&](int x, int y) { if (grid[y][x] & PIN) grid[y][x] = WALL; });
        if (!post(h, STAGE, n - pushes)) continue;
        ex.tx = p; ex.who = h; ex.at = d | pushes << 2;
        return wait();
      }
      setBit64(ex.outX + 8, p);
      return wait();
    }
    ex.step = 2;
    for (int i : upTo{8}) ex.outX[8 + i] = 0;
    // Now that some middles are known: which way to cover the goals is one that they can all get to? Best whatever the other middles are.
    bool any = false;
    for (int i : upTo{8}) any |= ex.outX[i];
    // Of those, the one with the shortest ways.
    int least = 1 << 30;
    for (int i = any ? 2 * COVERS : coverUsed = 0; i < 2 * COVERS; i++) {
      if (i == COVERS) { if (least < 1 << 30) break; coverUsed = 0; }
      sure = i < COVERS;
      if (!solveCover(0, coverUsed)) break;
      int cost = 0;
      for (int p : upTo{pb.np}) cost += farFor(p, p, pb.p[p].rot);
      if (cost < least && peels(-1)) { least = cost; ex.team = coverUsed; }
    }
    sure = false;
    return wait();
  }
  // Preserve a way in for either pivot while the current cover allows that.
  sure = true;
  sure = peels(-1);
  // Home, if the others can still get there afterwards. What lies on the goals comes first, and then what is near.
  auto over = [&](int p) { bool any = false; pieceTiles(pb.p[p], pb.p[p].sx, pb.p[p].sy, pb.p[p].srot, [&](int x, int y) { any |= pb.gbox.has(x, y); }); return any; };
  int left = 0, best = -1, cheap = NONE_BEST;
  // chain[] gets the way home for piece p, and the return is how long that is, or -1.
  auto homeFor = [&](int p, int hasty = 2, bool bare = false) {
    int n = 0, cost = 0, at = crew;
    patience();
    auto lie = [&] { layBoard(p, -1, bare); takeUp(p); };
    lie();
    const int start = pose[0];
    auto more = [&](int m) {                       // the next part of the way
      if (m < 0 || n + m > 2048) return false;
      for (int i : upTo{m}) pb.first[n + i] = chain[i];
      if (m) at = wayCrew;
      n += m; cost += wayCost; pose[0] = wayEnd; budget = MOST_OPENED;
      setDown(0); layPiece(pose[0], false);
      return true;
    };
    setDown(0); layPiece(pose[0], false);
    vague = !pieceIdea(p);
    haste = hasty == DOOR ? 2 : hasty;
    paintP(grid, pb.p[p], pb.tx0 + pb.p[p].gx * pb.u, pb.ty0 + pb.p[p].gy * pb.u, pb.p[p].rot, GOAL, true);
    aim();
    if (hasty == DOOR) {
      // In two parts, for all the ways around the goals are too many to look at: to where it can slide in, and then on with a fence around them.
      units(grid);
      const int out = slideOut(p), M = pb.k + 1;
      if (out < 0) return -1;
      const int by_ = ((out % PADDED - M - pb.p[p].gx) * pb.u + (out / PADDED - M - pb.p[p].gy) * pb.u * S) * ANGLES;
      for (int i : upTo{ends}) endPose[i] += by_;
      if (!more(findWay(pose[0], at))) return -1;
      each([&](int x, int y) { if (x < pb.gbox.x - 12 || y < pb.gbox.y - 12 || x >= pb.gbox.x + pb.gbox.w + 12 || y >= pb.gbox.y + pb.gbox.h + 12) grid[y][x] = WALL; });
      for (int i : upTo{ends}) endPose[i] -= by_;
      setDown(0); layPiece(pose[0], false);
    } else wayOut = crew;
    const bool good = more(findWay(pose[0], at));
    wayOut = 0;
    if (!good) return -1;
    for (int i : upTo{n}) chain[i] = pb.first[i];
    wayCost = cost;
    lie();
    pose[0] = start;
    return n;
  };
  auto homeBare = [&](int p) { const int n = homeFor(p, 2, true); return n < 0 ? homeFor(p, DOOR, true) : n; };
  // Puts piece p aside to where it gets soonest, with the tiles in m[] kept free.
  auto aside = [&](int p) {
    for (int k : {1, 0}) {
    patience();
    layBoard(p); takeUp(p);
    stageFor(0, crew);                           // for the tiles to keep off
    setDown(0); layPiece(pose[0], false); ends = 0; haste = 1;
    gentle = k; vague = !pieceIdea(p);
    const int from_ = pose[0] / ANGLES, n = seek(pose[0], crew, [&](const Step &s) {
      const int at = s.pose / ANGLES;
      if (s.pose % 6 || steps(at % S - from_ % S, at / S - from_ / S) < 8) return false;
      Mask &m = maskOf(s.pose);
      for (int j : upTo{m.n}) if (on(keepOff(), clip(at + m.at[j]))) return false;
      return true;
    });
    gentle = false;
    if (n > 0 && post(p, STAGE, n)) { setBit64(ex.outX + 8, p); return true; }
    }
    return false;
  };
  unsigned long long used = 0;
  for (int tries = 0; best < 0 || tries < 5;) {
    int p = -1, least = 0;
    for (int i : upTo{pb.np}) if (!atHome(i)) {
      left = 1;
      const int cost = farFor(i, i, pb.p[i].rot) - 60 * over(i) + 1000 * waits(i);
      if (!(used >> i & 1) && (p < 0 || cost < least)) { p = i; least = cost; }
    }
    if (p < 0 || least >= cheap) break;
    used |= 1ull << p;
    bool clear = true;
    layBoard(p);
    pieceTiles(pb.p[p], pb.tx0 + pb.p[p].gx * pb.u, pb.ty0 + pb.p[p].gy * pb.u, pb.p[p].rot, [&](int x, int y) { clear &= grid[y][x] == FLOOR; });
    if (!clear || !peels(p)) continue;
    tries++;
    const int cost = homeFor(p) < 0 && (exhausted || homeFor(p, DOOR) < 0) ? NONE_BEST : wayCost - 60 * over(p) + 1000 * waits(p);
    if (cost < cheap) { cheap = cost; best = p; }
  }
  if (best >= 0) {
    wipe(pb.m);
    if (waits(best) && ex.crew != STAGE && me.T & 4 && aside(best)) return wait();  // it went wrong from here
    int n = homeFor(best, 1);
    for (int k : {2, +DOOR}) if (n < 0) n = homeFor(best, k);
    // Whatever it would build in goes first.
    unsigned char kept_[sizeof chain];
    copy(kept_, chain);
    const PackPiece was = pb.p[best];
    for (int q : upTo{pb.np}) if (q != best && !atHome(q) && n >= 0) {
      auto shut = [&] { layBoard(q, -1, true); return held(q); };
      PackPiece &p = pb.p[best];
      p.sx = pb.tx0 + p.gx * pb.u; p.sy = pb.ty0 + p.gy * pb.u; p.srot = p.rot; setBit64(ex.outX, best);
      const bool bad = shut();
      ex.outX[best / 8] ^= 1 << best % 8; p = was;
      if (bad && !shut()) { if (aside(q)) return wait(); n = -1; }  // or later, if there is anything else to do
    }
    layBoard(best); takeUp(best);
    copy(chain, kept_);
    if ((n >= 0 && post(best, DELIVER, n)) || !waits(best)) { if (ex.order != POST) setBit64(ex.outX + 8, best); return wait(); }
  }
  if (!left) {
    // Inspect all non-target floor still reachable from the depot. Enclosed
    // holes can no longer be seen, so the checks during the pushes matter.
    reach(me.x, me.y, [](int x, int y) { return pb.land[y][x] == FLOOR && !(all_[y][x] & GOAL); });
    each([](int x, int y) { grid[y][x] = seen[y][x]; });
    ex.outs = 0;
    if (store(MINI_BITS)) { ex.crew = INSPECT; setOrd(POST); }
    else me.why = NO_ROUTE;
    return wait();
  }
  // Nothing can: the loose pieces on the way of the one that needs the fewest of them moved go aside. The way is as if they were not there.
  unsigned long long who[64] = {};
  showLying();
  auto along = [&](int n, auto f) {                // all tiles that the piece in hand comes to, and those next to them
    for (int i = 0, q = pose[0]; i <= n; i++) {
      tilesOf(0, q, [&](int t) { for (int k : upTo{9}) f(t + (k / 3 - 1) * S + k % 3 - 1); });
      if (i < n) q = afterMove(q, chain[i] & 7);
    }
  };
  for (int q : upTo{pb.np}) if (!atHome(q) && peels(q)) {
    const int n = homeBare(q);
    if (n < 0) continue;
    who[q] = blockers(q);
    along(n, [&](int t) { if (const int i = pb.save[t / S][t % S]; i && i != q + 1) who[q] |= 1ull << (i - 1); });
  }
  unsigned long long done_ = 0;
  for (bool loose = false;;) {                     // loose: wherever there is room, but not the same one again and again
    int q = -1, least = 99;
    for (int i : upTo{pb.np}) if (const int n = __builtin_popcountll(who[i]); n && n < least && !(done_ >> i & 1)) { least = n; q = i; }
    if (q < 0) { if (loose) break; loose = true; done_ = 0; continue; }
    done_ |= 1ull << q;
    wipe(pb.m);
    if (!loose) along(homeBare(q), [&](int t) { pb.m[t / S][t % S] = 1; });
    for (int p : upTo{pb.np}) if (who[q] >> p & 1 && !waits(p) && !(loose && p == ex.packs) && aside(p)) return wait();
  }
  ex.step = 1; ex.since = me.T + 60;               // maybe the pockets are open now, and if not, there is no hurry
  for (int i : upTo{8}) ex.outX[8 + i] = 0;
  return wait();
}
