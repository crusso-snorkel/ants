// Stage B, for mazes whose map fits in no single memory. Ants meet at a depot, where each keeper holds a part of the map and the
// host sends the others to where the map ends. This file: finding the depot, storing, trips, and knowing that the map is complete.
#pragma once
#include "crew.hpp"

static unsigned char (&all_)[S][S] = tileCrate;    // what the depot knows; findCrates() overwrites it
template <class F> void each(F f) { for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) f(x, y); }
inline bool atSite(int r) { return by(me.x + baseX, me.y + baseY, ex.px, ex.py, r); }
inline Action toSite(int close = 0) { return goTo(ex.px - baseX, ex.py - baseY, close); }
inline bool seated() { return ex.role >= KEEP; }
inline int roomBits() {                            // for the map, whatever this turn's action adds
  State s = me; s.act = WALK; s.box.w = 1;
  BitCount c; fields(c, s); extra(c, ex);
  return CAPACITY - c.n - (ex.site ? 0 : 20);      // it may hear of the depot at any time
}
inline void dropMap() { me.box = Rect{}; me.size = me.hash = me.whole = 0; opened = false; }
inline bool store(int limit = MAP_BYTES * 8) {     // the grid becomes my map, if it fits
  Rect b = knownBox();
  if (!b.w) { dropMap(); return true; }
  int room = roomBits();
  if (limit > room) limit = room;
  if (!holds(b)) return false;
  encodeGrid(b);
  if (codeSize < 0 || codeSize * 8 > limit) return false;
  __builtin_memcpy(raw, code, codeSize);
  me.size = codeSize; me.box = b; me.hash = hashGrid(b, baseX, baseY);
  return true;
}
// Everything but floor that can be walked to, crates and the walls around both goes back to unknown. Wall texture that nobody can
// touch is a quarter of a map. sides: walls only where they touch floor with a side: what a finished map says of others is a guess.
inline void skin(bool sides = false) {
  search(me.x, me.y, [](int a, int b) { return floorAt(a, b) && !startCrate(a, b); }, nowhere);
  for (int b = 1; b < S - 1; b++) for (int a = 1; a < S - 1; a++) {
    if (!grid[b][a] || seen[b][a] || (grid[b][a] & CRATE)) continue;
    bool touched = false;
    for (int i = 0; i < 9; i++) if (!sides || i & 1) { int u = a + i % 3 - 1, v = b + i / 3 - 1; touched |= seen[v][u] || (grid[v][u] & CRATE); }
    if (!touched || (grid[b][a] & 3) == FLOOR) grid[b][a] = 0;
  }
}
inline void keepAround(int cx, int cy, int r) { each([&](int x, int y) { if (!by(x, y, cx, cy, r)) grid[y][x] = 0; }); }
// Lays the grid so that my map and the frame place (fx, fy) are on it.
inline bool lay(int fx, int fy) {
  shift(me, baseX, baseY); baseX = baseY = 0;      // back to the frame, if the grid was laid already
  Rect r = surroundings(), with = r;
  with.add(fx, fy);
  // At the depot the window must hold everyone's tiles, or those outside it would be overlooked.
  if (ex.role >= HOME && ex.role != OUT && ex.role != WORK && !(ex.role == HOME && ex.legs)) for (int i = 0; i < nears; i++)
    if (!near[i].s.frame && !me.frame && nx[i].role >= HOME) with.add(near[i].s.box);
  if (with.w <= SPAN && with.h <= SPAN) r = with;
  if (r.w > SPAN || r.h > SPAN) return false;
  layGrid(r); readMap();
  return opened = true;
}
// Stores the grid without walls that nobody can touch. Too full: what lies farthest away is forgotten, nobody counts on it.
inline void storeNear(int limit) {
  skin();
  for (int r = 72; !store(limit) && r > 4; r -= 4) { keepAround(me.x, me.y, r); skin(); }
}
inline bool learn(int limit, bool forget = true) { // my view goes into my map
  changed = moved = false;
  observe();
  if (!changed) return true;
  if (forget) { storeNear(limit); return true; }
  skin();
  if (store(limit)) return true;
  readMap();                                       // on a trip: what is known holds the way back
  return false;
}
// Too full, and not known to be a maze yet: stay in stage A and look on, with what lies nearby.
inline void makeRoom() { readMap(); observe(); storeNear(WANDER_BITS); }
inline void setRole(int role) {
  Extra was = ex;
  ex = Extra{}; ex.role = role; ex.site = was.site; ex.px = was.px; ex.py = was.py; ex.since = me.T;
}
inline void enterDepot() {                         // from stage A: its map or plan did not fit, or it met a depot ant
  bool whole = me.whole;
  me.phase = DEPOT; me.why = NONE; me.plan = Plan{}; me.present = me.whole = me.acks = 0;
  ex = Extra{}; setRole(me.frame ? WANDER : HOME);
  if (!openMap()) return dropMap();
  if (whole) skin(true);
  storeNear(WANDER_BITS);
}

// One step towards a grid place, around ants in sight. Known floor first, then unknown tiles count as open too.
inline Action goTo(int gx, int gy, int close) {
  auto goal = [&](int x, int y) { return by(x, y, gx, gy, close); };
  if (goal(me.x, me.y)) return wait();
  // Two ants that wait for each other, or dodge in step, would do so for good. Without progress for a while, an ant now
  // and then takes some steps in a direction that depends on its ID and the time.
  unsigned dice = (unsigned)(me.id * 31 + (me.T >> 3)) * 2654435761u >> 16;
  if (!seated() && (me.T - me.last > 10 || me.T - ex.since > 60) && dice % 3 == 0 && crowded(me.x, me.y)) {
    Action a = walk(dice >> 4 & 3);
    if (me.act == WALK) return a;
  }
  for (int how = standsFirm() ? 2 : 0; how < 4; how++) {
    int at = search(me.x, me.y, [&](int x, int y) {
      if (crateAt(x, y) || (grid[y][x] & (CRATE | WALL)) || (inView(x, y) && seenAt(x, y) == Object::Wall)) return false;
      return ((how & 1) || floorAt(x, y)) && (how > 1 || !antAt(x, y));
    }, goal);
    if (at >= 0) { int k = way[at / S][at % S]; return k < 4 ? walk(k) : wait(); }
  }
  return wait();
}
// Looks for the others: towards unknown floor, but with one direction in mind for a while, not in circles.
inline Action wander() {
  int d = ((unsigned)(me.id * 7 + me.T / 220) * 2654435761u >> 20) & 7, best = -1, score = -(1 << 30);
  int n = -1 - search(me.x, me.y, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y) && !crateAt(x, y) && !antAt(x, y); }, nowhere);
  for (int i = 0; i < n; i++) {
    int x = order[i] % S, y = order[i] / S;
    if (grid[y - 1][x] && grid[y + 1][x] && grid[y][x - 1] && grid[y][x + 1]) continue;
    int u = x - me.x, v = y - me.y, value = (d < 2 ? u : d < 4 ? v : d < 6 ? u + v : u - v) * (d & 1 ? 2 : -2) - dist[y][x];
    if (value > score) { score = value; best = order[i]; }
  }
  int k = best < 0 ? 4 : way[best / S][best % S];
  return k < 4 ? walk(k) : wait();
}

// ---- What the ants in sight keep ----
inline bool inCell(const Extra &c, int x, int y) {  // grid tile
  x += baseX; y += baseY;
  return c.cell && x >= c.x0 && x <= c.x1 && y >= c.y0 && y <= c.y1;
}
inline bool within(const Extra &a, const Extra &b) { return a.x0 >= b.x0 && a.y0 >= b.y0 && a.x1 <= b.x1 && a.y1 <= b.y1; }
inline bool friendly(int i) { return !near[i].s.frame && near[i].s.epoch == me.epoch && near[i].s.phase == DEPOT; }
inline bool keeps(int i) { return friendly(i) && nx[i].role == KEEP; }
inline bool docks(int i) {                         // stands still with a load to unload, and knows where it is
  return friendly(i) && nx[i].role == HOME && nx[i].docked && near[i].s.act == STAY && near[i].s.x == me.x + baseX + near[i].u && near[i].s.y == me.y + baseY + near[i].v;
}
inline int find(int id) { for (int i = 0; i < nears; i++) if (near[i].s.id == id && friendly(i)) return i; return -1; }
inline int hostInSight() { for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role == HOST) return i; return -1; }
inline void readCode(int i, unsigned char *to) {   // neighbour i's coded map
  const Neighbour &n = near[i];
  Reader<ants::Snapshot> r{sense(n.u, n.v).memory};
  r.key = n.key; r.left = n.left; r.value = n.value;
  for (int j = 0; j < n.s.size && j < MAP_BYTES; j++) { int b; r(b, 8); to[j] = b; }
}
template <class F> void eachTile(int i, F f) {     // f(grid x, grid y, value) for every tile that neighbour i knows
  const Rect &b = near[i].s.box;
  if (!b.w || b.w > S || b.h > S) return;
  readCode(i, code); codeSize = near[i].s.size;
  decode(b.w, b.h);
  for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) {
    int gx = b.x + x - baseX, gy = b.y + y - baseY;
    if (cells[y][x] && inside(gx, gy)) f(gx, gy, (int)cells[y][x]);
  }
}
inline void copyGrid(int i) {
  __builtin_memset(grid, 0, sizeof grid);
  eachTile(i, [](int x, int y, int v) { grid[y][x] = v; });
}
// Does neighbour i keep every tile of my grid that lies in cell c?
inline bool covers(int i, const Extra &c) {
  __builtin_memset(spare_, 0, sizeof spare_);
  eachTile(i, [](int x, int y, int v) { spare_[y][x] = v; });
  bool all = true;
  each([&](int x, int y) { all = all && (!grid[y][x] || !inCell(c, x, y) || spare_[y][x] == grid[y][x]); });
  return all;
}
// Takes in what unloading ants bring for my cell. One load at a time, whole or not at all.
inline void absorb(int limit) {
  for (int i = 0; i < nears; i++) {
    if (!docks(i) && !(friendly(i) && nx[i].role == HOST && nx[i].order == MAIL)) continue;
    __builtin_memcpy(spare_, grid, sizeof grid);
    bool more = false, bad = false;
    eachTile(i, [&](int x, int y, int v) {
      if (!inCell(ex, x, y)) return;
      if (!grid[y][x]) { grid[y][x] = v; more = true; } else bad |= grid[y][x] != v;
    });
    if (bad || (more && !store(limit))) { ex.full |= !bad; __builtin_memcpy(grid, spare_, sizeof grid); }
  }
}

// ---- The host ----
// Seats: two sides first, then the corners of the other two, whose middle stays open as a way in. The inner ring only if walls take the rest.
static const signed char SEATS[18][2] = {{-2,-2},{2,2},{-2,2},{2,-2},{-2,-1},{2,1},{-2,1},{2,-1},{-2,0},{2,0},{-1,-2},{1,2},{-1,2},{1,-2},{-1,-1},{1,1},{-1,1},{1,-1}};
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
inline int chooseSite() {                          // an open 5x5 in open country: narrow ways out would jam
  int bx = me.x, by_ = me.y, best = 0, top = 0;
  avoidNothing();
  for (int turn = me.moves / 2; turn >= 0; turn--) {  // after two depots that failed the next best place, well away from the last
    int sx = bx, sy = by_;
    best = -1000;
    const int n = -1 - search(me.x, me.y, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y); }, nowhere);
    for (int i = 0; i < n; i++) {
      int x = order[i] % S, y = order[i] / S, value = -dist[y][x] / 4;
      if (dist[y][x] > SITE_WAY) break;
      if (avoid[y][x] || !by(x, y, MID - baseX, MID - baseY, SITE_FAR)) continue;
      for (int v = -SITE_VIEW; v <= SITE_VIEW; v++) for (int u = -SITE_VIEW; u <= SITE_VIEW; u++)
        if (inside(x + u, y + v) && seen[y + v][x + u]) value += by(u, v, 0, 0, 2) ? 14 : by(u, v, 0, 0, 4) ? 4 : 1;
      if (value > best) { best = value; bx = x; by_ = y; }
    }
    if (top < best) top = best;
    if (best * 4 < top * 3) { bx = sx; by_ = sy; best = top; break; }  // but not a much worse one
    if (turn) avoidTile(bx, by_, 5);
  }
  ex.px = bx + baseX; ex.py = by_ + baseY;
  return best;
}
inline void becomeHost() {
  lay(MID, MID);
  observe(); skin();
  setRole(HOST);
  ex.cell = 1; ex.x1 = ex.y1 = FAR_SIDE; me.last = me.T;
  for (int r = 60; !store(HOST_BITS) && r > 4; r -= 3) keepAround(ex.px - baseX, ex.py - baseY, r);
}
inline void collect() {                            // all_: the union of everything kept
  __builtin_memset(all_, 0, sizeof all_);
  if (ex.cell) __builtin_memcpy(all_, grid, sizeof all_);
  for (int i = 0; i < nears; i++) if (keeps(i) && nx[i].cell) eachTile(i, [&](int x, int y, int v) { if (inCell(nx[i], x, y)) all_[y][x] = v; });
}
inline bool seatAt(int x, int y) {
  for (int j = 0; j < nears; j++) if (keeps(j) && (by(x, y, me.x + SEATS[nx[j].seat][0], me.y + SEATS[nx[j].seat][1], 0) || by(x, y, me.x + near[j].u, me.y + near[j].v, 0))) return true;
  return false;
}
inline int freeSeat() {                            // the one that cuts off the least floor around the depot. all_: the map
  int best = -1, most = -1;
  for (int i = 0; i < 18; i++) {
    int x = me.x + SEATS[i][0], y = me.y + SEATS[i][1];
    auto used = [&](int a, int b) {
      return (inView(a, b) && (seenAt(a, b) == Object::Wall || seenAt(a, b) == Object::BlockA)) || seatAt(a, b);
    };
    if (used(x, y)) continue;
    int n = -1 - search(me.x, me.y, [&](int a, int b) { return (all_[b][a] & 7) == FLOOR && by(a, b, me.x, me.y, 9) && !by(a, b, x, y, 0) && !used(a, b); }, nowhere);
    if (n > most) { most = n; best = i; }
  }
  return best;
}
// The direction of the last step towards (x, y) in the last search, 4 at its start. k: preferred, if there is a choice.
inline int lastStep(int x, int y, int k = 0) {
  auto down = [&](int d) { int a = x - DX[d], b = y - DY[d]; return seen[b][a] && dist[b][a] == dist[y][x] - 1; };
  if (!dist[y][x]) return 4;
  if (!down(k)) for (k = 0; k < 4 && !down(k);) k++;
  return k;
}
// Writes the way to (x, y) that the last search found, as straight legs. False, and no legs, if they are too many.
inline bool writeLegs(int x, int y) {
  static unsigned char back[MOST_ROUTE];
  int n = 0, k = 0;
  for (; dist[y][x]; x -= DX[k], y -= DY[k]) {     // backwards, turning as rarely as possible
    int d = lastStep(x, y, k);
    if (!n || d != k || back[n - 1] >> 2 == 31) {
      if (n == MOST_ROUTE) return ex.legs = 0;
      back[n++] = d;
    }
    back[n - 1] += 4; k = d;
  }
  ex.legs = n;
  for (int i = 0; i < n; i++) ex.leg[i] = back[n - 1 - i];
  return true;
}
// Chooses a place for a trip and writes the way there: a near edge of the map away from other trips, or just any place.
// Returns false if the map has no edge. No legs: nothing within reach of a route.
#ifndef SAME_WAY
#define SAME_WAY 3
#endif
inline bool planTrip(bool patrol) {
  int skip[6][2], skips = 0;                       // the way leads around the seats: whoever walks it has no map of the depot
  auto open = [](int x, int y) { return (all_[y][x] & 7) == FLOOR && !seatAt(x, y); };
  int n = -1 - search(me.x, me.y, open, nowhere);
  bool any = false;
  while (true) {
    int best = -1, score = -(1 << 30);
    for (int i = 0; i < n; i++) {
      int x = order[i] % S, y = order[i] / S, apart = 30;
      if (!patrol && all_[y - 1][x] && all_[y + 1][x] && all_[y][x - 1] && all_[y][x + 1]) continue;
      any = true;
      bool no = false;
      for (int j = 0; j < skips; j++) no |= by(x, y, skip[j][0], skip[j][1], 8);
      if (no) continue;
      int same = 0;                                // ants already on their way there: too many would jam the lanes
      for (int j = 0; j < ex.outs; j++) {
        int a = ex.outX[j] * 8 + 4 - baseX, b = ex.outY[j] * 8 + 4 - baseY;
        same += by(a, b, x, y, 12);
        while (apart && by(a, b, x, y, apart - 1)) apart--;
      }
      if (same >= SAME_WAY + (me.T - me.last) / (PATIENCE / 2)) continue;
      int value = patrol ? (int)((order[i] * 2654435761u + me.T * 40503u) >> 16 & 0xFFF) + (dist[y][x] > 30) * 5000 : apart * 8 - dist[y][x];
      if (value > score) { score = value; best = order[i]; }
    }
    if (best < 0) return any;
    int x = best % S, y = best / S;
    ex.tx = x + baseX; ex.ty = y + baseY;
    if (writeLegs(x, y) || skips == 6) return true;
    skip[skips][0] = x; skip[skips++][1] = y;
  }
}
// Cuts a full cell in two, through the middle of its tiles and of the loads that are waiting. False if there is no such cut.
inline bool halve(int keeper) {
  Extra c = nx[keeper];
  static int along[2][S];
  __builtin_memset(along, 0, sizeof along);
  copyGrid(keeper);
  int sum = 0;
  Rect r{};
  for (int i = 0; i < nears; i++) if (i == keeper || docks(i)) eachTile(i, [&](int x, int y, int) {
    if (inCell(c, x, y)) { along[0][x]++; along[1][y]++; sum++; r.add(x, y); }
  });
  __builtin_memcpy(spare_, grid, sizeof grid);
  bool tall = r.w <= r.h;
  for (int part = 8; part > 0; part--) {           // half, or less if I cannot hold half of it
    int have = 0, cut = tall ? r.y : r.x;
    while (have * 16 < sum * part) have += along[tall][cut++];
    ex.cell = 1; ex.full = 0; ex.x0 = c.x0; ex.y0 = c.y0; ex.x1 = c.x1; ex.y1 = c.y1;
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
static int hostMissing;                            // for the simulation's report

inline Action handOut();
inline Action host() {
  if (!atSite(0) && !antAt(ex.px - baseX, ex.py - baseY) && (me.T & 7)) return toSite();  // back from a reset that did not come about
  if (ex.ready) return handOut();
  int before = me.present;
  me.present |= 1;
  for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role >= HOME) {
    me.present |= 1 << near[i].s.id;               // it knows this frame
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
      for (int j = 0; j < nears; j++) full |= keeps(j) && nx[j].full;
      collect();
      each([&](int x, int y) { kept = kept && (!grid[y][x] || grid[y][x] == all_[y][x]); });
      if (kept) me.last = me.T;                    // next turn: is anything left of the load?
      if (kept || full) forget();                  // full: first divide a cell, then once more
      else if (me.T - ex.since > 12) { forget(); ex.order = DROP; }  // it contradicts what is kept
    } else if (role != HOME) forget();
    if (ex.order) return wait();
  }
  int leaving = 0, split = -1, idle = -1, stuck = -1, load = -1, seats = 1;
  for (int i = 0; i < nears; i++) if (friendly(i)) {
    const Extra &o = nx[i];
    leaving += o.role == OUT;
    if (o.role == KEEP) {
      seats++;
      if (o.full) split = i;
      if (o.cell && ex.cell && within(ex, o)) return wait();  // a cell is being divided
    }
    if (o.role == FREE && (idle < 0 || near[i].s.id < near[idle].s.id)) idle = i;
    if (docks(i) && (load < 0 || o.since < nx[load].since)) load = i;
    if (docks(i) && me.T - o.since > 24 && (stuck < 0 || near[i].s.id < near[stuck].s.id)) stuck = i;
  }
  collect();
  const int seat = idle < 0 ? -1 : freeSeat();
  bool spare = count(me.present) - seats > 2, taker = idle >= 0 && seat >= 0 && spare;  // never the last two who can look for others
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
  else if (load >= 0) {                            // show the longest waiting load to all keepers, less what they have
    collect();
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
  bool found = planTrip(false);
  ex.complete = !found;
  if (!found) {
    int marks = 0;
    each([&](int x, int y) { marks |= all_[y][x] & GOAL; });
    if (!marks) return wait();
    bool own = ex.cell;
    if (own) __builtin_memcpy(spare_, grid, sizeof grid);
    __builtin_memcpy(grid, all_, sizeof grid);
    crates = 0;
    fillGrid(); findCrates(knownBox());
    int missing = (1 << teamSize()) - 1 & ~me.present;
    hostMissing = count(missing);
    if (own) __builtin_memcpy(grid, spare_, sizeof grid);
    // Whoever has not come after a long time will not come. The pushers and one bearer per pack are enough to go on.
    bool long_ = me.T - me.last > PATIENCE;
    if ((!missing && !ex.outs) || (long_ && (!missing || count(me.present) >= 6))) {
      if (ex.cell) return idle >= 0 && seat >= 0 ? give() : wait();  // the posters need all of my memory
      ex.ready = 1; ex.team = me.present; ex.step = ex.packs = ex.crew = ex.gone = ex.seat = 0; forget(); me.last = me.T;
      return wait();
    }
    if (!missing || idle < 0) return wait();       // nobody else is sent out; the last ones are on their way
    collect();
    planTrip(true);
  }
  if (!ex.legs || idle < 0) { ex.legs = 0; return wait(); }
  ex.order = GO; ex.who = near[idle].s.id;
  if (ex.cell) {
    if (roomBits() < me.size * 8) { ex.order = NO_ORDER; ex.legs = 0; ex.full = 1; }  // no room for the way
    return wait();
  }
  for (int r = WINDOW_R; r > 0; r -= 4) {          // the map around the place of the trip goes with the order
    __builtin_memcpy(grid, all_, sizeof grid);
    keepAround(ex.tx - baseX, ex.ty - baseY, r);
    if (store(CLIP_BITS)) break;
    dropMap(); opened = true;
  }
  return wait();
}

// ---- Everybody else ----
inline bool answer();
inline Action keep() {
  if (answer()) return wait();
  int h = hostInSight();
  if (h >= 0 && nx[h].cell && within(nx[h], ex)) {
    const Extra &c = nx[h];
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
  return by(me.x, me.y, x, y, 0) || (by(me.x, me.y, x, y, 1) && antAt(x, y));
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
  if (ex.role == CARRY && ex.at && me.T - ex.since > 60 && me.T >> 5 & 1) {
    int leg = ex.leg[ex.at - 1], n = leg >> 2;
    x -= DX[leg & 3] * n; y -= DY[leg & 3] * n;
  }
  return goTo(x, y);
}
inline Action follow() {
  Action a = along(1);
  if ((ex.at < ex.legs || !atCorner()) && me.T - ex.since <= 300) return a;
  me.act = STAY; ex.role = WORK; ex.since = me.T;
  return wait();
}
inline Action work() {
  Action a = wait();
  if (!learn(MAP_BYTES * 8, false) || !explore(a, ex.tx - baseX, ex.ty - baseY, WINDOW_R) || me.size * 8 > roomBits() - 120 || me.T - ex.since > 900) {
    me.act = STAY; ex.role = HOME; ex.docked = 0; ex.since = me.T;
    return wait();
  }
  return a;
}
inline Action goHome() {
  int h = hostInSight(), t = me.T - ex.since;
  bool there = h >= 0 && ex.site && near[h].s.x == ex.px && near[h].s.y == ex.py;
  auto dock = [] { ex.docked = 1; ex.legs = 0; ex.since = me.T; };
  if (ex.legs && !ex.docked && !there) {           // a trip's load is frozen until it is unloaded: trimming would drop it
    Action a = along(-1);
    if (!ex.at && atCorner()) { me.act = STAY; dock(); return wait(); }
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
    if (me.id && h < 0 && t > 200 && !((me.T / 64 + me.id) % 3)) return wander();
    int hx = MID - baseX, hy = MID - baseY;
    if (!me.id && ex.site) {                       // someone stands there and will not move: then it is here
      if (atSite(0) || (atSite(2) && t > 60) || (atSite(9) && t > 200)) {
        if (!atSite(0)) { ex.px = me.x + baseX; ex.py = me.y + baseY; if (ex.site < 7) ex.site++; }
        becomeHost(); return wait();
      }
    } else if (!me.id) {                           // first a look around: the depot needs an open place, and all others need the depot
      if (!ex.look && (by(me.x, me.y, hx, hy, 2) || (by(me.x, me.y, hx, hy, 9) && t > 150))) { ex.look = 1; ex.since = me.T; }
      if (ex.look) {
        Action a;
        const int turns = me.T - ex.since;         // longer, and farther out, if there is nothing good near the start
        if (explore(a, hx, hy, turns < LOOK_TURNS ? LOOK_R : SITE_FAR) && (turns < LOOK_TURNS || (turns < LOOK_MOST && chooseSite() < SITE_GOOD))) return a;
        me.act = STAY; chooseSite(); ex.site = 1; ex.look = 0; ex.since = me.T; return wait();
      }
    }
    if (ex.site) {
      if (atSite(2) && t > 100) { ex.site = 0; ex.since = me.T; }  // nobody here
      return toSite();
    }
    // Ant 0 is not at its start, and nobody has said where the depot is: look around there.
    // With an empty map, so that every tile is seen anew.
    if (!ex.look && (by(me.x, me.y, hx, hy, 2) || (by(me.x, me.y, hx, hy, 9) && t > 100))) { ex.look = 1; ex.since = me.T; dropMap(); return wait(); }
    Action a;
    if (ex.look) { if (explore(a, hx, hy, SITE_FAR)) return a; ex.look = 0; }
    return goTo(hx, hy, 1);
  }
  if (h >= 0 && (nx[h].ready || (nx[h].who == me.id && (nx[h].order == DROP || nx[h].order == STORED)))) dropMap();
  if (!me.box.w) { dropMap(); setRole(FREE); return wait(); }
  return toSite(1);
}
inline Action idle() {
  if (answer()) return wait();
  int h = hostInSight();
  if (h < 0 && me.T - ex.since > 100) {            // went too far aside and does not find back without a map
    ex.role = HOME; ex.docked = 0; ex.since = me.T;
    return wait();
  }
  bool mine = h >= 0 && nx[h].order && nx[h].who == me.id;
  if (h >= 0) {
    const Extra &o = nx[h];
    if (o.ready) me.present = 1;                   // tells the others that everyone is wanted at the depot
    if (mine && (o.order == GO || (o.order == TAKE && o.cell))) {
      copyGrid(h);
      if (o.order == GO) {                         // with what the depot knows around the place of the trip
        ex.role = OUT; ex.tx = o.tx; ex.ty = o.ty; ex.legs = o.legs; ex.at = 0; ex.wx = ex.px; ex.wy = ex.py;
        __builtin_memcpy(ex.leg, o.leg, sizeof o.leg);
        if (!store()) dropMap();
      } else {
        ex.role = KEEP; ex.cell = 1; ex.full = 0; ex.x0 = o.x0; ex.y0 = o.y0; ex.x1 = o.x1; ex.y1 = o.y1; ex.seat = o.seat;
        store();
      }
      return wait();
    }
    if (!o.complete || o.ready) ex.full = 0; else if (!me.present) ex.full = 1;
  }
  bool asked = false;                              // someone on the way home may be stuck behind me
  for (int i = 0; i < nears; i++) { asked |= nx[i].role == HOME; if (nx[i].role == FREE && friendly(i) && near[i].s.present) { me.present = 1; ex.full = 0; } }
  // Nothing to explore: out of the way of those who come home, but back every now and then for news.
  if (ex.full && !mine && ((me.T >> 5) + me.id) % 4) {
    if (asked) return walk((me.id + me.T / 5 * 3) & 3);
    auto roomy = [](int x, int y) {
      if (by(x + baseX, y + baseY, ex.px, ex.py, 4)) return false;
      for (int i = 0; i < 9; i++) { int a = x + i % 3 - 1, b = y + i / 3 - 1; if ((grid[b][a] & 3) == WALL || (inView(a, b) && seenAt(a, b) == Object::Wall)) return false; }
      return true;
    };
    int at = search(me.x, me.y, [](int x, int y) { return (grid[y][x] & 3) != WALL && !antAt(x, y) && !(inView(x, y) && (seenAt(x, y) == Object::Wall || crateAt(x, y))); }, roomy);
    return at >= 0 && way[at / S][at % S] < 4 ? walk(way[at / S][at % S]) : wait();
  }
  return toSite(h < 0 ? 1 : 2);
}
