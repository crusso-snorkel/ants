// Sokoban: four ants and no others. They meet, wait for a sign of a fifth, and then all work out the same plan from the same map.
// The map keeps the crates where they stood when it was made; the legs tell where they are now.
#pragma once
#include "sokosearch.hpp"

constexpr int FIFTH = 1000;                       // turns together without a sign of a fifth ant. Longest error on a maze: 698

// Plans from here: the crates at nowX, nowY, one of the four at (hx, hy). All four get the same legs. What does not fit is planned later.
// last: the places at a crate where they stand. It becomes a leg without pushes, so that the way on from there is walked together.
inline bool planLegs(int hx, int hy, int last = -1) {
  int most = (CAPACITY - SOKO_BITS - 8 * me.size) / legBits(crates);
  wipe(goalTaken);
  if (most < 2 || !cutGoals(0)) return false;
  copy(startX, nowX); copy(startY, nowY);
  me.legs = last >= 0;
  soko.stand[0] = last; soko.len[0] = 0;
  int found = solve(hx, hy, most, false);
  if (found < 0) found = solve(hx, hy, most, true);
  if (found < 1 || me.legs < 1) return false;
  soko.job = PUSHING; soko.crates = crates;
  me.leg = me.pushed = me.begun = me.acks = me.sync = 0; me.last = me.T;
  if (last >= 0) return true;
  me.slot = me.id;                                // a place each: whoever finds a deeper one free moves on to it
  const int stand = soko.stand[0] & 15, c = soko.stand[0] >> 4;
  layObstacles(c);
  me.last += 2 * fillOrder(shapes[c], nowX[c], nowY[c], shapes[c].group(stand), hx, hy, me.fill);
  return true;
}

// Nothing is left to explore; seen[][] holds what I can walk to. It is the same for all who have finished, so the first open
// place of 3 x 3 in reading order is, too, whatever frame they use. Around its middle all four see each other.
inline Action meet() {
  int gx = 0, gy = 0, hx = me.x, hy = me.y, agree = me.roster == 15;
  each([&](int x, int y) {
    bool all = !gy;
    for (int i = 0; all && i < 9; i++) all = seen[y + i / 3][x + i % 3];
    if (all) { gx = x + 1; gy = y + 1; }
  });
  for (int i : upTo{nears}) {
    const State &o = near[i].s;
    if (o.phase != SOKO || o.frame != me.frame || o.hash != me.hash || o.roster != 15) continue;
    agree++;
    if (!o.id) { hx += near[i].u; hy += near[i].v; }  // all count from ant 0
    if (nearSoko[i].since > soko.since) soko.since = nearSoko[i].since;
  }
  if (agree != 4) soko.since = me.T;
  if (me.T - soko.since >= FIFTH) {
    bool known = tellApart();
    copy(nowX, homeX); copy(nowY, homeY);
    if (!known || !planLegs(hx, hy)) soko.job = REST;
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
  if (soko.job != PUSHING || !openMap() || !tellApart()) return wait();
  const bool next = me.pushed >= soko.len[me.leg];
  if (next) { me.pushed = 0; me.leg++; }
  // Where the crates are now follows from the legs behind us.
  copy(nowX, homeX); copy(nowY, homeY);
  int from[4][2] = {}, c = 0, stand = 0;
  for (int i = 0; i <= me.leg; i++) {
    if (i == me.leg) for (int j : upTo{4}) { auto &q = shapes[c].group(stand)[j]; from[j][0] = nowX[c] + q[0]; from[j][1] = nowY[c] + q[1]; }
    if (i == me.legs) break;
    c = soko.stand[i] >> 4; stand = soko.stand[i] & 15;
    const int d = pushDir(stand / 4), n = i < me.leg ? soko.len[i] : me.pushed;
    nowX[c] += n * DX[d]; nowY[c] += n * DY[d];
  }
  layCrateNow();
  if (me.leg == me.legs) {
    bool home = true;
    each([&](int x, int y) {
      auto &t = grid[y][x];
      t &= ~CRATE;
      if (crateNow[y][x]) { t |= CRATE; home = home && t & GOAL; }
    });
    if (home) return done();                      // all four know that the last push worked, so they say it together
    // The plan was cut. From here on the map shows the crates where they are now.
    if (!keepMap() || !planLegs(from[1][0], from[1][1], soko.stand[me.legs - 1])) soko.job = REST;
    return wait();
  }
  layObstacles(c);
  me.cx = nowX[c]; me.cy = nowY[c];
  for (auto &q : from) { q[0] -= me.cx; q[1] -= me.cy; }
  if (next && soko.stand[me.leg] != soko.stand[me.leg - 1]) me.begun = me.T;  // and they set off together
  Action out = asExpected() ? carry(shapes[c], stand, from, !me.leg && !me.pushed) : giveUp();
  if (me.abort) soko.job = REST;
  return out;
}
