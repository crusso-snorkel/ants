// Sokoban: four ants and no others. They meet, wait for a sign of a fifth, and then all work out the same plan from the same map.
// The map keeps the crate where it stood at the start; where it is now goes with the plan.
#pragma once
#include "packs.hpp"

constexpr int FIFTH = 1000;                       // turns together without a sign of a fifth ant. Longest error on a maze: 698

// Plans from here: the crate at (me.cx, me.cy), the four at from. All four get the same legs. What does not fit is planned later.
// last: the places at the crate where they stand. It becomes a leg without pushes, so that the way on from there is walked together.
inline bool planLegs(const int (*from)[2], int last = -1) {
  const int more = last >= 0;
  int who[4], most = (CAPACITY - SOKO_BITS - 8 * me.size) / LEG_BITS;
  if (crates != 1 || most < 2 || !findGoals(me.box)) return false;
  if (!planRoute(shapes[0], me.cx, me.cy, goals[0], goalCount[0], from[1][0], from[1][1], route, MOST_LEGS - 1) || !route.legs) return false;
  soko.role = PUSHING;
  me.legs = route.legs + more < most ? route.legs + more : most; me.fill = route.fill; me.last = me.T + 2 * route.approach;
  me.leg = me.pushed = me.begun = me.acks = me.sync = 0;
  soko.stand[0] = last; soko.len[0] = 0;
  for (int i = more; i < me.legs; i++) { soko.stand[i] = route.stand[i - more]; soko.len[i] = route.len[i - more]; }
  if (more) return true;
  assignSlots(shapes[0], me.cx, me.cy, route.stand[0], from, who);
  for (int i : upTo{4}) if (from[who[i]][0] == me.x && from[who[i]][1] == me.y) me.slot = i;
  return true;
}

// Nothing is left to explore; seen[][] holds what I can walk to. It is the same for all who have finished, so the first open
// place of 3 x 3 in reading order is, too, whatever frame they use. Around its middle all four see each other.
inline Action meet() {
  int gx = 0, gy = 0, from[4][2], agree = me.roster == 15;
  each([&](int x, int y) {
    bool all = !gy;
    for (int i = 0; all && i < 9; i++) all = seen[y + i / 3][x + i % 3];
    if (all) { gx = x + 1; gy = y + 1; }
  });
  from[me.id & 3][0] = me.x; from[me.id & 3][1] = me.y;
  for (int i : upTo{nears}) {
    const State &o = near[i].s;
    if (o.phase != SOKO || o.frame != me.frame || o.hash != me.hash || o.roster != 15) continue;
    agree++;
    from[o.id & 3][0] = me.x + near[i].u; from[o.id & 3][1] = me.y + near[i].v;
    if (nearSoko[i].since > soko.since) soko.since = nearSoko[i].since;
  }
  if (agree != 4) soko.since = me.T;
  if (me.T - soko.since >= FIFTH) {
    bool known = findCrates(me.box);
    me.cx = homeX[0]; me.cy = homeY[0];
    layObstacles(0);
    if (!known || !planLegs(from)) soko.role = REST;
    return wait();
  }
  const bool taken = antAt(gx, gy);               // the middle first, or three could shut the fourth out of it
  auto close = [&](int x, int y) { return steps(x - gx, y - gy) <= taken; };
  if (!gy || close(me.x, me.y)) return wait();
  int at = search(me.x, me.y, [](int x, int y) { return freeFloor(x, y) && !crateAt(x, y) && !antAt(x, y); }, close);
  if (at < 0) at = search(me.x, me.y, freeFloor, close);
  return towards(at);
}

// After the first plan: the legs one after the other, exactly as planned.
inline Action warehouse() {
  if (soko.role == HOMED) return done();
  if (soko.role != PUSHING || !openMap() || !findCrates(me.box)) return wait();
  const Shape &s = shapes[0];
  layObstacles(0);
  auto group = [&](int leg) { return s.slot[soko.stand[leg] / 4][soko.stand[leg] % 4]; };
  if (me.pushed >= soko.len[me.leg]) {
    me.pushed = 0;
    if (++me.leg < me.legs) {
      if (soko.stand[me.leg] != soko.stand[me.leg - 1]) {
        me.begun = me.T;                          // all four know that this push worked, so they set off together
        if (rehearse(s, me.cx, me.cy, group(me.leg - 1), group(me.leg), true)) me.last = me.T + dance.length;
      }
    } else {
      int from[4][2];
      bool home = true;
      for (int i : upTo{s.n}) home = home && grid[me.cy + s.y[i]][me.cx + s.x[i]] & GOAL;
      if (home) { soko.role = HOMED; return done(); }  // and here they say it together
      for (int i : upTo{4}) { from[i][0] = me.cx + group(me.leg - 1)[i][0]; from[i][1] = me.cy + group(me.leg - 1)[i][1]; }
      if (!planLegs(from, soko.stand[me.leg - 1])) soko.role = REST;
      return wait();
    }
  }
  nowX[0] = me.cx; nowY[0] = me.cy;
  layCrateNow();
  Action out = asExpected() ? carry(s, soko.stand[me.leg], me.leg ? soko.stand[me.leg - 1] : 0, !me.leg && !me.pushed) : giveUp();
  if (me.abort) soko.role = REST;
  return out;
}
