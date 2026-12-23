// What one ant remembers: one stream of bits, 31 to a value. First this state, then the coded map.
// Parts that matter only in some phases are left out in the others, so an exploring ant has the most
// room for its map. tests/unit/decode.cpp reads replays with this same code.
#pragma once
#include <initializer_list>

enum Phase { EXPLORE, CREW, SPARE, LATE, HALT, LOST };
enum Act { STAY, WALK, PUSH, RESET };
enum Family { UNKNOWN, SOLIDS, PIANO, ARC };
enum Why { NONE, NOT_MAZE, MAP_FULL, CRATE_SHAPE, NO_ROUTE, CONFLICT };

constexpr int IDS = 30, MAX_LEGS = 30, MAX_CRATES = 10;
static const char KEYS[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&(";
constexpr int VALUES = sizeof KEYS - 1, CAPACITY = VALUES * 31;
// { } + entries "A":2147483647, less the last comma.
static_assert(2 + VALUES * 15 - 1 <= 1024, "memory limit");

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

// Places in here count from the corner of the map box, so a change of frame does not touch them.
struct Plan {
  int hash, go, home, crew[4];                     // home: where the route search started. crew[slot] = ID
  int crates, crate[MAX_CRATES], goal[MAX_CRATES]; // which crate next, and where its corner belongs
  int parks, park[IDS];                            // one place for each ant that is not in the crew
};
struct State {
  int T, x, y, frame, id;          // turn, position at the start of the turn, frame ID, ant ID
  int act, dir, rivals, sync;      // last action, and what is needed to settle it
  int family, phase, why, epoch;   // epoch counts joint resets
  int sx, sy, foot, errors;        // start position, paint + 1 underfoot before the last push
  int home;                        // which of the 25 tiles around the start are walls
  Rect box;                        // map box
  int hash, whole, size;           // map hash, map finished, coded map in bytes
  int tried;                       // hashes of maps that did not fit
  int roster, present, acks;       // ID sets: heard of, at their spots, holding the same plan
  int last, abort, trail;          // turn of the last progress; trouble; crew paint was seen
  Plan plan;
  int turn, cx, cy, slot, begun, fill;  // which crate of the plan, its corner now, my place at it, side change since
  int leg, pushed, legs, stand[MAX_LEGS], len[MAX_LEGS];
};

template <class IO> constexpr void fields(IO &io, State &s) {
  io(s.T, 15);
  io(s.id, 6);
  io(s.phase, 3);
  io(s.why, 3);
  io(s.family, 2);
  io(s.x, 10);
  io(s.y, 10);
  io(s.frame, 6);
  io(s.act, 2);
  if (s.act) io(s.dir, 2);
  if (s.act == WALK) io(s.rivals, 24);
  if (s.act == PUSH) io(s.foot, 4);
  io(s.sync, 3);
  io(s.epoch, 4);
  io(s.sx, 10);
  io(s.sy, 10);
  io(s.errors, 2);
  io(s.home, 25);
  io(s.roster, IDS);
  io(s.last, 15);
  io(s.trail, 1);
  io(s.abort, 1);
  io(s.box.w, 8);
  if (s.box.w) {
    io(s.box.x, 10);
    io(s.box.y, 10);
    io(s.box.h, 8);
    io(s.hash, 20);
    io(s.whole, 1);
    io(s.size, 9);
  }
  if (s.why == MAP_FULL) io(s.tried, 20);
  int some = s.present != 0;
  io(some, 1);
  if (some) io(s.present, IDS);
  some = s.plan.hash != 0;
  io(some, 1);
  if (some) {
    Plan &p = s.plan;
    io(p.hash, 30);
    io(p.go, 15);
    io(s.acks, IDS);
    io(p.home, 15);
    for (int i = 0; i < 4; i++) io(p.crew[i], 5);
    io(p.crates, 4);
    for (int i = 0; i < p.crates && i < MAX_CRATES; i++) { io(p.crate[i], 4); io(p.goal[i], 15); }
    io(p.parks, 5);
    for (int i = 0; i < p.parks && i < IDS; i++) io(p.park[i], 15);
  }
  if (s.phase == SPARE) io(s.slot, 5);             // its parking place
  if (s.phase == CREW) {
    io(s.turn, 4);
    io(s.cx, 10);
    io(s.cy, 10);
    io(s.slot, 2);
    io(s.begun, 15);
    io(s.fill, 9);
    io(s.leg, 5);
    io(s.pushed, 6);
    io(s.legs, 5);
    for (int i = 0; i < s.legs && i < MAX_LEGS; i++) { io(s.stand[i], 4); io(s.len[i], 6); }
  }
}

// Fields run on across the 31-bit values. Missing values read as zero.
template <class M> struct Reader {
  const M &m;
  int key = 0, left = 0;
  unsigned value = 0;
  void operator()(int &v, int n) {
    v = 0;
    for (int at = 0; at < n;) {
      if (!left) {
        char k[2] = {key < VALUES ? KEYS[key] : '~', 0};
        key++; value = (unsigned)(int)m[k]; left = 31;
      }
      int take = n - at < left ? n - at : left;
      v |= (int)((value & ((1u << take) - 1)) << at);
      value >>= take; left -= take; at += take;
    }
  }
};
static unsigned outgoing[VALUES];
struct Writer {
  int at = 0;  // bits so far; what does not fit is counted but not stored
  Writer() { for (unsigned &v : outgoing) v = 0; }
  void operator()(int &v, int n) {
    unsigned bits = (unsigned)v & (n < 32 ? (1u << n) - 1 : ~0u);
    while (n) {
      int used = at % 31, take = n < 31 - used ? n : 31 - used;
      if (at < CAPACITY) outgoing[at / 31] |= (bits & ((1u << take) - 1)) << used;
      bits >>= take; at += take; n -= take;
    }
  }
};
struct BitCount {
  int n = 0;
  constexpr void operator()(int &, int bits) { n += bits; }
};
inline int stateBits(State &s) { BitCount c; fields(c, s); return c.n; }
constexpr int exploringBits() {  // the most that an ant without a plan can need
  State s{};
  s.act = WALK; s.box.w = 1; s.present = 1; s.why = MAP_FULL;
  BitCount c; fields(c, s); return c.n;
}
constexpr int MAP_BYTES = (CAPACITY - exploringBits()) / 8;
