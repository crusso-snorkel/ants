// Sokoban: four ants and no others. They meet, wait for a sign of a fifth, and then all work out the same plan from the same map.
// The map keeps the crates where they stood when it was made; the legs tell where they are now.
#pragma once
#include "packing.hpp"

constexpr int MOST_PLANS = 24;                    // in one attempt. Whoever needs more goes round in circles

// Is there anything unseen that the crew could walk up to from here, if no crate were in the way?
inline bool fog(int x, int y) { return search(x, y, floorAt, [](int x, int y) { return edge(grid, x, y); }) >= 0; }

// Plans from here, for four of whom one is at (hx, hy). All four get the same legs. What does not fit is planned later. If it is not
// clear yet what goes where, or there is no way as far as anyone can see, they look for more first.
inline bool planLegs(int hx, int hy) {
  const int all = (1 << crates) - 1;
  int fit = 0, bits = SOKO_BITS + 8 * me.size + 3 * !!me.rough;
  fillHoles();
  copy(startX, homeX); copy(startY, homeY);
  me.legs = lap = 0;
  int at = hy * S + hx;
  // How patient? Half as much after every fourth reset, for a board that cannot be solved must not take forever. Not sooner: with less
  // than a hard board needs, no later attempt could do what the first ones have not done.
  auto with = [&](int share) { budget = MOST_OPENED / share >> me.epoch / 4; return true; };
  if (bits + legBits(crates) > CAPACITY || ++soko.plans > MOST_PLANS) return false;
  // First a few crates at a time, for a while; then those together that are in each other's way; then all at once, if
  // they are not many; then a few again, for longer; and then a look for more.
  auto plan = [&] {
    group[0] = 1;
    if (!findHomes() || (with(32) && deliver(at, 0))) return me.legs > 0;
    wipe(group);
    return with(1) && solve(at, all, false) && (deliver(at, -1) || (crates < 6 && with(1) && solve(at, all, false)) || (with(2) && deliver(at, 0)));
  };
  if (!(plan() && me.legs) && !(fog(hx, hy) && with(1) && solve(at, all, true))) return false;
  for (; fit < me.legs && (bits += legBits(crates) + 28 * !!soko.own[fit]) <= CAPACITY;) fit++;
  me.legs = fit;
  if (!me.legs) return false;
  copy(nowX, homeX); copy(nowY, homeY);
  soko.job = PUSHING; soko.crates = crates;
  me.leg = me.pushed = me.begun = me.acks = me.sync = 0;
  me.slot = me.id;                                // a place each: whoever finds a deeper one free moves on to it
  const int stand = useLeg(0) & 15, c = soko.stand[0] >> 4;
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
// place of 3 x 3 is, too, whatever frame they use. Sokoban: in the order of facing(), or it would depend on how the board is shown. Around its middle all four see each other. If there is none, the
// one with the most tiles, at least four; there nobody stays in the middle, which can be the only way through.
inline Action meet() {
  const bool five = me.family == PIANO && me.roster == FIVE && bridge();
  if (five) {
    reach(me.x, me.y, freeFloor);
    if (on(seen, lodge)) { soko.job = REST; me.sync = 7; me.trail = 1; return wait(); }  // it takes part in every reset, and in nothing else
  }
  const bool pack = isPackCrew();
  int gx = 0, gy = 0, hx = me.x, hy = me.y, agree = pack || five || me.roster == 15, seenCrew = 1;
  int px = me.sx, py = me.sy, best = 3, bestD = 1 << 30;
  if (pack) {
    // Use the same pivot first when planning. Rotate each angle's four
    // bits separately, including reports that replace our entire estimate.
    int first = soko.first;
    for (int i : upTo{nears}) if (near[i].s.phase == SOKO && near[i].s.hash == me.hash && nearSoko[i].first < first) first = nearSoko[i].first;
    auto align = [&](State &s, Talk &t) {
      int d = t.first - first & 3, mask = (15 >> d) * 0x111111;
      s.wrong = (s.wrong & mask) << d | (s.wrong & ~mask) >> (4 - d);
      t.first = first;
    };
    align(me, soko);
    for (int i : upTo{nears}) if (near[i].s.phase == SOKO && near[i].s.hash == me.hash) align(near[i].s, nearSoko[i]);
    for (int i : upTo{nears}) if (near[i].s.phase == SOKO && nearSoko[i].job == REST && near[i].s.hash == me.hash) {  // they have given up without me
      me.wrong = near[i].s.wrong; soko.moved = nearSoko[i].moved; soko.strikes = nearSoko[i].strikes;
      return leaveIt();
    }
    for (int i : upTo{nears}) if (Talk &t = nearSoko[i]; near[i].s.phase == SOKO && !t.job && near[i].s.hash == me.hash) {  // the last one to notice knows most, if it goes with what is in sight; it may count on moves that never were
      State &o = near[i].s;
      if (t.moved == soko.moved && steps(o.noticed - me.noticed, 0) < 4) { me.wrong |= o.wrong; if (o.noticed > me.noticed) me.noticed = o.noticed; }
      else {
        const int wrong = me.wrong, moved = soko.moved, noticed = me.noticed;
        const bool mine = sift();
        me.noticed = o.noticed; me.wrong = o.wrong; soko.moved = t.moved;
        if (!sift() || (mine && (noticed > o.noticed || (noticed == o.noticed && moved >= t.moved)))) { me.wrong = wrong; soko.moved = moved; me.noticed = noticed; }
      }
      if (t.strikes > soko.strikes) soko.strikes = t.strikes;
    }
    sift();
    const int strikes = soko.strikes;
    soko.strikes |= 1;                            // with all the room that there may be, for some of them may stand there
    const bool good = loadPack(guess());
    soko.strikes = strikes;
    if (!good) return leaveIt();
    each([](int x, int y) { grid[y][x] &= ~CRATE; });
    px = pose[0] / ANGLES % S; py = pose[0] / ANGLES / S;
    for (int i : upTo{pieces}) tilesOf(i, pose[i], [](int t) { on(grid, t) |= CRATE; });
    reach(me.x, me.y, freeFloor);
  }
  // Two rough maps can differ a little until their ants meet, so there it is a place near the first crate, too.
  const bool byCrate = pack || me.rough;
  if (me.rough) each([&](int x, int y) { if (!gy && startCrate(x, y)) { px = x; py = gy = y; } });
  const int side = me.family == PIANO ? 0 : facing(0);
  each([&](int x, int y) {
    int n = 0;
    flip(x, y, side, S - 1);
    if ((byCrate || best < 9) && seen[y][x]) for (int i : upTo{9}) n += seen[y - 1 + i / 3][x - 1 + i % 3];
    if (byCrate) {
      int d = steps(x - px, y - py) + 6 * (9 - n);   // near, but not in a notch where they do not all fit in
      if (pack && (me.noticed == 1 || me.T > me.last + (soko.strikes ? 25 : 140)) && d < 14) d += 99;  // some may think that it lies otherwise and wait on another side of it, so then farther off, where that does not matter
      if (n >= 4 && (d < bestD || (d == bestD && n > best))) { best = n; bestD = d; gx = x; gy = y; }
    } else if (n > best) { best = n; gx = x; gy = y; }
  });
  for (int i : upTo{nears}) {
    State &o = near[i].s;
    if (five && (lodger(i) || !on(seen, (me.y + near[i].v) * S + me.x + near[i].u))) continue;
    if (pack) ; else if (o.noticed - 1u < me.noticed - 1u) { me.noticed = o.noticed; me.wrong = o.wrong; }  // Piano: the first who did, and 0 is nobody
    if (!pack && o.noticed == me.noticed) me.wrong |= o.wrong;  // in the same turn: what either of them has ruled out
    if (soko.crates && (nearSoko[i].job == REST || o.phase == LOST)) soko.job = REST;  // it knows that this attempt has failed
    if (o.phase != SOKO || nearSoko[i].job || o.frame != me.frame || o.hash != me.hash) continue;
    seenCrew++;
    if ((!pack && o.roster != me.roster) || (me.family == PIANO && o.act)) continue;  // Piano: whoever walks may be out of someone's sight now
    agree++; me.trail |= o.trail;                 // or some would wait longer than others
    if (!o.id) { hx += near[i].u; hy += near[i].v; }  // all count from ant 0
    if (nearSoko[i].since > soko.since) soko.since = nearSoko[i].since;
    if (nearSoko[i].plans > soko.plans) soko.plans = nearSoko[i].plans;
  }
  if (pack && (me.T - me.last > (soko.strikes && seenCrew < 4 && pose[0] % 6 == 0 ? 80 : 240) || (soko.strikes >= FED_UP && pose[0] % 6 == 0 && me.wrong && me.T - me.last > 9) || soko.strikes > 14)) return leaveIt();
  if (agree != 4 || (me.family == PIANO && walked) || (pack && !by(me.x, me.y, gx, gy, 4))) soko.since = me.T;
  if (me.T - soko.since >= (pack ? 6 : me.trail || me.epoch || me.family == PIANO ? 8 : FIFTH)) {  // over for good when a crate has moved, or after a reset: that took all the ants there are
    if (me.family == PIANO) {
      if (pack) openMap(), readMap();
      if (beginHaul()) return wait();
      if (pack) {
        if (!loadPack(guess()) || pose[0] % 6 == 0) return leaveIt();
        soko.strikes = soko.strikes < FED_UP ? FED_UP : soko.strikes + 1; me.wrong = 0; soko.since = me.T;  // nobody else can deal with it if it lies like that
        return wait();
      }
      soko.job = REST; me.last = me.T;            // some gate may hang at its other end, or stand wrong, or another order may do: once more from the start
      return wait();
    }
    if (allHome() && (soko.crates || !fog(hx, hy))) { soko.job = SOLVED; me.last = me.T; }
    // No board is solved at the start: then there is more behind a crate.
    else {
      // Every attempt looks at the board from another side, chosen by its shape: all searches go in reading order. So does another
      // plan in the same attempt, or it would be the same one again when they could not even get to their places.
      me.cx = hx; me.cy = hy;
      spin(soko.turn);
      reach(me.cx, me.cy, freeFloor);
      const int to = soko.turn = facing(me.epoch + 16 * soko.plans);
      spin(to % 7 > 4 ? 11 - to : to);            // the way back from it: only 5 and 6 are not their own
      me.errors = !keepMap();                     // then the next attempt begins with nothing
      // Nothing has moved, so when a search fails they can try again at once. Only after the third time do they ask for a reset.
      if (me.errors || ((!tellApart() || !planLegs(me.cx, me.cy)) && (soko.plans += 7) >= MOST_PLANS)) soko.job = REST;
    }
    return wait();
  }
  if (pack && seenCrew == 4 && by(me.x, me.y, gx, gy, 4)) return wait();
  // One of us may have a rough map and wait elsewhere, if there is that much to it. And the legs need room, too.
  if (mayBeRough() && (me.rough ? 8 * me.size > ROUGH_BITS && me.rough < 7 : me.size > 99 && seenCrew < 4 && me.T - me.last > 500)) { me.rough++; keepMap(); return wait(); }
  int seated = 0;                                 // the middle first, or three could shut the fourth out of it
  for (int i : upTo{nears}) if (!pack || near[i].s.phase == SOKO) seated += by(me.x + near[i].u, me.y + near[i].v, gx, gy, 1);
  const int r = seated == 3 ? 2 : pack ? 1 : antAt(gx, gy);  // and if they do, from here it sees them all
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

// Split the final walk into quadrants. GOAL now marks non-target floor
// still to inspect. Only actual observations remove marks.
inline Action inspect() {
  int left = 0;
  each([&](int x, int y) {
    auto &t = grid[y][x];
    if (!t) return;
    if (me.T == me.last + 1 && soko.first == (x >= me.box.x + me.box.w / 2) + 2 * (y >= me.box.y + me.box.h / 2)) t |= GOAL;
    if (inView(x, y)) {
      if (crateAt(x, y)) me.why = NO_ROUTE;
      t = FLOOR;
    }
    left |= t & GOAL;
  });
  if (!left && !me.why) { soko.job = SOLVED; me.last = me.T; return wait(); }
  const int at = search(me.x, me.y, floorAt, [](int x, int y) { return grid[y][x] & GOAL; });
  if (!me.why && at >= 0 && me.T - me.last < PULSE && keepMap(MINI_BITS)) return goTo(at % S, at / S, 2);
  me.why = NO_ROUTE;
  return leaveIt();
}

// After the first plan: the legs one after the other, exactly as planned.
inline Action warehouse() {
  if (isPackCrew() && me.wrong != INSPECTION && soko.job == SOLVED && me.T < me.last + 3)
    for (int i : upTo{nears}) if (near[i].s.phase == SOKO && near[i].s.hash == me.hash && nearSoko[i].job == MEET) {  // someone has seen that it is not
      soko.job = MEET; soko.crates = soko.plans = 0; soko.since = me.last = me.T; me.noticed = 1;
      return wait();
    }
  if (isPackCrew() && (soko.job == SOLVED || soko.job == REST)) {
    // The way back is on their map, as far as nothing has come to lie on it. After a while they look for another one.
    if (me.T - me.last < 240 && !by(me.x, me.y, me.sx, me.sy, 3) && openMap()) {
      if (me.wrong == INSPECTION) return goTo(me.sx, me.sy, 2);
      const bool laid = loadPack(guess());
      each([](int x, int y) { grid[y][x] &= ~CRATE; });
      if (laid) for (int i : upTo{pieces}) tilesOf(i, pose[i], [](int t) { on(grid, t) |= CRATE; });
      return goTo(me.sx, me.sy, 2);
    }
    if (me.wrong != INSPECTION) tell();
    unlay();
    me.trail = soko.job == SOLVED; me.noticed = 1 | soko.contact << 1; dropMap();
    me.frame &= 63; me.phase = DEPOT; ex = Extra{}; ex.role = HOME; ex.site = 1; ex.px = me.sx; ex.py = me.sy;
    me.sx = 0;                                    // the trip used sx for the depot; reset in our own frame
    ex.since = me.T;
    return wait();
  }
  // All four come to think so in the same turn. If one of them has seen something else, it is not true, and nobody waits any longer.
  if (me.family == PIANO && me.sync == 7) {       // the fifth ant is done when it sees that the others are
    for (int i : upTo{nears}) if (nearSoko[i].job == SOLVED) return done();
    return openMap() && bridge() ? towards(search(me.x, me.y, freeFloor, [](int x, int y) { return y * S + x == lodge; })) : wait();
  }
  if (soko.job == SOLVED) for (int i : upTo{nears}) if (nearSoko[i].job != SOLVED && !lodger(i)) soko.job = REST;
  if (soko.job == SOLVED) return done();
  if (me.family == PIANO) return haul();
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
    c = soko.stand[i] >> 4; stand = useLeg(i) & 15;
    const int d = pushDir(stand / 4), n = i < me.leg ? soko.len[i] : me.pushed;
    nowX[c] += n * DX[d]; nowY[c] += n * DY[d];
  }
  layCrateNow();
  tooLong = false;
  const bool known = asExpected();
  if (me.leg < me.legs) {
    fillHoles();                                  // only now: a wall in there that somebody sees need not be in the way
    layObstacles(c);
    me.cx = nowX[c]; me.cy = nowY[c];
    for (auto &q : from) { q[0] -= me.cx; q[1] -= me.cy; }
    if (next && (soko.stand[me.leg] != soko.stand[me.leg - 1] || soko.own[me.leg] != soko.own[me.leg - 1])) me.begun = me.T;  // and they set off together
    bool together = known;
    for (int i : upTo{nears}) together &= nearSoko[i].job == PUSHING;  // one has given up: so do all
    Action out = together ? carry(shapes[c], stand, from, !me.leg && !me.pushed) : giveUp();
    if (!me.abort) return out;
    for (auto &q : shapes[c].group(stand)) if (const int x = me.cx + q[0], y = me.cy + q[1]; !antAt(x, y) && (inView(x, y) || !(me.leg + me.pushed))) tooLong = false;  // before the first push, who does not see all four cannot tell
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
