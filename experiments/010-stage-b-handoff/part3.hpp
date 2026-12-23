// Stage B, part 3: from the finished map to pushing. The plan is cut into packs; each pack is a map on which only the ways
// of its crates are floor. The host shows one pack at a time in its own memory (a poster), and the ant it is for copies it.
// Nothing about the plan is stored: the host works it out again for every poster, from the same map.
constexpr int MOST_PACKS = 9;
constexpr int PACK_BITS = CAPACITY - 64;           // every holder of a pack keeps this much free, at least
struct Pack { int from, meetX, meetY, x, y; };    // first crate; where the crew reads the pack; where its bearer stands (from pack 2 on)
static Pack packs_[MOST_PACKS + 2];
static Plan whole_;                                // all crates
static Rect box_;                                  // and the box that its places count in
inline int goalX(int i) { return box_.x + whole_.goal[i] % box_.w; }
inline int goalY(int i) { return box_.y + whole_.goal[i] / box_.w; }
static int endX_[MAX_CRATES + 1], endY_[MAX_CRATES + 1], packCount, packState, packLegs;
static bool (&keep_)[S][S] = crateNow;             // idle until the crew pushes
static unsigned char (&full_)[S][S] = spare_;      // the whole map, while grid holds a pack
using Tiles = bool[S][S];

inline void room(Tiles &to, int x, int y, int r) { for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) to[y + v][x + u] = true; }
inline void trace(Tiles &to, int x, int y) {       // the way the last search found to (x, y), three wide
  while (dist[y][x] > 0) {
    room(to, x, y, 1);
    int k = 0;
    while (k < 4 && !(seen[y - DY[k]][x - DX[k]] && dist[y - DY[k]][x - DX[k]] == dist[y][x] - 1)) k++;
    if (k == 4) return;
    x -= DX[k]; y -= DY[k];
  }
  room(to, x, y, 1);
}
// All tiles that the crew and the crate use in step k of the plan. Leaves in solid[] what stands around then.
inline bool markWays(const Rect &b, int k, Tiles &to) {
  const Plan &p = whole_;
  int c = p.crate[k], x0 = endX_[k], y0 = endY_[k];
  if (!planStep(b, p, k, x0, y0)) return false;
  const Shape &s = shapes[c];
  int x = nowX[c], y = nowY[c];
  auto group = [&](int stand) { return s.slot[stand / 4][stand % 4]; };
  auto sweep = [&] { for (int i = 0; i < s.n; i++) room(to, x + s.x[i], y + s.y[i], 1); };
  if (k) { const Shape &q = shapes[p.crate[k - 1]]; for (int i = 0; i < q.n; i++) room(to, nowX[p.crate[k - 1]] + q.x[i], nowY[p.crate[k - 1]] + q.y[i], 1); }
  const int(*z)[2] = group(route.stand[0]);
  for (int i = 0; i < 8; i++) {                    // to each of the four places, also around the other three
    auto other = [&](int a, int e) { for (int j = 0; j < 4; j++) if (i > 3 && j != (i & 3) && a == x + z[j][0] && e == y + z[j][1]) return true; return false; };
    int gx = x + z[i & 3][0], gy = y + z[i & 3][1];
    search(x0, y0, [&](int a, int e) { return !solid[e][a] && !s.has(a - x, e - y) && !other(a, e); }, nowhere);
    if (seen[gy][gx]) trace(to, gx, gy);
  }
  sweep();
  for (int l = 0; l < route.legs; l++) {
    int d = pushDir(route.stand[l] / 4);
    if (l && route.stand[l] != route.stand[l - 1] && rehearse(s, x, y, group(route.stand[l - 1]), group(route.stand[l])))
      for (int i = 0; i < 4; i++) for (int t = 0; t <= dance.length; t++) to[dance.at[i][t] / S][dance.at[i][t] % S] = true;
    for (int j = 0; j < route.len[l]; j++) { x += DX[d]; y += DY[d]; sweep(); }
  }
  const int *e = group(route.stand[route.legs - 1])[1];
  endX_[k + 1] = x + e[0]; endY_[k + 1] = y + e[1];
  return true;
}
// From where the crew stands before pack j: everything it can reach then, around the bearers of earlier packs.
inline void reachFrom(int j, int k) {
  const Plan &p = whole_;
  for (int c = 0; c < crates; c++) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
  for (int i = 0; i < k; i++) { nowX[p.crate[i]] = goalX(i); nowY[p.crate[i]] = goalY(i); }
  layObstacles(-1);
  for (int i = 2; i < j; i++) solid[packs_[i].y][packs_[i].x] = true;
  search(endX_[k], endY_[k], [](int x, int y) { return !solid[y][x]; }, nowhere);
}
// Where the pack that begins with step k changes hands: the bearer stands off all ways, and a tile that the crew can
// reach has it in sight.
inline bool chooseMeeting(int j, int k, int siteX, int siteY) {
  Pack &m = packs_[j];
  reachFrom(j, k);
  int reached = 0;
  for (auto &r : seen) for (bool q : r) reached += q;
  for (int i = 0; i < reached; i++) {
    int x = order[i] % S, y = order[i] / S;
    for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
      int a = x + u, b = y + v, c = x, d = y;
      if ((!u && !v) || !open_[b][a] || avoid[b][a] || !keepsFloor(a, b) || (a == siteX && b == siteY)) continue;
      bool on = false;                             // not on the way to the meeting itself
      while (dist[d][c] > 0) {
        int e = 0;
        while (e < 4 && !(seen[d - DY[e]][c - DX[e]] && dist[d - DY[e]][c - DX[e]] == dist[d][c] - 1)) e++;
        if (e == 4) break;
        on |= a == c && b == d; c -= DX[e]; d -= DY[e];
      }
      if (on) continue;
      m = {k, x, y, a, b};
      trace(avoid, x, y);
      return true;
    }
  }
  return false;
}
// Makes pack j, steps from..to-1, in the grid and in me.plan. False if somebody could not hold it.
inline bool layPack(const Rect &b, int j, int from, int to) {
  const Plan &p = whole_;
  __builtin_memset(keep_, 0, sizeof keep_);
  for (int k = from; k < to; k++) if (!markWays(b, k, keep_)) return false;
  if (from) { reachFrom(j, from); trace(keep_, packs_[j].meetX, packs_[j].meetY); room(keep_, packs_[j].meetX, packs_[j].meetY, 2); } else room(keep_, endX_[0], endY_[0], 3);
  if (to < p.crates) { reachFrom(j + 1, to); trace(keep_, packs_[j + 1].meetX, packs_[j + 1].meetY); }
  Rect r{};
  int gx[MAX_CRATES], gy[MAX_CRATES], hx[MAX_CRATES], hy[MAX_CRATES];
  for (int k = 0; k < p.crates; k++) { gx[k] = goalX(k); gy[k] = goalY(k); hx[k] = homeX[p.crate[k]]; hy[k] = homeY[p.crate[k]]; }
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
    bool floor = keep_[y][x] && (full_[y][x] & 3) == FLOOR;
    int own = 0;
    for (int k = 0; k < p.crates; k++) {
      const Shape &s = shapes[p.crate[k]];
      bool home = s.has(x - hx[k], y - hy[k]), goal = s.has(x - gx[k], y - gy[k]);
      if (k >= from && k < to) own |= (home ? CRATE : 0) | (goal ? GOAL : 0);
      if ((k < from && goal) || (k >= to && home)) floor = false;   // a crate that stands still in this pack
    }
    for (int i = 2; i <= j + (to < p.crates); i++) floor = floor && !(packs_[i].x == x && packs_[i].y == y);
    grid[y][x] = floor ? FLOOR | own : 0;
  }
  search(from ? packs_[j].meetX : endX_[0], from ? packs_[j].meetY : endY_[0], floorAt, nowhere);
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (seen[y][x]) r.add(x, y); else grid[y][x] = 0;
  r = {r.x - 1, r.y - 1, r.w + 2, r.h + 2};
  if (!holds(r)) return false;
  for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) if (!grid[y][x]) grid[y][x] = WALL;
  // The crew will plan each step from this map alone. So do that now, and count what it will have to remember.
  Plan &q = me.plan;
  q = Plan{}; q.hash = 1; q.go = 1; q.pack = j; q.crates = to - from; q.packs = MOST_PACKS;
  int mx = from ? packs_[j].meetX : endX_[0], my = from ? packs_[j].meetY : endY_[0], legs = 0;
  q.home = (my - r.y) * r.w + mx - r.x;
  if (to < p.crates) q.meet = (packs_[j + 1].meetY - r.y) * r.w + packs_[j + 1].meetX - r.x;
  bool good = findCrates(r) && crates == q.crates;
  for (int k = from; k < to && good; k++) {
    int c = 0;
    while (c < crates && (homeX[c] != hx[k] || homeY[c] != hy[k])) c++;
    good = c < crates;
    q.crate[k - from] = c; q.goal[k - from] = (gy[k] - r.y) * r.w + gx[k] - r.x;
  }
  for (int k = 0, x = mx, y = my; k < q.crates && good; k++) {
    good = planStep(r, q, k, x, y) && route.legs;
    if (!good) break;
    if (route.legs > legs) legs = route.legs;
    const int *e = shapes[q.crate[k]].slot[route.stand[route.legs - 1] / 4][route.stand[route.legs - 1] % 4][1];
    x = route.endX + e[0]; y = route.endY + e[1];
  }
  if (good) { encodeGrid(r); good = codeSize >= 0; }
  if (good) {
    State s = me; s.phase = CREW; s.act = WALK; s.box = r; s.present = 1; s.legs = legs; s.why = NONE;
    packState = stateBits(s);
    s.phase = DEPOT; s.legs = 0;
    Extra x = ex; x.order = POST; x.legs = j > 1 ? packLegs : 0;
    BitCount host; extra(host, x);
    x = Extra{}; x.role = CARRY; x.site = 1; x.legs = j > 1 ? packLegs : 0;
    BitCount bearer; extra(bearer, x);
    int most = stateBits(s) + (host.n > bearer.n ? host.n : bearer.n);
    if (most > packState) packState = most;
    good = packState + codeSize * 8 <= PACK_BITS;
  }
  if (good) {                                      // it is my map from here on
    __builtin_memcpy(raw, code, codeSize);
    me.size = codeSize; me.box = r; me.hash = hashGrid(r, baseX, baseY); me.whole = 1;
  }
  __builtin_memcpy(grid, full_, sizeof grid);
  findCrates(b);
  return good;
}
// The straight legs from the depot to the bearer's place of pack j, on the board as it is now.
inline bool layBearer(int j) {
  for (int c = 0; c < crates; c++) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
  layObstacles(-1);
  for (int i = 2; i < j; i++) solid[packs_[i].y][packs_[i].x] = true;
  search(me.x, me.y, [](int x, int y) { return !solid[y][x]; }, nowhere);
  if (!seen[packs_[j].y][packs_[j].x] || writeLegs(packs_[j].x, packs_[j].y) > MOST_ROUTE) return false;
  ex.tx = packs_[j].x + baseX; ex.ty = packs_[j].y + baseY; packLegs = ex.legs;
  return true;
}
// Cuts the whole plan into packs. grid: the union of what the keepers hold. want: which pack to leave in my memory; 0: the
// parking map; -1: none, only count them. Returns the number of packs, 0 if there is no plan.
inline int layPacks(int want) {
  crates = 0;
  fillGrid();
  const Rect b = knownBox();
  int legs, x0 = me.x, y0 = me.y;
  if (!findCrates(b) || !findGoals(b) || !planAll(b, whole_, x0, y0, 0, &legs)) return 0;
  whole_.parks = 0; box_ = b;
  __builtin_memcpy(full_, grid, sizeof grid);
  avoidNothing();
  endX_[0] = x0; endY_[0] = y0; room(avoid, x0, y0, 3);
  for (int k = 0; k < whole_.crates; k++) if (!markWays(b, k, avoid)) return 0;
  for (auto &m : packs_) m = {};
  for (int c = 0; c < crates; c++) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
  layObstacles(-1);
  search(x0, y0, [](int x, int y) { return !solid[y][x]; }, nowhere);
  __builtin_memcpy(open_, seen, sizeof open_);
  packCount = 1; packLegs = 0;
  for (int from = 0; from < whole_.crates;) {
    int to = 0, j = packCount;
    Pack best{};
    for (int e = from + 1; e <= whole_.crates; e++) {
      packs_[j + 1] = Pack{};
      if (e < whole_.crates && (j == MOST_PACKS || !chooseMeeting(j + 1, e, x0, y0))) continue;
      if (!layPack(b, j, from, e)) break;
      to = e; best = packs_[j + 1];
    }
    if (!to) return 0;
    packs_[j + 1] = best;
    if (to < whole_.crates) {
      open_[best.y][best.x] = false; packCount = j + 1;
      if (!layBearer(j + 1)) return 0;
    }
    from = to;
  }
  dropMap(); opened = true; me.plan = Plan{};
  if (want > 0) {
    if (want > 1 && !layBearer(want)) return 0;
    if (!layPack(b, want, packs_[want].from, want < packCount ? packs_[want + 1].from : whole_.crates)) return 0;
    me.plan.packs = packCount;
  }
  return packCount;
}
// The parking map: a piece of floor round the depot, and one place off all ways for each of n ants.
inline bool layParking(int n) {
  static int place[IDS][2];
  const int from[2] = {me.x, me.y};
  for (int i = 2; i <= packCount; i++) { grid[packs_[i].y][packs_[i].x] = WALL; avoidTile(packs_[i].x, packs_[i].y, 0); }
  // The depot lies on the crew's way. Beyond it nobody shall cross that way: a crate would come to stand before a parked ant's nose.
  bool found = false;
  for (across = 7; across < 2 * S && !found; across *= 32) if ((found = pick(whole_.crate[0], n, false, place, from) == n)) break;
  const int free_ = across;
  across = 0;
  if (!found) return false;
  Rect near_{me.x - 6, me.y - 6, 13, 13};
  for (int i = 0; i < n; i++) near_.add(place[i][0], place[i][1]);
  for (int more = 0; more < 60; more += 4) {
    Rect r{near_.x - more, near_.y - more, near_.w + 2 * more, near_.h + 2 * more};
    auto in = [&](int x, int y) { return r.has(x, y) && floorAt(x, y) && !startCrate(x, y) && (!avoid[y][x] || (x - me.x <= free_ && me.x - x <= free_ && y - me.y <= free_ && me.y - y <= free_)); };
    search(me.x, me.y, in, nowhere);
    bool all = true;
    for (int i = 0; i < n; i++) all = all && seen[place[i][1]][place[i][0]];
    if (!all) continue;
    r = {r.x - 1, r.y - 1, r.w + 2, r.h + 2};
    if (!holds(r)) return false;
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) grid[y][x] = !r.has(x, y) ? 0 : seen[y][x] ? FLOOR : WALL;
    Plan &p = me.plan;
    p = Plan{}; p.hash = 1; p.go = 1; p.parks = n;
    for (int i = 0; i < n; i++) p.park[i] = (place[i][1] - r.y) * r.w + place[i][0] - r.x;
    return store(MAP_BYTES * 8);
  }
  return false;
}

// Copies the plan and the map that neighbour i shows.
inline void take(int i) {
  const Neighbour &n = near[i];
  shift(me, baseX, baseY); baseX = baseY = 0; opened = false;
  Reader<ants::Snapshot> q{sense(n.u, n.v).memory};
  q.key = n.key; q.left = n.left; q.value = n.value;
  for (int j = 0; j < n.s.size; j++) { int b; q(b, 8); raw[j] = b; }
  me.box = n.s.box; me.size = n.s.size; me.hash = n.s.hash; me.whole = 1;
  me.plan = n.s.plan; me.present = n.s.present; me.last = me.T; me.act = STAY;
}
inline bool shows(int i) { return near[i].s.epoch == me.epoch && near[i].s.frame == 0 && !me.frame && near[i].s.plan.hash && near[i].s.box.w; }
// Is there a poster for me? Pushers get the first pack and wait for each other as in stage A; the rest get the parking map.
inline bool answer() {
  if (me.plan.hash && !(hostInSight() >= 0)) return false;
  for (int i = 0; i < nears; i++) {
    if (!shows(i)) continue;
    const State &o = near[i].s;
    bool host = o.phase == DEPOT && nx[i].role == HOST && nx[i].order == POST, mine = o.present >> me.id & 1, pushes = false;
    for (int c : o.plan.crew) pushes |= c == me.id;
    if (o.plan.pack > 1 || (!o.plan.pack && o.plan.crates)) {   // a later pack: only from the host, only for one
      if (!host || nx[i].who != me.id || ex.role != FREE || me.plan.hash) continue;
      Extra from = nx[i];
      take(i);
      int px = ex.px, py = ex.py, site = ex.site;
      ex = Extra{}; ex.role = CARRY; ex.site = site; ex.px = px; ex.py = py; ex.since = me.T;
      ex.tx = from.tx; ex.ty = from.ty; ex.legs = from.legs; ex.wx = px; ex.wy = py;
      for (int j = 0; j < from.legs; j++) ex.leg[j] = from.leg[j];
      return true;
    }
    if (o.plan.pack == 1) {
      if (!pushes || me.plan.hash || !host) continue;
      take(i);
      me.phase = EXPLORE; me.acks = 1 << me.id; me.why = NONE; ex = Extra{};
      return true;
    }
    bool usher = host && nx[i].who == me.id && nx[i].step == nx[i].packs - 1;
    if (usher) { if (!me.plan.hash) take(i); return true; }
    if (host ? nx[i].step <= nx[i].packs : o.phase != SPARE) continue;
    if (!mine || pushes) continue;
    take(i);
    me.phase = SPARE; me.why = NONE; me.slot = count(me.present & ((1 << me.id) - 1)); ex = Extra{};
    return true;
  }
  return false;
}
static int failedPacks;                            // for the simulation's report
inline Action handOut() {
  int idle = -1, seenIdle = 0;
  for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role == FREE && !near[i].s.plan.hash) {
    seenIdle++;
    if (!(ex.crew >> near[i].s.id & 1) && (idle < 0 || near[i].s.id < near[idle].s.id)) idle = i;
  }
  auto clear = [&] { shift(me, baseX, baseY); baseX = baseY = 0; dropMap(); me.plan = Plan{}; me.present = ex.team; me.acks = 0; ex.order = NO_ORDER; ex.legs = 0; };
  const int parking = ex.packs - 1, pushers = ex.packs, leave = ex.packs + 1;   // the steps after the bearers
  if (ex.order == POST) {
    if (ex.packs && ex.step < pushers) {
      int i = find(ex.who);
      if (i >= 0 && near[i].s.plan.hash == me.plan.hash) {
        if (ex.step < parking) ex.gone |= 1 << ex.who;
        clear(); ex.step++; me.last = me.T;
      } else if (me.T - ex.since > 40) clear();
      return wait();
    }
    if (ex.step == pushers) {                      // relays who has it and when to go
      for (int i = 0; i < nears; i++) if (near[i].s.plan.hash == me.plan.hash) {
        me.acks |= near[i].s.acks;
        if (near[i].s.plan.go) me.plan.go = near[i].s.plan.go;
      }
      int here = 0;
      for (int i = 0; i < nears; i++) here += near[i].s.phase == EXPLORE && near[i].s.plan.hash == me.plan.hash;
      // The crew leaves only when everybody else is here too: whoever is still about would be in its way later.
      for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role != WANDER) me.acks |= 1 << near[i].s.id;
      int all = ex.team & ~ex.gone & ~1;
      if (!me.plan.go && here == 4 && (me.acks & me.present) == me.present && ((me.acks & all) == all || me.T - ex.since > 500)) me.plan.go = me.T + 6;
      if (me.plan.go && me.T >= me.plan.go) { clear(); ex.step++; me.last = me.T; }
      return wait();
    }
    // The parking map is on show: stay until nobody needs it any more.
    for (int i = 0; i < nears; i++) if (near[i].s.phase == SPARE && near[i].s.plan.hash == me.plan.hash) me.acks |= 1 << near[i].s.id;
    int others = me.present & ~(1 << me.id);
    if ((me.acks & others) == others || me.T - ex.since > 160) {
      me.phase = SPARE; me.slot = count(me.present & ((1 << me.id) - 1)); me.last = me.T - LEAD; ex = Extra{};
    }
    return wait();
  }
  if (me.why) return wait();
  if (ex.packs && ex.step == leave) {              // the keepers' pieces are not needed any more
    for (int i = 0; i < nears; i++) if (shows(i) && !near[i].s.plan.crates && near[i].s.phase == DEPOT) { take(i); ex.order = POST; ex.since = me.T; me.acks = 0; me.last = me.T; return wait(); }
    return wait();
  }
  if (ex.packs && ex.step <= parking && idle < 0) return wait();
  collect(); __builtin_memcpy(grid, all_, sizeof grid);
  ex.since = me.T;
  if (!ex.packs) {
    ex.packs = layPacks(-1); ex.legs = 0;
    if (!ex.packs) { me.why = NO_ROUTE; failedPacks = 1; }
    dropMap(); me.present = ex.team; me.last = me.T;
    return wait();
  }
  bool good = false;
  ex.order = POST;
  if (ex.step < parking) {
    ex.who = near[idle].s.id;
    good = layPacks(ex.step + 2); me.present = 1 << ex.who;
  } else if (ex.step == parking) {                 // choose the pushers first: free ants if there are enough, those in sight before others
    ex.who = near[idle].s.id;
    int keepers = 1, left = ex.team & ~ex.gone & ~(1 << me.id) & ~(1 << ex.who), crew = 0;
    for (int i = 0; i < nears; i++) if (friendly(i) && nx[i].role == KEEP) keepers |= 1 << near[i].s.id;
    for (int round = 0; round < 3; round++) for (int id = 0; id < IDS && count(crew) < 4; id++) {
      if (!(left >> id & 1) || (crew >> id & 1) || (round < 2 && (keepers >> id & 1))) continue;
      int i = find(id);
      if (!round && (i < 0 || nx[i].role != FREE)) continue;
      crew |= 1 << id;
    }
    int rest = ex.team & ~ex.gone & ~crew;
    good = count(crew) == 4 && layPacks(-1) && (ex.legs = 0, layParking(count(rest)));
    ex.crew = crew; me.present = rest;
  } else {
    good = layPacks(1); me.present = ex.crew; ex.legs = 0;
    int ids[4], from[4][2], who[4] = {0, 1, 2, 3}, n = 0;
    for (int id = 0; id < IDS && n < 4; id++) if (ex.crew >> id & 1) {
      int i = find(id);
      from[n][0] = me.x + (i >= 0 ? near[i].u : 0); from[n][1] = me.y + (i >= 0 ? near[i].v : 0); ids[n++] = id;
    }
    if (good && planStep(box_, whole_, 0, me.x, me.y)) { int c = whole_.crate[0]; assignSlots(shapes[c], homeX[c], homeY[c], route.stand[0], from, who); }
    for (int i = 0; i < 4; i++) me.plan.crew[i] = ids[who[i]];
    me.plan.go = 0;
  }
  if (!good) { failedPacks = 2 + ex.step; clear(); me.why = NO_ROUTE; return wait(); }
  if (ex.step == parking) { int k = 0; for (int id = 0; id < IDS; id++) if (ex.crew >> id & 1) me.plan.crew[k++] = id; }
  me.plan.hash = planHash(); me.acks = 0;
  return wait();
}
// A bearer goes to its place by the host's directions. Its map shows the pack, not the way there.
// On the floor of a pack's map all is as in stage A. An ant beside it takes everything else for unknown, not for walls.
// Before the crew leaves, each pusher has a place beside the host that keeps the ways in open.
inline Action toPack() {
  static const signed char SIDE[4][2] = {{-1, 0}, {1, 0}, {-1, 1}, {1, 1}};
  int u = 0, v = 0;
  if (me.phase == EXPLORE) for (int i = 0; i < 4; i++) if (me.plan.crew[i] == me.id) { u = SIDE[i][0]; v = SIDE[i][1]; }
  for (auto &row : grid) for (unsigned char &g : row) if ((g & 3) == WALL) g = 0;
  return goTo(me.box.x + me.plan.home % me.box.w + u, me.box.y + me.plan.home / me.box.w + v);
}
inline Action carry() {
  if ((me.x + baseX == ex.tx && me.y + baseY == ex.ty) || (me.T - ex.since > 100 && !(me.T & 3))) return done();
  if (!ex.at && ex.legs) { ex.wx += DX[ex.leg[0] & 3] * (ex.leg[0] >> 2); ex.wy += DY[ex.leg[0] & 3] * (ex.leg[0] >> 2); ex.at = 1; }
  while (ex.at < ex.legs && atCorner()) {
    int k = ex.leg[ex.at] & 3, n = ex.leg[ex.at] >> 2;
    ex.wx += DX[k] * n; ex.wy += DY[k] * n; ex.at++; ex.since = me.T;
  }
  return goTo(ex.wx - baseX, ex.wy - baseY);
}
// The crew has pushed all crates of its pack home. The next pack waits near a place on this map.
inline Action nextPack() {
  for (int i = 0; i < nears; i++) if (shows(i) && near[i].s.plan.pack == me.plan.pack + 1 && (near[i].s.phase == CREW || nx[i].role == CARRY)) {
    int crew[4], slot = me.slot, present = me.present;
    for (int j = 0; j < 4; j++) crew[j] = me.plan.crew[j];
    take(i);
    for (int j = 0; j < 4; j++) me.plan.crew[j] = crew[j];
    me.present = present; me.slot = slot; me.turn = me.legs = me.leg = me.pushed = me.begun = me.acks = 0;
    return wait();
  }
  if (me.T > me.last + 500) return giveUp();
  int gx = me.box.x + me.plan.meet % me.box.w, gy = me.box.y + me.plan.meet / me.box.w;
  auto goal = [&](int x, int y) { return x - gx < 2 && gx - x < 2 && y - gy < 2 && gy - y < 2; };
  auto open = [](int x, int y) { return floorAt(x, y) && !crateNow[y][x]; };
  if (goal(me.x, me.y) && !((me.T >> 3) + me.id & 3)) return walk((me.id + (me.T >> 5)) & 3);   // makes room
  int at = -1;
  if (!standsFirm()) at = search(me.x, me.y, [&](int x, int y) { return open(x, y) && !antAt(x, y); }, [&](int x, int y) { return x == gx && y == gy; });
  if (at < 0) at = search(me.x, me.y, open, [&](int x, int y) { return x == gx && y == gy; });
  int k = at < 0 ? 4 : way[at / S][at % S];
  return k < 4 ? walk(k) : wait();
}

// ---- One turn of a depot ant ----
// A healthy depot has made progress lately. The host then does not take part in resets, and that alone stops them.
inline bool healthy() {
  if (ex.role == HOST) return me.T - me.last < 1500;
  int h = hostInSight();
  return h >= 0 && me.T - near[h].s.last < 1500;
}
inline void trimDepot() {                          // the last resort: a load may go, what a seated ant keeps never
  if (seated(ex.role) || ex.role == CARRY || me.plan.hash) return;
  if (me.size * 8 > roomBits()) { dropMap(); shed = 1; }
}
inline void relocate() {                           // I do not know where I am. Whoever meets me tells me.
  dropMap(); baseX = baseY = 0;
  me.x = me.y = me.sx = me.sy = MID; me.frame = 32 + me.id; me.errors = 0; me.plan = Plan{}; me.present = 0;
  ex = Extra{}; ex.role = WANDER;
}
inline Action depot() {
  stranger = false; adopt = me.frame;
  for (int i = 0; i < nears; i++) {                // whoever has a seat is right about places
    const State &o = near[i].s;
    if (o.epoch != me.epoch || o.phase == HALT || o.phase == LOST) continue;
    if (o.frame == me.frame) {
      if (o.act == STAY && (me.x + near[i].u != o.x || me.y + near[i].v != o.y) && !seated(ex.role)) me.errors = 1;
      if (o.phase == DEPOT && nx[i].site > ex.site && me.frame == 0 && ex.role != HOST) { ex.site = nx[i].site; ex.px = nx[i].px; ex.py = nx[i].py; }
      continue;
    }
    stranger = true;
    if (o.act == STAY && o.frame < adopt && !seated(ex.role)) { adopt = o.frame; shiftX = o.x - me.x - near[i].u; shiftY = o.y - me.y - near[i].v; }
  }
  if (me.errors) { relocate(); return wait(); }
  // The crew is at work, the depot is gone and nobody shows me the parking map: I am late, and wait as stage A's latecomers do.
  if (ex.role == FREE && hostInSight() >= 0) ex.since = me.T;
  if (!seated(ex.role) && ex.role != CARRY && hostInSight() < 0 && crewLeft() && !answer() && me.T - ex.since > 400) {
    dropMap(); me.phase = LATE; me.plan = Plan{}; me.present = 0; ex = Extra{};
    return wait();
  }
  if (me.phase != DEPOT) return wait();
  if (ex.role == CARRY) {                          // its map is no help on the way
    if (!opened) { shift(me, baseX, baseY); Rect r{me.x - 2, me.y - 2, 5, 5}; r.add(ex.wx, ex.wy); layGrid(r); __builtin_memset(grid, 0, sizeof grid); opened = true; }
    return carry();
  }
  if (!opened) {
    int fx = ex.role == HOME && ex.legs ? ex.wx : ex.role == HOME || ex.role == FREE || seated(ex.role) ? (ex.site ? ex.px : MID) : ex.role == OUT ? ex.wx : ex.role == WORK ? ex.tx : me.x,
        fy = ex.role == HOME && ex.legs ? ex.wy : ex.role == HOME || ex.role == FREE || seated(ex.role) ? (ex.site ? ex.py : MID) : ex.role == OUT ? ex.wy : ex.role == WORK ? ex.ty : me.y;
    if (me.frame) { fx = me.x; fy = me.y; }
    if (!lay(fx, fy)) { relocate(); return wait(); }
  }
  if (adopt != me.frame) {
    if (ex.role == WANDER) learn(WANDER_BITS);
    bool unsure = me.frame >= 32 || me.sx + baseX < 8;
    baseX += shiftX; baseY += shiftY; me.frame = adopt;
    if (unsure && adopt < 32) { me.sx = -baseX; me.sy = -baseY; }   // where it started is not known: 0, 0 in the frame
    if (me.box.w) me.hash = hashGrid(me.box, baseX, baseY);
    if (!adopt && ex.role == WANDER) { ex.role = HOME; ex.since = me.T; }
    return wait();
  }
  me.sync = stranger && !seated(ex.role) ? (me.sync + 1) % 7 : 0;
  if (me.sync == 1 || me.sync == 2) {
    if (ex.role == WANDER) learn(WANDER_BITS); else if (ex.role == WORK) learn(MAP_BYTES * 8, false);
    return wait();
  }
  switch (ex.role) {
    case WANDER: learn(WANDER_BITS); return wander();
    case HOME: return goHome();
    case FREE: return idle();
    case OUT: return follow();
    case WORK: return work();
    case KEEP: return keep();
    default: return host();
  }
}
