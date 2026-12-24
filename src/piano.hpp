// Piano Movers: how the engine turns and pushes a piece, in whole numbers, and what a piece can be.
#pragma once
#include "sokosearch.hpp"

// ---- Geometry ----
// A piece is a diagram that turns about its middle. A pose is the tile of that middle, which may lie outside the piece, and an
// angle: 24 steps of 15 degrees, clockwise.
struct Sines {
  int of[91];                                     // 0 to 90 degrees, in millionths
  constexpr Sines() : of() {
    constexpr double COS = .9998476951563913, SIN = .01745240643728351;  // of one degree
    double s = 0, c = 1;
    for (int i : upTo{91}) {
      of[i] = (int)(s * 1e6 + .5);
      const double t = c * COS - s * SIN;
      s = s * COS + c * SIN; c = t;
    }
  }
};
static constexpr Sines SINES;
inline int sine(int degrees) {                    // not for negative ones
  const int half = degrees % 180, v = SINES.of[half > 90 ? 180 - half : half];
  return degrees % 360 < 180 ? v : -v;
}
constexpr int MOST_WIDE = 32, UNIT = 1000000;
static struct Body { int w, h; bool on[MOST_WIDE * MOST_WIDE]; } body;  // the piece at hand
// The place in the diagram that covers tile (x, y), counted from the pivot. -1: none.
inline int spotOf(int x, int y, int degrees) {
  const int c = sine(degrees + 90), s = sine(degrees), u = x * c + y * s + UNIT / 2 * body.w, v = y * c - x * s + UNIT / 2 * body.h;
  // The signs come before the divisions, which round towards zero.
  return u < 0 || v < 0 || u >= body.w * UNIT || v >= body.h * UNIT ? -1 : v / UNIT * MOST_WIDE + u / UNIT;
}
// f gets every tile that the piece covers, as y * S + x from the pivot.
template <class F> void footprint(int degrees, F f) {
  const int r = (body.w + body.h) / 2 + 1;
  for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++)
    if (const int at = spotOf(x, y, degrees); at >= 0 && body.on[at]) f(y * S + x);
}
template <class T> T &on(T (&map)[S][S], int spot) { return map[spot / S][spot % S]; }
// What a turn from this angle to the next one runs over: all that the piece covers at each degree on the way.
inline const Mask &sweepOf(int angle) {
  Mask &m = swept[angle];
  if (m.n) return m;
  wipe(ran);
  for (int i : upTo{16}) footprint(angle * 15 + i, [&](int t) {
    bool &was = on(ran, S * S / 2 + S / 2 + t);
    if (!was && m.n < MOST_AREA) m.at[m.n++] = t;
    was = true;
  });
  return m;
}

// ---- Pushing ----
// n ants that push in direction d turn the piece if they stand off its middle: 1 clockwise, -1 the other way. 0: they do not, and four of
// them move it. A pinned piece has no band.
inline int leverOf(int pivot, int spot, int d) { return (spot % S - pivot % S) * DY[d] - (spot / S - pivot / S) * DX[d]; }
inline int spinOf(int lever, int n, int band = 1) { return lever > band * n ? 1 : lever < -band * n ? -1 : 0; }

// What a piece does: 0 to 3 a slide in that direction, then the turns. LOOK: nothing, the ants look at it.
enum { TURN = 4, BACK = 5, LOOK = 6 };
inline int stepTo(int m) { return m < TURN ? DY[m] * S + DX[m] : 0; }
inline int spinFor(int m) { return m < TURN ? 0 : 9 - 2 * m; }  // what spinOf() has to say
// Poses are numbers: 24 * tile + angle.
inline int turned(int pose, int m) { return pose - pose % ANGLES + (pose % ANGLES + (m == TURN ? 1 : ANGLES - 1)) % ANGLES; }
inline int afterMove(int pose, int m) { return m < TURN ? pose + stepTo(m) * ANGLES : turned(pose, m); }

static int startPose, ends, endPose[ANGLES];      // where it is at first, and where it covers its goal

inline const Mask &maskOf(int pose) { return still[pose % ANGLES]; }
inline void lay(int pose, bool there) {           // the piece, on the maps of what is in the way
  for (int i : upTo{maskOf(pose).n}) { const int t = pose / ANGLES + maskOf(pose).at[i]; on(solid, t) = on(crateNow, t) = there; }
}
inline void setDown(int pose) {                   // and nothing else but walls
  wipe(crateNow);
  each([](int x, int y) { solid[y][x] = !floorAt(x, y); });
  lay(pose, true);
}
// Every tile that it needs on the way, from the pivot at the end.
inline const Mask &pathOf(int pose, int m) { return m < TURN ? maskOf(pose) : sweepOf((m == TURN ? pose : turned(pose, m)) % ANGLES); }
// Can the piece that is laid down do m? hit(tile, from the pivot): asked for everything that it strikes. Later that can be another
// piece, which may give way; for a turn the force on it is at right angles to the second number.
template <class Hit> bool canMove(int pose, int m, Hit hit) {
  const Mask &over = pathOf(pose, m);
  for (int i : upTo{over.n}) {
    const int t = pose / ANGLES + stepTo(m) + over.at[i];
    if ((unsigned)t >= S * S || (on(solid, t) && !on(crateNow, t) && !hit(t, over.at[i]))) return false;
  }
  return true;
}
inline bool fixed(int, int) { return false; }     // a wall

// What nobody has seen in the hole of a crate is floor, or no crate with a wide hole would ever get far, and may be a
// goal. If it is a wall, a push fails. The map does not keep this: it is worked out again in every turn of the plan.
inline void fillHoles() {
  reach(EDGE, EDGE, [](int x, int y) { return !startCrate(x, y); });  // from outside, and through walls: a room behind a crate is no hole
  each([](int x, int y) { if (inside(x, y) && !grid[y][x] && !seen[y][x]) grid[y][x] = FLOOR | HIDDEN; });
}

// ---- What is it? ----
// The diagram is what the goal looks like, or, if that is no way to get the piece, the piece: one of them is turned by a multiple of 90
// degrees. Nobody can see where the pivot is: a side of even length has two middles, and which one it is depends on the way the diagram
// was turned. So there are four ideas of a piece, and they differ as soon as it turns. Diagrams are more often wide than high, so
// that comes first. A piece may also look the same at more than one angle, which gives the next four ideas, and so on. False: not one single piece whose goal is in sight.
inline bool know(int idea) {
  int first[2] = {}, count[2] = {};
  const int turns = idea >> 2;
  idea &= 3;
  fillHoles();
  Rect box[2] = {};
  auto marked = [](int t, int piece) { return on(grid, t) & (piece ? CRATE | HIDDEN : +GOAL); };
  each([&](int x, int y) {
    for (int i : upTo{2}) if (marked(y * S + x, i)) { box[i].add(x, y); if (!count[i]++) first[i] = y * S + x; }
  });
  for (int own : upTo{2}) {
    const Rect r = box[own];
    if (!r.w || r.w > MOST_WIDE || r.h > MOST_WIDE || count[own] > MOST_AREA / 2 ||
        reach(first[own] % S, first[own] / S, [&](int x, int y) { return marked(y * S + x, own) != 0; }) != count[own]) return false;
    const int k = ((r.h > r.w) + 2 * idea + idea / 2) & 3, px = r.x + (r.w - (k == 1 || k == 2)) / 2, py = r.y + (r.h - k / 2) / 2;
    wipe(body);
    body.w = k & 1 ? r.h : r.w; body.h = k & 1 ? r.w : r.h;
    for (int i : upTo{count[own]}) body.on[spotOf(order[i] % S - px, order[i] / S - py, k * 90)] = true;
    int skip = turns;
    startPose = ends = 0;
    for (int i : upTo{ANGLES}) {
      const int a = (i + k * 6) % ANGLES;         // a piece that looks the same from two sides: each idea begins with another one
      Mask &m = still[a];
      m.n = swept[a].n = 0;
      footprint(a * 15, [&](int t) { m.at[m.n++] = t; });
      // Where does it cover all that is marked, and nothing else that anybody has seen?
      for (int piece : upTo{2}) for (int j : upTo{m.n}) {
        const int at = first[piece] - m.at[j];
        int n = 0;
        for (int l = 0; l < m.n && n >= 0; l++) if (const int t = at + m.at[l]; (unsigned)t >= S * S) n = -1; else n = marked(t, piece) ? n + 1 : on(grid, t) ? -1 : n;
        if (n != count[piece]) continue;
        if (!piece) endPose[ends++] = at * ANGLES + a; else if (!skip--) startPose = at * ANGLES + a;
        break;
      }
    }
    if (ends && startPose) return true;
  }
  return false;
}
