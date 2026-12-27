// Stage B: from the finished map to pushing. The plan is cut into packs; each pack is a map on which only the ways of its crates
// are floor. The host shows one pack at a time in its own memory (a poster), and the ant it is for copies it. Nothing about the
// plan is stored: the host works it out again for every poster, from the same map.
//   posters 0 .. K-2: packs 2 .. K, each for one bearer, who waits with it where the crew will come by
//   poster  K-1:      pack 1 for the four pushers. Those who keep a part of the map get it from the others afterwards
//   poster  K:        the parking map for everybody else. Now the parts are not needed any more, and the depot dissolves
#pragma once
#include "depot.hpp"

// Why a hand-out fails, for the tests. 11: the map, 12: no order of crates, 13: a way, 14: no way to a pack's bearer, 15: the code of a pack,
// 16: its size, 17: no place to meet, 18: something else in it. Of several tries the last one counts.
#ifdef TEST_REPORT
static int failedPacks, whyPacks;
#define BECAUSE(code) (whyPacks = code, false)
#endif
#ifndef BECAUSE
#define BECAUSE(code) false
#endif
constexpr int MOST_PACKS = 9, PACK_BITS = CAPACITY - 16;  // the size check counts the largest state there can be
struct Pack { int from, meetX, meetY, x, y; };     // first crate; where the crew reads the pack; where its bearer stands (from pack 2 on)
static Pack packs_[MOST_PACKS + 2];
static Plan whole_;                                // all crates
static Rect box_;                                  // and the box that its places count in
static int endX_[MAX_CRATES + 1], endY_[MAX_CRATES + 1], packCount, packLegs;
static bool (&ways_)[S][S] = crateNow;             // idle until the crew pushes
static unsigned char (&full_)[S][S] = spare_;      // the whole map, while grid holds a pack
using Tiles = bool[S][S];

inline void room(Tiles &to, int x, int y, int r) { for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) to[y + v][x + u] = true; }
inline void trace(Tiles &to, int x, int y) {       // the way the last search found to (x, y), three wide
  room(to, x, y, 1);
  for (int k; (k = lastStep(x, y)) < 4;) { x -= DX[k]; y -= DY[k]; room(to, x, y, 1); }
}
// All tiles that the crew and the crate use in step k of the plan.
inline bool markWays(int k, Tiles &to) {
  Plan &p = whole_;
  int c = p.crate[k];
  if (!planStep(box_, p, k, endX_[k], endY_[k])) return false;
  Shape &s = shapes[c];
  int x = nowX[c], y = nowY[c];
  auto sweep = [&](Shape &q, int a, int b) { for (int i : upTo{q.n}) room(to, a + q.x[i], b + q.y[i], 1); };
  if (k) sweep(shapes[p.crate[k - 1]], nowX[p.crate[k - 1]], nowY[p.crate[k - 1]]);
  const int(*z)[2] = s.group(route.stand[0]);
  for (int i : upTo{8}) {                    // to each of the four places, also around the other three
    int gx = x + z[i & 3][0], gy = y + z[i & 3][1];
    reach(endX_[k], endY_[k], [&](int a, int e) {
      for (int j : upTo{4}) if (i > 3 && j != (i & 3) && a == x + z[j][0] && e == y + z[j][1]) return false;
      return !solid[e][a] && !s.has(a - x, e - y);
    });
    if (seen[gy][gx]) trace(to, gx, gy);
  }
  sweep(s, x, y);
  for (int l : upTo{route.legs}) {
    int d = pushDir(route.stand[l] / 4);
    if (l && route.stand[l] != route.stand[l - 1] && rehearse(s, x, y, s.group(route.stand[l - 1]), s.group(route.stand[l])))
      for (int i : upTo{4}) for (int t = 0; t <= dance.length; t++) to[dance.at[i][t] / S][dance.at[i][t] % S] = true;
    for (int j = route.len[l]; j--;) { x += DX[d]; y += DY[d]; sweep(s, x, y); }
  }
  const int *e = s.group(route.stand[route.legs - 1])[1];
  endX_[k + 1] = x + e[0]; endY_[k + 1] = y + e[1];
  return true;
}
// What can be walked to from (x, y) when the first k crates are home, around the bearers of packs 2 .. j-1.
inline int reachFrom(int x, int y, int j, int k) {
  Plan &p = whole_;
  for (int c : upTo{crates}) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
  for (int i : upTo{k}) { nowX[p.crate[i]] = box_.atX(p.goal[i]); nowY[p.crate[i]] = box_.atY(p.goal[i]); }
  layObstacles(-1);
  for (int i = 2; i < j; i++) solid[packs_[i].y][packs_[i].x] = true;
  return reach(x, y, [](int a, int b) { return !solid[b][a]; });
}
// Where the pack that begins with step k changes hands: the bearer stands on the first good place off all ways, the crew comes
// to the tile before it.

// Makes pack j, steps from .. to-1, in the grid and in me.plan. False if somebody could not hold it.
inline bool layPack(int j, int from, int to) {
  Plan &p = whole_;
  Pack &here = packs_[j], &next = packs_[j + 1];
  const int mx = from ? here.meetX : endX_[0], my = from ? here.meetY : endY_[0];
  wipe(ways_);
  for (int k = from; k < to; k++) if (!markWays(k, ways_)) return BECAUSE(18);
  if (from) { reachFrom(endX_[from], endY_[from], j, from); trace(ways_, mx, my); }
  room(ways_, mx, my, from ? 2 : 3);
  if (to < p.crates) { reachFrom(endX_[to], endY_[to], j + 1, to); trace(ways_, next.meetX, next.meetY); }
  int hx[MAX_CRATES], hy[MAX_CRATES];
  for (int k : upTo{p.crates}) { hx[k] = homeX[p.crate[k]]; hy[k] = homeY[p.crate[k]]; }
  each([&](int x, int y) {
    bool floor = ways_[y][x] && (full_[y][x] & 3) == FLOOR;
    int own = 0;
    for (int k : upTo{p.crates}) {
      Shape &s = shapes[p.crate[k]];
      bool home = s.has(x - hx[k], y - hy[k]), goal = s.has(x - box_.atX(p.goal[k]), y - box_.atY(p.goal[k]));
      if (k >= from && k < to) own |= (home ? CRATE : 0) | (goal ? GOAL : 0);
      if (k < from ? goal : k >= to && home) floor = false;  // a crate that stands still in this pack
    }
    for (int i = 2; i <= j + (to < p.crates); i++) if (packs_[i].x == x && packs_[i].y == y) floor = false;
    grid[y][x] = floor ? FLOOR | own : 0;
  });
  reach(mx, my, floorAt);
  Rect r{};
  each([&](int x, int y) { if (seen[y][x]) r.add(x, y); else grid[y][x] = 0; });
  r = {r.x - 1, r.y - 1, r.w + 2, r.h + 2};
  if (!holds(r)) return BECAUSE(18);
  each([&](int x, int y) { if (r.has(x, y) && !grid[y][x]) grid[y][x] = WALL; });
  // The crew will plan each step from this map alone. So do that now, and count what it will have to remember.
  Plan &q = me.plan;
  q = Plan{}; q.hash = q.go = 1; q.pack = j; q.crates = to - from; q.packs = MOST_PACKS;
  q.home = r.number(mx, my);
  if (to < p.crates) q.meet = r.number(next.meetX, next.meetY);
  bool good = findCrates(r) && crates == q.crates;
  int legs = 0;
  for (int k = from, x = mx, y = my; k < to && good; k++) {
    int c = 0;
    while (c < crates && (homeX[c] != hx[k] || homeY[c] != hy[k])) c++;
    q.crate[k - from] = c; q.goal[k - from] = r.number(box_.atX(p.goal[k]), box_.atY(p.goal[k]));
    good = c < crates && planStep(r, q, k - from, x, y) && route.legs;
    if (!good) break;
    if (route.legs > legs) legs = route.legs;
    const int *e = shapes[c].group(route.stand[route.legs - 1])[1];
    x = route.endX + e[0]; y = route.endY + e[1];
  }
  good = good || BECAUSE(18);
  if (good) { encodeGrid(r); good = codeSize >= 0 || BECAUSE(15); }
  if (good) {
    State s = me; s.phase = CREW; s.act = WALK; s.box = r; s.present = 1; s.legs = legs; s.why = NONE;
    int most = stateBits(s);
    s.phase = DEPOT; s.legs = 0;
    for (int role : {CARRY, HOST}) {
      Extra x = ex; x.role = role; x.site = x.ready = 1; x.order = POST; x.legs = packLegs;
      BitCount c; fields(c, s); extra(c, s, x);
      if (c.n > most) most = c.n;
    }
    good = most + codeSize * 8 <= PACK_BITS || BECAUSE(16);
  }
  if (good) { adoptCode(r); me.whole = 1; }
  copy(grid, full_);
  findCrates(box_);
  return good;
}
// The straight legs from the depot to the bearer's place of pack j, on the board as it is now.
inline bool layBearer(int j) {
  Pack &m = packs_[j];
  reachFrom(me.x, me.y, j, 0);
  ex.tx = m.x + baseX; ex.ty = m.y + baseY;
  bool good = seen[m.y][m.x] && writeLegs(m.x, m.y);
  packLegs = ex.legs;
  return good;
}
// Cuts the whole plan into packs. grid: the union of what the keepers hold. want: which pack to leave in my memory; 0: none, only
// count them. Returns the number of packs, 0 if there is no plan.
inline int layPacks(int want) {
  crates = packLegs = 0;
  fillGrid();
  box_ = knownBox();
  int legs;
  if (!findCrates(box_) || !findGoals(box_)) return BECAUSE(11);
  if (!planAll(box_, whole_, me.x, me.y, 0, &legs)) return BECAUSE(12);
  copy(full_, grid);
  avoidNothing();
  endX_[0] = me.x; endY_[0] = me.y; room(avoid, me.x, me.y, 3);
  for (int k : upTo{whole_.crates}) if (!markWays(k, avoid)) return BECAUSE(13);
  reachFrom(me.x, me.y, 0, 0);
  copy(open_, seen);
  packCount = 1;
  for (int from = 0, to; from < whole_.crates; from = to) {
    int j = packCount;
    Pack best{};
    to = 0;
    for (int e = from + 1; e <= whole_.crates; e++) {
      packs_[j + 1] = Pack{};
      if (e < whole_.crates) { if (j == MOST_PACKS) continue; int n = reachFrom(endX_[e], endY_[e], j + 1, e), ok = 0; for (int i = 1; i < n && !ok; i++) if (int x = order[i] % S, y = order[i] / S; standsWell(x, y)) { int d = lastStep(x, y); packs_[j + 1] = {e, x - DX[d], y - DY[d], x, y}; trace(avoid, x - DX[d], y - DY[d]); ok = 1; } if (!ok) { (void)BECAUSE(17); continue; } }
      if (!layPack(j, from, e)) { if (to) break; continue; }
      to = e; best = packs_[j + 1];
    }
    if (!to) return 0;
    packs_[j + 1] = best;
    if (to < whole_.crates) {
      open_[best.y][best.x] = false; packCount = j + 1;
      if (!layBearer(j + 1)) return BECAUSE(14);
    }
  }
  dropMap(); opened = true; me.plan = Plan{};
  ex.legs = packLegs = 0;
  if (!want) return packCount;
  if (want > 1 && !layBearer(want)) return 0;
  if (!layPack(want, packs_[want].from, want < packCount ? packs_[want + 1].from : whole_.crates)) return 0;
  me.plan.packs = packCount;
  return packCount;
}
// The parking map: a piece of floor round the depot, and one place off all ways for each of n ants.


// Copies the plan and the map that neighbour i shows. last comes along: it says when the poster was made.
inline void take(int i) {
  State &o = near[i].s;
  unlay();
  readCode(near[i], raw);
  me.box = o.box; me.size = o.size; me.hash = o.hash; me.whole = 1;
  me.plan = o.plan; me.present = o.present; me.last = o.last; me.act = STAY; me.acks = o.acks | 1 << me.id; me.why = NONE;
}
// Is there a poster for me? Pushers get pack 1 and wait beside the host; the rest get the parking map and go.
inline bool answer() {
  for (int i : upTo{nears}) {
    State &o = near[i].s;
    if (o.epoch != me.epoch || o.frame || !o.plan.hash || !o.box.w) continue;
    bool host = o.phase == DEPOT && nx[i].role == HOST && nx[i].order == POST, mine = crewOf(o.plan) >> me.id & 1, parking = o.plan.parks && !o.plan.crates;
    if (o.plan.pack > 1) {                         // a later pack: only from the host, only for one
      if (!host || nx[i].who != me.id || ex.role != FREE) continue;
      take(i);
      setRole(CARRY);
      takeWay(nx[i]); ex.at = 0; ex.wx = ex.px; ex.wy = ex.py;
      return true;
    }
    if (o.plan.pack) {                             // nobody who keeps a part of the map may take it before the parking map is made
      int h = hostInSight();
      if (!mine || !(host || o.phase == EXPLORE) || (ex.role == KEEP && h >= 0 && !near[h].s.plan.parks)) continue;
      take(i);
      me.phase = EXPLORE; ex = Extra{};
      return true;
    }
    if (!parking || !(host || o.phase == SPARE) || (mine && me.T - o.last < LOST_AFTER)) continue;
    take(i);
    me.phase = SPARE; me.last = me.T - LEAD; ex = Extra{};
    me.slot = me.present >> me.id & 1 ? count(me.present & ((1 << me.id) - 1)) : me.id % me.plan.parks;
    return true;
  }
  return false;
}
constexpr int HANDOVER = 150, DISSOLVE = 500, MOST_SWAPS = 6;      // turns to wait for a pusher before another takes its place; for the last ones to take the parking map
inline Action handOut() {
  int idle = -1, hands = 0, here = 0, keepers = 0, sight = 0;  // sight: depot ants that still need something
  for (int i : upTo{nears}) {
    int id = near[i].s.id;
    if (me.plan.hash && near[i].s.plan.hash == me.plan.hash && near[i].s.epoch == me.epoch) me.acks |= near[i].s.acks | 1 << id;
    if (keeps(i)) keepers |= 1 << id;
    if (!friendly(i) || nx[i].role == CARRY) continue;
    sight |= 1 << id;
    if (nx[i].role != FREE || near[i].s.act != STAY) continue;
    hands++; here |= 1 << id;
    if (idle < 0 || id < near[idle].s.id) idle = i;
  }
  auto clear = [] { dropMap(); me.plan = Plan{}; me.present = ex.team; me.acks = 0; ex.order = NO_ORDER; ex.legs = 0; };
  auto fail = [&](int code) {                      // no longer healthy: the team starts over
#ifdef TEST_REPORT
    failedPacks = code == 1 ? whyPacks : code;
#endif
    clear(); me.why = NO_ROUTE; return wait();
  };
  const int first = ex.packs - 1, late = waited();
  if (ex.order == POST) {
    if (ex.step < first) {
      if (me.acks >> ex.who & 1) { ex.gone |= 1 << ex.who; clear(); ex.step++; me.last = me.T; }
      else if (late > 40) clear();
    } else if (ex.step == first) {
      int open = ex.crew & ~me.acks & ~keepers;
      if (!open) { clear(); ex.step++; me.last = me.T; }
      else if (late > HANDOVER) {                  // someone has not come: another takes its place, and the others copy again
        int other = here & ~ex.crew, id = highest(open) - 1;
        if (!other) other = count(ex.crew & keepers) < 3 ? keepers & ~ex.crew : 0;    // never four of them: somebody has to hold the pack now. which is always here, and gets the pack later
        if (!other || ++ex.seat > MOST_SWAPS) return fail(9);
        other = highest(other) - 1;
        ex.crew ^= 1 << id | 1 << other; me.present = ex.crew;
        for (int &c : me.plan.crew) if (c == id) c = other;
        me.plan.hash = planHash(); me.acks = 0; ex.since = me.last = me.T;  // last tells the others which one is newer
      }
    } else if (sight && late < DISSOLVE) me.last = me.T;  // some still have to copy; whoever is not here gets the map from the others
    else if (me.T - me.last > 24) {
      if (ex.crew & keepers) return fail(10);      // a keeper that shall push has not got its pack
      me.phase = SPARE; me.slot = 0; me.last = me.T - LEAD; ex = Extra{};
    }
    return wait();
  }
  if (me.why) return wait();
  // Nobody is here to take the next one. All were counted who have ever been here, so some may be lost, and then waiting is no use.
  if (ex.packs && ex.step <= first && idle < 0) return me.T - me.last > PATIENCE ? fail(7) : wait();
  if (ex.packs && ex.step == first && hands < 4 && me.T - me.last < HANDOVER) return wait();
  collect(); copy(grid, all_);
  ex.since = me.T;
  if (!ex.packs) {
    ex.packs = layPacks(0);
    if (!ex.packs) return fail(1);
    // Every later pack needs a free ant, pack 1 four more, and one of these four has to be free as well.
    if (count(ex.team) - 1 < ex.packs + 3 || count(ex.team & ~keepers) - 1 < ex.packs) return fail(8);
    me.last = me.T;
    dropMap();
    return wait();
  }
  bool good;
  ex.order = POST;
  if (ex.step < first) {
    ex.who = near[idle].s.id;
    good = layPacks(ex.step + 2); me.present = 1 << ex.who;
  } else if (ex.step == first) {                   // free ants in sight first, then other free ants, keepers last
    int left = ex.team & ~ex.gone & ~1, n = 0, ids[4];
    for (int set : {left & here, left & ~keepers, left}) for (int id = 0; id < IDS && n < 4; id++) if (set >> id & 1 && !(ex.crew >> id & 1)) { ex.crew |= 1 << id; ids[n++] = id; }
    good = n == 4 && layPacks(1); me.present = ex.crew;
    for (int k : upTo{n}) me.plan.crew[k] = ids[k];
    me.plan.go = 0;
  } else {
    me.present = me.roster & ~ex.gone & ~ex.crew;  // a place for each, also for those who come late
    good = layPacks(0) && [&](int n){
  static int place[IDS][2];
  const int from[2] = {me.x, me.y};
  for (int i = 2; i <= packCount; i++) { grid[packs_[i].y][packs_[i].x] = WALL; avoidTile(packs_[i].x, packs_[i].y, 0); }
  // The depot lies on the crew's way. Beyond it nobody shall cross that way: a crate would come to stand before a parked ant's nose.
  bool found = false;
  for (across = 7; across < 2 * S && !found; across += found ? 0 : S) found = pick(whole_.crate[0], n, false, place, from) == n;
  Rect all{me.x - 6, me.y - 6, 13, 13};
  for (int i : upTo{n}) all.add(place[i][0], place[i][1]);
  for (int more = 0; more < 60 && found; more += 4) {
    Rect r{all.x - more, all.y - more, all.w + 2 * more, all.h + 2 * more};
    reach(me.x, me.y, [&](int x, int y) { return r.has(x, y) && freeFloor(x, y) && (!avoid[y][x] || by(x, y, me.x, me.y, across)); });
    bool good = true;
    for (int i : upTo{n}) good &= seen[place[i][1]][place[i][0]];
    if (!good) continue;
    r = {r.x - 1, r.y - 1, r.w + 2, r.h + 2};
    if (!holds(r)) return false;
    each([&](int x, int y) { grid[y][x] = !r.has(x, y) ? 0 : seen[y][x] ? FLOOR : WALL; });
    me.plan = Plan{}; me.plan.hash = me.plan.go = 1; me.plan.parks = n;
    for (int i : upTo{n}) me.plan.park[i] = r.number(place[i][0], place[i][1]);
    return store();
  }
  return false;
}(count(me.present));
    int n = 0;
    for (int id : upTo{IDS}) if (ex.crew >> id & 1) me.plan.crew[n++] = id;
    me.last = me.T;
  }
  if (!good) return fail(2 + ex.step);
  me.plan.hash = planHash(); me.acks = 0;
  return wait();
}
// The four with pack 1 wait beside the host until it has gone and all are together. Whoever holds a pack that was changed since
// takes the new one, or goes back to being free.
constexpr int HEAD_START = 100;                    // turns for the others to get out of the lanes, or they meet the crew in one
inline Action muster() {
  Plan &p = me.plan;
  int here = 1 << me.id, crew = crewOf(p);
  bool host = false;
  for (int i : upTo{nears}) {
    State &o = near[i].s;
    if (o.epoch != me.epoch) continue;
    host |= friendly(i) && nx[i].role == HOST;
    if (o.plan.pack != 1) continue;
    if (o.plan.hash == p.hash) {
      if (o.phase == EXPLORE) here |= 1 << o.id;
      me.acks |= o.acks;                           // the host may not see all four
      if (o.plan.go) p.go = o.plan.go;
    } else if (o.last > me.last && !p.go) {
      if (crewOf(o.plan) >> me.id & 1) take(i); else { dropMap(); p = Plan{}; me.phase = DEPOT; me.present = 0; setRole(HOME); }
      return wait();
    }
  }
  if (!p.go && here == crew && !(crew & ((1 << me.id) - 1)) && !host && nearby(me.box.atX(p.home), me.box.atY(p.home), 2)) p.go = me.T + HEAD_START;
  if (p.go && me.T >= p.go) {
    me.phase = CREW; me.turn = me.legs = 0; me.last = me.T;
    for (int i : upTo{4}) if (p.crew[i] == me.id) me.slot = i;
    return wait();
  }
  return openMap() ? toPack() : wait();
}
// To where this pack begins. On the floor of a pack's map all is as in stage A, but beside it an ant takes everything else for
// unknown, not for walls.
inline Action offMap(int x, int y, int close) {
  each([](int a, int b) { if ((grid[b][a] & 3) == WALL) grid[b][a] = 0; });
  return goTo(x, y, close);
}
inline Action toPack(int close) {                 // or to where the next one is, when this one is done
  int to = me.phase == CREW && me.turn == me.plan.crates && me.plan.pack < me.plan.packs ? me.plan.meet : me.plan.home;
  return offMap(me.box.atX(to), me.box.atY(to), close);
}
// A bearer goes to its place by the host's directions. Its map shows the pack, not the way there.
inline Action carry() {
  if (by(me.x + baseX, me.y + baseY, ex.tx, ex.ty, 0) || (waited() > 100 && !(me.T & 3))) return done();
  return along(1);
}
// The crew has pushed all crates of its pack home. The next pack waits near a place on this map.
inline Action nextPack() {
  for (int i : upTo{nears}) {
    State &o = near[i].s;
    if (o.epoch != me.epoch || o.plan.pack != me.plan.pack + 1 || (o.phase != CREW && nx[i].role != CARRY)) continue;
    int crew[4], slot = me.slot, present = me.present;
    copy(crew, me.plan.crew);
    take(i);
    copy(me.plan.crew, crew);
    me.present = present; me.slot = slot; me.turn = me.legs = me.leg = me.pushed = me.begun = 0; me.acks = 1 << me.id; me.plan.go = 0; me.last = me.T;
    return wait();
  }
  if (me.T > me.last + 500) return giveUp();
  int gx = me.box.atX(me.plan.meet), gy = me.box.atY(me.plan.meet);
  if (int k = (me.id + (me.T >> 5)) & 3; nearby(gx, gy, 1) && !(((me.T >> 3) + me.id) & 3) && floorAt(me.x + DX[k], me.y + DY[k])) return walk(k);   // makes room
  each([](int x, int y) { if (floorAt(x, y)) grid[y][x] = crateNow[y][x] ? WALL : FLOOR; });
  return goTo(gx, gy);
}

// ---- One turn of a depot ant ----
// A healthy depot has made progress lately. The host then does not take part in resets, and that alone stops them.
constexpr int HELD_UP = 8;                         // turns without a step
constexpr int PULSE = 2500;                        // one trip to the far end of a large maze and back takes up to 1,500 turns
inline bool healthy() {
  int h = hostInSight();
  if (ex.role == HOST) return !me.why && me.T - me.last < PULSE;
  return h >= 0 && !near[h].s.why && me.T - near[h].s.last < PULSE;
}
inline void relocate() {                           // I do not know where I am. Whoever meets me tells me.
  dropMap(); baseX = baseY = 0;
  me.x = me.y = me.sx = me.sy = MID; me.frame = (me.family == PIANO ? 64 : 32) + me.id; me.errors = 0; me.plan = Plan{}; me.present = 0;
  ex = Extra{}; ex.role = WANDER;
}
inline Action depot() {
  stranger = false; adopt = me.frame;
  const bool fixed = seated();
  for (int i : upTo{nears}) {                // whoever has a seat is right about places
    State &o = near[i].s;
    if (o.epoch != me.epoch || o.phase == HALT || o.phase == LOST) continue;
    if (o.phase == DEPOT && o.why) me.why = NO_ROUTE;
    if (me.family == PIANO && !me.noticed && !fixed && ex.role != CARRY && ((o.phase == LATE && o.trail) || o.phase == SOKO)) {
      if (o.frame == me.frame) { me.sx = o.sx; me.sy = o.sy; } return goLate(1);
    }  // the host has failed. Everyone passes it on, and asks for a reset
    if (o.frame == me.frame) {
      if (o.act == STAY && (me.x + near[i].u != o.x || me.y + near[i].v != o.y) && !fixed) me.errors = 1;
      if (o.phase == DEPOT && (nx[i].site > ex.site || (nx[i].role == HOST && me.family == PIANO && nx[i].ready)) && !me.frame && ex.role != HOST) takeSite(nx[i]);
      continue;
    }
    stranger = true;
    if (o.act == STAY && o.frame < adopt && !fixed) { adopt = o.frame; shiftX = o.x - me.x - near[i].u; shiftY = o.y - me.y - near[i].v; }
  }
#ifdef TEST_SICK                                   // the first host finds no plan from this turn on
  if (!me.epoch && ex.role == HOST && me.T >= TEST_SICK) me.why = NO_ROUTE;
#endif
#ifdef TEST_LOST                                   // one ant or two are wrong about their places. Never one with a seat: it takes nobody's word
  if (me.T == TEST_LOST && !fixed && (me.id == 2 || me.id == 5)) me.errors = 1;
#endif
  if (me.errors) { relocate(); return wait(); }
  bool alone = hostInSight() < 0;
  // Who is lost may never hear that all is done, so it agrees now and then. Ant 0 does not: with it the depot begins, and
  // where it has been left, there is a crew.
  if (alone && me.id && !fixed && !(me.T & 15)) return done();
  if (ex.role == FREE && !alone && (me.family != PIANO || !me.present)) ex.since = me.T;
  // The crew is at work, the depot is gone and nobody shows me the parking map: I am late, and wait as stage A's latecomers do.
  const bool stray = !fixed && ex.role != CARRY && alone && !(me.family == PIANO && me.noticed), late = stray && crewLeft();
  if (late && adopt == me.frame) {                 // a change of frame comes first: a poster counts in frame zero
    if (!me.frame && answer()) return wait();
    if (waited() > 200) return goLate();
  }
  if (ex.role == CARRY) {                          // its map is no help on the way
    if (!opened) { Rect r{me.x - 2, me.y - 2, 5, 5}; r.add(ex.wx, ex.wy); if (wide(r)) { relocate(); return wait(); } layGrid(r); wipe(grid); opened = true; }
#ifdef TEST_BEARER                                 // the bearer of pack 2 never gets to its place
    if (!me.epoch && me.plan.pack == 2 && ex.at) return wait();
#endif
    return carry();
  }
  if (!opened) {
    int fx = me.x, fy = me.y;                      // what the window must show besides my map: where I am going
    if (!me.frame) {
      if (ex.role == OUT || (ex.role == HOME && ex.legs)) { fx = ex.wx; fy = ex.wy; }
      else if (ex.role == WORK) { fx = ex.tx; fy = ex.ty; }
      else if (ex.role != WANDER) { fx = ex.site ? ex.px : MID; fy = ex.site ? ex.py : MID; }
    }
    if (!lay(fx, fy)) { relocate(); return wait(); }
  }
  if (adopt != me.frame) {
    if (ex.role == WANDER) learn(WANDER_BITS);
    const int rel = me.family == PIANO ? 64 : 32;
    bool unsure = me.frame >= rel || me.sx + baseX < 8;
    baseX += shiftX; baseY += shiftY; me.frame = adopt;
    if (unsure && adopt < rel) { me.sx = -baseX; me.sy = -baseY; }  // where it started is not known: 0, 0 in the frame
    if (me.box.w) me.hash = hashGrid(me.box, baseX, baseY);
    if (!adopt && ex.role == WANDER) { ex.role = HOME; ex.since = me.T; }
    return wait();
  }
  me.sync = stranger && !fixed ? (me.sync + 1) % 7 : 0;
  if (me.sync == 1 || me.sync == 2) {
    if (ex.role == WANDER) learn(WANDER_BITS); else if (ex.role == WORK) learn(MAP_BYTES * 8, false);
    return wait();
  }
#ifdef TEST_STRANDED                               // from this turn on one ant that the host counts on stands where it is
  if (!me.epoch && me.T >= TEST_STRANDED && me.id == 3 && !fixed) return wait();
#endif
#ifdef TEST_KEEPER                                 // the keepers never take what the hand-out has for them
  if (!me.epoch && ex.role == KEEP && !alone && near[hostInSight()].s.phase == DEPOT && nx[hostInSight()].ready) return wait();
#endif
#ifdef TEST_SLOW                                   // the second host needs so many turns to set up
  if (me.epoch == 1 && !me.id && ex.role == HOME && me.T < me.born * WINDOW + TEST_SLOW) return wait();
#endif
  // Out of the way of a crate: at once if there is a crew, and also if I get no further. Whoever stands before a crate does not see
  // who pushes it. An ant that comes home and finds no host, or was left behind, does so half of the time, or it would step before the crate again. The
  // other half is enough to get past a crate that nobody pushes, and a crew waits longer than the half.
  if (late || (stray && (me.T - me.last > HELD_UP || ((ex.role == HOME || ex.role == FREE) && !ex.legs && me.T & 32)))) { backOff(); if (me.act == WALK) return acted(); }
  switch (ex.role) {
    case WANDER: learn(WANDER_BITS); return wander();
    case HOME: return goHome();
    case FREE: return idle();
    case OUT: { Action a = along(1); if ((ex.at < ex.legs || !atCorner()) && waited() <= 300) return a; me.act = STAY; ex.role = WORK; ex.since = me.T; return wait(); }
    case WORK: { Action a = wait(); if (!learn(MAP_BYTES * 8, false) || !explore(a, ex.tx - baseX, ex.ty - baseY, me.size * 8 < 900 ? 2 * WINDOW_R : WINDOW_R) || me.size * 8 > roomBits() - 120 || waited() > 900) { me.act = STAY; ex.role = HOME; ex.docked = 0; ex.since = me.T; return wait(); } return a; }
    case KEEP: return keep();
    default: return host();
  }
}
