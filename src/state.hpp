// What one ant remembers. Every field is packed into META_KEYS values of 31 bits each, so
// this part of memory can never exceed 20 x 15 bytes. tests/check_solver.py reads the field
// list below to decode replays, so keep one io(...) call per line.
#pragma once

enum Phase { EXPLORE, CREW, SPARE, LATE, HALT, LOST };
enum Act { STAY, WALK, PUSH, RESET };
enum Family { UNKNOWN, SOLIDS, PIANO, ARC };
enum Why { NONE, NOT_MAZE, MAP_FULL, CRATE_SHAPE, NO_ROUTE, CONFLICT };

constexpr int MAX_LEGS = 24, IDS = 24;
static const char META[] = "0123456789!#$%&()*+,";
constexpr int META_KEYS = sizeof META - 1;

struct Rect {
  int x, y, w, h;  // w == 0: nothing yet
  bool has(int a, int b) const { return a >= x && a < x + w && b >= y && b < y + h; }
  void add(int a, int b) {
    if (!w) { x = a; y = b; w = h = 1; return; }
    if (a < x) { w += x - a; x = a; }
    if (b < y) { h += y - b; y = b; }
    if (a >= x + w) w = a - x + 1;
    if (b >= y + h) h = b - y + 1;
  }
  void add(const Rect &r) {
    if (r.w) { add(r.x, r.y); add(r.x + r.w - 1, r.y + r.h - 1); }
  }
};

struct State {
  int T, x, y, frame, id;         // turn, position at the start of the turn, frame ID, ant ID
  int act, dir, rivals, sync;     // last action, and what is needed to settle it
  int family, phase, why, epoch;  // epoch counts joint resets
  int sx, sy, foot, errors;       // start position, paint + 1 underfoot before the last push
  Rect box, crate, goal;          // map box, crate's starting place, goal area
  int solid;                      // which of the 4x4 tiles in the starting place were seen as crate
  int roster, present, acks;      // ID sets: heard of, at their spots, holding the same plan
  int plan, go, crew[4];          // plan hash, departure turn
  int cx, cy, leg, pushed;        // crate now, progress along the route
  int last, abort, trail;         // turn of the last progress; trouble; crew paint was seen
  int legs, side[MAX_LEGS], len[MAX_LEGS], ccw[MAX_LEGS];
};

template <class IO> constexpr void fields(IO &io, State &s) {
  io(s.T, 15);
  io(s.x, 8);
  io(s.y, 8);
  io(s.frame, 6);
  io(s.id, 6);
  io(s.act, 2);
  io(s.dir, 2);
  io(s.rivals, 24);
  io(s.sync, 3);
  io(s.family, 2);
  io(s.phase, 3);
  io(s.why, 3);
  io(s.epoch, 4);
  io(s.sx, 8);
  io(s.sy, 8);
  io(s.foot, 4);
  io(s.errors, 4);
  io(s.box.x, 8);
  io(s.box.y, 8);
  io(s.box.w, 7);
  io(s.box.h, 7);
  io(s.crate.x, 8);
  io(s.crate.y, 8);
  io(s.crate.w, 3);
  io(s.crate.h, 3);
  io(s.solid, 16);
  io(s.goal.x, 8);
  io(s.goal.y, 8);
  io(s.goal.w, 3);
  io(s.goal.h, 3);
  io(s.roster, IDS);
  io(s.present, IDS);
  io(s.acks, IDS);
  io(s.plan, 30);
  io(s.go, 15);
  io(s.cx, 8);
  io(s.cy, 8);
  io(s.leg, 5);
  io(s.pushed, 6);
  io(s.last, 15);
  io(s.trail, 1);
  io(s.abort, 1);
  io(s.legs, 5);
  for (int i = 0; i < 4; i++) io(s.crew[i], 5);
  for (int i = 0; i < MAX_LEGS; i++) {
    io(s.side[i], 2);
    io(s.len[i], 6);
    io(s.ccw[i], 1);
  }
}

// Fields run on across the 31-bit values.
template <class M> struct Reader {
  const M &m;
  int key = 0, left = 0, value = 0;
  void operator()(int &v, int n) {
    v = 0;
    for (int at = 0; at < n;) {
      if (!left) { char k[2] = {META[key++], 0}; value = m[k]; left = 31; }
      int take = n - at < left ? n - at : left;
      v |= (value & ((1u << take) - 1)) << at;
      value >>= take; left -= take; at += take;
    }
  }
};
struct Writer {
  unsigned value = 0;
  int key = 0, used = 0;
  void flush() {
    if (key < META_KEYS) { char k[2] = {META[key], 0}; memory[k] = (int)value; }
    key++; value = 0; used = 0;
  }
  void operator()(int &v, int n) {
    unsigned bits = (unsigned)v & (n < 32 ? (1u << n) - 1 : ~0u);
    while (n) {
      int take = n < 31 - used ? n : 31 - used;
      value |= (bits & ((1u << take) - 1)) << used;
      bits >>= take; used += take; n -= take;
      if (used == 31) flush();
    }
  }
};
struct BitCount {
  int n = 0;
  constexpr void operator()(int &, int bits) { n += bits; }
};
constexpr int stateBits() { State s{}; BitCount c; fields(c, s); return c.n; }
static_assert(stateBits() <= META_KEYS * 31, "the state needs more keys");
template <class M> void load(const M &m, State &s) { Reader<M> r{m}; fields(r, s); }
inline void save(State &s) { Writer w; fields(w, s); if (w.used) w.flush(); }
