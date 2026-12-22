// Explore, gather, agree on a plan.
#pragma once
#include "actions.hpp"

constexpr int EXPECTED = 6;     // a hint only: practice mazes have four ants and two per crate
static int places[IDS][2];

inline bool startCrate(int x, int y) { return me.crate.has(x, y); }

// Walks towards the nearest floor tile with an unknown neighbour. Returns false if there is none.
inline bool explore(Action &out) {
  auto frontier = [](int x, int y) { return !grid[y - 1][x] || !grid[y + 1][x] || !grid[y][x - 1] || !grid[y][x + 1]; };
  auto open = [](int x, int y) { return floorAt(x, y) && !startCrate(x, y) && !crateAt(x, y); };
  int at = -1;
  if (!standsFirm()) at = search(me.x, me.y, [&](int x, int y) { return open(x, y) && !antAt(x, y); }, frontier);
  if (at < 0) at = search(me.x, me.y, open, frontier);
  if (at < 0) return false;
  int k = way[at / S][at % S];
  out = k < 4 ? walk(k) : wait();
  return true;
}

inline void avoidRoute() {
  avoidNothing();
  alongRoute(me, [](int x, int y) { avoidAround({x, y, SIDE, SIDE}, 1); });
}

// Orders the crew along the first side so that their walks from places[] add up to the least.
inline void assignSlots() {
  int walk_[4][4], best = 1 << 28, order_[4] = {0, 1, 2, 3}, ids[4];
  for (int i = 0; i < 4; i++) {
    ids[i] = me.crew[i];
    search(places[ids[i]][0], places[ids[i]][1], [](int x, int y) { return floorAt(x, y) && !startCrate(x, y); },
           [](int, int) { return false; });
    for (int r = 0; r < 4; r++) {
      int x, y;
      ringTile(5 * me.side[0] + 1 + r, me.crate.x, me.crate.y, x, y);
      walk_[i][r] = seen[y][x] ? dist[y][x] : 999;
    }
  }
  for (int code = 0; code < 256; code++) {
    int r[4] = {code & 3, code >> 2 & 3, code >> 4 & 3, code >> 6}, used = 0, sum = 0;
    // Squares favour equal walks.
    for (int i = 0; i < 4; i++) { used |= 1 << r[i]; sum += walk_[i][r[i]] * walk_[i][r[i]]; }
    if (used == 15 && sum < best) { best = sum; for (int i = 0; i < 4; i++) order_[i] = r[i]; }
  }
  for (int i = 0; i < 4; i++) me.crew[order_[i]] = ids[i];
}

// Parking for the first n spares: off the whole route, and never cutting off the crew's way to its
// first side, even once all four slots are taken. The places start at parking[4].
static int parking[4 + IDS][2];
inline bool findParking(int n) {
  avoidRoute();
  int taken = me.legs ? 4 : 0;
  for (int i = 0; i < taken; i++) ringTile(5 * me.side[0] + 1 + i, me.crate.x, me.crate.y, parking[i][0], parking[i][1]);
  if (pick(me.crate, taken + n, false, parking, taken) < taken + n) return false;
  if (!taken) for (int i = n - 1; i >= 0; i--) { parking[4 + i][0] = parking[i][0]; parking[4 + i][1] = parking[i][1]; }
  return true;
}

// Walks to a slot or parking place, keeping off everyone else's.
inline Action takePlace(int gx, int gy) {
  int n = count(me.present);  // four slots, then the spares
  return walkTo(gx, gy, startCrate, [&](int x, int y) {
    for (int i = me.legs ? 0 : 4; i < n; i++) if (parking[i][0] == x && parking[i][1] == y) return true;
    return false;
  });
}

inline bool makePlan() {
  int n = 0;
  for (int i = 0; i < IDS && n < 4; i++) if (me.present >> i & 1) me.crew[n++] = i;
  if (!planRoute(me, me.x, me.y)) return false;
  if (me.legs) assignSlots();
  if (!findParking(count(me.present) - 4)) return false;
  me.plan = planHash(me);
  me.acks = 1 << me.id; me.last = me.T;
  return true;
}

// Runs at a gathering spot: pool who is here, copy and confirm the host's plan, then leave together.
inline Action agree() {
  int before = me.present;
  if (!me.plan) me.present |= 1 << me.id;
  for (int i = 0; i < nears; i++) {
    const State &o = near[i].s;
    if (o.phase != EXPLORE || o.frame != me.frame || o.epoch != me.epoch) continue;
    if (!me.plan && !o.plan) me.present |= o.present;
    if (!me.plan && o.plan && (o.present >> me.id & 1)) {
      State keep = me;
      me.present = o.present; me.legs = o.legs;
      for (int j = 0; j < 4; j++) me.crew[j] = o.crew[j];
      for (int j = 0; j < MAX_LEGS; j++) { me.side[j] = o.side[j]; me.len[j] = o.len[j]; me.ccw[j] = o.ccw[j]; }
      if (planHash(me) == o.plan) { me.plan = o.plan; me.acks = 1 << me.id; me.last = me.T; }
      else { me = keep; me.errors += me.errors < 15; }
    }
    if (me.plan && o.plan == me.plan) { me.acks |= o.acks; if (o.go) me.go = o.go; }
  }
  if (me.present != before) me.last = me.T;
  bool host = !(me.present & ((1 << me.id) - 1));
  if (!me.plan && host && isMaze() && !me.why) {
    int n = count(me.present);
    bool all = me.present == me.roster && me.present == (1 << EXPECTED) - 1;
    if ((all || (n >= 4 && me.T - me.last > PATIENCE)) && !makePlan()) { me.why = NO_ROUTE; me.plan = 0; }
  }
  if (me.plan && host && !me.go && (me.acks & me.present) == me.present) me.go = me.T + count(me.present) + 2;  // time for the news to pass along the chain
  if (me.go && me.T >= me.go) {
    me.phase = SPARE;
    for (int c : me.crew) if (c == me.id) me.phase = CREW;
    me.cx = me.crate.x; me.cy = me.crate.y; me.leg = me.pushed = 0; me.last = me.T + 64;
  }
  return wait();
}

inline Action gather() {
  Action out;
  if (explore(out)) return out;
  // The map is complete. Without a crate and a goal area of the supported shape there is nothing to do.
  bool square = me.crate.w == SIDE && me.crate.h == SIDE && me.goal.w == SIDE && me.goal.h == SIDE;
  for (int i = 0; i < 16 && square; i++) {
    unsigned char &tile = grid[me.crate.y + i / SIDE][me.crate.x + i % SIDE];
    if (me.solid >> i & 1) continue;
    if (tile) square = false;                    // seen, and it was not crate
    else { tile = 1; me.solid |= 1 << i; }       // never seen from outside: inside the crate
  }
  if (!square && !me.why) me.why = CRATE_SHAPE;
  if (me.why) return wait();
  int n = EXPECTED;
  for (int i = n; i < IDS; i++) if (me.roster >> i & 1) n = i + 1;
  avoidNothing();
  avoidAround(me.crate, 2);
  if (me.id >= n || pick(me.crate, n, true, places) <= me.id) return wait();
  int gx = places[me.id][0], gy = places[me.id][1];
  // Two ants can block each other's last steps for good. The place itself does not matter: an ant that
  // is stuck in sight of seated ants joins them where it stands, and then stays.
  bool seated = me.present || (me.x == gx && me.y == gy);
  for (int i = 0; i < nears && me.T - me.last > 40; i++)
    seated = seated || (near[i].s.present && near[i].s.frame == me.frame && near[i].s.epoch == me.epoch);
  if (seated) return agree();
  return walkTo(gx, gy, startCrate, [&](int x, int y) {
    for (int i = 0; i < n; i++) if (places[i][0] == x && places[i][1] == y) return true;
    return false;
  });
}
