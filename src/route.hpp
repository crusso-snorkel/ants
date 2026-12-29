// The shortest way to push one crate somewhere, with everything else in the way standing still.
#pragma once
#include "shapes.hpp"

// ---- Changing sides: four ants walk from one group of places to another, rehearsed step by step ----
constexpr int FIELD = 32, PAD = 4, STEPS = 48;    // a window around the crate
constexpr int STROLL = 1000;                      // the longest walk between two legs in Sokoban
static struct { int length, most, to[4], arrive[4]; unsigned short at[4][STROLL + 1]; } dance;  // tiles as y * S + x

// Fills dance. Ants are interchangeable, so the farthest free place is filled first, by the nearest ant.
// roam: over the whole board. Each takes the shortest way past those who still wait and the places already filled, and sets off as
// soon as it can go through without a stop. If that fails, once more with whoever stands on a place already staying there, and then
// each ant in turn goes first to each of the places. how: 0, 1, 2 + 4 * ant + place.
inline bool rehearse(const Shape &s, int cx, int cy, const int (*from)[2], const int (*to)[2], bool roam = false, int how = 0) {
  auto failed = [&] { return roam && how < 17 && rehearse(s, cx, cy, from, to, true, how + 1); };
  int ox = cx - PAD, oy = cy - PAD, start[4], target[4];
  auto cell = [&](int x, int y) { return (y - oy) * FIELD + x - ox; };
  auto open = [&](int x, int y) { return (roam || ((unsigned)(x - ox) < FIELD && (unsigned)(y - oy) < FIELD)) && inside(x, y) && !solid[y][x] && !s.has(x - cx, y - cy); };
  bool planned[4] = {}, filled[4] = {};
  for (int i : upTo{4}) {
    start[i] = (cy + from[i][1]) * S + cx + from[i][0]; target[i] = (cy + to[i][1]) * S + cx + to[i][0];
    if (!open(start[i] % S, start[i] / S) || !open(target[i] % S, target[i] / S)) return false;
  }
  const int most = dance.most = roam ? STROLL : STEPS;
  dance.length = 0;
  auto clear = [&](int x, int y) {
    for (int j : upTo{4}) if ((!planned[j] && start[j] == y * S + x) || (roam && filled[j] && target[j] == y * S + x)) return false;
    return open(x, y);
  };
  for (int round : upTo{4}) {
    int far[4] = {9999, 9999, 9999, 9999}, nearest[4] = {-1, -1, -1, -1}, best = -1, who = -1;
    for (int i : upTo{4}) if (!planned[i]) {
      search(start[i] % S, start[i] / S, clear, nowhere);
      for (int j : upTo{4}) if (!filled[j] && seen[target[j] / S][target[j] % S])
        if (int d = dist[target[j] / S][target[j] % S]; d < far[j]) { far[j] = d; nearest[j] = i; }
    }
    for (int j : upTo{4}) { if (how == 1 && !far[j]) far[j] = 9999; if (!filled[j] && nearest[j] >= 0 && (best < 0 || far[j] > far[best])) best = j; }
    if (!round && how > 1) { best = (how - 2) & 3; nearest[best] = (how - 2) >> 2; }
    if (best < 0) return failed();
    who = nearest[best];
    auto clash = [&](int tile, int t) {
      for (int i : upTo{4}) if (i != who) {
        if (!planned[i]) { if (start[i] == tile) return true; continue; }
        for (int k = t - 1; k <= t + 1; k++) if (dance.at[i][k < 0 ? 0 : k > most ? most : k] == tile) return true;
      }
      return false;
    };
    unsigned short *mine = dance.at[who];
    int end = -1, at = target[best];
    if (roam) {
      search(start[who] % S, start[who] / S, clear, nowhere);
      int d0 = seen[at / S][at % S] ? dist[at / S][at % S] : most + 1;
      for (int late = 0; end < 0 && late + d0 <= most; late++) {
        end = late + d0;
        for (int t = most, tile = at; t >= 0; t--) {
          mine[t] = tile;
          if (clash(tile, t)) { end = -1; break; }
          if (t <= end && t > late) for (int k : upTo{4}) if (int x = tile % S - DX[k], y = tile / S - DY[k]; seen[y][x] && dist[y][x] == t - late - 1) { tile = y * S + x; break; }
        }
      }
    } else {
      __builtin_memset(scratch.steps, 255, sizeof scratch.steps);
      unsigned short *now = (unsigned short *)order, *next = now + FIELD * FIELD;
      int n = 1;
      now[0] = start[who]; scratch.steps[0][cell(start[who] % S, start[who] / S)] = 4;
      for (int t = 0; t <= STEPS && end < 0; t++) {
        int m = 0;
        for (int i = 0; i < n && end < 0; i++) {
          if (now[i] == at) { int ok = 1; for (int k = t; k <= most && ok; k++) ok = !clash(at, k); if (ok) { end = t; break; } }
          if (t == STEPS) continue;
          for (int k : upTo{5}) if (int x = now[i] % S + (k < 4 ? DX[k] : 0), y = now[i] / S + (k < 4 ? DY[k] : 0); open(x, y) && scratch.steps[t + 1][cell(x, y)] == 255 && !clash(y * S + x, t + 1)) {
            scratch.steps[t + 1][cell(x, y)] = k; next[m++] = y * S + x;
          }
        }
        auto tmp = now; now = next; next = tmp; n = m;
      }
      if (end < 0) return false;
      for (int t = STEPS; t > end; t--) mine[t] = at;
      for (int t = end; t >= 0; t--) { mine[t] = at; if (int k = scratch.steps[t][cell(at % S, at / S)]; k < 4) at -= DY[k] * S + DX[k]; }
    }
    if (end < 0) return failed();
    dance.to[who] = best; dance.arrive[who] = end;
    if (end > dance.length) dance.length = end;
    planned[who] = filled[best] = true;
  }
  return true;
}

// ---- The route ----
struct Route { int turns, approach, fill, legs, stand[MAX_LEGS], len[MAX_LEGS]; int endX, endY; };  // stand = 4 * side + group

// In what order can ants that come from (hx, hy) take four places beside a crate? In a gap one tile wide
// the deepest must be first. fill: the places, deepest first, two bits each; bit 8: any order will do.
// Returns the longest walk, or -1 if some place cannot be reached.
inline int fillOrder(Shape &s, int cx, int cy, const int (*slot)[2], int hx, int hy, int &fill) {
  int at[4], most = 0, alone = 0;
  bool open[4] = {};
  for (int i : upTo{4}) at[i] = (cy + slot[i][1]) * S + cx + slot[i][0];
  auto blocked = [&](int x, int y) {
    for (int i : upTo{4}) if (!open[i] && at[i] == y * S + x) return true;
    return solid[y][x] || s.has(x - cx, y - cy);
  };
  fill = 0;
  for (int left = 3; left >= 0; left--) {
    reach(hx, hy, [&](int x, int y) { return !blocked(x, y); });
    int who = -1, far = 0;
    for (int i : upTo{4}) if (!open[i]) {
      int x = at[i] % S, y = at[i] / S, d = x == hx && y == hy ? 0 : 9999;
      for (int k : upTo{4}) if (seen[y + DY[k]][x + DX[k]] && dist[y + DY[k]][x + DX[k]] < d) d = dist[y + DY[k]][x + DX[k]] + 1;
      if (d == 9999) continue;
      if (left == 3) alone++;
      if (who < 0 || d < far) { who = i; far = d; }
    }
    if (who < 0) return -1;
    fill |= who << (2 * left);
    if (far > most) most = far;
    open[who] = true;
  }
  if (alone == 4) fill |= 256;
  return most;
}

// Moves the crate from (cx, cy) to one of the goals (corners), for a crew that comes from (hx, hy).
// Each leg is a group of places and a number of pushes.
inline bool planRoute(Shape &s, int cx, int cy, const int (*goals)[2], int count, int hx, int hy, Route &out) {
  Search &m = scratch.plan;
  constexpr int NEVER = 65535, MOST_BANS = 24;
  static unsigned char fits[S][S];                // 0: not checked, 1: yes, 2: no
  wipe(fits);
  auto fit = [&](int x, int y) {
    if (!inside(x, y) || !inside(x + s.w - 1, y + s.h - 1)) return false;
    if (!fits[y][x]) {
      fits[y][x] = 1;
      for (int i : upTo{s.n}) if (solid[y + s.y[i]][x + s.x[i]]) { fits[y][x] = 2; break; }
    }
    return fits[y][x] == 1;
  };
  // The planner numbers only the places that the crate can reach, in reading order: place[number], and dist[][] the other way.
  // The rehearsals further down overwrite dist[][], but not place[].
  const int spots = -1 - search(cx, cy, fit, nowhere);
  int cap = PLAN_STATES;
  if (spots * 4 > cap) {
    cap = 65532;
    if (spots * 4 > cap || (!addedSize && !growAdded())) return false;
  }
  int groups = cap / (spots * 4);
  if (groups > STANDS) groups = STANDS;
  const int per = groups * 4, n = spots * per;
  static unsigned short place0[PLAN_STATES / 4];
  unsigned short *cost = cap > PLAN_STATES ? (unsigned short *)added : m.cost, *back = cost + cap, *heap = back + cap, *where = heap + cap, *place = cap > PLAN_STATES ? where + cap : place0;
  // Can four ants stand there and push the crate one tile?
  auto pushes = [&](int x, int y, int stand) {
    int side = stand / groups, g = stand % groups, d = pushDir(side);
    if (g >= s.stands[side] || !fit(x + DX[d], y + DY[d])) return false;
    for (int i : upTo{4}) {
      int u = x + s.slot[side][g][i][0], v = y + s.slot[side][g][i][1];
      if (!inside(u, v) || solid[v][u]) return false;
    }
    return true;
  };
  auto id = [&](int x, int y, int stand) { return dist[y][x] * per + stand; };

  static int first[4 * STANDS];
  for (int stand : upTo{per}) {
    int fill, far = pushes(cx, cy, stand) ? fillOrder(s, cx, cy, s.slot[stand / groups][stand % groups], hx, hy, fill) : -1;
    first[stand] = far < 0 ? NEVER : far + 4;
  }

  static struct { int state, stand; } bans[MOST_BANS];  // side changes that failed the rehearsal
  for (int banned = 0; banned < MOST_BANS;) {
    int head = 0, tail = 0, tiles = 0, best = 60001, goal = -1;
    search(cx, cy, fit, nowhere);
    each([&](int x, int y) { if (seen[y][x]) { dist[y][x] = tiles; place[tiles++] = y * S + x; } });
    for (int i : upTo{n}) { cost[i] = back[i] = NEVER; where[i] = 0; }
    auto relax = [&](int v, int c, int from) {
      if (c >= cost[v] || c >= best) return;
      cost[v] = c; back[v] = from;
      if (!where[v]) { where[v] = 1; heap[tail++ % cap] = v; }
    };
    for (int stand : upTo{per}) if (first[stand] < NEVER) relax(id(cx, cy, stand), first[stand], NEVER);
    while (head != tail) {
      int at = heap[head++ % cap], stand = at % per, x = place[at / per] % S, y = place[at / per] / S, c = cost[at];
      where[at] = 0;
      if (c >= best) continue;
      for (int i : upTo{count}) if (x == goals[i][0] && y == goals[i][1]) { best = c; goal = at; }
      if (goal == at) continue;
      int side = stand / groups, d = pushDir(side);
      if (pushes(x, y, stand)) relax(id(x + DX[d], y + DY[d], stand), c + 2, at);
      // A leg without a push would leave nobody sure that all four have arrived: no side change at the
      // start or straight after another one.
      if (back[at] == NEVER || back[at] / per == at / per) continue;
      // Other places that can push from here. The ants stand beside the crate now, so a small search will do.
      unsigned char far[FIELD * FIELD];
      __builtin_memset(far, 255, sizeof far);
      int ox = x - PAD, oy = y - PAD, head = 0, tail = 0, w = s.w + 2 * PAD, h = s.h + 2 * PAD;
      const int *mine = s.slot[side][stand % groups][1];
      order[tail++] = (mine[1] + PAD) * FIELD + mine[0] + PAD; far[order[0]] = 0;
      while (head < tail) {
        int q = order[head++], u = q % FIELD, v = q / FIELD;
        if (far[q] >= STEPS) break;
        for (int k : upTo{4}) if (int a = u + DX[k], e = v + DY[k]; (unsigned)a < (unsigned)w && (unsigned)e < (unsigned)h && far[e * FIELD + a] == 255 && inside(ox + a, oy + e) && !solid[oy + e][ox + a] && !s.has(a - PAD, e - PAD)) {
          far[e * FIELD + a] = far[q] + 1; order[tail++] = e * FIELD + a;
        }
      }
      for (int t : upTo{per}) if (t != stand && pushes(x, y, t)) {
        int most = 0;
        for (int i : upTo{banned}) if (bans[i].state == at && bans[i].stand == t) most = 255;
        for (int j : upTo{4}) { const int *q = s.slot[t / groups][t % groups][j]; if (int f = far[(q[1] + PAD) * FIELD + q[0] + PAD]; f > most) most = f; }
        if (most < 255) relax(at - stand + t, c + most + 5, at);
      }
    }
    if (goal < 0) return false;
    static unsigned short chain[4096];
    int steps = 0;
    out.turns = cost[goal];
    for (int at = goal; at != NEVER; at = back[at]) { if (steps == 4096) return false; chain[steps++] = at; }
    out.legs = 0; out.endX = place[goal / per] % S; out.endY = place[goal / per] / S;
    bool good = true;
    for (int i = steps - 1; i >= 0; i--) {
      int stand = chain[i] % per, before = i + 1 < steps ? chain[i + 1] % per : -1;
      bool turned = stand != before;
      if (turned || out.len[out.legs - 1] == 63) {
        if (out.legs == MAX_LEGS) return false;
        out.stand[out.legs] = 4 * (stand / groups) + stand % groups; out.len[out.legs++] = 0;
      }
      if (before >= 0 && !turned) out.len[out.legs - 1]++;
      if (before >= 0 && turned) {
        int x = place[chain[i] / per] % S, y = place[chain[i] / per] / S;
        // The rehearsal overwrites the search tables, which are no longer needed.
        if (!rehearse(s, x, y, s.slot[before / groups][before % groups], s.slot[stand / groups][stand % groups])) {
          bans[banned++] = {chain[i + 1], stand};
          good = false; break;
        }
      }
    }
    if (good) { out.approach = first[out.stand[0] / 4 * groups + out.stand[0] % 4]; fillOrder(s, cx, cy, s.group(out.stand[0]), hx, hy, out.fill); return true; }
  }
  return false;
}
