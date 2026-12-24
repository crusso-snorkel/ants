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
  int ox = cx - PAD, oy = cy - PAD;
  auto cell = [&](int x, int y) { return (y - oy) * FIELD + x - ox; };
  auto open = [&](int x, int y) {
    return (roam || (x >= ox && y >= oy && x < ox + FIELD && y < oy + FIELD)) && inside(x, y) && !solid[y][x] && !s.has(x - cx, y - cy);
  };
  bool planned[4] = {}, filled[4] = {};
  int start[4], target[4];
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
    // Distances from every free ant, with the other waiting ants in the way.
    int far[4], best = -1, who = -1;
    for (int j : upTo{4}) far[j] = 9999;
    int nearest[4] = {-1, -1, -1, -1};
    for (int i : upTo{4}) {
      if (planned[i]) continue;
      search(start[i] % S, start[i] / S, clear, nowhere);
      for (int j : upTo{4}) {
        if (filled[j] || !seen[target[j] / S][target[j] % S]) continue;
        int d = dist[target[j] / S][target[j] % S];
        if (d < far[j]) { far[j] = d; nearest[j] = i; }
      }
    }
    for (int j : upTo{4}) if (how == 1 && !far[j]) far[j] = 9999;
    for (int j : upTo{4}) if (!filled[j] && nearest[j] >= 0 && (best < 0 || far[j] > far[best])) best = j;
    if (!round && how > 1) { best = how - 2 & 3; nearest[best] = how - 2 >> 2; }
    if (best < 0) return failed();
    who = nearest[best];
    // Search in space and time. No tile may be used within one turn of another ant using it, because
    // an ant cannot enter a tile that was occupied when the turn began.
    auto clash = [&](int tile, int t) {
      for (int i : upTo{4}) {
        if (i == who) continue;
        if (!planned[i]) { if (start[i] == tile) return true; continue; }
        for (int k = t - 1; k <= t + 1; k++) if (dance.at[i][k < 0 ? 0 : k > most ? most : k] == tile) return true;
      }
      return false;
    };
    auto stays = [&](int t) {
      for (int k = t; k <= most; k++) if (clash(target[best], k)) return false;
      return true;
    };
    unsigned short *mine = dance.at[who];
    int end = -1, at = target[best];
    if (roam) {
      search(start[who] % S, start[who] / S, clear, nowhere);
      const int far = seen[at / S][at % S] ? dist[at / S][at % S] : most + 1;
      for (int late = 0; end < 0 && late + far <= most; late++) {
        end = late + far;
        for (int t = most, tile = at; t >= 0; t--) {  // from the place back to the start
          mine[t] = tile;
          if (clash(tile, t)) { end = -1; break; }
          if (t <= end && t > late) for (int k : upTo{4}) {
            int x = tile % S - DX[k], y = tile / S - DY[k];
            if (seen[y][x] && dist[y][x] == t - late - 1) { tile = y * S + x; break; }
          }
        }
      }
    } else {
      __builtin_memset(scratch.steps, 255, sizeof scratch.steps);
      static unsigned short now[FIELD * FIELD], next[FIELD * FIELD];
      int n = 1;
      now[0] = start[who]; scratch.steps[0][cell(start[who] % S, start[who] / S)] = 4;
      for (int t = 0; t <= STEPS && end < 0; t++) {
        int m = 0;
        for (int i = 0; i < n && end < 0; i++) {
          if (now[i] == target[best] && stays(t)) { end = t; break; }
          if (t == STEPS) continue;
          for (int k : upTo{5}) {
            int x = now[i] % S + (k < 4 ? DX[k] : 0), y = now[i] / S + (k < 4 ? DY[k] : 0);
            if (!open(x, y) || scratch.steps[t + 1][cell(x, y)] != 255 || clash(y * S + x, t + 1)) continue;
            scratch.steps[t + 1][cell(x, y)] = k; next[m++] = y * S + x;
          }
        }
        for (int i : upTo{m}) now[i] = next[i];
        n = m;
      }
      if (end < 0) return false;
      for (int t = STEPS; t > end; t--) mine[t] = at;
      for (int t = end; t >= 0; t--) {
        mine[t] = at;
        int k = scratch.steps[t][cell(at % S, at / S)];
        if (k < 4) at -= DY[k] * S + DX[k];
      }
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
inline int fillOrder(const Shape &s, int cx, int cy, const int (*slot)[2], int hx, int hy, int &fill) {
  int at[4], most = 0, alone = 0;
  bool open[4] = {};
  for (int i : upTo{4}) at[i] = (cy + slot[i][1]) * S + cx + slot[i][0];
  auto blocked = [&](int x, int y) {
    for (int i : upTo{4}) if (!open[i] && at[i] == y * S + x) return true;
    return solid[y][x] || s.has(x - cx, y - cy);
  };
  int tail = -1 - search(hx, hy, [&](int x, int y) { return !blocked(x, y); }, nowhere), head = tail;
  fill = 0;
  // Backwards: the last ant finds the other three places taken, the one before it two, and so on.
  for (int left = 3; left >= 0; left--) {
    int who = -1, far = 0;
    for (int i : upTo{4}) {
      if (open[i]) continue;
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
    if (!seen[at[who] / S][at[who] % S]) { seen[at[who] / S][at[who] % S] = true; dist[at[who] / S][at[who] % S] = far; order[tail++] = at[who]; }
    for (; head < tail; head++) for (int k : upTo{4}) {
      int x = order[head] % S + DX[k], y = order[head] / S + DY[k];
      if (!inside(x, y) || seen[y][x] || blocked(x, y)) continue;
      seen[y][x] = true; dist[y][x] = dist[y - DY[k]][x - DX[k]] + 1; order[tail++] = y * S + x;
    }
  }
  if (alone == 4) fill |= 256;
  return most;
}

// Moves the crate from (cx, cy) to one of the goals (corners), for a crew that comes from (hx, hy).
// Each leg is a group of places and a number of pushes.
inline bool planRoute(const Shape &s, int cx, int cy, const int (*goals)[2], int count, int hx, int hy, Route &out) {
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
  if (spots * 4 > PLAN_STATES) return false;
  int groups = PLAN_STATES / (spots * 4);
  if (groups > STANDS) groups = STANDS;
  const int per = groups * 4, n = spots * per;
  static unsigned short place[PLAN_STATES / 4];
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
    int size = 0, tiles = 0;
    search(cx, cy, fit, nowhere);
    each([&](int x, int y) { if (seen[y][x]) { dist[y][x] = tiles; place[tiles++] = y * S + x; } });
    for (int i : upTo{n}) { m.cost[i] = NEVER; m.back[i] = NEVER; m.where[i] = NEVER; }
    auto put = [&](int i, int v) { m.heap[i] = v; m.where[v] = i; };
    auto less = [&](int a, int c) { return m.cost[a] < m.cost[c] || (m.cost[a] == m.cost[c] && a < c); };
    auto relax = [&](int v, int c, int from) {
      if (c >= m.cost[v]) return;
      m.cost[v] = c; m.back[v] = from;
      int i = m.where[v] == NEVER ? size++ : m.where[v];
      for (; i && less(v, m.heap[(i - 1) / 2]); i = (i - 1) / 2) put(i, m.heap[(i - 1) / 2]);
      put(i, v);
    };
    for (int stand : upTo{per}) if (first[stand] < NEVER) relax(id(cx, cy, stand), first[stand], NEVER);
    int goal = -1;
    while (size) {
      int at = m.heap[0], last = m.heap[--size];
      if (size) {
        int i = 0;
        while (true) {
          int c = 2 * i + 1;
          if (c >= size) break;
          if (c + 1 < size && less(m.heap[c + 1], m.heap[c])) c++;
          if (!less(m.heap[c], last)) break;
          put(i, m.heap[c]); i = c;
        }
        put(i, last);
      }
      int stand = at % per, x = place[at / per] % S, y = place[at / per] / S;
      for (int i : upTo{count}) if (x == goals[i][0] && y == goals[i][1]) goal = at;
      if (goal >= 0) break;
      int side = stand / groups, d = pushDir(side), c = m.cost[at];
      if (c > 60000) return false;
      if (pushes(x, y, stand)) relax(id(x + DX[d], y + DY[d], stand), c + 2, at);
      // A leg without a push would leave nobody sure that all four have arrived: no side change at the
      // start or straight after another one.
      if (m.back[at] == NEVER || m.back[at] / per == at / per) continue;
      // Other places that can push from here. The ants stand beside the crate now, so a small search will do.
      int other[4 * STANDS], others = 0;
      for (int t : upTo{per}) {
        if (t == stand || !pushes(x, y, t)) continue;
        bool no = false;
        for (int i : upTo{banned}) no |= bans[i].state == at && bans[i].stand == t;
        if (!no) other[others++] = t;
      }
      if (!others) continue;
      static unsigned short queue[FIELD * FIELD];
      static unsigned char far[FIELD * FIELD];
      __builtin_memset(far, 255, sizeof far);
      int ox = x - PAD, oy = y - PAD, head = 0, tail = 0, w = s.w + 2 * PAD, h = s.h + 2 * PAD;
      const int *mine = s.slot[side][stand % groups][1];
      queue[tail++] = (mine[1] + PAD) * FIELD + mine[0] + PAD; far[queue[0]] = 0;
      while (head < tail) {
        int q = queue[head++], u = q % FIELD, v = q / FIELD;
        if (far[q] >= STEPS) break;               // too far to rehearse; and 255 means not reached
        for (int k : upTo{4}) {
          int a = u + DX[k], e = v + DY[k];
          if (a < 0 || e < 0 || a >= w || e >= h || far[e * FIELD + a] != 255 || !inside(ox + a, oy + e)) continue;
          if (solid[oy + e][ox + a] || s.has(a - PAD, e - PAD)) continue;
          far[e * FIELD + a] = far[q] + 1; queue[tail++] = e * FIELD + a;
        }
      }
      for (int i : upTo{others}) {
        int most = 0;
        for (int j : upTo{4}) {
          const int *q = s.slot[other[i] / groups][other[i] % groups][j];
          int f = far[(q[1] + PAD) * FIELD + q[0] + PAD];
          if (f > most) most = f;
        }
        if (most < 255) relax(at - stand + other[i], c + most + 5, at);
      }
    }
    if (goal < 0) return false;
    // Turn the chain of states into legs, last state first.
    static unsigned short chain[4096];
    int steps = 0;
    out.turns = m.cost[goal];
    for (int at = goal; at != NEVER; at = m.back[at]) { if (steps == 4096) return false; chain[steps++] = at; }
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
          bans[banned].state = chain[i + 1]; bans[banned++].stand = stand;
          good = false; break;
        }
      }
    }
    if (good) { out.approach = first[out.stand[0] / 4 * groups + out.stand[0] % 4]; fillOrder(s, cx, cy, s.group(out.stand[0]), hx, hy, out.fill); return true; }
  }
  return false;
}
