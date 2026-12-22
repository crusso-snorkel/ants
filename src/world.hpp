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
inline bool isMaze() { return me.family == SOLIDS && me.crate.w && (me.roster >> 4); }
inline bool atStart() { return me.x == me.sx && me.y == me.sy; }

inline void look() {
  nears = 0;
  for (int v = 0; v < 5; v++)
    for (int u = 0; u < 5; u++) {
      Tile t = sense(u - 2, v - 2);
      view[v][u] = t.object; ground[v][u] = t.role;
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
  } else if (act == PUSH && foot + 1 != me.foot) {
    me.x += DX[k]; me.y += DY[k]; me.cx += DX[k]; me.cy += DY[k];
    me.pushed++; me.last = me.T;
  } else if (act == RESET && foot != ownColour()) {
    me.x = me.sx; me.y = me.sy; me.epoch = (me.epoch + 1) & 15;
    me.phase = EXPLORE; me.why = NONE; me.last = me.T;
    me.present = me.acks = me.plan = me.go = me.leg = me.pushed = me.abort = me.legs = 0;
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
    if (o.why == CRATE_SHAPE && me.phase == EXPLORE && o.phase == EXPLORE && o.epoch == me.epoch) me.why = CRATE_SHAPE;
  }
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
    if (o.phase == HALT) continue;
    int ax = 0, ay = 0;  // ours = theirs + a
    if (o.frame != me.frame) {
      stranger = true;
      if (o.act != STAY) continue;
      ax = me.x + near[i].u - o.x; ay = me.y + near[i].v - o.y;
    } else if (o.act == STAY && (me.x + near[i].u != o.x || me.y + near[i].v != o.y)) {
      me.errors += me.errors < 15;
      continue;
    }
    if (o.box.w) {
      unpack(sense(near[i].u, near[i].v).memory, o.box, other);
      for (int y = o.box.y; y < o.box.y + o.box.h; y++)
        for (int x = o.box.x; x < o.box.x + o.box.w; x++) mark(x + ax, y + ay, other[y][x]);
    }
    if (me.phase == EXPLORE) {
      Rect c = o.crate, g = o.goal;
      c.x += ax; c.y += ay; g.x += ax; g.y += ay;
      Rect both = me.crate; both.add(c);
      if (both.w > SIDE || both.h > SIDE) me.why = CRATE_SHAPE; else me.crate = both;
      both = me.goal; both.add(g);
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
    if (o == Object::BlockA) {
      Rect c = me.crate; c.add(x, y);
      if (c.w > SIDE || c.h > SIDE) me.why = CRATE_SHAPE; else me.crate = c;
    }
    if (ground[v + 2][u + 2] == Tile::Target) {
      Rect g = me.goal; g.add(x, y);
      if (g.w > SIDE || g.h > SIDE) me.why = CRATE_SHAPE; else me.goal = g;
    }
  }
  // An empty crate place means that a crew has left. Part of a crate there means an odd shape.
  if (gone && there) me.why = CRATE_SHAPE;
  if (gone >= 4 && !there && isMaze() && !me.plan) { me.phase = LATE; me.why = NONE; }
}
