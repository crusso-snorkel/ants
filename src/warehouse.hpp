// Sokoban: four ants and no others. They meet, wait for a sign of a fifth, and then all work out the same plan from the same map.
// The map keeps the crates where they stood when it was made; the legs tell where they are now.
#pragma once
#include "sokosearch.hpp"

constexpr int MOST_PLANS = 24;                    // in one attempt. Whoever needs more goes round in circles

// Is there anything unseen that the crew could walk up to from here, if no crate were in the way?
inline bool fog(int x, int y) { return search(x, y, floorAt, [](int x, int y) { return edge(grid, x, y); }) >= 0; }

// Plans from here, for four of whom one is at (hx, hy). All four get the same legs. What does not fit is planned later. If it is not
// clear yet what goes where, or there is no way as far as anyone can see, they look for more first.
inline bool planLegs(int hx, int hy) {
  const int most = (CAPACITY - SOKO_BITS - 8 * me.size) / legBits(crates), all = (1 << crates) - 1;
  copy(startX, homeX); copy(startY, homeY);
  wipe(group);
  me.legs = 0;
  int x = hx, y = hy;
  // How patient? Half as much after every second reset: a board that cannot be solved must not use up the time of all the others.
  auto with = [&](int share) { tries = 0; budget = MOST_OPENED / share >> me.epoch / 2; return true; };
  if (most < 1 || ++soko.plans > MOST_PLANS) return false;
  // First one crate after the other, which costs little; then in groups; then all at once; and then a look for more.
  auto plan = [&] {
    if (!findHomes() || !with(8)) return false;
    for (int c : upTo{crates}) group[c] = 1 << c;
    if (solveGroups(all, x, y)) return true;
    wipe(group);
    return with(1) && solve(x, y, all, false) && (solveGroups(all, x, y) || (group[0] != all && with(1) && solve(x, y, all, false)));
  };
  if (!(plan() && me.legs) && !(fog(hx, hy) && with(1) && solve(x, y, all, true))) return false;
  if (me.legs > most) me.legs = most;
  if (!me.legs) return false;
  copy(nowX, homeX); copy(nowY, homeY);
  soko.job = PUSHING; soko.crates = crates;
  me.leg = me.pushed = me.begun = me.acks = me.sync = 0;
  me.slot = me.id;                                // a place each: whoever finds a deeper one free moves on to it
  const int stand = soko.stand[0] & 15, c = soko.stand[0] >> 4;
  layObstacles(c);
  me.last = me.T + 2 * fillOrder(shapes[c], nowX[c], nowY[c], shapes[c].group(stand), hx, hy, me.fill);
  return true;
}

// Does every crate that anyone has seen cover goals, and every goal have its crate?
inline bool allHome() {
  int all = 0;                                    // 4: there are some. 1, 2: one is without the other
  each([&](int x, int y) { if (const int t = grid[y][x] / CRATE) all |= t ^ 7; });
  return all == 4;
}

// Nothing is left to explore; seen[][] holds what I can walk to. It is the same for all who have finished, so the first open
// place of 3 x 3 in reading order is, too, whatever frame they use. Around its middle all four see each other. If there is none, the
// one with the most tiles, at least four; there nobody stays in the middle, which can be the only way through.
inline Action meet() {
  int gx = 0, gy = 0, hx = me.x, hy = me.y, agree = me.roster == 15;
  int best = 3;
  each([&](int x, int y) {
    int n = 0;
    if (best < 9 && seen[y][x]) for (int i : upTo{9}) n += seen[y - 1 + i / 3][x - 1 + i % 3];
    if (n > best) { best = n; gx = x; gy = y; }
  });
  for (int i : upTo{nears}) {
    const State &o = near[i].s;
    if (soko.crates && (nearSoko[i].job == REST || o.phase == LOST)) soko.job = REST;  // it knows that this attempt has failed
    if (o.phase != SOKO || nearSoko[i].job || o.frame != me.frame || o.hash != me.hash || o.roster != 15) continue;
    agree++; me.trail |= o.trail;                 // or some would wait longer than others
    if (!o.id) { hx += near[i].u; hy += near[i].v; }  // all count from ant 0
    if (nearSoko[i].since > soko.since) soko.since = nearSoko[i].since;
    if (nearSoko[i].plans > soko.plans) soko.plans = nearSoko[i].plans;
  }
  if (agree != 4) soko.since = me.T;
  if (me.T - soko.since >= (me.trail || me.epoch ? 8 : FIFTH)) {  // over for good when a crate has moved, or after a reset: that took all the ants there are
    if (allHome() && (soko.crates || !fog(hx, hy))) { soko.job = SOLVED; me.last = me.T; }
    // No board is solved at the start: then there is more behind a crate.
    else if (!tellApart() || !planLegs(hx, hy)) soko.job = REST;
    return wait();
  }
  int seated = 0;                                 // the middle first, or three could shut the fourth out of it
  for (int i : upTo{nears}) seated += by(me.x + near[i].u, me.y + near[i].v, gx, gy, 1);
  const int r = seated == 3 ? 2 : antAt(gx, gy);  // and if they do, from here it sees them all
  auto close = [&](int x, int y) { return by(x, y, gx, gy, r); };
  if (!gy || (best > 8 && me.x == gx && me.y == gy)) return wait();
  if (close(me.x, me.y)) {                        // changes places until all are there, or one could stand in the only door for good
    const int k = roll(me.T * 4 + me.id) >> 30;
    return agree < 4 && by(me.x + DX[k], me.y + DY[k], gx, gy, 1) ? walk(k) : wait();
  }
  int at = search(me.x, me.y, [](int x, int y) { return freeFloor(x, y) && !crateAt(x, y) && !antAt(x, y); }, close);
  if (at < 0) at = search(me.x, me.y, freeFloor, close);
  return towards(at);
}

// After the first plan: the legs one after the other, exactly as planned.
inline Action warehouse() {
  // All four come to think so in the same turn. If one of them has seen something else, it is not true, and nobody waits any longer.
  if (soko.job == SOLVED) for (int i : upTo{nears}) if (nearSoko[i].job != SOLVED) soko.job = REST;
  if (soko.job == SOLVED) return done();
  if (soko.job == PUSHING && (!openMap() || !tellApart())) soko.job = REST;
  if (soko.job != PUSHING) return wait();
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
  tooLong = false;
  const bool known = asExpected();
  if (me.leg < me.legs) {
    layObstacles(c);
    me.cx = nowX[c]; me.cy = nowY[c];
    for (auto &q : from) { q[0] -= me.cx; q[1] -= me.cy; }
    if (next && soko.stand[me.leg] != soko.stand[me.leg - 1]) me.begun = me.T;  // and they set off together
    bool together = known;
    for (int i : upTo{nears}) together &= nearSoko[i].job == PUSHING;  // one has given up: so do all
    Action out = together ? carry(shapes[c], stand, from, !me.leg && !me.pushed) : giveUp();
    if (!me.abort) return out;
    for (auto &q : shapes[c].group(stand)) if (const int x = me.cx + q[0], y = me.cy + q[1]; !antAt(x, y)) tooLong = false;  // who does not see all four cannot tell
  }
  if (!me.leg && !me.pushed) soko.plans += 3;      // they did not even get to their places: soon time for another way
  // The plan is at its end. A new map shows the crates where they are now, and only what somebody has seen.
  readMap();
  for (int i : upTo{tooLong * shapes[c].n}) {     // all in their places, and the push fails: at a wall that nobody could see
    const int d = pushDir(stand / 4), x = nowX[c] + shapes[c].x[i] + DX[d], y = nowY[c] + shapes[c].y[i] + DY[d];
    if (!grid[y][x] && !crateNow[y][x]) grid[y][x] = WALL;
  }
  each([&](int x, int y) {
    auto &t = grid[y][x];
    t &= ~CRATE;
    if (t && crateNow[y][x]) t |= CRATE;
  });
  // The last push moved more or less than planned: some crate is not what it seemed. Only another attempt can tell.
  const bool wrong = me.leg == me.legs && !known;
  me.trail = 1; me.abort = 0; soko.since = me.last = me.T;
  // All four know that the last push worked, so they are done together. But first they explore what has come into reach, meet, and
  // plan again if there is anything to do.
  soko.job = !keepMap() || wrong ? REST : allHome() && search(me.x, me.y, freeFloor, [](int x, int y) { return edge(grid, x, y); }) < 0 ? SOLVED : MEET;
  return wait();
}
