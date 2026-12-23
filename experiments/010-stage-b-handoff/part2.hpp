// Stage B, part 2: finding each other, the depot, trips, and knowing that the map is complete.
static unsigned char (&all_)[S][S] = tileCrate;    // what the depot knows; findCrates() overwrites it
static int shed;                                   // for the simulation's report
inline bool seated(int role) { return role >= KEEP; }
inline int roomBits() {                            // for the map, whatever this turn's action adds
  State s = me; s.act = WALK; s.box.w = 1; BitCount c; extra(c, ex);
  return CAPACITY - stateBits(s) - c.n - (ex.site ? 0 : 20);  // it may hear of the depot at any time
}
inline void dropMap() { me.box = Rect{}; me.size = me.hash = me.whole = 0; opened = false; }
inline bool store(int limit) {                     // the grid becomes my map, if it fits
  Rect b = knownBox();
  if (!b.w) { dropMap(); return true; }
  int room = roomBits(); if (limit > room) limit = room;
  if (!holds(b)) return false;
  encodeGrid(b);
  if (codeSize < 0 || codeSize * 8 > limit) return false;
  __builtin_memcpy(raw, code, codeSize);
  me.size = codeSize; me.box = b; me.hash = hashGrid(b, baseX, baseY);
  return true;
}
// Everything but floor that can be walked to from (x, y), crates and the walls around both goes back to
// unknown. Wall texture that nobody can touch is a quarter of a map.
inline void skin(int x, int y) {
  search(x, y, [](int a, int b) { return floorAt(a, b) && !startCrate(a, b); }, nowhere);
  for (int b = 1; b < S - 1; b++) for (int a = 1; a < S - 1; a++) {
    if (!grid[b][a] || seen[b][a] || (grid[b][a] & CRATE)) continue;
    bool near_ = false;
    for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) near_ |= seen[b + v][a + u] || (grid[b + v][a + u] & CRATE);
    if (!near_ || (grid[b][a] & 3) == FLOOR) grid[b][a] = 0;
  }
}
// Lays the grid so that my map and the frame place (fx, fy) are on it.
inline bool lay(int fx, int fy) {
  shift(me, baseX, baseY); baseX = baseY = 0;      // back to the frame, if the grid was laid already
  Rect r = surroundings();
  Rect with = r; with.add(fx, fy);
  // At the depot the window must hold everyone's tiles, or those outside it would be overlooked.
  if (ex.role >= HOME && ex.role != OUT && ex.role != WORK && !(ex.role == HOME && ex.legs)) for (int i = 0; i < nears; i++)
    if (near[i].s.frame == 0 && me.frame == 0 && near[i].s.box.w && nx[i].role >= HOME) with.add(near[i].s.box);
  if (with.w <= SPAN && with.h <= SPAN) r = with;
  if (r.w > SPAN || r.h > SPAN) return false;
  layGrid(r); readMap(); opened = true;
  return true;
}
// Too full: what lies farthest away is forgotten. Nobody counts on it.
inline bool shrink(int limit) {
  for (int r = 72; r > 4; r -= 4) {
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++)
      if (x < me.x - r || x > me.x + r || y < me.y - r || y > me.y + r) grid[y][x] = 0;
    skin(me.x, me.y);
    if (store(limit - 160)) return true;
  }
  return false;
}
// My view goes into my map. When it is too full, what lies farthest away is forgotten: nobody counts on it.
inline bool learn(int limit, bool forget = true) {
  changed = moved = false;
  observe();
  if (!changed) return true;
  skin(me.x, me.y);
  if (store(limit)) return true;
  if (!forget) { readMap(); return false; }        // on a trip: what is known holds the way back
  return shrink(limit);
}
// Too full, and not known to be a maze yet: stay in stage A and look on, with what lies nearby.
inline void makeRoom() { readMap(); observe(); skin(me.x, me.y); if (!store(WANDER_BITS)) shrink(WANDER_BITS); }
inline void enterDepot() {                         // from stage A: its map did not fit any more, or it met a depot ant
  bool whole = me.whole;
  me.phase = DEPOT; me.why = NONE; me.plan = Plan{}; me.present = me.whole = me.acks = 0;
  ex = Extra{}; ex.role = me.frame ? WANDER : HOME; ex.since = me.T;
  if (!opened && !openMap()) { dropMap(); return; }
  if (whole) dropMap(); else { skin(me.x, me.y); if (!store(WANDER_BITS)) shrink(WANDER_BITS); }
}

// One step towards a grid place, around ants in sight. Known floor first, then unknown tiles count as open too.
inline Action goTo(int gx, int gy, int close) {
  auto goal = [&](int x, int y) { return x - gx <= close && gx - x <= close && y - gy <= close && gy - y <= close; };
  if (goal(me.x, me.y)) return wait();
  // Two ants that wait for each other, or dodge in step, would do so for good. Without progress for a while, an ant now
  // and then takes some steps in a direction that depends on its ID and the time.
  unsigned dice = (unsigned)(me.id * 31 + (me.T >> 3)) * 2654435761u >> 16;
  bool company = false;                            // alone, a random step only leads off the way
  for (int i = 0; i < nears; i++) company |= near[i].u < 2 && near[i].u > -2 && near[i].v < 2 && near[i].v > -2;
  if (company && !seated(ex.role) && (me.T - me.last > 10 || me.T - ex.since > 60) && dice % 3 == 0) {
    Action a = walk(dice >> 4 & 3);
    if (me.act == WALK) return a;
  }
  for (int how = standsFirm() ? 2 : 0; how < 4; how++) {
    int at = search(me.x, me.y, [&](int x, int y) {
      if (crateAt(x, y) || (grid[y][x] & CRATE) || (grid[y][x] & 3) == WALL || (inView(x, y) && seenAt(x, y) == Object::Wall)) return false;
      return ((how & 1) || floorAt(x, y)) && (how > 1 || !antAt(x, y));
    }, goal);
    if (at >= 0) { int k = way[at / S][at % S]; return k < 4 ? walk(k) : wait(); }
  }
  return wait();
}
inline Action exploreNear(int cx, int cy, int r, bool &none) {
  int at = -1;
  for (int how = standsFirm(); how < 2 && at < 0; how++) at = search(me.x, me.y, [&](int x, int y) {
    return floorAt(x, y) && !startCrate(x, y) && !crateAt(x, y) && (how || !antAt(x, y));
  }, [&](int x, int y) {
    return x - cx <= r && cx - x <= r && y - cy <= r && cy - y <= r && (!grid[y - 1][x] || !grid[y + 1][x] || !grid[y][x - 1] || !grid[y][x + 1]);
  });
  none = at < 0;
  if (none) return wait();
  int k = way[at / S][at % S];
  return k < 4 ? walk(k) : wait();
}
// Looks for the others: towards unknown floor, but with one direction in mind for a while, not in circles.
inline Action wander() {
  int k = ((unsigned)(me.id * 7 + me.T / 220) * 2654435761u >> 20) & 7, u = (k % 4 != 2) * (k < 2 || k > 6 ? 1 : k == 2 || k == 6 ? 0 : -1), v = k == 0 || k == 4 ? 0 : k < 4 ? 1 : -1;
  int best = -1, score = -(1 << 30);
  int n = -1 - search(me.x, me.y, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y) && !crateAt(x, y) && !antAt(x, y); }, nowhere);
  for (int i = 0; i < n; i++) {
    int x = order[i] % S, y = order[i] / S;
    if (grid[y - 1][x] && grid[y + 1][x] && grid[y][x - 1] && grid[y][x + 1]) continue;
    int value = 2 * ((x - me.x) * u + (y - me.y) * v) - dist[y][x];
    if (value > score) { score = value; best = order[i]; }
  }
  if (best < 0) return wait();
  int d = way[best / S][best % S];
  return d < 4 ? walk(d) : wait();
}

// ---- What the ants in sight keep ----
inline bool inCell(const Extra &c, int fx, int fy) { return c.cell && fx >= c.x0 && fx <= c.x1 && fy >= c.y0 && fy <= c.y1; }
inline bool sameCell(const Extra &a, const Extra &b) { return a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1; }
inline bool within(const Extra &a, const Extra &b) { return a.x0 >= b.x0 && a.y0 >= b.y0 && a.x1 <= b.x1 && a.y1 <= b.y1; }
inline bool friendly(int i) { return near[i].s.frame == 0 && near[i].s.epoch == me.epoch && near[i].s.phase == DEPOT; }
inline bool openNeighbour(int i) {                 // decodes its map into cells[][]
  const Neighbour &n = near[i];
  if (!n.s.box.w || n.s.box.w > S || n.s.box.h > S || n.s.size > MAP_BYTES) return false;
  Reader<ants::Snapshot> r{sense(n.u, n.v).memory};
  r.key = n.key; r.left = n.left; r.value = n.value;
  for (int j = 0; j < n.s.size; j++) { int b; r(b, 8); code[j] = b; }
  codeSize = n.s.size;
  decode(n.s.box.w, n.s.box.h);
  return true;
}
template <class F> void eachTile(int i, F f) {     // f(grid x, grid y, value) for every known tile
  const Rect &b = near[i].s.box;
  for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) {
    int gx = b.x + x - baseX, gy = b.y + y - baseY;
    if (cells[y][x] && inside(gx, gy)) f(gx, gy, (int)cells[y][x]);
  }
}
inline int hostInSight() {
  for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role == HOST) return i;
  return -1;
}
// Does neighbour i keep every tile of my grid that lies in cell c?
inline bool covers(int i, const Extra &c) {
  static unsigned char (&other)[S][S] = spare_;
  __builtin_memset(other, 0, sizeof other);
  if (openNeighbour(i)) eachTile(i, [&](int x, int y, int v) { other[y][x] = v; });
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (grid[y][x] && inCell(c, x + baseX, y + baseY) && other[y][x] != grid[y][x]) return false;
  return true;
}
// Takes in what unloading ants bring for my cell. One load at a time, whole or not at all.
inline void absorb(int limit) {
  for (int i = 0; i < nears; i++) {
    if (!friendly(i) || near[i].s.act != STAY || !((nx[i].role == HOME && nx[i].docked) || (nx[i].role == HOST && nx[i].order == MAIL))) continue;
    if (near[i].s.x != me.x + baseX + near[i].u || near[i].s.y != me.y + baseY + near[i].v) continue;  // it is lost
    if (!openNeighbour(i)) continue;
    __builtin_memcpy(spare_, grid, sizeof grid);
    bool more = false, bad = false;
    eachTile(i, [&](int x, int y, int v) {
      if (!inCell(ex, x + baseX, y + baseY)) return;
      if (!grid[y][x]) { grid[y][x] = v; more = true; } else bad |= grid[y][x] != v;
    });
    if (bad || (more && !store(limit))) { if (!bad) ex.full = 1; __builtin_memcpy(grid, spare_, sizeof grid); }
  }
}
// ---- The host ----
// Seats: the two outer columns or rows first. The middle of the last two sides stays open as a way in.
static const signed char SEATS[18][2] = {{-2,-2},{2,2},{-2,2},{2,-2},{-2,-1},{2,1},{-2,1},{2,-1},{-2,0},{2,0},{-1,-2},{1,2},{-1,2},{1,-2},{0,0},{0,0},{0,0},{0,0}};
inline int freeSeat() {
  for (int i = 0; i < 14; i++) {
    int x = SEATS[i][0], y = SEATS[i][1];
    if (seenAt(me.x + x, me.y + y) == Object::Wall || seenAt(me.x + x, me.y + y) == Object::BlockA) continue;
    bool used = false;
    for (int j = 0; j < nears; j++) used |= friendly(j) && nx[j].role == KEEP && nx[j].seat == i;
    if (!used) return i;
  }
  return -1;
}
constexpr int SITE_FAR = 24, SITE_VIEW = 6;         // the depot may lie this far from ant 0's start; how wide it should be open
#ifndef LOOK_R
#define LOOK_R 14
#define LOOK_TURNS 120
#endif
#ifndef SITE_COST
#define SITE_COST 4
#endif
inline void chooseSite() {                         // an open 5x5 in open country: narrow ways out would jam
  int best = -1000, bx = me.x, by = me.y;
  avoidNothing();
  for (int turn = me.epoch % 4; turn >= 0; turn--, best = turn >= 0 ? -1000 : best) {  // after a reset the next best place, well away from the last
  int n = -1 - search(MID - baseX, MID - baseY, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y); }, nowhere);
  for (int i = 0; i < n; i++) {
    int x = order[i] % S, y = order[i] / S, open = 0, wide = 0;
    if (dist[y][x] > SITE_FAR) break;
    if (avoid[y][x]) continue;
    for (int v = -SITE_VIEW; v <= SITE_VIEW; v++) for (int u = -SITE_VIEW; u <= SITE_VIEW; u++)
      if (inside(x + u, y + v) && seen[y + v][x + u]) { wide += u > -5 && u < 5 && v > -5 && v < 5 ? 4 : 1; open += u > -3 && u < 3 && v > -3 && v < 3; }
    int value = 10 * open + wide - dist[y][x] / SITE_COST;
    if (value > best) { best = value; bx = x; by = y; }
  }
  if (turn) avoidTile(bx, by, 5);
  }
  ex.site = 1; ex.px = bx + baseX; ex.py = by + baseY;
}
inline void becomeHost() {
  lay(MID, MID);
  changed = false; observe(); skin(me.x, me.y);
  int px = ex.px, py = ex.py, site = ex.site;
  ex = Extra{}; ex.role = HOST; ex.site = site; ex.px = px; ex.py = py; ex.since = me.T;
  ex.cell = 1; ex.x1 = ex.y1 = FAR_SIDE; me.last = me.T;
  int cx = px - baseX, cy = py - baseY;
  if (!store(HOST_BITS)) for (int r = 60; r > 4; r -= 3) {
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (x < cx - r || x > cx + r || y < cy - r || y > cy + r) grid[y][x] = 0;
    if (store(HOST_BITS)) break;
  }
}
static int frontierLeft, floorLeft;                // in the depot's map, reachable from the site
inline void collect() {                            // all_: the union of everything kept
  __builtin_memset(all_, 0, sizeof all_);
  if (ex.cell) __builtin_memcpy(all_, grid, sizeof all_);
  for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role == KEEP && nx[i].cell && openNeighbour(i))
    eachTile(i, [&](int x, int y, int v) { if (inCell(nx[i], x + baseX, y + baseY)) all_[y][x] = v; });
}
inline bool edge(int x, int y) { return !all_[y - 1][x] || !all_[y + 1][x] || !all_[y][x - 1] || !all_[y][x + 1]; }
// Writes the way to (x, y) that the last search found, as straight legs. Returns how many it needs; ex.leg holds the first ones.
inline int writeLegs(int x, int y) {
  static unsigned char back[512], len[512];
  int n = 0, k = -1;
  while (dist[y][x] && n < 511) {                  // backwards, turning as rarely as possible
    auto down = [&](int d) { int a = x - DX[d], b = y - DY[d]; return seen[b][a] && dist[b][a] == dist[y][x] - 1; };
    if (k < 0 || !down(k) || len[n - 1] == 31) {
      if (k < 0 || !down(k)) for (int d = 0; d < 4; d++) if (down(d)) { k = d; break; }
      back[n] = k; len[n++] = 0;
    }
    x -= DX[k]; y -= DY[k]; len[n - 1]++;
  }
  ex.legs = 0;
  for (int i = n - 1; i >= 0 && ex.legs < MOST_ROUTE; i--) ex.leg[ex.legs++] = back[i] | len[i] << 2;
  return n;
}
// Chooses a place for a trip and writes the way there. Prefers a near edge of the map away from other trips.
inline bool planTrip(bool patrol) {
  int n = -1 - search(me.x, me.y, [](int x, int y) { return (all_[y][x] & 3) == FLOOR && !(all_[y][x] & CRATE); }, nowhere);
  int skip[6][2], skips = 0;
  frontierLeft = 0; floorLeft = n;
  while (true) {
    int best = -1, score = -(1 << 30);
    for (int i = 0; i < n; i++) {
      int x = order[i] % S, y = order[i] / S;
      if (!patrol && !edge(x, y)) continue;
      frontierLeft += !skips;
      bool no = false;
      for (int j = 0; j < skips; j++) no |= x - skip[j][0] < 9 && skip[j][0] - x < 9 && y - skip[j][1] < 9 && skip[j][1] - y < 9;
      if (no) continue;
      int apart = 99;
      for (int j = 0; j < ex.outs; j++) {
        int a = ex.outX[j] * 8 + 4 - baseX - x, b = ex.outY[j] * 8 + 4 - baseY - y;
        a = a < 0 ? -a : a; b = b < 0 ? -b : b; a = a > b ? a : b;
        if (a < apart) apart = a;
      }
      int value = patrol ? (int)((order[i] * 2654435761u + me.T * 40503u) >> 16 & 0xFFF) + (dist[y][x] > 30) * 5000 : (apart < 30 ? apart * 8 - 240 : 0) - dist[y][x];
      if (value > score) { score = value; best = order[i]; }
    }
    if (best < 0) return frontierLeft && !patrol;  // edges, but none within reach of a route: not complete, and nobody is sent
    ex.tx = best % S + baseX; ex.ty = best / S + baseY;
    if (writeLegs(best % S, best / S) <= MOST_ROUTE) return true;
    if (skips == 6) { ex.legs = 0; return frontierLeft && !patrol; }
    skip[skips][0] = best % S; skip[skips++][1] = best / S;
  }
}
// Where to cut a full cell in two: through the middle of its tiles and of the loads that are waiting.
inline void halve(int keeper) {
  Extra c = nx[keeper];
  __builtin_memset(grid, 0, sizeof grid);
  static int col[S], row[S];
  __builtin_memset(col, 0, sizeof col); __builtin_memset(row, 0, sizeof row);
  int sum = 0;
  Rect r{};
  for (int i = 0; i < nears; i++) {
    bool load = friendly(i) && nx[i].role == HOME && nx[i].docked;
    if ((i != keeper && !load) || !openNeighbour(i)) continue;
    eachTile(i, [&](int x, int y, int v) {
      if (!inCell(c, x + baseX, y + baseY)) return;
      col[x]++; row[y]++; sum++; r.add(x, y);
      if (i == keeper) grid[y][x] = v;
    });
  }
  __builtin_memcpy(spare_, grid, sizeof grid);
  bool wide = r.w > r.h;
  for (int part = 8; part > 0; part--) {           // half, or less if I cannot hold half of it
    int have = 0, cut = wide ? r.x : r.y;
    for (int *a = wide ? col : row; have * 16 < sum * part; cut++) have += a[cut];
    ex.cell = 1; ex.full = 0; ex.x0 = c.x0; ex.y0 = c.y0; ex.x1 = c.x1; ex.y1 = c.y1;
    int end = cut - 1 + (wide ? baseX : baseY), low = wide ? c.x0 : c.y0, high = wide ? c.x1 : c.y1;
    if (end < low) end = low;
    if (end >= high) end = high - 1;
    if (end < low) break;                          // one tile wide: cannot be cut
    (wide ? ex.x1 : ex.y1) = end;
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) grid[y][x] = inCell(ex, x + baseX, y + baseY) ? 0 : spare_[y][x];
    if (!store(KEEPER_BITS)) { dropMap(); continue; }  // the keeper must be able to hold the rest
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) grid[y][x] = inCell(ex, x + baseX, y + baseY) ? spare_[y][x] : 0;
    if (store(HOST_BITS)) return;
  }
  ex.cell = 0; dropMap();
}
inline int find(int id) { for (int i = 0; i < nears; i++) if (near[i].s.id == id && friendly(i)) return i; return -1; }
static int hostMissing, hostCrates;                // for the simulation's report

inline Action handOut();
inline Action host() {
  if ((me.x + baseX != ex.px || me.y + baseY != ex.py) && !antAt(ex.px - baseX, ex.py - baseY) && (me.T & 7)) return goTo(ex.px - baseX, ex.py - baseY);  // back from a reset that did not come about
  if (ex.ready) return handOut();
  int before = me.present;
  for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role >= HOME) {
    me.present |= 1 << near[i].s.id;               // it knows this frame
    if (nx[i].role != OUT) for (int j = 0; j < ex.outs; j++) if (ex.outId[j] == near[i].s.id) {
      ex.outs--; ex.outId[j] = ex.outId[ex.outs]; ex.outX[j] = ex.outX[ex.outs]; ex.outY[j] = ex.outY[ex.outs]; break;
    }
  }
  me.present |= 1;
  if (me.present != before) me.last = me.T;
  if (ex.order) {                                  // one order at a time, until it is seen to be done
    int i = find(ex.who);
    if (i < 0) { if (!ex.cell) dropMap(); ex.order = NO_ORDER; }
    else if (ex.order == TAKE) {
      if (nx[i].role == KEEP && nx[i].cell && sameCell(nx[i], ex) && covers(i, ex)) { ex.cell = ex.full = 0; dropMap(); ex.order = NO_ORDER; return wait(); }
      if (nx[i].role != FREE && nx[i].role != KEEP) ex.order = NO_ORDER;
    } else if (ex.order == GO) {
      if (nx[i].role == OUT) {
        if (ex.outs == MOST_OUTS) ex.outs--;       // forget one that has been out for long
        ex.outId[ex.outs] = ex.who; ex.outX[ex.outs] = ex.tx >> 3; ex.outY[ex.outs++] = ex.ty >> 3;
      }
      if (nx[i].role != FREE) ex.order = NO_ORDER;
      if (!ex.order && !ex.cell) dropMap();
    } else if (ex.order == MAIL) {
      bool full = false, kept_ = true;
      for (int j = 0; j < nears; j++) full |= friendly(j) && nx[j].role == KEEP && nx[j].full;
      collect();
      for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) kept_ = kept_ && (!grid[y][x] || grid[y][x] == all_[y][x]);
      if (kept_) { ex.order = NO_ORDER; me.last = me.T; dropMap(); }        // next turn: is anything left of the load?
      else if (full) { ex.order = NO_ORDER; dropMap(); }       // first divide a cell, then once more
      else if (me.T - ex.since > 12) { ex.order = DROP; dropMap(); }  // it contradicts what is kept
    } else if (nx[i].role != HOME) ex.order = NO_ORDER;
    if (ex.order) return wait();
  }
  int leaving = 0, split = -1, idle = -1, stuck = -1, load = -1;
  bool moving = false;                             // a cell is being divided or handed over
  for (int i = 0; i < nears; i++) if (friendly(i)) {
    leaving += nx[i].role == OUT;
    if (nx[i].role == KEEP && nx[i].full) split = i;
    if (nx[i].role == KEEP && nx[i].cell && ex.cell && within(ex, nx[i])) moving = true;
    if (nx[i].role == FREE && (idle < 0 || near[i].s.id < near[idle].s.id)) idle = i;
    if (nx[i].role == HOME && nx[i].docked && near[i].s.act == STAY && (load < 0 || nx[i].since < nx[load].since)) load = i;
    if (nx[i].role == HOME && nx[i].docked && me.T - nx[i].since > 24 && (stuck < 0 || near[i].s.id < near[stuck].s.id)) stuck = i;
  }
  int seat = freeSeat(), seats = 1;
  for (int i = 0; i < nears; i++) seats += friendly(i) && nx[i].role == KEEP;
  bool spare = count(me.present) - seats > 2;      // never the last two who can look for others
  bool taker = idle >= 0 && seat >= 0 && spare;    // nothing is divided before somebody can take the half
  if (ex.cell && !ex.full && !moving) absorb(HOST_BITS);
  if (moving) {                                    // take what the keeper has added meanwhile
    for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role == KEEP && nx[i].cell && within(ex, nx[i]) && !covers(i, ex)) return wait();
    return wait();
  }
  if (!ex.cell && split >= 0 && taker) { halve(split); return wait(); }
  if (ex.cell) {                                   // my memory is the mailbox: whoever is free takes the cell over
    if (taker) { ex.order = TAKE; ex.who = near[idle].s.id; ex.seat = seat; return wait(); }
    if (stuck >= 0) { ex.order = DROP; ex.who = near[stuck].s.id; }
    if (stuck >= 0 || idle < 0 || spare) return wait();
  } else if (split >= 0 && stuck >= 0 && !taker) { ex.order = DROP; ex.who = near[stuck].s.id; return wait(); }  // it can then take a cell
  else if (load >= 0) {                                 // show the longest waiting load to all keepers, less what they have
    collect();
    __builtin_memset(grid, 0, sizeof grid);
    bool any = false;
    if (openNeighbour(load)) eachTile(load, [&](int x, int y, int v) { if (all_[y][x] != v) { grid[y][x] = v; any = true; } });
    ex.who = near[load].s.id; ex.since = me.T;
    if (!any) ex.order = STORED;                   // stored, or no news: only a tile more is progress
    else {                                         // in parts, if it is too much for one
      ex.order = MAIL;
      __builtin_memcpy(spare_, grid, sizeof grid);
      for (int rows = S; rows > 1 && !store(MAP_BYTES * 8); rows = rows * 3 / 4) {
        Rect b{}; for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (spare_[y][x]) b.add(x, y);
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) grid[y][x] = y < b.y + b.h * rows / S * 3 / 4 + 1 ? spare_[y][x] : 0;
      }
    }
    return wait();
  }
  if (leaving > 2) return wait();                  // let them get out first
  // Has something changed that needs a look at the whole map? Only a free ant, or everyone in.
  collect();
  bool found = planTrip(false);
  ex.complete = !found;
  if (!found) {
    int marks = 0;
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) marks += all_[y][x] >> 2 & 1;
    if (!marks) return wait();
    int fresh = count(me.present);
    __builtin_memcpy(grid, all_, sizeof grid);
    crates = 0;
    fillGrid(); findCrates(knownBox());
    int team = teamSize(), missing = 0;
    for (int i = 0; i < team; i++) missing += !(me.present >> i & 1);
    hostMissing = missing; hostCrates = crates;
    // Whoever has not come after a long time will not come. The pushers and one bearer per pack are enough to go on.
    if (missing && fresh >= 6 && me.T - me.last > PATIENCE) missing = 0;
    if (!missing && ex.outs && me.T - me.last < PATIENCE) return wait();  // nobody else is sent out; the last ones are on their way
    if (!missing) {
      ex.ready = 1; ex.team = me.present; ex.step = ex.packs = ex.crew = ex.gone = 0; ex.order = NO_ORDER; ex.legs = 0; me.last = me.T;
      return wait();
    }
    if (idle < 0) return wait();
    collect();
    if (!planTrip(true)) return wait();
  }
  if (!ex.legs) return wait();                     // no place within reach of a route
  if (idle >= 0) {
    ex.order = GO; ex.who = near[idle].s.id;
    if (ex.cell && roomBits() < me.size * 8) { ex.order = NO_ORDER; ex.legs = 0; ex.full = 1; return wait(); }  // no room for the way
    for (int r = WINDOW_R; r > 0 && !ex.cell; r -= 4) {  // the map around the place of the trip goes with the order
      for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
        int a = x + baseX - ex.tx, b = y + baseY - ex.ty;
        grid[y][x] = a <= r && a >= -r && b <= r && b >= -r ? all_[y][x] : 0;
      }
      if (store(CLIP_BITS)) break;
      dropMap();
    }
  }
  return wait();
}
inline bool answer();
inline Action keep() {
  if (answer()) return wait();
  int gx = ex.px + SEATS[ex.seat][0] - baseX, gy = ex.py + SEATS[ex.seat][1] - baseY, h = hostInSight();
  if (h >= 0 && nx[h].cell && within(nx[h], ex)) {
    if (!sameCell(nx[h], ex) && covers(h, nx[h])) {  // it has everything of its part: my cell shrinks
      const Extra &c = nx[h];
      for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (inCell(c, x + baseX, y + baseY)) grid[y][x] = 0;
      if (c.x1 < ex.x1) ex.x0 = c.x1 + 1; else if (c.y1 < ex.y1) ex.y0 = c.y1 + 1;
      ex.full = 0;
      store(MAP_BYTES * 8);                          // the host has checked that the rest fits
    }
  } else if (!ex.full && h >= 0) absorb(KEEPER_BITS);
  Action a = goTo(gx, gy);                         // a seat is nice to have, but the host must see me at all times
  int u = me.x + DX[me.dir] + baseX - ex.px, v = me.y + DY[me.dir] + baseY - ex.py, w = me.x + baseX - ex.px, z = me.y + baseY - ex.py;
  bool in = w <= 2 && w >= -2 && z <= 2 && z >= -2;
  if (me.act == WALK && in && (u > 2 || u < -2 || v > 2 || v < -2)) { me.act = STAY; return wait(); }
  return a;
}
inline void setRole(int role) {
  int px = ex.px, py = ex.py, site = ex.site;
  ex = Extra{}; ex.role = role; ex.site = site; ex.px = px; ex.py = py; ex.since = me.T;
}
inline Action goBack();
inline Action goHome() {
  int h = hostInSight();
  // A full memory cannot hold the walls of a dead end. Whoever is under way for too long forgets the load; the depot
  // never counted on it.
  if (h < 0 && !ex.legs && me.T - ex.since > LOST_AFTER) { dropMap(); ex.docked = 0; ex.since = me.T; return wait(); }
  bool there = h >= 0 && near[h].s.x == ex.px && near[h].s.y == ex.py && ex.site;
  if (!ex.docked && ex.legs) {                     // a trip's load is frozen: trimming here would drop it
    if (!there) return goBack();
    ex.docked = 1; ex.legs = 0; ex.since = me.T;
  }
  if (!ex.docked) {
    learn(MAP_BYTES * 8);
    if (me.id == 0 && ex.site) {                   // on the way there it is an ordinary ant with a map of its own
      int a = me.x + baseX - ex.px, b = me.y + baseY - ex.py, t = me.T - ex.since;
      bool close = a <= 2 && a >= -2 && b <= 2 && b >= -2;
      if ((!a && !b) || (close && t > 60) || t > 280) {  // someone stands there and will not move: then it is here
        if (a || b) { ex.px = me.x + baseX; ex.py = me.y + baseY; if (ex.site < 7) ex.site++; }
        becomeHost(); return wait();
      }
    } else if (me.id == 0) {                              // first a look around: the depot needs an open place, and all others need the depot
      bool here = me.x + baseX - MID <= 2 && MID - me.x - baseX <= 2 && me.y + baseY - MID <= 2 && MID - me.y - baseY <= 2, none = false;
      if (!ex.look && (here || me.T - ex.since > 150)) { ex.look = 1; ex.since = me.T; }  // or as near as the others let it
      if (ex.look) {
        Action a = exploreNear(MID - baseX, MID - baseY, LOOK_R, none);
        if (!none && me.T - ex.since < LOOK_TURNS) return a;
        me.act = STAY; lay(MID, MID); chooseSite(); ex.look = 0; ex.since = me.T; return wait();
      }
    }
    if (there) { ex.docked = 1; ex.legs = 0; ex.since = me.T; }
    else {
      if (ex.site) {
        int a = me.x + baseX - ex.px, b = me.y + baseY - ex.py;
        if (a <= 2 && a >= -2 && b <= 2 && b >= -2) { if (!(me.T & 63)) { if (ex.look) ex.site = 0; ex.look = !ex.look; } }  // nobody here
        return goTo(ex.px - baseX, ex.py - baseY);
      }
      // Ant 0 is not at its start, and nobody has said where the depot is: look around there.
      int k = me.T / 40 + me.id;
      if (me.x + baseX - MID < 3 && MID - me.x - baseX < 3 && me.y + baseY - MID < 3 && MID - me.y - baseY < 3) ex.look = 1;
      if (!ex.look) return goTo(MID - baseX, MID - baseY, 1);
      return goTo(MID - baseX + DX[k & 3] * 13 + DX[(k / 4 + 1) & 3] * 7, MID - baseY + DY[k & 3] * 13 + DY[(k / 4 + 1) & 3] * 7, 3);
    }
  }
  if (h >= 0 && (nx[h].ready || (nx[h].who == me.id && (nx[h].order == DROP || nx[h].order == STORED)))) dropMap();
  if (!me.box.w) { dropMap(); setRole(FREE); return wait(); }
  return goTo(ex.px - baseX, ex.py - baseY, 1);
}
inline bool answer();
inline Action idle() {
  if (answer()) return wait();
  int h = hostInSight();
  int off = me.x + baseX - ex.px, off2 = me.y + baseY - ex.py;
  if (off < 0) off = -off;
  if (off2 < 0) off2 = -off2;
  if (me.plan.hash) return goTo(ex.px - 1 - baseX, ex.py - 1 - baseY);  // it keeps the parking map for the others, out of the ways in
  bool ready = false;
  for (int i = 0; i < nears; i++) ready |= friendly(i) && ((nx[i].role == HOST && nx[i].ready) || (nx[i].role == FREE && near[i].s.present));
  if (h >= 0 && nx[h].ready) me.present = 1;       // tells the others that everyone is wanted at the depot
  if (ready) me.present = 1;
  // The first pack is on show, and it is not for me: I have been counted, so I make room and look in again later.
  bool counted = h >= 0 && nx[h].ready && nx[h].order == POST && nx[h].step == nx[h].packs && nx[h].packs;
  if (counted) for (int c : near[h].s.plan.crew) counted = counted && c != me.id;
  if (counted) ex.full = 1;
  if (h >= 0 && (!nx[h].complete || (nx[h].ready && !counted))) ex.full = 0;
  // Nothing to explore: out of the way of those who come home, but back every now and then for news.
  if ((ex.full || (!me.present && h >= 0 && nx[h].complete)) && !(h >= 0 && nx[h].order && nx[h].who == me.id) && (ready ? ((me.T >> 4) + me.id) % 3 : ((me.T >> 5) + me.id) % 4)) {
    ex.full = 1;
    bool asked = false;                            // someone on the way home may be stuck behind me: shuffle about
    for (int i = 0; i < nears; i++) asked |= nx[i].role == HOME;
    if (asked) return walk((me.id + me.T / 5 * 3) & 3);
    auto roomy = [](int x, int y) { for (int i = 0; i < 9; i++) { int a = x + i % 3 - 1, b = y + i / 3 - 1; if ((grid[b][a] & 3) == WALL || (inView(a, b) && seenAt(a, b) == Object::Wall)) return false; } return true; };
    if ((off > 4 || off2 > 4) && roomy(me.x, me.y)) return wait();
    int at = search(me.x, me.y, [](int x, int y) { return (grid[y][x] & 3) != WALL && !antAt(x, y) && !(inView(x, y) && (seenAt(x, y) == Object::Wall || crateAt(x, y))); },
                    [&](int x, int y) { int a = x + baseX - ex.px, b = y + baseY - ex.py; return (a > 4 || a < -4 || b > 4 || b < -4) && roomy(x, y); });
    return at >= 0 && way[at / S][at % S] < 4 ? walk(way[at / S][at % S]) : wait();
  }
  if (h < 0) return goTo(ex.px - baseX, ex.py - baseY, 1);
  const Extra &o = nx[h];
  if (o.order == TAKE && o.who == me.id && o.cell) {
    ex.role = KEEP; ex.cell = 1; ex.full = 0; ex.x0 = o.x0; ex.y0 = o.y0; ex.x1 = o.x1; ex.y1 = o.y1; ex.seat = o.seat;
    __builtin_memset(grid, 0, sizeof grid);
    if (openNeighbour(h)) eachTile(h, [&](int x, int y, int v) { grid[y][x] = v; });
    store(MAP_BYTES * 8);
    return wait();
  }
  if (o.order == GO && o.who == me.id) {
    ex.role = OUT; ex.tx = o.tx; ex.ty = o.ty; ex.legs = o.legs; ex.at = 0; ex.wx = ex.px; ex.wy = ex.py;
    for (int i = 0; i < o.legs; i++) ex.leg[i] = o.leg[i];
    __builtin_memset(grid, 0, sizeof grid);        // with what the depot knows around the place of the trip
    if (openNeighbour(h)) eachTile(h, [&](int x, int y, int v) { grid[y][x] = v; });
    if (!store(MAP_BYTES * 8)) dropMap();
    return wait();
  }
  return goTo(ex.px - baseX, ex.py - baseY, 2);
}
// Along the way that the host gave, out or back. Nothing is written down: the depot knows these tiles.
// Corners are taken exactly: the way beside a leg may be walled. Only a corner that is occupied counts from beside it.
inline bool atCorner() {
  int a = ex.wx - me.x - baseX, b = ex.wy - me.y - baseY;
  return (!a && !b) || (a <= 1 && a >= -1 && b <= 1 && b >= -1 && antAt(me.x + a, me.y + b));
}
inline Action follow() {
  if (!ex.at && ex.legs && hostInSight() >= 0) { ex.wx += DX[ex.leg[0] & 3] * (ex.leg[0] >> 2); ex.wy += DY[ex.leg[0] & 3] * (ex.leg[0] >> 2); ex.at = 1; }
  while (ex.at < ex.legs && atCorner()) {
    int k = ex.leg[ex.at] & 3, n = ex.leg[ex.at] >> 2;
    ex.wx += DX[k] * n; ex.wy += DY[k] * n; ex.at++; ex.since = me.T;
  }
  if ((ex.at == ex.legs && atCorner()) || me.T - ex.since > 300) { ex.role = WORK; ex.since = me.T; return wait(); }
  return goTo(ex.wx - baseX, ex.wy - baseY);
}
inline Action goBack() {
  while (ex.at && atCorner()) {
    ex.at--; int k = ex.leg[ex.at] & 3, n = ex.leg[ex.at] >> 2;
    ex.wx -= DX[k] * n; ex.wy -= DY[k] * n; ex.since = me.T;
  }
  // Back at the depot the load stays frozen: it does not touch this place, and trimming would drop all of it.
  if (!ex.at && atCorner()) { ex.legs = 0; ex.docked = 1; ex.since = me.T; return wait(); }
  if (me.T - ex.since > 200) { ex.legs = ex.at = 0; dropMap(); return wait(); }  // lost the way: the room is needed to find a new one
  return goTo(ex.wx - baseX, ex.wy - baseY);
}
inline Action work() {
  bool none = !learn(MAP_BYTES * 8, false), full = none;
  Action a = exploreNear(ex.tx - baseX, ex.ty - baseY, WINDOW_R, none);
  if (none || full || me.size * 8 > roomBits() - 120 || me.T - ex.since > 900) { me.act = STAY; ex.role = HOME; ex.docked = 0; ex.since = me.T; return wait(); }
  return a;
}

