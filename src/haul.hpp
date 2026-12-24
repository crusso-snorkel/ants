// Piano Movers: four ants and one free piece. They meet like in Sokoban, and then all work out the same way for the piece, the same
// places to stand and the same walks. A slide is counted by the paint, see pushCycle(). A turn moves no ant, so it happens in a turn
// that all four know, and the next one shows whether everything in sight is as it should be.
#pragma once
#include "piano.hpp"
#include "crew.hpp"

constexpr int NONE_BEST = 99999, IDEAS = 16, HALF = 1 << 15, HAUL_BITS = 520, LEG_BITS = legBits(1);  // the most that anything but legs and map can need
static int from[4], to[4];                        // tiles: where the four stand by slot; the places for the next move
static int banned[64], bans;                      // moves that they could not get ready for

// The best places for move m, into to[], and in me.fill which way they push. The last search says where the ants can go, and how far that is. Two for a turn, clear of all
// that it runs over. all: also the places for the other two, or for four that look.
inline int takePlaces(int pose, int m, bool all) {
  int best = m == LOOK ? 0 : NONE_BEST, n, pick[4], tile[MOST_AREA];
  const bool slides = m < TURN, turns = !slides && m < LOOK;
  const int need = slides ? 4 : 2, at = pose / ANGLES;
  const Mask &over = pathOf(pose, m), &now = maskOf(pose);  // first, for it may need ran, too
  wipe(ran);
  for (int i : upTo{turns ? over.n : 0}) on(ran, at + over.at[i]) = true;
  for (int d : upTo{4}) {
    if (!turns && d != m) continue;
    n = 0;
    for (int i : upTo{now.n}) {
      const int q = at + now.at[i] - stepTo(d);
      // Not in a gap that the piece would run over.
      if (on(crateNow, q) || !on(seen, q) || on(ran, q) || (slides && on(crateNow, q - stepTo(d)))) continue;
      tile[n++] = q;
    }
    auto take = [&](auto &self, int left, int next, int lever, int cost) -> void {
      if (cost >= best) return;
      if (left) {
        for (int i = next; i < n; i++) { pick[left - 1] = tile[i]; self(self, left - 1, i + 1, lever + leverOf(at, tile[i], d), cost + on(dist, tile[i])); }
        return;
      }
      if (spinOf(lever, need) != spinFor(m)) return;
      // As far from the limit as can be, in case that the pivot is one tile off.
      const int size = lever < 0 ? -lever : lever;
      cost += slides ? 2 * size : size < 5 ? 8 : 0;
      if (cost < best) { best = cost; me.fill = d; for (int i : upTo{need}) to[i] = pick[i]; }
    };
    take(take, need, 0, 0, 0);
  }
  if (!all || best == NONE_BEST || slides) return best;
  // The rest: near, out of the way, and if neither pusher sees a tile that changes, then the third one does.
  wipe(news);
  for (int i : upTo{now.n}) on(news, at + now.at[i]) = true;
  if (turns) { auto &next = maskOf(turned(pose, m)); for (int i : upTo{next.n}) on(news, at + next.at[i]) ^= true; }
  auto sees = [&](int q, bool clear) {
    int all = 0;
    for (int i : upTo{25}) { bool &t = news[q / S - 2 + i / 5][q % S - 2 + i % 5]; all += t; if (clear) t = false; }
    return all;
  };
  bool look = !turns || !(sees(to[0], false) + sees(to[1], false));
  for (int i = turns ? 2 : 0; i < 4; i++) {
    int most = -NONE_BEST;
    each([&](int x, int y) {
      const int q = y * S + x;
      if (!seen[y][x] || ran[y][x]) return;
      for (int j : upTo{i}) if (to[j] == q) return;
      if (const int v = (look ? 32 * sees(q, false) : 0) - dist[y][x]; v > most) { most = v; to[i] = q; }
    });
    if (most == -NONE_BEST) return NONE_BEST;
    if (look) sees(to[i], true);
    look = !turns;
  }
  return best;
}
// The walk of all four from from[] to to[], past the piece that is laid down.
inline bool rehearseWalk() {
  static Shape none;                              // the piece is on solid already
  int a[4][2] = {}, b[4][2] = {};
  for (int i : upTo{4}) { a[i][0] = from[i]; b[i][0] = to[i]; }  // whole tiles in place of x
  return rehearse(none, 0, 0, a, b, true);
}
inline bool notSolid(int x, int y) { return !solid[y][x]; }
inline bool getReady(int pose, int m) {
  reach(from[0] % S, from[0] / S, notSolid);
  for (int q : from) { if (!on(seen, q)) return false; on(dist, q) = 0; }  // who is there already need not walk
  return takePlaces(pose, m, true) < NONE_BEST && rehearseWalk();
}

// ---- The way of the piece ----
struct Step { int from, next, pose, m, cost, crew; };
// The cheapest moves from this pose to the goal, into chain[]; how many, or -1. The same pose counts again if the ants are in another room.
inline int findWay(int pose, int crew) {
  heap = added; heapSize = addedSize; heapUsed = 0;
  constexpr int POSES = S * S * ANGLES;
  if (!need(4 * QUEUES + 4 * POSES, true)) return -1;
  int *queue = (int *)heap, states = 0, waiting = 0, low = 0, found = 0, steps = 0;
  auto rooms = (unsigned short(*)[2])(queue + QUEUES);
  Step *node = (Step *)(rooms + POSES) - 1;
  __builtin_memset(heap, 0, 4 * QUEUES + 4 * POSES);
  auto put = [&](int from, int pose, int m, int cost, int crew) {
    int left = NONE_BEST;
    for (int i : upTo{ends}) {
      const int a = (pose + ANGLES - endPose[i] % ANGLES) % ANGLES, t = pose / ANGLES, u = endPose[i] / ANGLES, h = 2 * ::steps(t % S - u % S, t / S - u / S) + 6 * (a > 12 ? ANGLES - a : a);
      if (h < left) left = h;
    }
    left += cost;
    if (!need(sizeof(Step), true)) return;
    int &first = queue[left % QUEUES];
    node[++states] = {from, first, pose, m, cost, crew};
    first = states; waiting++;
    if (left < low) low = left;
  };
  put(0, pose, LOOK, 0, crew);
  while (waiting && !found) {
    while (!queue[low % QUEUES]) low++;
    const int i = queue[low % QUEUES];
    const Step n = node[i];
    queue[low % QUEUES] = n.next; waiting--;
    auto &room = rooms[n.pose];
    if (room[1]) continue;
    lay(n.pose, true);
    int area = S * S;
    for (int k : upTo{reach(n.crew % S, n.crew / S, notSolid)}) if (order[k] < area) area = order[k];
    if (room[0] != area) {
      room[!!room[0]] = area;
      for (int k : upTo{ends}) if (n.pose == endPose[k]) found = i;
      for (int m : upTo{6}) {
        bool no = false;
        for (int k : upTo{bans}) no |= banned[k] == n.pose * 6 + m;
        if (no || !canMove(n.pose, m, fixed)) continue;
        int cost = n.cost + 2, crew = n.crew;
        if (m != n.m || m >= TURN) {
          const int walk = takePlaces(n.pose, m, false);
          if (walk == NONE_BEST) continue;
          cost += 3 + walk / 2; crew = to[0];
        }
        put(i, afterMove(n.pose, m), m, cost, crew + stepTo(m));
      }
    }
    lay(n.pose, false);
  }
  for (int i = found; i; i = node[i].from) if (steps++ == MOST_CHAIN) return -1;
  for (int i = found, k = steps - 1; k > 0; i = node[i].from) chain[--k] = node[i].m;
  return steps - 1;
}
// Plans from this pose, with the ants at from[], which stays. All four get the same legs. What does not fit is planned later. A leg
// is a move and how many times.
inline bool planHaul(int pose) {
  int start[4];
  copy(start, from);
  for (bans = 0; bans < 64;) {
    setDown(pose);
    lay(pose, false);
    int steps = findWay(pose, from[0]);
    const int fit = (CAPACITY - HAUL_BITS - 8 * me.size) / LEG_BITS;
    int p = pose;
    me.legs = me.leg = me.pushed = 0;
    if (steps < 0) return false;
    if (!steps) chain[steps++] = LOOK;
    for (int k : upTo{steps}) {
      const int m = chain[k];
      if (!k || m != chain[k - 1] || soko.len[me.legs - 1] == 63) {
        if (me.legs >= fit) break;
        soko.stand[me.legs] = m << 2; soko.len[me.legs++] = 0;
      }
      unsigned char &n = soko.len[me.legs - 1];
      setDown(p);
      if ((m >= TURN || !n) && !getReady(p, m)) { banned[bans++] = p * 6 + m; me.legs = 0; break; }  // on a slide they stay as they are
      p = afterMove(p, m); n++;
      for (int i : upTo{4}) from[i] = to[i] += stepTo(m);
    }
    copy(from, start);
    setDown(pose);
    if (me.legs || fit < 1) return me.legs;
  }
  return false;
}
// Sets the ants off to the places for the leg at hand. They are kept as seen from the pivot, so they go with the piece.
inline bool setOff(int pose, int when) {
  if (!getReady(pose, soko.stand[me.leg] >> 2)) return false;
  for (int i : upTo{4}) { soko.place[i] = from[i] - pose / ANGLES + HALF; soko.place[4 + i] = to[i] - pose / ANGLES + HALF; }
  me.begun = when; me.last = when + dance.length;
  return true;
}

// One free piece, all of it and its goal in sight?
inline bool isPiece() { return know(0) || know(1) || know(2) || know(3); }
// All four see each other, and have the same map. False: nothing to be done with this board.
inline bool beginHaul() {
  from[me.id] = me.y * S + me.x;
  for (int i : upTo{nears}) from[near[i].s.id & 3] = (me.y + near[i].v) * S + me.x + near[i].u;
  me.noticed = 0;
  for (int i : upTo{IDEAS}) {
    const int idea = (i + me.epoch) % IDEAS;      // the next one first after each reset, but none that has been wrong
    if (me.wrong >> idea & 1 || !know(idea) || !planHaul(startPose)) continue;
    me.cx = startPose / ANGLES % S; me.cy = startPose / ANGLES / S; me.slot = me.id; me.trail = 1;
    soko.how = idea; soko.angle = startPose % ANGLES; soko.job = PUSHING; soko.crates = 1;
    return setOff(startPose, me.T + 1);
  }
  if (!me.wrong) return false;
  me.wrong = 0;                                   // the right one was among them
  return beginHaul();
}
// Something is not as planned: a reset, and then another idea. Those that do not go with what is in sight are out, too, if there is one
// that does. Whoever notices last may count on moves that never were, so the word of the first one holds; see meet().
inline Action failHaul() {
  const int by = me.cy * S + me.cx - startPose / ANGLES, turns = soko.angle - startPose % ANGLES + ANGLES, mine = 1 << soko.how;
  int wrong = mine, right = 0;
  for (int i : upTo{IDEAS}) if (know(i)) {
    setDown((startPose / ANGLES + by) * ANGLES + (startPose + turns) % ANGLES);
    (asExpected() ? right : wrong) |= 1 << i;
  }
  me.wrong |= right & ~mine ? wrong : mine;
  me.noticed = me.T;
  soko.job = REST; me.last = me.T;
  return wait();
}
inline Action haul() {
  if (soko.job == PUSHING) for (int i : upTo{nears}) if (nearSoko[i].job == REST) soko.job = REST;
  if (soko.job != PUSHING || !openMap() || !know(soko.how)) return wait();
  const int at = me.cy * S + me.cx, here = me.y * S + me.x, m = soko.stand[me.leg] >> 2, len = soko.len[me.leg];
  for (int i : upTo{4}) { from[i] = at + soko.place[i] - HALF; to[i] = at + soko.place[4 + i] - HALF; }
  int pose = at * ANGLES + soko.angle;
  setDown(pose);
  bool next = !me.begun && me.pushed >= len;
  if (me.begun) {
    if (!rehearseWalk()) return failHaul();
    if (me.T > me.last) {                         // the piece was turned in the last turn
      pose = turned(pose, m);
      soko.angle = pose % ANGLES; me.pushed++;
      setDown(pose);
      me.slot = dance.to[me.slot];
      next = true;
    }
  }
  if (!asExpected() || me.T > me.last + STUCK) return failHaul();
  if (next) {
    copy(from, to);
    if (me.pushed >= len) { me.pushed = 0; me.leg++; }
    if ((me.leg == me.legs && !planHaul(pose)) || !setOff(pose, me.T)) return failHaul();
  }
  const int now = soko.stand[me.leg] >> 2;
  if (me.begun) {
    const unsigned short *path = dance.at[me.slot] + (me.T - me.begun);
    if (*path != here) return failHaul();
    if (me.T < me.last) {
      for (int k : upTo{4}) if (here + stepTo(k) == path[1]) return walk(k);
      return wait();
    }
    if (now == LOOK) { soko.job = SOLVED; return wait(); }
    const int place = dance.to[me.slot];
    if (now >= TURN) return place < 2 ? move("NESW"[me.fill]) : wait();
    me.slot = place; me.begun = 0;
  }
  return here == to[me.slot] ? pushCycle(now + 2 & 3) : failHaul();
}
