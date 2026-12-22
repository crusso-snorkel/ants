// After departure: the four pushers, and the ants that wait for them.
#pragma once
#include "gather.hpp"

constexpr int STUCK = 64;  // turns without a successful push before a pusher gives up

inline Action ringStep(int from, int way) {
  int x, y;
  ringTile(from + way, me.cx, me.cy, x, y);
  for (int k = 0; k < 4; k++) if (me.x + DX[k] == x && me.y + DY[k] == y) return walk(k);
  return wait();
}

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

// The outer two pushers walk round to the far corners. Everyone vouches only for what they see, and
// done() needs everyone.
inline Action finish(int rank) {
  if (me.legs) {
    int home = 5 * me.side[me.legs - 1] + 1 + rank, at = ringIndex(me.x, me.y, me.cx, me.cy);
    int way = rank == 0 ? -1 : rank == 3 ? 1 : 0, target = home;
    for (int i = 0; way && i < 4 && ringFree(target + way, target + way, me.cx, me.cy); i++) target += way;
    if (at != (target + RING) % RING) return ringStep(at, way);
  }
  if (me.cx != me.goal.x || me.cy != me.goal.y) return wait();
  for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++)
    if ((view[v][u] == Object::BlockA) != (ground[v][u] == Tile::Target)) return wait();
  return done();
}

inline Action approach(int rank) {
  if (!findParking(count(me.present) - 4)) { me.abort = 1; return wait(); }
  return takePlace(parking[rank][0], parking[rank][1]);
}

// A route can start with a side change. No push has then proved that all four have arrived, so they
// form up from the back (me.pushed = 1: I and everyone behind me are in place). Then the front ant
// leaves, and each other ant once it has seen the one ahead leave. Nobody is overtaken on the ring.
inline bool mayLeaveFirstSide(int rank) {
  if (ringIndex(me.x, me.y, me.cx, me.cy) != 5 * me.side[0] + 1 + rank) return false;
  int way = me.legs > 1 && me.ccw[1] ? -1 : 1, ahead = rank + way, behind = rank - way;
  if (behind < 0 || behind > 3) me.pushed = 1;
  bool left = ahead < 0 || ahead > 3;
  for (int i = 0; i < nears; i++) {
    const State &o = near[i].s;
    if (o.phase != CREW || o.epoch != me.epoch) continue;
    if (behind >= 0 && behind <= 3 && o.id == me.crew[behind] && o.pushed) me.pushed = 1;
    if (ahead >= 0 && ahead <= 3 && o.id == me.crew[ahead] && o.leg) left = true;
  }
  return me.pushed && left;
}

inline Action crew() {
  Rect crate{me.cx, me.cy, SIDE, SIDE};
  for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++)
    if ((view[v][u] == Object::BlockA) != crate.has(me.x + u - 2, me.y + v - 2)) me.abort = 1;
  for (int i = 0; i < nears; i++) if (near[i].s.phase == CREW && near[i].s.epoch == me.epoch && near[i].s.abort) me.abort = 1;
  if (me.errors || me.T > me.last + STUCK) me.abort = 1;
#ifdef TEST_ABORT
  if (me.T == TEST_ABORT && me.id == me.crew[0]) me.abort = 1;
#endif
  if (me.abort) return wait();
  int rank = 0;
  while (rank < 4 && me.crew[rank] != me.id) rank++;
  if (rank == 4) { me.abort = 1; return wait(); }
  if (me.legs && !me.leg && !me.len[0] && !mayLeaveFirstSide(rank)) return approach(rank);
  while (me.leg < me.legs && me.pushed >= me.len[me.leg]) { me.leg++; me.pushed = 0; }
  if (me.leg == me.legs) return finish(rank);
  int side = me.side[me.leg], slot = 5 * side + 1 + rank, at = ringIndex(me.x, me.y, me.cx, me.cy);
  if (at == slot) return pushCycle(side);
  if (me.leg) {
    if (at < 0) { me.abort = 1; return wait(); }
    return ringStep(at, me.ccw[me.leg] ? -1 : 1);
  }
  return approach(rank);
}

// Spares leave the route and then agree to everything: done() alone does nothing.
inline Action spare() {
#ifdef TEST_STUBBORN
  if (me.epoch == 0) return done();
#endif
  int index = 0;
  for (int i = 0; i < me.id; i++) index += me.present >> i & 1;
  for (int c : me.crew) index -= c < me.id;
  if (!findParking(count(me.present) - 4)) return done();
  int gx = parking[4 + index][0], gy = parking[4 + index][1];
  if (me.x == gx && me.y == gy) return done();
  Action a = takePlace(gx, gy);
  return a == wait() ? done() : a;
}
