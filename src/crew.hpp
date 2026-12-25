// After departure: the four pushers, and the ants that wait for them.
#pragma once
#include "gather.hpp"

constexpr int LEAD = 16;   // turns that the crew has to itself before the others leave
constexpr int STUCK = 64;  // turns without a successful push before a pusher gives up

// Odd turns: make the paint underfoot differ from the paint under the crate tile ahead.
// Even turns: push. Then the paint underfoot tells whether the push worked. No other signal is needed:
// a crate moves only if all four push, so all four count the same pushes.
inline Action pushCycle(int side) {
  int k = pushDir(side), ahead = sense(DX[k], DY[k]).paint;
  if (me.T & 1) return foot == ahead ? paint(ahead == 1 ? 2 : 1) : wait();
  if (foot == ahead) return wait();
  me.act = PUSH; me.dir = k; me.foot = foot + 1;
  return move("NESW"[k]);
}

inline void layCrateNow() {
  wipe(crateNow);
  for (int i : upTo{crates}) stamp(crateNow, i, nowX[i], nowY[i], true);
}
// Where every crate stands now, and what the pushers have to walk around.
inline void layCrates() {
  const Plan &p = me.plan;
  for (int c : upTo{crates}) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
  for (int i : upTo{me.turn}) { nowX[p.crate[i]] = me.box.atX(p.goal[i]); nowY[p.crate[i]] = me.box.atY(p.goal[i]); }
  int c = me.turn < p.crates ? p.crate[me.turn] : -1;
  if (c >= 0 && me.legs) { nowX[c] = me.cx; nowY[c] = me.cy; }
  layCrateNow();
  layObstacles(c);
  layParked(me.box, p);
}

// Starts on the next crate. Every pusher computes the same route and the same places.
inline bool beginCrate() {
  const Plan &p = me.plan;
  int hx = me.box.atX(p.home), hy = me.box.atY(p.home), from[4][2];
  if (me.turn) {                                  // from the last places at the crate before this one
    int c = p.crate[me.turn - 1], stand = me.stand[me.legs - 1], x = me.box.atX(p.goal[me.turn - 1]), y = me.box.atY(p.goal[me.turn - 1]);
    for (int i : upTo{4}) { from[i][0] = x + shapes[c].group(stand)[i][0]; from[i][1] = y + shapes[c].group(stand)[i][1]; }
    hx = from[1][0]; hy = from[1][1];
  }
  if (!planStep(me.box, p, me.turn, hx, hy) || !route.legs) return false;
  int c = p.crate[me.turn];
  if (me.turn) {
    int who[4] = {0, 1, 2, 3}, was = me.slot;
    assignSlots(shapes[c], nowX[c], nowY[c], route.stand[0], from, who);
    for (int i : upTo{4}) if (who[i] == was) me.slot = i;
  }
  me.cx = nowX[c]; me.cy = nowY[c]; me.leg = me.pushed = me.begun = me.acks = me.sync = 0; me.legs = route.legs; me.fill = route.fill;
  for (int i : upTo{route.legs}) { me.stand[i] = route.stand[i]; me.len[i] = route.len[i]; }
  me.last = me.T + 2 * route.approach;
  return true;
}

inline int crewOf(const Plan &p) { int all = 0; for (int c : p.crew) all |= 1 << c; return all; }
inline Action giveUp() { me.abort = 1; return wait(); }

inline Action offMap(int x, int y, int close = 0);
// The four leave a meeting together: whoever left at once would take the new pack out of sight of the last one.
inline bool waitsForCrew() {
  const int all = crewOf(me.plan);
  for (int i : upTo{nears}) {
    const State &o = near[i].s;
    if (o.phase == CREW && o.epoch == me.epoch && o.plan.hash == me.plan.hash) { me.acks |= o.acks; if (o.plan.go > me.plan.go) me.plan.go = o.plan.go; }
  }
  if ((me.acks & all) == all && !me.plan.go) me.plan.go = me.T + 6;  // time for the word to reach all four
  return !me.plan.go || me.T < me.plan.go;
}
// Everything in sight must be as expected. All four check this every turn. Only a crew with the whole map knows every tile, and movers of a piece.
inline bool asExpected() {
  for (int v : upTo{5}) for (int u : upTo{5}) {
    int x = me.x + u - 2, y = me.y + v - 2;
    if (((view[v][u] == Object::BlockA) != crateNow[y][x] && (me.phase + me.plan.pack == CREW || me.family == PIANO || floorAt(x, y))) || (view[v][u] == Object::Wall && floorAt(x, y))) return false;
  }
  return true;
}
// The leg at hand: the way to its places, then the pushes. first: each still finds its own way there, and any place will do.
// Otherwise they come together, from where the last leg has left them: from, counted from the crate. Both families do it like this.
inline Action carry(const Shape &s, int stand, const int (*from)[2], bool first) {
  const Plan &p = me.plan;
  // Before the first push there may be a crowd: the last pusher has to get past everybody who parks.
  // tooLong: all this time at the crate, and it has not moved.
  tooLong = me.T > me.last + (first ? 4 * STUCK : STUCK);
  if (me.errors || tooLong) return giveUp();
  if (me.begun) {
    // All four know the turn in which the last push worked, so they all start the same rehearsed walk.
    if (!rehearse(s, me.cx, me.cy, from, s.group(stand), me.phase == SOKO)) return giveUp();
    if (me.phase == SOKO) me.last = me.begun + dance.length;  // patience begins after the walk
    const unsigned short *path = dance.at[me.slot];
    int step = me.T - me.begun, here = me.y * S + me.x;
    if (step > dance.most) step = dance.most;
    while (step >= 0 && path[step] != here) step--;
    if (step < 0) return giveUp();
    if (step < dance.arrive[me.slot]) {
      int next = path[step + 1];
      for (int k : upTo{4}) if (here + DY[k] * S + DX[k] == next) return walk(k);
      return wait();
    }
    me.slot = dance.to[me.slot]; me.begun = 0;
  }
  const int(*slot)[2] = s.group(stand);
  auto on = [&](int i) { return me.x == me.cx + slot[i][0] && me.y == me.cy + slot[i][1]; };
  auto takenBy = [&](int i) { return antAt(me.cx + slot[i][0], me.cy + slot[i][1]) && !on(i); };
  if (!first) return on(me.slot) ? pushCycle(stand / 4) : giveUp();
  // Before the first push. Ants are interchangeable, so whoever comes first goes as deep as it can.
  auto parkedAt = [&](int x, int y) { for (int i : upTo{p.parks}) if (x == parkX(i) && y == parkY(i)) return true; return false; };
  auto open = [&](int x, int y) { return floorAt(x, y) && !crateNow[y][x] && !antAt(x, y); };
  int here = -1;
  for (int i : upTo{4}) if (on(i)) here = i;
  if (here >= 0) me.slot = here;
  // Some place may be free where the last ant cannot see or reach it. After a while everyone seated moves
  // on to the deepest free place, and the last ant makes for the place that is easiest to reach.
  bool slow = me.T > me.last;
  if (slow && here < 0 && me.T == me.last + 1) me.slot = me.fill >> 6 & 3;
  // Sokoban, much later, if any order would have done: the other way, for the last one may be at the other end.
  const bool other = me.phase == SOKO && me.T > me.last + 128 && me.fill >> 8;
  for (int r = 0; r < 4 && (slow || !(me.fill >> 8)); r++) {
    int i = me.fill >> 2 * (other ? 3 - r : r) & 3, x = me.cx + slot[i][0], y = me.cy + slot[i][1];
    if (i == here) break;
    if (here < 0 || !inView(x, y) || takenBy(i)) continue;
    if (int at = search(me.x, me.y, open, [&](int a, int b) { return a == x && b == y; }); at >= 0 && dist[y][x] < 5) {
      me.slot = i;                                // on a ragged side the way leads past places that are none
      return towards(at);
    }
  }
  if (here >= 0) return pushCycle(stand / 4);
  // If my place is taken, the last one to be filled is still free, or will be once its ant moves in.
  // Remember which places are taken, also when they are out of sight, and count one that I cannot get nearer to as taken.
  for (int i : upTo{4}) if (inView(me.cx + slot[i][0], me.cy + slot[i][1])) me.acks = takenBy(i) ? me.acks | 1 << i : me.acks & ~(1 << i);
  // The clock is for one that walks in circles around the others.
  if (slow && (++me.sync == 7 || (me.T - me.last) % (me.phase == SOKO ? 128 : 32) == 0)) { me.acks |= 1 << me.slot; me.sync = 0; }
  if ((me.acks & 15) == 15) me.acks = 0;
  if (me.acks >> me.slot & 1) for (int r = 3; r >= 0; r--) {
    int i = me.fill >> (2 * r) & 3;
    if (!(me.acks >> i & 1)) { me.slot = i; break; }
  }
  int gx = me.cx + slot[me.slot][0], gy = me.cy + slot[me.slot][1];
  return walkTo(gx, gy, [](int x, int y) { return crateNow[y][x]; }, [&](int x, int y) {
    for (int i : upTo{4}) if (x == me.cx + slot[i][0] && y == me.cy + slot[i][1]) return true;
    return parkedAt(x, y);
  }, true);
}
inline Action crew() {
  const Plan &p = me.plan;
  if (me.abort) return wait();
  if (!findCrates(me.box)) return giveUp();
  if (p.pack > 1 && !me.turn && !me.legs && waitsForCrew()) return me.T > me.last + 500 ? giveUp() : toPack();  // never on without the last one. Close together, or one may not see the others
  if (me.turn < p.crates && !me.legs && !beginCrate()) return giveUp();
  while (me.turn < p.crates && me.pushed >= me.len[me.leg]) {
    me.pushed = 0;
    if (++me.leg < me.legs) { if (me.stand[me.leg] != me.stand[me.leg - 1]) me.begun = me.T; continue; }
    if (++me.turn < p.crates && !beginCrate()) return giveUp();
    if (me.turn == p.crates) me.last = me.T;
  }
  layCrates();
  if (p.pack && !floorAt(me.x, me.y)) return me.T > me.last + 500 ? giveUp() : toPack(0);
  if (!asExpected()) return giveUp();
  for (int i : upTo{nears}) if (near[i].s.phase == CREW && near[i].s.epoch == me.epoch && near[i].s.abort) return giveUp();
#ifdef TEST_ABORT
  if (me.T == TEST_ABORT && me.id == p.crew[0]) return giveUp();
#endif
#ifdef TEST_GIVEUP                                 // so many turns after leaving, in the first attempt
  if (!me.epoch && p.pack < 2 && me.T == p.go + TEST_GIVEUP && me.id == p.crew[0]) return giveUp();
#endif
#ifdef TEST_PACK                                   // on the first crate of this pack, in the first attempt
  if (!me.epoch && p.pack == TEST_PACK && me.pushed == 3 && me.id == p.crew[0]) return giveUp();
#endif
  if (me.turn == p.crates && p.pack < p.packs) return nextPack();
  if (me.turn == p.crates) {
    // done() needs everyone. If someone never agrees, a reset gives them another chance.
    if (me.T > me.last + 600) return giveUp();
    for (int v : upTo{5}) for (int u : upTo{5}) if (view[v][u] == Object::BlockA && ground[v][u] != Tile::Target) return giveUp();
    return done();
  }
  const Shape &s = shapes[p.crate[me.turn]];
  const int before = me.leg ? me.stand[me.leg - 1] : 0;
  return carry(s, me.stand[me.leg], s.group(before), !me.leg && !me.pushed);
}

// The others leave the route and then agree to everything: done() alone does nothing. They are
// interchangeable too. Parking places are numbered outwards, so in a narrow lane the higher ones lie deeper:
// a parked ant moves on to a higher place if someone still looks for one, and an ant that finds its place
// taken tries the next one.
inline bool parkFree(int i) { return inView(parkX(i), parkY(i)) && seenAt(parkX(i), parkY(i)) == Object::Empty; }
inline bool parked() {
  const Plan &p = me.plan;
  if (me.slot >= p.parks) return true;
  // Two that meet in a narrow lane, each on the way to behind the other, trade their places. Both see the same, so both do it.
  if (!p.crates && !(me.T & 15)) for (int i : upTo{nears}) {
    const State &o = near[i].s;
    auto far = [&](int u, int v, int k) { return steps(me.x + u - parkX(k), me.y + v - parkY(k)); };
    if (o.phase != SPARE || o.epoch != me.epoch || o.slot >= p.parks || far(0, 0, me.slot) + far(near[i].u, near[i].v, o.slot) <= far(0, 0, o.slot) + far(near[i].u, near[i].v, me.slot)) continue;
    me.slot = o.slot;
    break;
  }
  // Stage B parks more ants than a lane may let pass. Whoever is held up on a place for somebody else takes that one, so that
  // the ant in front no longer thinks that all have a place, and moves on.
  if (!p.crates && me.T % 32 == 1) for (int i : upTo{p.parks}) if (me.x == parkX(i) && me.y == parkY(i)) me.slot = i;
  if (me.x != parkX(me.slot) || me.y != parkY(me.slot)) return false;
  bool searching = false;
  int heard = 0;
  for (int i : upTo{nears}) {
    const State &o = near[i].s;
    if (o.phase != SPARE || o.epoch != me.epoch) continue;
    bool there = false;
    for (int j : upTo{p.parks}) there |= me.x + near[i].u == parkX(j) && me.y + near[i].v == parkY(j);
    searching |= !there;
    if (o.sync > heard + 1) heard = o.sync - 1;
  }
  if (!p.crates) { me.sync = searching ? 7 : heard; searching = me.sync; }  // stage B: the word is passed on along the lane, up to seven ants
  for (int i = p.parks - 1; searching && i > me.slot; i--) if (parkFree(i)) { me.slot = i; return false; }
  return true;
}
// Away from the crates in sight, step by step until there is room for one to pass.
inline Action backOff() {
  auto away = [](int x, int y) {
    int d = 4;
    for (int i : upTo{25}) if (view[i / 5][i % 5] == Object::BlockA)
      while (d && by(me.x + i % 5 - 2, me.y + i / 5 - 2, x, y, d - 1)) d--;
    return d;
  };
  const int here = away(me.x, me.y);
  if (here == 4) return wait();
  int at = search(me.x, me.y, [](int x, int y) { return inView(x, y) ? seenAt(x, y) == Object::Empty : floorAt(x, y); }, [&](int x, int y) { return away(x, y) > here; });
  return towards(at);
}
inline Action spare() {
#ifdef TEST_STUBBORN
  if (me.epoch == 0) return done();
#endif
  if (me.T < me.last + LEAD) return done();
  const Plan &p = me.plan;
  // Stage B: out of the way of a crate first, half of the time. If it only did so when held up, it might step back before the crate on
  // just those turns on which the crew pushes.
  if (!p.crates && me.T & 32) { backOff(); if (me.act == WALK) return acted(); }
  if (!p.crates && !floorAt(me.x, me.y)) return offMap(parkX(me.slot), parkY(me.slot));  // off the parking map
  for (int i = 0; i < p.parks && antAt(parkX(me.slot), parkY(me.slot)) && (me.x != parkX(me.slot) || me.y != parkY(me.slot)); i++)
    me.slot = me.slot ? me.slot - 1 : p.parks - 1;
  Action a = walkTo(parkX(me.slot), parkY(me.slot), startCrate, [&](int x, int y) {
    for (int i : upTo{p.parks}) if (x == parkX(i) && y == parkY(i)) return true;
    return false;
  });
  if (a == wait() && !p.crates) a = backOff();     // held up before a crate: out of its way first, or the crew waits for good
  return a == wait() ? done() : a;
}
