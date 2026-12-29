// Explore, gather, agree on a plan.
#pragma once
#include "actions.hpp"

static int places[IDS][2];
inline Action meet();
inline int isPiece();
inline bool mazeCrates(const Rect &b);

// ---- A fifth ant ----
// It is shut up in a room of its own. The first wall one tile thick, in reading order, with floor on both sides and no way from one to the other: ants beside it can
// read each other. The one in the smaller room stays there all the time, at lodge, and is no more than a wall for the others. False: there is no such wall.
constexpr int FIVE = 31;                          // a roster
static int lodge, window;                         // the places on both sides
inline bool bridge() {
  for (int t : upTo{lodge ? 0 : S * S}) if (on(grid, t) == WALL) for (int d : {1, S}) {
    int a = t - d, b = t + d;
    if (lodge || !freeFloor(a % S, a / S) || !freeFloor(b % S, b / S)) continue;
    const int size = reach(a % S, a / S, freeFloor);
    if (on(seen, b)) continue;
    if (size >= reach(b % S, b / S, freeFloor)) a ^= b ^= a ^= b;
    if (!(on(grid, a) & GOAL)) { lodge = a; window = b; }
  }
  return lodge;
}
inline bool lodger(int i) { return me.family == PIANO && near[i].s.sync == 7; }  // no other ant ever has that number
Action halt(int why);

// Walks towards the nearest floor tile with an unknown neighbour, at most r away from (cx, cy). Returns false if there is none.
// walls: also where nobody has looked behind a wall yet.
inline bool explore(Action &out, int cx = 0, int cy = 0, int r = S, bool walls = false) {
  const Rect box = knownBox();
  auto frontier = [&](int x, int y) {
    bool looks = edge(grid, x, y);
    // Piano: also what may be a piece's tile between it and a wall, for without it nobody knows the shape.
    for (int i = 0; (walls || me.family == PIANO) && i < 25; i++) for (int k : upTo{4}) {
      const int u = x - 2 + i % 5, v = y - 2 + i / 5;
      looks |= !grid[v][u] && startCrate(u + DX[k], v + DY[k]);
    }
    for (int k : upTo{(walls && me.family != SOLIDS) * 4}) if (const int u = x + 2 * DX[k], v = y + 2 * DY[k]; !me.family || box.has(u, v)) looks |= !grid[v][u] && grid[y + DY[k]][x + DX[k]] == WALL;
    return looks && by(x, y, cx, cy, r);
  };
  auto open = [](int x, int y) { return freeFloor(x, y) && !crateAt(x, y); };
  int at = -1;
  if (!standsFirm()) at = search(me.x, me.y, [&](int x, int y) { return open(x, y) && !antAt(x, y); }, frontier);
  if (at < 0) at = search(me.x, me.y, open, frontier);
  out = towards(at);
  return at >= 0;
}

// Brings a finished map into one form that depends only on the board: everything nobody can walk to is
// wall. So equal boards give equal maps, equal hashes and equal plans, whatever each ant happened to see.
inline void fillGrid() {
  // Unknown tiles with nothing but crate around them are inside the crate.
  unsigned short *part = order;                   // no search is running
  Rect b = knownBox();
  auto crateBeyond = [&](int at, int k) {         // is the next known tile a crate, both ways?
    for (int d : {k, k + 2}) {
      int x = at % S, y = at / S;
      while (b.has(x, y) && !grid[y][x]) { x += DX[d]; y += DY[d]; }
      if (!b.has(x, y) || !(grid[y][x] & CRATE)) return false;
    }
    return true;
  };
  wipe(seen);
  for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) {
    if (grid[y][x] || seen[y][x]) continue;
    int tail = 0;
    bool closed = true;
    part[tail++] = y * S + x; seen[y][x] = true;
    for (int head = 0; head < tail; head++) for (int k : upTo{4}) {
      int u = part[head] % S + DX[k], v = part[head] / S + DY[k];
      if (!b.has(u, v)) { closed = false; continue; }
      if (grid[v][u] & CRATE) continue;
      if (grid[v][u]) {                           // or against a wall, with crate on two opposite sides
        closed = closed && grid[v][u] == WALL && (crateBeyond(part[head], 0) || crateBeyond(part[head], 1));
        continue;
      }
      if (!seen[v][u]) { seen[v][u] = true; part[tail++] = v * S + u; }
    }
    if (closed) for (int i : upTo{tail}) grid[part[i] / S][part[i] % S] = FLOOR | CRATE | 16;
  }
  mazeCrates(b);
  each([](int x, int y) { grid[y][x] &= ~16; });
  reach(me.x, me.y, freeFloor);
  Rect r{};
  each([&](int x, int y) { if (!seen[y][x] && !startCrate(x, y)) grid[y][x] = WALL; else r.add(x, y); });
  r.pad();
  each([&](int x, int y) { if (!r.has(x, y)) grid[y][x] = 0; });
}


inline bool finishMap() {
  fillGrid(); if (!keepMap()) return false; me.whole = 1;
  if (!mazeCrates(me.box)) me.why = CRATE_SHAPE;
  return true;
}
// Hash of everything the team must agree on.
inline int planHash() {
  unsigned h = 1;
  auto add = [&](int v) { h = mix(h, v); };
  Plan &p = me.plan;
  add(me.hash); add(me.frame); add(me.epoch); add(me.present); add(p.home); add(p.crates); add(p.parks);
  for (int c : p.crew) add(c);
  for (int i : upTo{p.crates}) { add(p.crate[i]); add(p.goal[i]); }
  for (int i : upTo{p.parks}) add(p.park[i]);
  h ^= h >> 15;
  return (h & 0x3fffffff) | 1;  // never zero: zero means no plan
}

inline int teamSize() {
  int hint = 4 + 2 * crates, known = highest(me.roster);  // practice mazes have two spare ants per crate
  return known > hint ? known : hint < IDS ? hint : IDS;
}
// Gathering places by ID: near the first crate, off all crates, each in sight of another. A pocket beside
// a crate can be too small for the whole team; then its places are ruled out and the search goes on. After
// a failed attempt the team gathers elsewhere, if it can, because the same game would fail again.
inline int findPlaces(int n) {
  int found = 0, most = 0, best[IDS][2];
  for (int skip = me.epoch % 4; skip >= 0; skip--) for (int margin = 2, left = skip; margin > 0; margin--) {
    wipe(avoid);
    for (int c : upTo{crates}) for (int i : upTo{shapes[c].n}) room(avoid, homeX[c] + shapes[c].x[i], homeY[c] + shapes[c].y[i], margin);
    for (int tries = 12; tries--;) {
      found = pick(0, n, true, places);
      if (!found) break;
      if (found == n && left-- <= 0) return n;
      if (found > most) { most = found; copy(best, places); }
      for (int i : upTo{found}) room(avoid, places[i][0], places[i][1], found == n ? 2 : 0);
    }
  }
  if (most) copy(places, best);  // too cramped for all: a part of the team can still do it
  return most;
}

inline bool makePlan() {
  if (!openMap() || !mazeCrates(me.box)) return false;
  int n = 0, ids[4], legs = 0;
  for (int i = 0; i < IDS && n < 4; i++) if (me.present >> i & 1) ids[n++] = i;
#ifdef TEST_NO_ROUTE
  if (me.epoch < TEST_NO_ROUTE) return false;
#endif
  Plan &p = me.plan;
  if (!planAll(me.box, p, me.x, me.y, count(me.present) - 4, &legs)) return false;
  for (int i : upTo{4}) p.crew[i] = ids[i];
  // Would a pusher's memory hold all of it?
  static State s;
  s = me; s.phase = CREW; s.act = WALK; s.legs = legs; s.plan.hash = 1;
#ifndef TEST_PLAN_BITS
#define TEST_PLAN_BITS CAPACITY
#endif
  if (stateBits(s) + 8 * me.size > TEST_PLAN_BITS) { me.why = MAP_FULL; return false; }  // there is a plan, but not for one memory
  p.hash = planHash();
  me.acks = 1 << me.id; me.last = me.T;
  return true;
}

// The parking places, and which one an ant that is not in the crew goes to first.
inline int parkX(int i) { return me.box.atX(me.plan.park[i]); }
inline int parkY(int i) { return me.box.atY(me.plan.park[i]); }


// First open 3x3 (or largest >= 4) in facing(0) order, matching meet() when !byCrate.
inline int sokoSpot(int &gx, int &gy, int side = -1) {
  int best = 3;
  if (side < 0) side = facing(0);
  each([&](int x, int y) {
    int n = 0;
    flip(x, y, side, S - 1);
    if (best < 9 && seen[y][x]) for (int i : upTo{9}) n += seen[y - 1 + i / 3][x - 1 + i % 3];
    if (n > best) { best = n; gx = x; gy = y; }
  });
  return best;
}

// Runs at a gathering place: pool who is here, copy and confirm the host's plan, then leave together.
// Needs no map, except for the host in the one turn when it plans.
inline Action agree() {
  int before = me.present;
  Plan &p = me.plan;
  if (!p.hash) me.present |= 1 << me.id;
  for (int i : upTo{nears}) {
    State &o = near[i].s;
    if (o.phase != EXPLORE || o.frame != me.frame || o.epoch != me.epoch) continue;
    if (!p.hash && !o.plan.hash) me.present |= o.present;
    if (!p.hash && o.plan.hash && (o.present >> me.id & 1)) {
      int mine = me.present;
      me.present = o.present; p = o.plan; p.go = 0;
      if (planHash() == o.plan.hash) { me.acks = 1 << me.id; me.last = me.T; }
      else { p = Plan{}; me.present = mine; }
    }
    if (p.hash && o.plan.hash == p.hash) { me.acks |= o.acks; if (o.plan.go) p.go = o.plan.go; }
  }
  if (me.present != before) me.last = me.T;
  bool host = !(me.present & ((1 << me.id) - 1));
  if (!p.hash && host && isMaze() && !me.why) {
    int n = count(me.present);
    bool all = me.present == me.roster && n >= 6;
    if (all && openMap() && mazeCrates(me.box)) all = n >= teamSize();
    if ((all || (n >= 4 && me.T - me.last > PATIENCE)) && !makePlan()) { p = Plan{}; 
      // No plan: once more from another gathering place, with the same map, and then with a depot, which plans from elsewhere and in parts.
      if (me.why || me.epoch > 1) enterDepot(); else me.why = NO_ROUTE;
      return wait();
    }
  }
  if (p.hash && host && !p.go && (me.acks & me.present) == me.present) p.go = me.T + count(me.present) + 2;  // time for the news to pass along the chain
  if (p.go && me.T >= p.go) {
    me.phase = SPARE; me.slot = 0; for (int i : upTo{me.id}) me.slot += me.present >> i & 1; for (int c : me.plan.crew) me.slot -= c < me.id;
    for (int i : upTo{4}) if (p.crew[i] == me.id) { me.phase = CREW; me.slot = i; }
    me.turn = 0; me.legs = me.leg = me.pushed = me.begun = 0; me.last = me.T;
  }
  if (!p.hash && isMaze() && !me.why && (me.present & 15) != 15 && me.id >= 4) {
    const int d = me.T - me.last;
    if (d > 100 && d < 550) {
      for (int i : upTo{nears}) if (near[i].s.phase == SOKO && !(near[i].s.roster >> 4)) { me.present = 0; me.born = me.T / WINDOW; return wait(); }
      if (openMap()) {
        int gx = 0, gy = 0;
        if (d < 350 && count(me.present) < 4 && me.id == highest(me.roster) - 1) {
          reach(me.x, me.y, freeFloor);
          sokoSpot(gx, gy);
          if (gy && !by(me.x, me.y, gx, gy, 2)) return goTo(gx, gy, 2);
        } else if (d >= 350 && mazeCrates(me.box)) {
          int n = teamSize();
          if (findPlaces(n) > me.id && !by(me.x, me.y, places[me.id][0], places[me.id][1], 2))
            return goTo(places[me.id][0], places[me.id][1], 2);
        }
      }
    }
  }
  return wait();
}

inline Action gather() {
  Action out = wait();
  auto either = [](int x, int y) { return y * S + x == lodge || y * S + x == window; };
  if (!me.whole) {
    // In bands from the top (or bottom on odd attempts), or there would be too many edges for a rough map.
    for (int r = S; me.rough && r < 2 * S; r += 12) if (explore(out, me.x, knownBox().y + (me.epoch & 1 ? knownBox().h + S : -S), r)) return out;
    if (explore(out)) return out;
    int odd = !me.family;
    if (me.family == SOLIDS && me.roster == 15 && !me.rough && !trimmed) each([&](int x, int y) { odd += grid[y][x] / GOAL - startCrate(x, y); });
    if (odd && explore(out, 0, 0, S, true)) return out;
    // Nobody else and nothing at all in here: a room of its own. It waits where somebody may see it.
    if (!me.family && bridge()) return towards(search(me.x, me.y, freeFloor, either));
    if (me.family == PIANO && !me.phase) {         // meet() comes a turn later, for this uses up the search
      if (!me.epoch) {                            // later on it is one, and the maps are not the same before they meet
        const int good = isPiece();
        auto near2 = [](int x, int y) { return by(x, y, lodge % S, lodge / S, 2); };
        unlay();
        lodge = 0;
        if (me.roster > FIVE || !openMap() || (!good && me.T > 3000)) return halt(NOT_MAZE);
        // Maybe some ants are behind a wall and know more. All look behind each wall, and then wait at the same one.
        if (!good) return explore(out, 0, 0, S, true) ? out : bridge() ? towards(search(me.x, me.y, freeFloor, either)) : halt(NOT_MAZE);
        // And whoever knows enough goes and sees if a fifth one is there, and that it knows enough, too: once they push, it would get lost.
        if (me.T < 3000 && bridge()) {
          auto whole = [](int at) { return search(at % S, at / S, freeFloor, [](int x, int y) { return edge(grid, x, y); }) < 0; };
          bool ready = me.roster < 16 || (me.roster == FIVE && whole(lodge) && whole(window)), told = near2(me.x, me.y) && me.roster < 16;
          for (int i : upTo{nears}) told |= lodger(i);
          reach(me.x, me.y, freeFloor);
          int sides = on(seen, lodge) * 3;        // is there a room of its own at all? The others have been on both sides of it, or it is only the next room behind a gate
          for (int i : upTo{S}) sides |= seen[lodge / S][i] << (i > lodge % S) | seen[i][lodge % S] << (2 + (i > lodge / S));
          if ((good > 1 || sides % 4 > 2 || sides > 11) && (!ready || !(told || on(seen, lodge)))) if (const int at = search(me.x, me.y, freeFloor, near2); at >= 0) return towards(at);
        }
      }
      me.phase = SOKO; soko.since = me.T;
      return out;
    }
    if (!isMaze()) { me.phase = SOKO; return meet(); }  // nothing below runs on a Sokoban board
    if (!finishMap()) { me.why = MAP_FULL; return wait(); }
  }
  if (me.why || !mazeCrates(me.box)) return wait();
  int n = teamSize();
  if (me.id >= n || findPlaces(n) <= me.id) return wait();
  int gx = places[me.id][0], gy = places[me.id][1];
  // Two ants can block each other's last steps for good. The place itself does not matter: an ant that
  // is stuck in sight of seated ants joins them where it stands, and then stays.
  bool seated = me.x == gx && me.y == gy;
  for (int i = 0; i < nears && me.T - me.last > 40; i++)
    seated |= near[i].s.present && near[i].s.frame == me.frame && near[i].s.epoch == me.epoch;
  if (seated) return agree();
  return walkTo(gx, gy, startCrate, [&](int x, int y) {
    for (int i : upTo{n}) if (places[i][0] == x && places[i][1] == y) return true;
    return false;
  });
}
