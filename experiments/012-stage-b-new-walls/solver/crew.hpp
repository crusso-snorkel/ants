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

// Where every crate stands now, and what the pushers have to walk around.
inline void layCrates() {
  const Plan &p = me.plan;
  for (int c = 0; c < crates; c++) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
  for (int i = 0; i < me.turn; i++) { nowX[p.crate[i]] = me.box.x + p.goal[i] % me.box.w; nowY[p.crate[i]] = me.box.y + p.goal[i] / me.box.w; }
  int c = me.turn < p.crates ? p.crate[me.turn] : -1;
  if (c >= 0 && me.legs) { nowX[c] = me.cx; nowY[c] = me.cy; }
  wipe(crateNow);
  for (int i = 0; i < crates; i++) for (int j = 0; j < shapes[i].n; j++) crateNow[nowY[i] + shapes[i].y[j]][nowX[i] + shapes[i].x[j]] = true;
  layObstacles(c);
  layParked(me.box, p);
}

// Starts on the next crate. Every pusher computes the same route and the same places.
inline bool beginCrate() {
  const Plan &p = me.plan;
  int hx = me.box.x + p.home % me.box.w, hy = me.box.y + p.home / me.box.w, from[4][2];
  if (me.turn) {                                  // from the last places at the crate before this one
    int c = p.crate[me.turn - 1], stand = me.stand[me.legs - 1], x = me.box.x + p.goal[me.turn - 1] % me.box.w, y = me.box.y + p.goal[me.turn - 1] / me.box.w;
    for (int i = 0; i < 4; i++) { from[i][0] = x + shapes[c].slot[stand / 4][stand % 4][i][0]; from[i][1] = y + shapes[c].slot[stand / 4][stand % 4][i][1]; }
    hx = from[1][0]; hy = from[1][1];
  }
  if (!planStep(me.box, p, me.turn, hx, hy) || !route.legs) return false;
  int c = p.crate[me.turn];
  if (me.turn) {
    int who[4] = {0, 1, 2, 3}, was = me.slot;
    assignSlots(shapes[c], nowX[c], nowY[c], route.stand[0], from, who);
    for (int i = 0; i < 4; i++) if (who[i] == was) me.slot = i;
  }
  me.cx = nowX[c]; me.cy = nowY[c]; me.leg = me.pushed = me.begun = me.acks = me.sync = 0; me.legs = route.legs; me.fill = route.fill;
  for (int i = 0; i < route.legs; i++) { me.stand[i] = route.stand[i]; me.len[i] = route.len[i]; }
  me.last = me.T + 2 * route.approach;
  return true;
}

inline Action giveUp() { me.abort = 1; return wait(); }

inline Action offMap(int x, int y, int close = 0);
// The four leave a meeting together: whoever left at once would take the new pack out of sight of the last one.
inline bool waitsForCrew() {
  int all = 0;
  for (int c : me.plan.crew) all |= 1 << c;
  for (int i = 0; i < nears; i++) {
    const State &o = near[i].s;
    if (o.phase == CREW && o.epoch == me.epoch && o.plan.hash == me.plan.hash) { me.acks |= o.acks; if (o.plan.go > me.plan.go) me.plan.go = o.plan.go; }
  }
  if ((me.acks & all) == all && !me.plan.go) me.plan.go = me.T + 6;  // time for the word to reach all four
  return !me.plan.go || me.T < me.plan.go;
}
inline Action crew() {
  const Plan &p = me.plan;
  if (me.abort) return wait();
  if (!findCrates(me.box)) return giveUp();
  if (p.pack > 1 && !me.turn && !me.legs && waitsForCrew()) return me.T > me.last + 500 ? giveUp() : wait();  // never on without the last one
  if (me.turn < p.crates && !me.legs && !beginCrate()) return giveUp();
  while (me.turn < p.crates && me.pushed >= me.len[me.leg]) {
    me.pushed = 0;
    if (++me.leg < me.legs) { if (me.stand[me.leg] != me.stand[me.leg - 1]) me.begun = me.T; continue; }
    if (++me.turn < p.crates && !beginCrate()) return giveUp();
    if (me.turn == p.crates) me.last = me.T;
  }
  layCrates();
  if (p.pack && !floorAt(me.x, me.y)) return me.T > me.last + 500 ? giveUp() : toPack();
  // Everything in sight must be as expected. All four check this every turn.
  for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) {
    int x = me.x + u - 2, y = me.y + v - 2;
    if (((view[v][u] == Object::BlockA) != crateNow[y][x] && (!p.pack || floorAt(x, y))) || (view[v][u] == Object::Wall && floorAt(x, y))) return giveUp();
  }
  for (int i = 0; i < nears; i++) if (near[i].s.phase == CREW && near[i].s.epoch == me.epoch && near[i].s.abort) return giveUp();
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
    for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (view[v][u] == Object::BlockA && ground[v][u] != Tile::Target) return giveUp();
    return done();
  }
  // Before the first push there may be a crowd: the last pusher has to get past everybody who parks.
  if (me.errors || me.T > me.last + (!me.leg && !me.pushed ? 4 * STUCK : STUCK)) return giveUp();
  const Shape &s = shapes[p.crate[me.turn]];
  auto group = [&](int stand) { return s.slot[stand / 4][stand % 4]; };
  if (me.begun) {
    // All four know the turn in which the last push worked, so they all start the same rehearsed walk.
    if (!rehearse(s, me.cx, me.cy, group(me.stand[me.leg - 1]), group(me.stand[me.leg]))) return giveUp();
    const unsigned short *path = dance.at[me.slot];
    int step = me.T - me.begun, here = me.y * S + me.x;
    if (step > STEPS) step = STEPS;
    while (step >= 0 && path[step] != here) step--;
    if (step < 0) return giveUp();
    if (step < dance.arrive[me.slot]) {
      int next = path[step + 1];
      for (int k = 0; k < 4; k++) if (here + DY[k] * S + DX[k] == next) return walk(k);
      return wait();
    }
    me.slot = dance.to[me.slot]; me.begun = 0;
  }
  const int(*slot)[2] = group(me.stand[me.leg]);
  auto on = [&](int i) { return me.x == me.cx + slot[i][0] && me.y == me.cy + slot[i][1]; };
  auto takenBy = [&](int i) { return antAt(me.cx + slot[i][0], me.cy + slot[i][1]) && !on(i); };
  if (me.leg || me.pushed) return on(me.slot) ? pushCycle(me.stand[me.leg] / 4) : giveUp();
  // Before the first push. Ants are interchangeable, so whoever comes first goes as deep as it can.
  auto parkedAt = [&](int x, int y) { for (int i = 0; i < p.parks; i++) if (x == parkX(i) && y == parkY(i)) return true; return false; };
  auto open = [&](int x, int y) { return floorAt(x, y) && !crateNow[y][x] && !antAt(x, y); };
  int here = -1;
  for (int i = 0; i < 4; i++) if (on(i)) here = i;
  if (here >= 0) me.slot = here;
  // Some place may be free where the last ant cannot see or reach it. After a while everyone seated moves
  // on to the deepest free place, and the last ant makes for the place that is easiest to reach.
  bool slow = me.T > me.last;
  if (slow && here < 0 && me.T == me.last + 1) me.slot = me.fill >> 6 & 3;
  for (int r = 0; r < 4 && (slow || !(me.fill >> 8)); r++) {
    int i = me.fill >> (2 * r) & 3, x = me.cx + slot[i][0], y = me.cy + slot[i][1];
    if (i == here) break;
    if (here < 0 || !inView(x, y) || takenBy(i)) continue;
    if (search(me.x, me.y, open, [&](int a, int b) { return a == x && b == y; }) >= 0 && dist[y][x] < 5) {
      me.slot = i;                                // on a ragged side the way leads past places that are none
      return walk(way[y][x]);
    }
  }
  if (here >= 0) return pushCycle(me.stand[me.leg] / 4);
  // If my place is taken, the last one to be filled is still free, or will be once its ant moves in.
  // Remember which places are taken, also when they are out of sight, and count one that I cannot get nearer to as taken.
  for (int i = 0; i < 4; i++) if (inView(me.cx + slot[i][0], me.cy + slot[i][1])) me.acks = takenBy(i) ? me.acks | 1 << i : me.acks & ~(1 << i);
  // The clock is for one that walks in circles around the others.
  if (slow && (++me.sync == 7 || (me.T - me.last) % 32 == 0)) { me.acks |= 1 << me.slot; me.sync = 0; }
  if ((me.acks & 15) == 15) me.acks = 0;
  if (me.acks >> me.slot & 1) for (int r = 3; r >= 0; r--) {
    int i = me.fill >> (2 * r) & 3;
    if (!(me.acks >> i & 1)) { me.slot = i; break; }
  }
  int gx = me.cx + slot[me.slot][0], gy = me.cy + slot[me.slot][1];
  return walkTo(gx, gy, [](int x, int y) { return crateNow[y][x]; }, [&](int x, int y) {
    for (int i = 0; i < 4; i++) if (x == me.cx + slot[i][0] && y == me.cy + slot[i][1]) return true;
    return parkedAt(x, y);
  }, true);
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
  if (!p.crates && !(me.T & 15)) for (int i = 0; i < nears; i++) {
    const State &o = near[i].s;
    auto far = [&](int u, int v, int k) { return steps(me.x + u - parkX(k), me.y + v - parkY(k)); };
    if (o.phase != SPARE || o.epoch != me.epoch || o.slot >= p.parks || far(0, 0, me.slot) + far(near[i].u, near[i].v, o.slot) <= far(0, 0, o.slot) + far(near[i].u, near[i].v, me.slot)) continue;
    me.slot = o.slot;
    break;
  }
  // Stage B parks more ants than a lane may let pass. Whoever is held up on a place for somebody else takes that one, so that
  // the ant in front no longer thinks that all have a place, and moves on.
  if (!p.crates && me.T % 32 == 1) for (int i = 0; i < p.parks; i++) if (me.x == parkX(i) && me.y == parkY(i)) me.slot = i;
  if (me.x != parkX(me.slot) || me.y != parkY(me.slot)) return false;
  bool searching = false;
  int heard = 0;
  for (int i = 0; i < nears; i++) {
    const State &o = near[i].s;
    if (o.phase != SPARE || o.epoch != me.epoch) continue;
    bool there = false;
    for (int j = 0; j < p.parks; j++) there |= me.x + near[i].u == parkX(j) && me.y + near[i].v == parkY(j);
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
    for (int i = 0; i < 25; i++) if (view[i / 5][i % 5] == Object::BlockA)
      while (d && by(me.x + i % 5 - 2, me.y + i / 5 - 2, x, y, d - 1)) d--;
    return d;
  };
  const int here = away(me.x, me.y);
  if (here == 4) return wait();
  int at = search(me.x, me.y, [](int x, int y) { return inView(x, y) ? seenAt(x, y) == Object::Empty : floorAt(x, y); }, [&](int x, int y) { return away(x, y) > here; });
  return at >= 0 ? walk(way[at / S][at % S]) : wait();
}
inline Action spare() {
#ifdef TEST_STUBBORN
  if (me.epoch == 0) return done();
#endif
  if (me.T < me.last + LEAD) return done();
  const Plan &p = me.plan;
  if (!p.crates && !floorAt(me.x, me.y)) return offMap(parkX(me.slot), parkY(me.slot));  // off the parking map
  for (int i = 0; i < p.parks && antAt(parkX(me.slot), parkY(me.slot)) && (me.x != parkX(me.slot) || me.y != parkY(me.slot)); i++)
    me.slot = me.slot ? me.slot - 1 : p.parks - 1;
  Action a = walkTo(parkX(me.slot), parkY(me.slot), startCrate, [&](int x, int y) {
    for (int i = 0; i < p.parks; i++) if (x == parkX(i) && y == parkY(i)) return true;
    return false;
  });
  if (a == wait() && !p.crates) a = backOff();     // held up before a crate: out of its way first, or the crew waits for good
  return a == wait() ? done() : a;
}
