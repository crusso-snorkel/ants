// Stage B, for mazes whose map fits in no single memory. Ants meet at a depot, where each keeper holds a part of the map and the
// host sends the others to where the map ends. This file: finding the depot, storing, trips, and knowing that the map is complete.
#pragma once
#include "crew.hpp"

static unsigned char (&all_)[S][S] = tileCrate;    // what the depot knows; findCrates() overwrites it
inline bool atSite(int r) { return by(me.x + baseX, me.y + baseY, ex.px, ex.py, r); }
inline Action toSite(int close = 0) { return goTo(ex.px - baseX, ex.py - baseY, close); }
inline bool seated() { return ex.role >= KEEP; }
inline int roomBits() {                            // for the map, whatever this turn's action adds
  State s = me; s.act = WALK; s.box.w = 1;
  BitCount c; fields(c, s); extra(c, s, ex);
  return CAPACITY - c.n - (ex.site ? 0 : 20);      // it may hear of the depot at any time
}
inline void dropMap() { me.box = Rect{}; me.size = me.hash = me.whole = me.rough = 0; opened = false; }
inline bool store(int limit = MAP_BYTES * 8) {     // the grid becomes my map, if it fits
  Rect b = knownBox();
  if (!b.w) { dropMap(); return true; }
  int room = roomBits();
  if (limit > room) limit = room;
  return keepMap(limit);
}
// Everything but floor that can be walked to, crates and the walls around both goes back to unknown. Wall texture that nobody can
// touch is a quarter of a map. sides: walls only where they touch floor with a side: what a finished map says of others is a guess.
inline void skin(bool sides = false) {
  reach(me.x, me.y, freeFloor);
  for (int b = 1; b < S - 1; b++) for (int a = 1; a < S - 1; a++) {
    if (!grid[b][a] || seen[b][a] || (grid[b][a] & (CRATE | (me.family == PIANO ? GOAL : 0)))) continue;
    bool touched = false;
    for (int i : upTo{9}) if (!sides || i & 1) { int u = a + i % 3 - 1, v = b + i / 3 - 1; touched |= seen[v][u] || (grid[v][u] & CRATE); }
    if (!touched || grid[b][a] & FLOOR) grid[b][a] = 0;
  }
}
// Lays the grid so that my map and the frame place (fx, fy) are on it.
inline bool lay(int fx, int fy) {
  unlay();                                         // back to the frame, if the grid was laid already
  Rect r = surroundings(), with = r;
  with.add(fx, fy);
  // At the depot the window must hold everyone's tiles, or those outside it would be overlooked.
  if (ex.role >= HOME && ex.role != OUT && ex.role != WORK && !(ex.role == HOME && ex.legs)) for (int i : upTo{nears}) 
    if (!near[i].s.frame && !me.frame && nx[i].role >= HOME) with.add(near[i].s.box);
  if (!wide(with)) r = with;
  if (wide(r)) return false;
  layGrid(r); readMap();
  return opened = true;
}
// Stores the grid without walls that nobody can touch. Too full: what lies farthest away is forgotten, nobody counts on it.
inline void storeNear(int limit) {
  skin();
  for (int r = 72; !store(limit) && r > 4; r -= 4) { each([&](int x, int y) { if (!by(x, y, me.x, me.y, r)) grid[y][x] = 0; }); skin(); }
}
inline bool learn(int limit, bool forget = true) {
  changed = moved = false; observe();
  if (!changed) return true;
  if (forget) { storeNear(limit); return true; }
  skin();
  return store(limit) || (readMap(), false);
}
// Too full, and not known to be a maze yet: stay in stage A and look on, with what lies nearby.

inline void takeSite(Extra &o) { ex.site = o.site; ex.px = o.px; ex.py = o.py; }
inline void setRole(int role) {
  Extra was = ex;
  ex = Extra{}; ex.role = role; takeSite(was); ex.since = me.T;
}
inline bool writeLegs(int x, int y, bool cut = false);
inline void enterDepot() {                         // from stage A: its map or plan did not fit, or it met a depot ant
  bool whole = me.whole;
  me.phase = DEPOT; me.born = me.T / WINDOW; me.why = NONE; me.plan = Plan{}; me.present = me.whole = me.acks = 0;
  setRole(me.frame ? WANDER : HOME);
  if (me.rough || !openMap()) return dropMap();
  if (int x = MID - baseX, y = MID - baseY; !me.frame && inside(x, y)) {  // the way home, before the map around it is forgotten
    reach(x, y, freeFloor);
    if (seen[me.y][me.x] && writeLegs(me.x, me.y)) { ex.at = ex.legs; ex.wx = me.x + baseX; ex.wy = me.y + baseY; }
  }
  if (whole) skin(true);
  storeNear(WANDER_BITS);
}

// One step towards a grid place, around ants in sight. Known floor first, then unknown tiles count as open too.
inline Action goTo(int gx, int gy, int close) {
  auto goal = [&](int x, int y) { return by(x, y, gx, gy, close); };
  if (goal(me.x, me.y)) return wait();
  // Two ants that wait for each other, or dodge in step, would do so for good. Without progress for a while, an ant now
  // and then takes some steps in a direction that depends on its ID and the time.
  unsigned dice = roll(me.id * 31 + (me.T >> 3)) >> 16;
  if (!seated() && (me.T - me.last > 10 || waited() > 60) && dice % 3 == 0 && crowded(me.x, me.y)) {
    Action a = walk(dice >> 4 & 3);
    if (me.act == WALK) return a;
  }
  for (int how = standsFirm() ? 2 : 0; how < 4; how++) {
    int at = search(me.x, me.y, [&](int x, int y) {
      if (crateAt(x, y) || (grid[y][x] & (CRATE | WALL)) || (inView(x, y) && seenAt(x, y) == Object::Wall)) return false;
      return ((how & 1) || floorAt(x, y)) && (how > 1 || !antAt(x, y));
    }, goal);
    if (at >= 0) return towards(at);
  }
  return wait();
}
// Looks for the others: towards unknown floor, but with one direction in mind for a while, not in circles.
inline Action wander() {
  int d = (roll(me.id * 7 + me.T / 220) >> 20) & 3, best = -1, score = -(1 << 30);
  int n = reach(me.x, me.y, [](int x, int y) { return freeFloor(x, y) && !crateAt(x, y) && !antAt(x, y); });
  for (int i : upTo{n}) if (int x = order[i] % S, y = order[i] / S; edge(grid, x, y))
    if (int v = 2 * (DX[d] * (x - me.x) + DY[d] * (y - me.y)) - dist[y][x]; v > score) { score = v; best = order[i]; }
  return towards(best);
}

// ---- What the ants in sight keep ----
inline bool inCell(Extra &c, int x, int y) {  // grid tile
  x += baseX; y += baseY;
  return c.cell && x >= c.x0 && x <= c.x1 && y >= c.y0 && y <= c.y1;
}
inline bool within(Extra &a, Extra &b) { return a.x0 >= b.x0 && a.y0 >= b.y0 && a.x1 <= b.x1 && a.y1 <= b.y1; }
inline void takeCell(Extra &o) { ex.cell = 1; ex.full = 0; ex.x0 = o.x0; ex.y0 = o.y0; ex.x1 = o.x1; ex.y1 = o.y1; }
inline void takeWay(Extra &o) {              // the legs, and how much of them is done
  ex.legs = o.legs; ex.at = o.at; ex.wx = o.wx; ex.wy = o.wy; ex.tx = o.tx; ex.ty = o.ty; ex.since = me.T; copy(ex.leg, o.leg);
}
inline bool friendly(int i) { return !near[i].s.frame && near[i].s.epoch == me.epoch && near[i].s.phase == DEPOT; }
inline bool keeps(int i) { return friendly(i) && nx[i].role == KEEP; }
inline bool docks(int i) {                         // stands still with a load to unload, and knows where it is
  return friendly(i) && nx[i].role == HOME && nx[i].docked && near[i].s.act == STAY && near[i].s.x == me.x + baseX + near[i].u && near[i].s.y == me.y + baseY + near[i].v;
}
inline int find(int id) { for (int i : upTo{nears}) if (near[i].s.id == id && friendly(i)) return i; return -1; }
inline int hostInSight() { for (int i : upTo{nears}) if (friendly(i) && nx[i].role == HOST) return i; return -1; }
template <class F> void eachTile(int i, F f) {     // f(grid x, grid y, value) for every tile that neighbour i knows
  Rect &b = near[i].s.box;
  if (!b.w || b.w > S || b.h > S) return;
  readCode(near[i], code); codeSize = near[i].s.size;
  decode(b.w, b.h);
  for (int y : upTo{b.h}) for (int x : upTo{b.w}) {
    int gx = b.x + x - baseX, gy = b.y + y - baseY;
    if (cells[y][x] && inside(gx, gy)) f(gx, gy, (int)cells[y][x]);
  }
}
inline void copyGrid(int i) {
  wipe(grid);
  eachTile(i, [](int x, int y, int v) { grid[y][x] = v; });
}
// Does neighbour i keep every tile of my grid that lies in cell c?
inline bool covers(int i, Extra &c) {
  wipe(spare_); eachTile(i, [](int x, int y, int v) { spare_[y][x] = v; });
  bool all = true; each([&](int x, int y) { all &= !grid[y][x] || !inCell(c, x, y) || spare_[y][x] == grid[y][x]; });
  return all;
}
// Takes in what unloading ants bring for my cell. One load at a time, whole or not at all.
inline void absorb(int limit) {
  for (int i : upTo{nears}) {
    if (!docks(i) && !(friendly(i) && nx[i].role == HOST && nx[i].order == MAIL)) continue;
    copy(spare_, grid);
    bool more = false, bad = false;
    eachTile(i, [&](int x, int y, int v) {
      if (!inCell(ex, x, y)) return;
      if (!grid[y][x]) { grid[y][x] = v; more = true; } else bad |= grid[y][x] != v;
    });
    if (bad || (more && !store(limit))) { ex.full |= !bad; copy(grid, spare_); }
  }
}

// ---- The host ----
// Seats: two sides first, then the corners of the other two, whose middle stays open as a way in. The inner ring only if walls take the rest.
static signed char SEATS[18][2] = {-2, -2, 2,2, -2,2, 2, -2, -2, -1, 2,1, -2,1, 2, -1, -2,0, 2,0, -1, -2, 1,2, -1,2, 1, -2, -1, -1, 1,1, -1,1, 1, -1};
#ifndef LOOK_TURNS
#define LOOK_TURNS 120
#endif
#ifndef LOOK_MOST
#define LOOK_MOST 300
#endif
#ifndef SITE_GOOD
#define SITE_GOOD 400
#endif
#ifndef LOOK_R
#define LOOK_R 14
#endif
#ifndef SITE_WAY
#define SITE_WAY 60
#endif
constexpr int SITE_FAR = 22, SITE_VIEW = 6;  // the depot may lie this far from ant 0's start; how wide it should be open
inline int chooseSite() {
  int bx = me.x, by_ = me.y, best = 0, top = 0, n = reach(me.x, me.y, freeFloor);
  wipe(avoid);
  for (int turn = me.moves / 2; turn >= 0; turn--) {
    int sx = bx, sy = by_; best = -1000;
    for (int i : upTo{n}) {
      int x = order[i] % S, y = order[i] / S, val = -dist[y][x] / 4;
      if (dist[y][x] > SITE_WAY) break;
      if (avoid[y][x] || !by(x, y, MID - baseX, MID - baseY, SITE_FAR)) continue;
      for (int v = -SITE_VIEW; v <= SITE_VIEW; v++) for (int u = -SITE_VIEW; u <= SITE_VIEW; u++)
        if (inside(x + u, y + v) && seen[y + v][x + u]) val += (by(u, v, 0, 0, 2) ? 14 : 2) - (me.family == PIANO && (grid[y + v][x + u] & GOAL) ? 14 : 0);
      if (val > best) { best = val; bx = x; by_ = y; }
    }
    if (top < best) top = best;
    if (best * 4 < top * 3) { bx = sx; by_ = sy; best = top; break; }
    if (turn) room(avoid, bx, by_, 5);
  }
  ex.px = bx + baseX; ex.py = by_ + baseY;
  return best;
}
inline void collect() {                            // all_: the union of everything kept
  wipe(all_);
  if (ex.cell) copy(all_, grid);
  for (int i : upTo{nears}) if (keeps(i) && nx[i].cell) eachTile(i, [&](int x, int y, int v) { if (inCell(nx[i], x, y)) all_[y][x] = v; });
}
inline bool seatAt(int x, int y) {
  for (int j : upTo{nears}) if (keeps(j) && (by(x, y, me.x + SEATS[nx[j].seat][0], me.y + SEATS[nx[j].seat][1], 0) || (x == me.x + near[j].u && y == me.y + near[j].v))) return true;
  return false;
}
inline int freeSeat() {
  int best = -1, most = -1;
  auto used = [&](int a, int b) { return (inView(a, b) && (seenAt(a, b) == Object::Wall || seenAt(a, b) == Object::BlockA)) || seatAt(a, b); };
  for (int k : upTo{18}) if (int i = me.family == PIANO ? (k + 14) % 18 : k, x = me.x + SEATS[i][0], y = me.y + SEATS[i][1]; !used(x, y))
    if (int n = reach(me.x, me.y, [&](int a, int b) { return (all_[b][a] & 7) == FLOOR && by(a, b, me.x, me.y, 9) && (a != x || b != y) && !used(a, b); }); n > most) { most = n; best = i; }
  return best;
}
// The direction of the last step towards (x, y) in the last search, 4 at its start. k: preferred, if there is a choice.
inline int lastStep(int x, int y, int k = 0) {
  auto down = [&](int d) { int a = x - DX[d], b = y - DY[d]; return seen[b][a] && dist[b][a] == dist[y][x] - 1; };
  if (!dist[y][x]) return 4;
  if (!down(k)) for (k = 0; k < 4 && !down(k);) k++;
  return k;
}
static bool (&rest_)[S][S] = crateNow;            // the end of a long way: for a trip with more legs than an ant can hold
static int cutX, cutY;                            // and where it begins
// Writes the way to (x, y) that the last search found, as straight legs. Too many: false, and no legs, or if cut the first of them, and
// the rest of the way goes to rest_, for the map that the ant takes along.
inline bool writeLegs(int x, int y, bool cut) {
  unsigned char *back = (unsigned char *)order;
  int from = order[0], head = 0, cnt = 1, n = 0, x0 = x, y0 = y;
  wipe(rest_); each([](int a, int b) { dist[b][a] = 32000; });
  dist[from / S][from % S] = 0;
  while (cnt) {
    int at = order[head], a = at % S, b = at / S;
    head = (head + 1) % (S * S); cnt--; rest_[b][a] = false;
    for (int k : upTo{4}) for (int l = 1, c = a + DX[k], d = b + DY[k]; l < 32 && seen[d][c]; l++, c += DX[k], d += DY[k])
      if (int cost = dist[b][a] + 6 + l; cost < dist[d][c]) {
        dist[d][c] = cost; way[d][c] = k + 4 * l;
        if (!rest_[d][c]) { rest_[d][c] = true; order[(head + cnt++) % (S * S)] = d * S + c; }
      }
  }
  if (dist[y][x] == 32000) return ex.legs = 0;
  while (y * S + x != from) { int g = back[n++] = way[y][x]; x -= DX[g & 3] * (g >> 2); y -= DY[g & 3] * (g >> 2); }
  wipe(rest_);
  if (n > MOST_ROUTE && !cut) return ex.legs = 0;
#ifndef TEST_LEGS
#define TEST_LEGS MOST_ROUTE
#endif
  ex.legs = n < TEST_LEGS ? n : TEST_LEGS;
  for (int i : upTo{ex.legs}) ex.leg[i] = back[n - 1 - i];
  for (int i : upTo{n - ex.legs}) for (int l = back[i] >> 2, d = back[i] & 3, j = 0; j <= l; j++) {
    for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) if (inside(x0 + u, y0 + v)) rest_[y0 + v][x0 + u] = true;
    if (j < l) { x0 -= DX[d]; y0 -= DY[d]; }
  }
  cutX = x0; cutY = y0;
  return true;
}
// Chooses a place for a trip and writes the way there: a near edge of the map away from other trips, or just any place.
// Returns false if the map has no edge. No legs: nothing within reach of a route.
#ifndef SAME_WAY
#define SAME_WAY 3
#endif
static bool hidden;                               // the seats cut off a part of the map that is not known yet
inline bool planTrip(bool patrol, bool send) {
  hidden = false;
  // The way leads around the seats: whoever walks it has no map of the depot.
  auto open = [](int x, int y) { return (all_[y][x] & 7) == FLOOR && !seatAt(x, y); };
  int n = reach(me.x, me.y, open);
  bool any = false;
  int best = -1, score = -(1 << 30);
  for (int i : upTo{n}) {
    int x = order[i] % S, y = order[i] / S, apart = 30;
    if (!patrol && !edge(all_, x, y)) continue;
    any = true;
    int same = 0;                                // ants already on their way there: too many would jam the lanes
    for (int j : upTo{ex.outs}) {
      int a = ex.outX[j] * 8 + 4 - baseX, b = ex.outY[j] * 8 + 4 - baseY, d = steps(a - x, b - y);
      same += by(a, b, x, y, 12);
      if (d < apart) apart = d;
    }
    if (same >= SAME_WAY + (me.T - me.last) / (PATIENCE / 2)) continue;
    int value = patrol ? (int)(roll(order[i] + me.T * 7) >> 16 & 0xFFF) + (dist[y][x] > 30) * 5000 : apart * 8 - dist[y][x];
    if (value > score) { score = value; best = order[i]; }
  }
  if (best < 0) {
    if (any || patrol) return any;
    // Before the map counts as complete: is there more behind a seat? Then the depot stands in its own way.
    n = reach(me.x, me.y, [](int x, int y) { return (all_[y][x] & 7) == FLOOR; });
    for (int i = 0; i < n && !hidden; i++) hidden = edge(all_, order[i] % S, order[i] / S);
    return hidden;
  }
  int x = best % S, y = best / S;
  ex.tx = x + baseX; ex.ty = y + baseY;
  ex.legs = 0;
  if (send) writeLegs(x, y, true);
  return true;
}
// Cuts a full cell in two, through the middle of its tiles and of the loads that are waiting. False if there is no such cut.
inline bool halve(int keeper) {
  Extra c = nx[keeper];
  int along[2][S] = {};
  copyGrid(keeper);
  int sum = 0;
  Rect r{};
  for (int i : upTo{nears}) if (i == keeper || docks(i)) eachTile(i, [&](int x, int y, int) {
    if (inCell(c, x, y)) { along[0][x]++; along[1][y]++; sum++; r.add(x, y); }
  });
  copy(spare_, grid);
  bool tall = r.w <= r.h;
  for (int part = 8; sum && part > 0; part--) {    // half, or less if I cannot hold half of it. Without tiles there is no cut
    int have = 0, cut = tall ? r.y : r.x;
    while (have * 16 < sum * part) have += along[tall][cut++];
    takeCell(c);
    int &end = tall ? ex.y1 : ex.x1;
    if (have == sum) { have -= along[tall][--cut]; }  // both parts must have tiles
    if (!have) break;
    end = cut - 1 + (tall ? baseY : baseX);
    each([&](int x, int y) { grid[y][x] = inCell(ex, x, y) ? 0 : spare_[y][x]; });
    if (!store(KEEPER_BITS)) continue;             // the keeper must be able to hold the rest
    each([&](int x, int y) { grid[y][x] = inCell(ex, x, y) ? spare_[y][x] : 0; });
    if (store(HOST_BITS)) return true;
  }
  ex.cell = 0; dropMap();
  return false;
}

inline Action handOut();
inline Action pianoHost();
inline Action host() {
  if (!atSite(0) && !antAt(ex.px - baseX, ex.py - baseY) && (me.T & 7)) return toSite();  // back from a reset that did not come about
  if (ex.ready) return me.family == PIANO ? pianoHost() : handOut();
  if (me.why) return wait();                       // failed: nobody is sent out any more
  int before = me.present;
  me.present |= 1;
  for (int i : upTo{nears}) if (friendly(i) && nx[i].role >= HOME) {
    if (near[i].s.id < IDS) me.present |= 1 << near[i].s.id;  // it knows this frame
    if (nx[i].role != OUT) for (int j = 0; j < ex.outs; j++) if (ex.outId[j] == near[i].s.id) {
      ex.outs--; ex.outId[j] = ex.outId[ex.outs]; ex.outX[j] = ex.outX[ex.outs]; ex.outY[j] = ex.outY[ex.outs];
    }
  }
  if (me.present != before) me.last = me.T;
  auto forget = [] { ex.order = NO_ORDER; ex.legs = 0; if (!ex.cell) dropMap(); };
  if (ex.order) {                                  // one order at a time, until it is seen to be done
    int i = find(ex.who), role = i < 0 ? HOST : nx[i].role;
    if (ex.order == TAKE) {
      if (role == KEEP && nx[i].cell && within(nx[i], ex) && within(ex, nx[i]) && covers(i, ex)) { ex.cell = ex.full = 0; forget(); return wait(); }
      if (role != FREE && role != KEEP) forget();
    } else if (ex.order == GO) {
      if (role == OUT) {
        if (ex.outs == MOST_OUTS) ex.outs--;       // forget one that has been out for long
        ex.outId[ex.outs] = ex.who; ex.outX[ex.outs] = ex.tx >> 3; ex.outY[ex.outs++] = ex.ty >> 3;
      }
      if (role != FREE) forget();
    } else if (i < 0) forget();
    else if (ex.order == MAIL) {
      bool full = false, kept = true;
      for (int j : upTo{nears}) full |= keeps(j) && nx[j].full;
      collect();
      each([&](int x, int y) { kept &= (!grid[y][x] || grid[y][x] == all_[y][x]); });
      if (kept) me.last = me.T;                    // next turn: is anything left of the load?
      if (kept || full) forget();                  // full: first divide a cell, then once more
      else if (waited() > 12) { forget(); ex.order = DROP; }  // it contradicts what is kept
    } else if (role != HOME) forget();
    if (ex.order) return wait();
  }
  int leaving = 0, split = -1, idle = -1, stuck = -1, load = -1, seats = 1, freeNear = 0;
  for (int i : upTo{nears}) if (friendly(i)) {
    Extra &o = nx[i];
    leaving += o.role == OUT;
    if (o.role == KEEP) {
      seats++;
      if (o.full) split = i;
      if (o.cell && ex.cell && within(ex, o)) return wait();  // a cell is being divided
    }
    if (o.role == FREE) { freeNear++; if (idle < 0 || near[i].s.id < near[idle].s.id) idle = i; }
    if (docks(i) && (load < 0 || o.since < nx[load].since)) load = i;
    if (docks(i) && me.T - o.since > 24 && (stuck < 0 || near[i].s.id < near[stuck].s.id)) stuck = i;
  }
  collect();
  const int seat = idle < 0 ? -1 : freeSeat();
  const bool piano = me.family == PIANO;
  int n = count(me.present); bool spare = n - seats > (piano ? 4 : n > 5 ? 2 : 1) || (piano && freeNear > 4), taker = idle >= 0 && seat >= 0 && spare;  // never the last pushers
  auto drop = [&](int i) { ex.order = DROP; ex.who = near[i].s.id; return wait(); };
  auto give = [&] { ex.order = TAKE; ex.who = near[idle].s.id; ex.seat = seat; return wait(); };
  if (ex.cell && !ex.full) absorb(HOST_BITS);
  if (split >= 0 && !ex.cell && taker) {           // nothing is divided before somebody can take the half
    if (halve(split)) return wait();
    if (load >= 0) return drop(load);
  }
  if (ex.cell) {                                   // my memory is the mailbox: whoever is free takes the cell over
    if (taker) return give();
    if (stuck >= 0) return drop(stuck);
    if (idle < 0 || spare) return wait();
  } else if (split >= 0 && stuck >= 0 && !taker) return drop(stuck);  // it can then take a cell
  else if (load >= 0) {
    copyGrid(load);
    each([](int x, int y) { if (grid[y][x] == all_[y][x]) grid[y][x] = 0; });
    ex.who = near[load].s.id; ex.since = me.T; ex.order = MAIL;
    Rect b = knownBox();
    if (!b.w) { ex.order = STORED; return wait(); }  // stored, or no news: only a tile more is progress
    for (int rows = b.h; rows && !store();) {       // in parts, if it is too much for one
      rows = rows * 3 / 4;
      each([&](int x, int y) { if (y >= b.y + rows) grid[y][x] = 0; });
    }
    return wait();
  }
  if (leaving > 2) return wait();                  // let them get out first
  collect();
  bool found = planTrip(false, idle >= 0);
  if (hidden) { if (waited() > 64) me.why = NO_ROUTE; return wait(); }  // not at once: a keeper may still be on its way to its seat
  ex.complete = !found;
  if (!found) {
    int marks = 0;
    each([&](int x, int y) { marks |= all_[y][x] & GOAL; });
    if (!marks) return wait();
    int missing = 0;
    if (piano) {
      if (ex.outs && me.T - me.last < 250) return wait();
    } else {
      copy(spare_, grid); copy(grid, all_); crates = 0; fillGrid(); mazeCrates(knownBox());
      missing = (1 << teamSize()) - 1 & ~me.present; copy(grid, spare_);
    }
    if (piano || (!missing && !ex.outs) || (me.T - me.last > PATIENCE && (!missing || count(me.present) >= 5))) {
      if (ex.cell) { if (piano && idle >= 0 && seat < 0) me.why = NO_ROUTE; return idle >= 0 && seat >= 0 ? give() : wait(); }
      ex.ready = 1; ex.team = piano ? 0 : me.present; ex.step = ex.packs = ex.crew = ex.gone = ex.seat = 0;
            forget(); me.last = me.T; return wait();
    }
    if (!missing || idle < 0) return wait();
    collect(); planTrip(true, true);
  }
  if (!ex.legs || idle < 0) { ex.legs = 0; return wait(); }
  ex.order = GO; ex.who = near[idle].s.id;
  if (ex.cell) {
    if (roomBits() < me.size * 8) { ex.order = NO_ORDER; ex.legs = 0; ex.full = 1; }  // no room for the way
    return wait();
  }
  for (int r = WINDOW_R; r > 0; r -= 4) {          // the map around the place of the trip goes with the order
    copy(grid, all_);
    each([&](int x, int y) { if (!rest_[y][x] && !by(x, y, ex.tx - baseX, ex.ty - baseY, r)) grid[y][x] = 0; });
    if (store(CLIP_BITS)) break;
    dropMap(); opened = true;
    // The rest of a long way alone is too much: then the trip ends where the legs do, and goes on from there with what lies around.
    if (r < 5 && (ex.tx != cutX + baseX || ex.ty != cutY + baseY)) { wipe(rest_); ex.tx = cutX + baseX; ex.ty = cutY + baseY; r = WINDOW_R + 4; }
  }
  return wait();
}

// ---- Everybody else ----
inline bool answer();
inline Action keep() {
  if (answer()) return wait();
  int h = hostInSight();
  if (h >= 0 && me.family == PIANO && nx[h].ready && nx[h].step == 3) return done();
  if (h >= 0 && nx[h].cell && within(nx[h], ex)) {
    Extra &c = nx[h];
    if (!within(ex, c) && covers(h, c)) {          // it has everything of its part: my cell shrinks
      each([&](int x, int y) { if (inCell(c, x, y)) grid[y][x] = 0; });
      if (c.x1 < ex.x1) ex.x0 = c.x1 + 1; else ex.y0 = c.y1 + 1;
      ex.full = 0;
      store();                                     // the host has checked that the rest fits
    }
  } else if (!ex.full && h >= 0 && !nx[h].ready) absorb(KEEPER_BITS);
  bool in = atSite(2);
  int close = h >= 0 && nx[h].ready && nx[h].order == POST && near[h].s.plan.parks;  // still here: a pusher, whose pack is beside the host
  Action a = close ? toSite(1) : goTo(ex.px + SEATS[ex.seat][0] - baseX, ex.py + SEATS[ex.seat][1] - baseY);
  // A seat is nice to have, but the host must see me at all times.
  if (me.act == WALK && in && !by(me.x + DX[me.dir] + baseX, me.y + DY[me.dir] + baseY, ex.px, ex.py, 2)) { me.act = STAY; return wait(); }
  return a;
}
// Along the way that the host gave, out or back. Corners are taken exactly: the way beside a leg may be walled. Only a corner
// that is occupied counts from beside it.
inline bool atCorner() {
  int x = ex.wx - baseX, y = ex.wy - baseY;
  return nearby(x, y, antAt(x, y));
}
inline Action along(int by_) {                     // by_: 1 out, -1 back
  while (by_ > 0 ? ex.at < ex.legs && (!ex.at || atCorner()) : ex.at && atCorner()) {
    if (by_ < 0) ex.at--;
    int leg = ex.leg[ex.at], n = (leg >> 2) * by_;
    ex.wx += DX[leg & 3] * n; ex.wy += DY[leg & 3] * n; ex.since = me.T;
    if (by_ > 0) ex.at++;
  }
  int x = ex.wx - baseX, y = ex.wy - baseY;
  // Between two corners the way is straight. A bearer that has strayed, into the hollow of a crate perhaps, goes back to the last one.
  if (ex.role == CARRY && ex.at && waited() > 60 && (me.T >> 5 & 3) == 3) {   // a leg is at most 31 long, so three parts forward are enough for all of it
    int leg = ex.leg[ex.at - 1], n = leg >> 2;
    x -= DX[leg & 3] * n; y -= DY[leg & 3] * n;
  }
  return goTo(x, y);
}
inline Action goLate(int trail = 0) { dropMap(); me.phase = LATE; me.trail = trail; me.present = 0; ex = Extra{}; return wait(); }
// Who does not know the way home takes it from an ant that is on its way: from the straight between two corners that one walks on.
inline Action goHome() {
  int h = hostInSight(), t = waited();

  bool there = h >= 0 && ex.site && near[h].s.x == ex.px && near[h].s.y == ex.py;
  auto dock = [] { ex.docked = 1; ex.legs = 0; ex.since = me.T; };
  if (ex.legs && !ex.docked && !there) {           // a trip's load is frozen until it is unloaded: trimming would drop it
    Action a = along(-1);
    if (!ex.at && atCorner()) { me.act = STAY; ex.legs = 0; if (ex.site) dock(); else ex.since = me.T; return wait(); }
    if (t <= 200) return a;
    me.act = STAY; ex.legs = ex.at = 0; dropMap(); // lost the way: the room is needed to find a new one
    return wait();
  }
  // A full memory cannot hold the walls of a dead end. Whoever is under way for too long forgets the load; the depot
  // never counted on it.
  if (h < 0 && t > (ex.look ? 900 : LOST_AFTER)) { dropMap(); ex.docked = ex.look = 0; ex.since = me.T; return wait(); }
  if (there && !ex.docked) dock();
  if (!ex.docked) {
    learn(MAP_BYTES * 8);
    // In a dead end that points homewards, those behind press in and those in front cannot get out. So after a while each
    // goes its own way every now and then.
    if (me.id && me.box.w && h < 0 && t > 200 && !((me.T / 64 + me.id) % 3)) return wander();
    int hx = MID - baseX, hy = MID - baseY;
    if (!me.id && ex.site && (atSite(0) || (atSite(2) && t > 60) || (atSite(9) && t > 200))) {
      if (!atSite(0)) { ex.px = me.x + baseX; ex.py = me.y + baseY; if (ex.site < 7) ex.site++; }
      lay(MID, MID); observe(); setRole(HOST); ex.cell = 1; ex.x1 = ex.y1 = FAR_SIDE; me.last = me.T; storeNear(HOST_BITS); return wait();
    }
    if (ex.site) {
      if (atSite(2) && t > 100) { ex.site = 0; ex.since = me.T; }
      return toSite();
    }
    if (!ex.look && (nearby(hx, hy, 2) || (nearby(hx, hy, 9) && t > (me.id ? 100 : 150)))) {
      ex.look = 1; ex.since = me.T; if (me.id) { dropMap(); return wait(); }
    }
    Action a;
    if (ex.look) {
      if (me.id) { if (explore(a, hx, hy, SITE_FAR)) return a; ex.look = 0; }
      else {
        int turns = waited();
        if (explore(a, hx, hy, turns < LOOK_TURNS ? LOOK_R : SITE_FAR) && (turns < LOOK_TURNS || (turns < LOOK_MOST && chooseSite() < SITE_GOOD))) return a;
        me.act = STAY; chooseSite(); ex.site = 1; ex.look = 0; ex.since = me.T; return wait();
      }
    }
    return goTo(hx, hy, 1);
  }
  if (h >= 0 && (nx[h].ready || (nx[h].who == me.id && (nx[h].order == DROP || nx[h].order == STORED)))) dropMap();
  if (!me.box.w) { dropMap(); setRole(FREE); return wait(); }
  return toSite(1);
}
inline Action idle() {
  if (answer()) return wait();
  int h = hostInSight();
  if (h < 0 && waited() > 100) {            // went too far aside and does not find back without a map
    ex.role = HOME; ex.docked = 0; ex.since = me.T;
    return wait();
  }
  const bool piano = me.family == PIANO, mine = h >= 0 && nx[h].order && nx[h].who == me.id;
  if (h >= 0) {
    Extra &o = nx[h];
    if (piano && o.ready) {
      int k = -1;
      for (int i : upTo{4}) if (o.step && o.outId[i] == me.id) k = i;
      if (k >= 0 && o.order == POST && near[h].s.box.w && !(o.gone >> k & 1)) {
        unlay(); readCode(near[h], raw);
        me.box = near[h].s.box; me.size = near[h].s.size; me.hash = near[h].s.hash; me.whole = 1;
        me.sx = ex.px; me.sy = ex.py; me.frame |= 64; me.phase = SOKO; me.slot = k; me.trail = 0; me.wrong = o.look > 3 ? 0xFFFFFE : 0xFFFFF0; me.noticed = 0;
        soko = Soko{}; soko.job = MEET; soko.moved = 128 | 128 << 8; soko.first = o.look & 3;
        if (o.crew == INSPECT) { soko.first = k; me.wrong = INSPECTION; }
        soko.since = me.last = me.T; ex = Extra{};
        return wait();
      }
      if (!o.step || k >= 0) { if (k >= 0) me.noticed |= 1; ex.full = 0; return o.step == 3 ? done() : atSite(0) ? walk((me.id + me.T) & 3) : toSite(k < 0 || o.step == 4 ? 1 : 2); }
      ex.full = me.present = 1;
    } else {
      if (o.ready) me.present = 1;                 // tells the others that everyone is wanted at the depot
      if (mine && (o.order == GO || (o.order == TAKE && o.cell))) {
        copyGrid(h);
        if (o.order == GO) {                       // with what the depot knows around the place of the trip
          takeWay(o); ex.role = OUT; ex.at = 0; ex.wx = ex.px; ex.wy = ex.py;
          if (!store()) dropMap();
        } else {
          ex.role = KEEP; takeCell(o); ex.seat = o.seat;
          store();
        }
        return wait();
      }
      if (!o.complete || o.ready) {
        int free = 0, loads = 0;                   // enough others wait for orders, and some cannot get in with what they bring
        for (int i : upTo{nears}) if (friendly(i)) { free += nx[i].role == FREE && near[i].s.id < me.id; loads += nx[i].role == HOME; }
        ex.full = piano && !o.ready && !mine && free > 2 && loads > 2;
      } else if (!me.present) ex.full = 1;
    }
  }
  bool asked = false;                              // someone on the way home may be stuck behind me
  for (int i : upTo{nears}) { asked |= nx[i].role == HOME; if (!piano && nx[i].role == FREE && friendly(i) && near[i].s.present) { me.present = 1; ex.full = 0; } }
  // Nothing to explore: out of the way of those who come home, but back every now and then for news.
  if (ex.full && !mine && ((piano && me.present) || ((me.T >> 5) + me.id) % 4)) {
    if (piano && me.present && (!atSite(4) || waited() > 80)) return goLate(1);
    if (asked) return walk((me.id + me.T / 5 * 3) & 3);
    return towards(search(me.x, me.y, [](int x, int y) { return !(grid[y][x] & WALL) && !antAt(x, y) && !(inView(x, y) && (seenAt(x, y) == Object::Wall || crateAt(x, y))); }, [](int x, int y) { return !by(x + baseX, y + baseY, ex.px, ex.py, 4); }));
  }
  return toSite(h < 0 ? 1 : 2);
}
