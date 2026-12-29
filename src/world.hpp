// One turn's view: what the ant sees, whom it sees, and the map it keeps.
#pragma once
#include "order.hpp"

#include "extra.hpp"
static unsigned char raw[MAP_BYTES + 1];          // my coded map
static bool walked,                               // I took a step last turn
    opened,                               // the grid holds my map
    wasReset, unsure,                             // a joint reset happened last turn; perhaps
    changed, moved, tooLong,                      // map changed; a crate is not where it was; it should have moved long ago
    reopen,                                       // see updateMap()
    astray, trimmed,                              // I stand where the rough map has no floor; map was truncated this turn
    stranger;                                     // an ant from another frame is in sight
struct Neighbour { State s; int u, v, key, left; unsigned value; };
static Neighbour near[24];
static int nears, foot,                           // paint underfoot, -1 if none
    baseX, baseY,                                 // frame position of grid tile (0, 0)
    adopt, shiftX, shiftY;                        // the frame to change to, and how
static bool pinAt[5][5];                          // Piano: there is a tile of a pinned piece
static Object view[5][5];
static Tile::Role ground[5][5];

inline Object seenAt(int x, int y) { return view[y - me.y + 2][x - me.x + 2]; }
inline bool inView(int x, int y) { return by(me.x, me.y, x, y, 2); }
inline bool antAt(int x, int y) { return inView(x, y) && seenAt(x, y) == Object::Player; }
inline bool crateAt(int x, int y) { return inView(x, y) && seenAt(x, y) == Object::BlockA; }
inline int waited() { return me.T - ex.since; }
inline bool nearby(int x, int y, int r) { return by(me.x, me.y, x, y, r); }
inline int count(int set) { return __builtin_popcount((unsigned)set); }
inline int highest(int set) { return 32 - __builtin_clz((unsigned)set | 1); }  // highest ID in the set, + 1
constexpr int PATIENCE = 1000;                    // then the host leaves with the ants it has
inline bool isPackCrew() { return me.family == PIANO && (me.frame & 64); }
inline int behind() { return isPackCrew() ? me.pushed % 3 : 0; }  // how far back a pusher has painted, see pushCycle()


// ---- Eight ways to look at a board ----
// Sokoban plans on a map that is turned or mirrored, by the shape of the board and not by how it is shown; see facing(). Everything an
// ant remembers from then on is turned, too, so only what it sees and what it does has to be turned back.
// Mirrors x if t is odd, then y, and then swaps them. end: where 0 goes.
inline void flip(int &x, int &y, int t, int end) {
  if (t & 1) x = end - x;
  if (t & 2) y = end - y;
  if (t & 4) { const int z = x; x = y; y = z; }
}
inline Tile peek(int x, int y) { flip(x, y, soko.turn, 0); return sense(x, y); }
inline Action go(int k) {
  int x = DX[k], y = DY[k];
  flip(x, y, soko.turn, 0);
  return move("NW ES"[x + 2 * y + 2]);
}
// Turns the grid and my places in it. In the frame, a tile at 0 goes to 1023.
inline void spin(int t) {
  copy(spare_, grid);
  each([&](int x, int y) { const int v = spare_[y][x]; flip(x, y, t, S - 1); grid[y][x] = v; });
  flip(me.x, me.y, t, S - 1); flip(me.sx, me.sy, t, S - 1); flip(me.cx, me.cy, t, S - 1); flip(baseX, baseY, t, 1024 - S);
}
// One of the eight ways to read what the last search has reached: the same tiles come in the same order, however the board is shown.
// Another seed gives another one, as if by chance.
inline int facing(int seed) {
  int best = 0;
  unsigned least = -1;
  for (int t : upTo{8}) {
    unsigned h = seed;
    int last = 0;
    each([&](int x, int y) {
      const int at = y * S + x;
      flip(x, y, t, S - 1);
      if (!seen[y][x]) return;
      if (last) h = mix(h, 16 * (at - last) + grid[y][x]);
      last = at;
    });
    if (h < least) { least = h; best = t; }
  }
  return best;
}

inline void look() {
  nears = 0;
  for (int v : upTo{5}) 
    for (int u : upTo{5}) {
      Tile t = peek(u - 2, v - 2);
      view[v][u] = t.object; ground[v][u] = t.role; pinAt[v][u] = t.object == Object::BlockC;
      if (t.object == Object::BlockB || t.object == Object::BlockC) {  // Piano: a free piece is a crate until somebody pushes it
        me.family = PIANO; view[v][u] = Object::BlockA;
      }
      if ((t.paint == 1 || t.paint == 2) && me.family < PIANO) me.trail = 1;  // on mazes only crews use these colours
      if (u == 2 && v == 2) { foot = t.paint; continue; }
      if (t.object == Object::Player && t.memory.has("0")) {
        Neighbour &n = near[nears++];
        n.s = State{};
        Reader<ants::Snapshot> r{t.memory};
        fields(r, n.s);
        nx[nears - 1] = Extra{};
        Soko other{};
        if (n.s.phase == DEPOT) extra(r, n.s, nx[nears - 1]);
        if (n.s.phase == SOKO) sokoExtra(r, n.s, other);
        nearSoko[nears - 1] = other;
        if (other.job == PUSHING && me.family == PIANO && me.phase == SOKO && soko.job == MEET && soko.crates && n.s.hash == me.hash) {  // it has planned for me, see beginHaul()
          other.contact |= soko.contact;          // observations survive a teammate's new plan
          soko = other;
          for (auto p : {&State::cx, &State::cy, &State::begun, &State::fill, &State::leg, &State::legs, &State::pushed, &State::last, &State::trail, &State::wrong}) me.*p = n.s.*p;
        }
        n.u = u - 2; n.v = v - 2; n.key = r.key; n.left = r.left; n.value = r.value;
      }
    }
}

// Position rules: did last turn's action move us?
constexpr int WINDOW = 256, VOTE = 9;             // turns from one vote to the next; the colour that marks a voter's place
inline void dropMap() { me.box = Rect{}; me.size = me.hash = me.whole = me.rough = 0; opened = false; }
inline bool openMap();
inline void unlay();
inline bool keepMap(int limit = CAPACITY);
inline void settle() {
  int act = me.act, k = me.dir;
  wasReset = unsure = false;
  walked = act == WALK;
  me.act = STAY;
  if (act == WALK) {
    // Lost only to a lower ID that stood beside our tile, claimed it too and is now one tile ahead.
    for (int i : upTo{nears}) {
      Neighbour &n = near[i];
      if (n.u == DX[k] && n.v == DY[k] && n.s.act == WALK && n.s.id < me.id &&
          ((me.rivals >> (6 * ((n.s.dir + 2) & 3))) & 63) == n.s.id + 1) return;
    }
    me.x += DX[k]; me.y += DY[k];
    // Here last means: not stuck. For a host and for whoever holds a pack it is a clock that walking must not turn back.
    if ((me.phase == EXPLORE && !me.plan.pack && !me.present) || (me.phase == DEPOT && ex.role != HOST)) me.last = me.T;
    if (me.phase == CREW || soko.job == PUSHING) me.sync = 0;
  } else if (act == PUSH && peek(-behind() * DX[k], -behind() * DY[k]).paint + 1 != me.foot) {
    me.x += DX[k]; me.y += DY[k]; me.cx += DX[k]; me.cy += DY[k];
    me.pushed++; me.last = me.T;
  } else if (act == RESET && foot == VOTE) {
    unsure = me.T % WINDOW == 1;
  } else if (act == RESET) {
    wasReset = me.T % WINDOW == 1;                // whoever was unsure has called it twice already
    // After a conflict nothing learnt can be trusted. Start over: an ant's own start is always MID in
    // the frame that carries its ID, so its new map agrees with anyone still using that frame.
    // An ant without a plan may have seen a crate only where a crew had pushed it. Neither keeps its map.
    // Sokoban, every other time: walls and goals stay where they are, also those that nobody can see before a push. The rest is seen again.
    // Piano: then the whole map stays, for nobody writes to it while a free piece moves; and the pinned ones turn back.
    const int rel = me.family == PIANO ? 64 : 32;
    bool known = me.phase == SOKO && !isMaze() && !me.errors && me.frame < rel && me.sx >= 8 && (me.family == PIANO || !(me.epoch & 1));
    if (known) { soko.pins = 0; me.x = me.sx; me.y = me.sy; known = openMap(); }
    if (known) {
      each([](int x, int y) { auto &t = grid[y][x]; t = t == WALL || me.family == PIANO ? t : t & GOAL ? FLOOR | GOAL : 0; });
    }
    spin(soko.turn);                              // back to how the board is shown
    known = known && keepMap();
    unlay();
    bool drop = me.errors || (me.phase >= LATE && !known) || (me.phase == EXPLORE && !me.plan.hash && !(me.whole && me.why == NO_ROUTE));  // no crew, no crate moved
    // What stage B split up is gone for good. Its ants begin again at once, those who know their start in the shared frame there.
    bool shared = me.phase == DEPOT || me.plan.pack || (me.phase == SPARE && !me.plan.crates);
    drop |= shared;
    if (shared && !me.id) me.moves = (me.moves + (me.phase == DEPOT ? 2 : 1)) & 7;  // elsewhere next time, at once if the depot failed
    if (me.errors || me.frame >= rel || me.sx < 8) { me.sx = me.sy = MID; me.frame = me.id; me.errors = 0; }
    if (drop || me.rough) dropMap();
    me.x = me.sx; me.y = me.sy; me.epoch = me.epoch == 15 && (me.roster == 15 || me.family == PIANO) ? 4 : (me.epoch + 1) & 15;  // Sokoban: four of them later patient again, but never as at first
    me.phase = EXPLORE; me.why = NONE; me.last = me.T; me.born = me.T / WINDOW;
    me.trail = me.present = me.acks = me.abort = 0;
    me.plan = Plan{}; soko = Soko{};
    // On late confirmation we act this turn. The first look used the old
    // plan's orientation, so read the view again in the restored frame.
    if (!wasReset) look();
    if (shared) { me.phase = DEPOT; ex = Extra{}; ex.role = me.frame ? WANDER : HOME; ex.since = me.T; }
  }
}

// Reads family clues from the view and from neighbours. ARC and piano boards need positive evidence.


// Has anyone in sight left the gathering place in this attempt? Then a crew exists.
inline bool crewLeft() {
  for (int i : upTo{nears}) {
    State &o = near[i].s;
    if (o.epoch != me.epoch || (o.phase != CREW && o.phase != SPARE && o.phase != LATE)) continue;
    if (o.phase != LATE || o.trail) me.trail = 1;
    return true;
  }
  return false;
}

// ---- The map ----
inline void shift(State &s, int dx, int dy) {
  for (int *x : {&s.x, &s.sx, &s.cx}) *x += dx;
  for (int *y : {&s.y, &s.sy, &s.cy}) *y += dy;
  if (s.box.w) { s.box.x += dx; s.box.y += dy; }
}
inline void unlay() { shift(me, baseX, baseY); baseX = baseY = 0; opened = false; }  // positions count in the frame again
inline bool wide(Rect &r) { return r.w > SPAN || r.h > SPAN; }
// Lays the grid around the given area of the frame. My positions count in the grid from here on.
inline void layGrid(Rect &r) {
  int x = r.x + r.w / 2 - S / 2, y = r.y + r.h / 2 - S / 2;
  shift(me, baseX - x, baseY - y);
  baseX = x; baseY = y;
}
inline void readMap() {
  wipe(grid);
  if (!me.box.w) return;
  __builtin_memcpy(code, raw, me.size); codeSize = me.size;
  decode(me.box.w, me.box.h);
  for (int y : upTo{me.box.h}) for (int x : upTo{me.box.w}) 
    if (inside(me.box.x + x, me.box.y + y)) grid[me.box.y + y][me.box.x + x] = cells[y][x];
}
inline Rect surroundings() {
  Rect r = me.box;
  r.add(Rect{me.x - 2, me.y - 2, 5, 5});
  return r;
}
void turnPins(bool now);
void doubtPins(int tile);
// Check the unmodified trip map on every leg, including the walk back.
// Keeper seats at the depot are artificial walls.
inline void checkObstacles() {
  for (int i : upTo{25}) {
    int x = me.x - 2 + i % 5, y = me.y - 2 + i / 5;
    if (grid[y][x] == WALL && (seenAt(x, y) == Object::Empty || antAt(x, y)) && !by(x, y, me.sx, me.sy, 2)) me.why = NO_ROUTE;
  }
}
inline bool openMap() {
  if (opened) return true;
  Rect r = surroundings();
  if (wide(r)) return false;
  layGrid(r);
  readMap();
  if (me.phase == SOKO && isPackCrew()) checkObstacles();
  turnPins(true);
  return opened = true;
}
inline void adoptCode(Rect &b) {              // the map coded last is mine from here on
  __builtin_memcpy(raw, code, codeSize);
  me.size = codeSize; me.box = b; me.hash = hashGrid(b, baseX, baseY);
}
// ---- Rough maps ----
// A Sokoban map that does not fit is made simpler, more and more until it does. Take all squares of k x k tiles of floor. A piece of floor that none of them covers
// becomes wall if it leads nowhere, for it touches one piece of what is covered and no more. So no way is ever cut off, and ragged walls cost less. All stays
// as it is near crates and goals, and near what nobody has seen, for that can change it all: two ants must never close two ways that each took the other for open.
// What one ant has made a wall stays one for all, so all come to the same map; but see updateMap(). me.rough never falls before the next reset.
constexpr int ROUGH_BITS = 1600;                  // room for the legs of a plan, too
inline bool mayBeRough() { return me.family == SOLIDS && !isMaze() && me.T > FIFTH; }  // on a maze the depot takes care of it
inline void smooth() {
  if (isMaze()) return;
  int at = me.y * S + me.x;                       // in the largest piece
  for (int k = 2; k < 4 + me.rough; k++) {
    for (int more : {1, 0}) {
      for (int i : upTo{S * S}) on(avoid, i) = on(grid, i) ? on(grid, i) & FLOOR : more;
      for (int n = k; --n;) for (int i : upTo{S * S - S - 1}) on(avoid, i) &= on(avoid, i + 1) & on(avoid, i + S) & on(avoid, i + S + 1);
      for (int n = k; --n;) for (int i = S * S; --i > S;) on(avoid, i) |= on(avoid, i - 1) | on(avoid, i - S) | on(avoid, i - S - 1);
      each([&](int x, int y) { if (more ? floorAt(x, y) && edge(grid, x, y) : grid[y][x] & (CRATE | GOAL)) room(avoid, x, y, more || k < 4 ? 1 : 5); });
      for (int i : upTo{S * S}) if (more || on(avoid, i)) on(tileCrate, i) = 1 + 2 * more - on(avoid, i);  // 0 covered, 2 may be covered, 3 the rest
    }
    int most = 0;
    wipe(dist);
    for (int what : {0, 2, 3}) for (int i : upTo{S * S}) if (freeFloor(i % S, i / S) && on(tileCrate, i) == what && !on(dist, i)) {
      const int n = reach(i % S, i / S, [&](int x, int y) { return freeFloor(x, y) && tileCrate[y][x] == what; });
      if (n > most && !what) { most = n; at = i; }
      int next = 0;                               // the piece it touches
      bool shut = what > 2 && !seen[me.y][me.x];
      for (int j : upTo{n}) {
        const int spot = order[j];
        on(dist, spot) = i;
        for (int d : {1, -1, S, -S}) if (const int o = on(dist, spot + d); o && on(tileCrate, spot + d) != what) { shut &= !next || next == o; next = o; }
      }
      if (shut && next) for (int j : upTo{n}) on(grid, order[j]) = WALL;
    }
  }
  reach(at % S, at / S, floorAt);                 // what an ant has seen of the other side of a wall goes
  for (int i : upTo{S * S}) on(tileCrate, i) = !on(seen, i);
  each([](int x, int y) { auto &v = grid[y][x]; if (v & FLOOR ? tileCrate[y][x] : v == WALL && !edge(tileCrate, x, y)) v = 0; });
}
// Codes the grid as my map. Returns false, and keeps the old map, if it does not fit.
inline bool keepMap(int limit) {
  const int was = me.rough;
  if (me.rough && isMaze()) return false;
  for (;; me.rough++) {
    if (me.rough) smooth();
    Rect b = knownBox();
    if (!holds(b)) break;
    encodeGrid(b);
    if (codeSize >= 0 && codeSize * 8 <= limit && !(me.family == PIANO && codeSize > PIANO_BYTES)) { adoptCode(b); return true; }
    if (!mayBeRough() || me.rough > 6) break;
  }
  me.rough = was;
  return false;
}

// Adds knowledge about one tile. A crate that comes or goes proves that a crew exists.
inline void mark(int x, int y, int v) {
  unsigned char &g = grid[y][x];
  if (!v || g == v) return;
  if (me.rough && !reopen) v = (v | g) & WALL ? WALL : v | g;
  if (!g || me.rough > 8 * reopen) { changed |= g != v; g = v; return; }
  // Sokoban, after a push or a reset, which keeps walls and goals: some walls are only a guess after a failed push; see warehouse().
  // And a tile of a crate that nobody could see has come along with the others.
  if (reopen || (me.phase == SOKO && me.trail) || (me.epoch && (me.roster == 15 || me.family == PIANO))) {
    v = v == WALL ? g : g == WALL ? v : g | v;
    changed |= v != g;
    g = v;
    return;
  }
  if ((g ^ v) & CRATE && g & v & FLOOR && isMaze()) { moved = true; return; }
  me.errors = 1;
}
inline void observe() {
  // Piano: a gate is not where it should be, so someone was wrong about its hinge. Nothing in sight goes into the map then.
  for (int i : upTo{!soko.job && soko.pins ? 25 : 0})
    if (const int x = me.x - 2 + i % 5, y = me.y - 2 + i / 5; floorAt(x, y) && startCrate(x, y) != crateAt(x, y)) { doubtPins(y * S + x); changed = true; soko.job = REST; return; }
  for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
    int x = me.x + u, y = me.y + v;
    Object o = view[v + 2][u + 2];
    int now = o == Object::Wall ? WALL : FLOOR | (o == Object::BlockA ? CRATE : 0) | (ground[v + 2][u + 2] == Tile::Target ? GOAL : 0);
    // Piano: whoever sees a pinned piece cannot tell where it was at first, so what the map says about that stays.
    if (pinAt[v + 2][u + 2]) now |= PIN;
    if (me.family == PIANO && grid[y][x]) now = (now & ~PIN) | (grid[y][x] & (PIN | NOW));
    // A finished map shows walls wherever nobody can walk.
    if (me.whole && !(grid[y][x] & FLOOR)) continue;
    if (startCrate(x, y) && now == FLOOR && !isMaze()) me.errors = 1;
    if (grid[y][x] & NOW && !(grid[y][x] & 3)) { grid[y][x] = now; changed = true; }  // under a gate that has been turned
    mark(x, y, now);
  }
}

// How to turn a neighbour's frame into mine. A walking neighbour's position is one move old, so only
// neighbours that stood still last turn can relate two frames.
inline bool related(Neighbour &n, int &ax, int &ay) {
  ax = -baseX; ay = -baseY;
  if (n.s.frame == me.frame) return true;
  ax = me.x + n.u - n.s.x; ay = me.y + n.v - n.s.y;
  return n.s.act == STAY;
}


inline void readCode(const Neighbour &n, unsigned char *to) {  // its coded map
  Reader<ants::Snapshot> r{peek(n.u, n.v).memory};
  r.key = n.key; r.left = n.left; r.value = n.value;
  for (int i = 0; i < n.s.size && i < MAP_BYTES; i++) { int b; r(b, 8); to[i] = b; }
}


inline bool useful(Neighbour &n) {
  State &o = n.s;
  return (o.phase == EXPLORE || (o.phase == SOKO && nearSoko[&n - near].job != PUSHING)) && !o.plan.pack && o.epoch == me.epoch && o.box.w >= 3 && o.box.h >= 3 && o.box.h < S && o.box.w < S && o.size <= MAP_BYTES && (o.frame != me.frame || o.hash != me.hash) && !(isMaze() && o.rough);
}
// Updates the map from the view and the neighbours. Returns false if what I see does not fit in memory;
// then the old map stays. A neighbour's map that does not fit is left out.
inline bool updateMap() {
  changed = moved = astray = trimmed = false;
  opened = false;
  Rect area = surroundings();
  int offer = 0;                                  // hash of all maps on offer
  bool take[24] = {};
  for (int i : upTo{nears}) {
    int ax, ay;
    if (me.whole || !useful(near[i]) || !related(near[i], ax, ay)) continue;
    Rect r = near[i].s.box, both = area;
    r.x += ax; r.y += ay;                         // the base is still zero: positions in the frame
    both.add(r);
    if (wide(both)) continue;
    area = both; take[i] = true; offer ^= near[i].s.hash * (2 * i + 1) & 0xFFFFF;
  }
  if (wide(area)) return false;
  if (me.why == MAP_FULL) {
    if (mayBeRough()) me.why = NONE;
    else if (!offer || offer == me.tried) return false;
    me.tried = offer;
  }
  layGrid(area);
  readMap();
  opened = true;
  if (me.rough && me.box.w && !floorAt(me.x, me.y)) return astray = true;  // it looks for the way back first, see step()
  turnPins(true);
  observe();
  turnPins(false);
  if (me.whole) return true;
  bool mine = changed, any = false;
  int errors = me.errors, rough = me.rough;
  bool was = moved;
  for (int i : upTo{nears}) any |= take[i];
  if (any) {
    copy(spare_, grid);
    if (!isMaze()) for (int i : upTo{nears}) if (take[i] && near[i].s.rough > me.rough) me.rough = near[i].s.rough;
    changed = me.rough != rough;
    do {
      copy(grid, spare_);
      for (int i : upTo{nears}) {
        int ax, ay;
        if (!take[i] || me.whole) continue;
        related(near[i], ax, ay);
        Neighbour &n = near[i];
        readCode(n, code); codeSize = n.s.size; decode(n.s.box.w, n.s.box.h);
        if (n.s.whole) {
          each([&](int x, int y) {
            int a = x - n.s.box.x - ax, b = y - n.s.box.y - ay, mine = grid[y][x];
            int now = a >= 0 && b >= 0 && a < n.s.box.w && b < n.s.box.h ? cells[b][a] : 0;
            if (mine && now & FLOOR) mark(x, y, now);
            grid[y][x] = now;
          });
          me.whole = changed = true;
        } else for (int y : upTo{n.s.box.h}) for (int x : upTo{n.s.box.w}) mark(n.s.box.x + ax + x, n.s.box.y + ay + y, cells[y][x]);
      }
      // Of two rough maps, each may have closed another side of a loop. Then all is open again, and all close the same one.
      reach(me.x, me.y, floorAt);
      bool cut = false;
      for (int i : upTo{S * S}) cut |= on(grid, i) & (CRATE | GOAL) && !on(seen, i);
      reopen = me.rough && cut && !reopen;
    } while (reopen);
    if (!changed || keepMap()) {
      if (changed) { if (me.why == MAP_FULL) me.why = NONE; return true; }
    } else {
      copy(grid, spare_);
      me.whole = 0; me.errors = errors; moved = was; me.rough = rough;
    }
  }
  if (!mine) return true;
  if (keepMap()) { if (me.why == MAP_FULL) me.why = NONE; return true; }
  readMap();
  return false;
}

// Looks for ants from other frames. Ants that hold a plan keep their frame; everyone else takes theirs.
// Otherwise the lowest wins.
inline void compareFrames() {
  stranger = false; adopt = me.frame; shiftX = shiftY = 0;
  bool committed = me.plan.hash;
  for (int i : upTo{nears}) {
    State &o = near[i].s;
    if (o.phase == HALT || o.phase == LOST || o.epoch != me.epoch) continue;
    if (o.frame == me.frame) {
      if (o.act == STAY && (me.x + near[i].u != o.x || me.y + near[i].v != o.y)) me.errors = 1;
      continue;
    }
    stranger = true;
    if (o.act != STAY || me.plan.hash) continue;
    if (int x = me.sx + o.x - me.x - near[i].u, y = me.sy + o.y - me.y - near[i].v; x < 8 || y < 8 || x > 1015 || y > 1015) continue;  // my start would not fit: a wide board, no maze
    bool theirs = o.plan.hash, better = theirs ? !committed || o.frame < adopt : !committed && o.frame < adopt;
    if (better) { adopt = o.frame; shiftX = o.x - me.x - near[i].u; shiftY = o.y - me.y - near[i].v; committed |= theirs; }
  }
}
