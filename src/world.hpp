// One turn's view: what the ant sees, whom it sees, and the merged map.
#pragma once
#include "spots.hpp"
#include "route.hpp"

static State me;
struct Neighbour { State s; int u, v; };
static Neighbour near[24];
static int nears;
static int foot;  // paint underfoot, -1 if none
static Object view[5][5];
static Tile::Role ground[5][5];

inline Object seenAt(int x, int y) { return view[y - me.y + 2][x - me.x + 2]; }
inline bool inView(int x, int y) { return x >= me.x - 2 && x <= me.x + 2 && y >= me.y - 2 && y <= me.y + 2; }
inline bool antAt(int x, int y) { return inView(x, y) && seenAt(x, y) == Object::Player; }
inline bool crateAt(int x, int y) { return inView(x, y) && seenAt(x, y) == Object::BlockA; }
inline int count(int set) { return __builtin_popcount((unsigned)set); }
inline int ownColour() { return 3 + me.id % 7; }
// Mazes are the only boards with single-crate pushing that have more than four ants.
inline bool isMaze() { return me.family == SOLIDS && (me.roster >> 4); }
constexpr int PATIENCE = 1000;  // then the host leaves with the ants it has
inline bool atStart() { return me.x == me.sx && me.y == me.sy; }

inline void look() {
  nears = 0;
  for (int v = 0; v < 5; v++)
    for (int u = 0; u < 5; u++) {
      Tile t = sense(u - 2, v - 2);
      view[v][u] = t.object; ground[v][u] = t.role;
      if (t.paint == 1 || t.paint == 2) me.trail = 1;  // only crews use these colours
      if (u == 2 && v == 2) { foot = t.paint; continue; }
      char first[2] = {META[0], 0};
      if (t.object == Object::Player && t.memory.has(first)) {
        load(t.memory, near[nears].s);
        near[nears].u = u - 2; near[nears++].v = v - 2;
      }
    }
}

// Position rules: did last turn's action move us?
inline void settle() {
  int act = me.act, k = me.dir;
  me.act = STAY;
  if (act == WALK) {
    // Lost only to a lower ID that stood beside our tile, claimed it too and is now one tile ahead.
    for (int i = 0; i < nears; i++) {
      const Neighbour &n = near[i];
      if (n.u == DX[k] && n.v == DY[k] && n.s.act == WALK && n.s.id < me.id &&
          ((me.rivals >> (6 * ((n.s.dir + 2) & 3))) & 63) == n.s.id + 1) return;
    }
    me.x += DX[k]; me.y += DY[k];
    if (me.phase == EXPLORE) me.last = me.T;
  } else if (act == PUSH && foot + 1 != me.foot) {
    me.x += DX[k]; me.y += DY[k]; me.cx += DX[k]; me.cy += DY[k];
    me.pushed++; me.last = me.T;
  } else if (act == RESET && foot != ownColour()) {
    // After a conflict nothing learnt can be trusted. Start over: an ant's own start is always MID in
    // the frame that carries its ID, so its new map agrees with anyone still using that frame.
    if (me.errors) {
      me.sx = me.sy = MID; me.frame = me.id; me.errors = me.solid = 0;
      me.box = me.crate = me.goal = Rect{};
    }
    // A late ant may have seen the crate only where the crew had pushed it. Forget it, and the map too:
    // with a finished map it would never go and look for the crate again.
    if (me.phase == LATE) { me.crate = me.box = Rect{}; me.solid = 0; }
    me.x = me.sx; me.y = me.sy; me.epoch = (me.epoch + 1) & 15;
    me.phase = EXPLORE; me.why = NONE; me.last = me.T;
    me.trail = me.present = me.acks = me.plan = me.go = me.leg = me.pushed = me.abort = me.legs = 0;
  }
}

// Reads family clues from the view and from neighbours. ARC and piano boards need positive evidence.
inline void identify() {
  for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) {
    if (ground[v][u] >= Tile::Input) me.family = ARC;
    if (view[v][u] == Object::BlockB || view[v][u] == Object::BlockC) me.family = PIANO;
    if (view[v][u] == Object::BlockA && me.family == UNKNOWN) me.family = SOLIDS;
  }
  if (me.id < IDS) me.roster |= 1 << me.id;
  for (int i = 0; i < nears; i++) {
    const State &o = near[i].s;
    me.roster |= o.roster;
    if (o.family > me.family) me.family = o.family;
    if ((o.why == CRATE_SHAPE || o.why == NO_ROUTE) && me.phase == EXPLORE && o.phase == EXPLORE && o.epoch == me.epoch) me.why = o.why;
  }
}

// Has anyone in sight left the gathering place in this attempt? Then a crew exists.
inline bool crewLeft() {
  for (int i = 0; i < nears; i++) {
    const State &o = near[i].s;
    if (o.epoch == me.epoch && (o.phase == CREW || o.phase == SPARE || o.phase == LATE)) return true;
  }
  return false;
}

// Adds sightings of the crate in its starting place. mask: which tiles of r were seen as crate.
constexpr int RIM = 0xF99F;  // the 12 outer tiles of a 4x4 crate
inline void addCrate(const Rect &r, int mask) {
  if (!r.w) return;
  Rect both = me.crate;
  both.add(r);
  if (both.w > SIDE || both.h > SIDE) { me.why = CRATE_SHAPE; return; }
  int all = 0;
  for (int i = 0; i < 16; i++) {
    int x = both.x + i % SIDE, y = both.y + i / SIDE;
    int a = x - me.crate.x, b = y - me.crate.y, c = x - r.x, d = y - r.y;
    bool old = me.crate.w && a >= 0 && b >= 0 && a < SIDE && b < SIDE && (me.solid >> (b * SIDE + a) & 1);
    bool now = c >= 0 && d >= 0 && c < SIDE && d < SIDE && (mask >> (d * SIDE + c) & 1);
    all |= (old || now) << i;
  }
  me.crate = both; me.solid = all;
}

inline void mark(int x, int y, int v) {
  if (!v || !inside(x, y)) return;
  if (grid[y][x] && grid[y][x] != v) { me.errors += me.errors < 15; return; }
  grid[y][x] = v;
}

// Merges neighbours' maps. Returns true if an ant from another frame is in sight. shiftX and shiftY
// say how to move our own coordinates into the frame to adopt. A walking neighbour's position is one
// move old, so only neighbours that stood still last turn can relate two frames.
static int shiftX, shiftY, adopt;
inline bool merge() {
  bool stranger = false, committed = me.plan;
  shiftX = shiftY = 0; adopt = me.frame;
  for (int i = 0; i < nears; i++) {
    const State &o = near[i].s;
    if (o.phase == HALT || o.phase == LOST) continue;
    if (o.epoch != me.epoch) continue;  // a memory from before a reset may show a crate that was moved
    int ax = 0, ay = 0;  // ours = theirs + a
    if (o.frame != me.frame) {
      stranger = true;
      if (o.act != STAY) continue;
      ax = me.x + near[i].u - o.x; ay = me.y + near[i].v - o.y;
    } else if (o.act == STAY && (me.x + near[i].u != o.x || me.y + near[i].v != o.y)) {
      me.errors += me.errors < 15;
      continue;
    }
    if (o.box.w && !validBox(o.box)) continue;
    if (o.box.w) {
      unpack(sense(near[i].u, near[i].v).memory, o.box, other);
      for (int y = o.box.y; y < o.box.y + o.box.h; y++)
        for (int x = o.box.x; x < o.box.x + o.box.w; x++) mark(x + ax, y + ay, other[y][x]);
    }
    if (me.phase == EXPLORE) {
      Rect c = o.crate, g = o.goal;
      c.x += ax; c.y += ay; g.x += ax; g.y += ay;
      addCrate(c, o.solid);
      Rect both = me.goal; both.add(g);
      if (both.w > SIDE || both.h > SIDE) me.why = CRATE_SHAPE; else me.goal = both;
    }
    // Ants that hold a plan keep their frame; everyone else takes theirs. Otherwise the lowest wins.
    bool better = o.plan ? !committed || o.frame < adopt : !committed && o.frame < adopt;
    if (o.frame != me.frame && !me.plan && better) { adopt = o.frame; shiftX = -ax; shiftY = -ay; committed |= o.plan != 0; }
  }
  return stranger;
}

inline void observe() {
  int gone = 0, there = 0;
  for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
    int x = me.x + u, y = me.y + v;
    Object o = view[v + 2][u + 2];
    mark(x, y, o == Object::Wall ? 2 : 1);
    if (me.phase != EXPLORE) continue;
    if (me.crate.w == SIDE && me.crate.h == SIDE && me.crate.has(x, y)) (o == Object::BlockA ? there : gone)++;
    if (o == Object::BlockA) addCrate({x, y, 1, 1}, 1);
    if (ground[v + 2][u + 2] == Tile::Target) {
      Rect g = me.goal; g.add(x, y);
      if (g.w > SIDE || g.h > SIDE) me.why = CRATE_SHAPE; else me.goal = g;
    }
  }
  // Only a crew moves crates. So a crew has left if it is in sight, or if tiles are now free in a place
  // that was seen filled by a solid crate. Without that proof, free tiles mean an unsupported shape,
  // unless a crew has left its paint: no crew ever forms on an unsupported board. An ant that finds
  // nothing wrong but waits longer than any team would is waiting at a crate that was moved.
  bool moved = gone && (me.solid & RIM) == RIM;
  if (gone && there && !moved) me.why = CRATE_SHAPE;
  bool behind = me.trail && (me.why == CRATE_SHAPE || me.T - me.last > PATIENCE + 200);
  if ((moved || behind || crewLeft()) && isMaze() && !me.plan) { me.phase = LATE; me.why = NONE; }
}
