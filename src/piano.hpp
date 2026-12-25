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
constexpr int UNIT = 1000000;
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
// Tile 0 for whatever is off the map: nobody ever takes that one for floor.
inline int clip(int spot) { return (unsigned)spot < S * S ? spot : 0; }
// Too much for a mask: then one tile of it is off the map, and nothing moves like that.
inline void put(Mask &m, int t) { if (m.n < MOST_AREA) m.at[m.n++] = t; else m.at[0] = 32767; }
// What a turn from this angle to the next one runs over: all that the piece covers at each degree on the way.
inline const Mask &sweepOf(int angle) {
  Mask &m = swept[angle];
  if (m.n) return m;
  wipe(ran);
  for (int i : upTo{16}) footprint(angle * 15 + i, [&](int t) {
    bool &was = on(ran, S * S / 2 + S / 2 + t);
    if (!was) put(m, t);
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

constexpr int MOST_ENDS = 99;
static int hand,                                  // the piece at hand
    startPose, ends, endPose[MOST_ENDS],   // where it is at first, and where it covers its goal, or has to go
    pieces, began[MOST_PIECES], pose[MOST_PIECES], goal[MOST_PIECES];  // of all of them: at first, now, in the end

inline const Mask &maskOf(int pose) {
  Mask &m = still[pose % ANGLES];
  if (!m.n) footprint(pose % ANGLES * 15, [&](int t) { put(m, t); });
  return m;
}
inline void lay(int pose, bool there) {           // the piece at hand, on the maps of what is in the way
  for (int i : upTo{maskOf(pose).n}) { const int t = clip(pose / ANGLES + maskOf(pose).at[i]); on(solid, t) = on(crateNow, t) = there; }
}
// f gets every tile of piece i in this pose. Another one is at hand after that.
template <class F> void tilesOf(int i, int pose, F f) {
  body = part[i];
  footprint(pose % ANGLES * 15, [&](int t) { f(clip(pose / ANGLES + t)); });
}
inline void clearMasks() { for (int a : upTo{ANGLES}) still[a].n = swept[a].n = 0; }
// Takes piece c in hand. solid gets the walls and those of the set with, c among them; crateNow gets c alone.
inline void setDown(int c, int with = ~0) {
  wipe(crateNow);
  each([](int x, int y) { solid[y][x] = !floorAt(x, y); });
  for (int i : upTo{pieces}) if (with >> i & 1) tilesOf(i, pose[i], [](int t) { on(solid, t) = true; });
  body = part[hand = c];
  clearMasks();
  lay(pose[c], true);
}
// Pushes piece c one tile, and with it all that it strikes, and what those strike. False: against a wall, and nothing has moved.
// mark: ran gets all tiles that they come to. No ant may be there.
inline bool shove(int c, int d, bool mark = false) {
  bool good = true;
  int moving = 1 << c, done = 0, was[MOST_PIECES];
  copy(was, pose);
  wipe(news);
  for (int i : upTo{pieces}) tilesOf(i, pose[i], [&](int t) { on(news, t) = i + 1; });
  while (moving != done) {
    const int i = __builtin_ctz(moving & ~done);
    done |= 1 << i; pose[i] += stepTo(d) * ANGLES;
    tilesOf(i, pose[i], [&](int t) {
      good = good && floorAt(t % S, t / S);
      if (const int o = on(news, t)) moving |= 1 << (o - 1);
      if (mark) on(ran, t) = true;
    });
  }
  if (!good) copy(pose, was);
  return good;
}
// Every tile that it needs on the way, from the pivot at the end.
inline const Mask &pathOf(int pose, int m) { return m < TURN || m == LOOK ? maskOf(pose) : sweepOf((m == TURN ? pose : turned(pose, m)) % ANGLES); }
// Can the piece that is laid down do m? hit(tile, from the pivot): asked for everything that it strikes. For a turn the force on that is at
// right angles to the second number.
template <class Hit> bool canMove(int pose, int m, Hit hit) {
  const Mask &over = pathOf(pose, m);
  for (int i : upTo{over.n}) {
    const int t = pose / ANGLES + stepTo(m) + over.at[i];
    if ((unsigned)t >= S * S || (on(solid, t) && !on(crateNow, t) && !hit(t, over.at[i]))) return false;
  }
  return true;
}
inline bool fixed(int, int) { return false; }     // a wall, or a piece that has to stay

// What nobody has seen in the hole of a crate is floor, or no crate with a wide hole would ever get far, and may be a
// goal. If it is a wall, a push fails. The map does not keep this: it is worked out again in every turn of the plan.
inline void fillHoles() {
  reach(EDGE, EDGE, [](int x, int y) { return !startCrate(x, y); });  // from outside, and through walls: a room behind a crate is no hole
  each([](int x, int y) { if (inside(x, y) && !grid[y][x] && !seen[y][x]) grid[y][x] = FLOOR | HIDDEN; });
}

// ---- What is it? ----
// The first n tiles of order[], with r around them, are a piece whose diagram has been turned by k * 90 degrees. Takes it in hand and returns its pose.
inline int draw(const Rect &r, int n, int k) {
  const int px = r.x + (r.w - (k == 1 || k == 2)) / 2, py = r.y + (r.h - k / 2) / 2;
  wipe(body);
  body.w = k & 1 ? r.h : r.w; body.h = k & 1 ? r.w : r.h;
  for (int i : upTo{n}) body.on[spotOf(order[i] % S - px, order[i] / S - py, k * 90)] = true;
  clearMasks();
  return (py * S + px) * ANGLES + k * 6;
}
// The four ideas of a piece, the likely one first, see know().
inline int quarter(const Rect &r, int idea) { return ((r.h > r.w) + 2 * idea + idea / 2) & 3; }
inline bool marked(int t, int piece) { return on(grid, t) & (piece ? CRATE | HIDDEN : +GOAL); }

// The diagram is what the goal looks like, or, if that is no way to get the piece, the piece: one of them is turned by a multiple of 90
// degrees. Nobody can see where the pivot is: a side of even length has two middles, and which one it is depends on the way the diagram
// was turned. So there are four ideas of a piece, and they differ as soon as it turns. Diagrams are more often wide than high, so
// that comes first. A piece may also look the same at more than one angle, which gives the next four ideas, and so on. False: not one single piece whose goal is in sight.
inline bool know(int idea) {
  int first[2] = {}, count[2] = {};
  Rect box[2] = {};
  each([&](int x, int y) {
    for (int i : upTo{2}) if (marked(y * S + x, i)) { box[i].add(x, y); if (!count[i]++) first[i] = y * S + x; }
  });
  for (int own : upTo{2}) {
    const Rect r = box[own];
    if (!r.w || r.w > MOST_WIDE || r.h > MOST_WIDE || count[own] > MOST_AREA / 2 ||
        reach(first[own] % S, first[own] / S, [&](int x, int y) { return marked(y * S + x, own); }) != count[own]) return false;
    const int k = quarter(r, idea & 3);
    draw(r, count[own], k);
    int skip = idea >> 2;
    startPose = ends = 0;
    for (int i : upTo{ANGLES}) {
      const int a = (i + k * 6) % ANGLES;         // a piece that looks the same from two sides: each idea begins with another one
      const Mask &m = maskOf(a);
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
// Which idea of a piece is the first that is not out? If all are, then the right one was among them.
inline int ideaOf(unsigned wrong, int piece) { return __builtin_ctz((~(wrong >> 4 * piece) & 15) | 16) & 3; }
// Finds the pieces, in reading order. With several each patch is one, turned by a multiple of 90 degrees, and me.wrong says which ideas of
// it are out, four bits for each.  The first of the others counts.
inline bool findPieces(int idea) {
  bool good = true;
  fillHoles();
  pieces = 0;
  wipe(news);
  each([&](int x, int y) {
    if (!good || news[y][x] || !marked(y * S + x, 1)) return;
    Rect r{};
    const int n = reach(x, y, [](int x, int y) { return marked(y * S + x, 1); });
    for (int i : upTo{n}) { r.add(order[i] % S, order[i] / S); on(news, order[i]) = 1; }
    good = pieces < MOST_PIECES && r.w <= MOST_WIDE && r.h <= MOST_WIDE && n < MOST_AREA / 2;
    if (!good) return;
    pose[pieces] = began[pieces] = draw(r, n, quarter(r, ideaOf(me.wrong, pieces)));
    part[pieces++] = body;
  });
  if (!good || pieces != 1) return good && pieces;
  if (!know(idea)) return false;
  part[0] = body; pose[0] = began[0] = startPose;
  return true;
}

// ---- Packing ----
inline int apart(int p, int q) {                  // what it costs at least to get from one pose to the other
  const int a = (p + ANGLES - q % ANGLES) % ANGLES, t = p / ANGLES, u = q / ANGLES;
  return 2 * steps(t % S - u % S, t / S - u / S) + 6 * (a > 12 ? ANGLES - a : a);
}
// If piece c is at home, with all that are there now: can the others still slide in, one after the other? c = -1: from none on. Seen from
// the end: some piece can slide out, off all goals, between the walls and those that are left, and then the next one.
inline bool leavesRoom(int c) {
  int left = 0;
  wipe(news);
  for (int i : upTo{pieces}) {
    left |= (c < 0 || (i != c && pose[i] != goal[i])) << i;
    tilesOf(i, goal[i], [&](int t) { on(news, t) = i + 1; });
  }
  for (int i = 0; left && i < pieces; i++) if (left >> i & 1) {
    body = part[i];
    clearMasks();
    const Mask &m = maskOf(goal[i]);
    auto all = [&](int x, int y, bool off) {
      for (int j : upTo{m.n}) if (const int t = y * S + x + m.at[j]; off ? marked(t, 0) : !floorAt(t % S, t / S) || (on(news, t) && on(news, t) != i + 1)) return false;
      return true;
    };
    if (search(goal[i] / ANGLES % S, goal[i] / ANGLES / S, [&](int x, int y) { return all(x, y, false); }, [&](int x, int y) { return all(x, y, true); }) < 0) continue;
    tilesOf(i, goal[i], [](int t) { on(news, t) = 0; });
    left ^= 1 << i; i = -1;
  }
  return !left;
}
static int cheapest, coverings, bestGoal[MOST_PIECES];
// Covers the goal tiles with all pieces, each turned by a multiple of 90 degrees: some piece begins at the first tile that is left. Of all
// ways the one with the least to move.
inline void cover(int used, int cost) {
  int at = 0;
  constexpr int MIDDLE = (S * S + S) / 2;
  while (at < S * S && (!marked(at, 0) || on(ran, at))) at++;
  if (cost >= cheapest || coverings-- < 0) return;
  if (at == S * S) {
    if (used != (1 << pieces) - 1) return;
    if (!leavesRoom(-1)) cost += 1 << 19;         // only if there is no other: it may still work with turns
    if (cost < cheapest) { cheapest = cost; copy(bestGoal, goal); }
    return;
  }
  for (int i : upTo{pieces}) if (!(used >> i & 1)) for (int k : upTo{4}) {
    int from = S * S;
    bool good = true;
    auto look = [&](int t) {                      // in reading order, so the first tile comes first
      if (from == S * S) from = at - t;
      t += from;
      good = good && (unsigned)t < S * S && marked(t, 0) && !on(ran, t);
    };
    tilesOf(i, MIDDLE * ANGLES + k * 6, look);
    if (!good) continue;
    goal[i] = (MIDDLE + from) * ANGLES + k * 6;
    tilesOf(i, goal[i], [](int t) { on(ran, t) = true; });
    cover(used | 1 << i, cost + apart(began[i], goal[i]));
    tilesOf(i, goal[i], [&](int t) { on(ran, t) = false; });
  }
}
// Finds out where each piece belongs. With one that is known already.
inline bool findSlots() {
  if (pieces == 1) return true;
  cheapest = 1 << 20; coverings = 20000;
  wipe(ran);
  cover(0, 0);
  copy(goal, bestGoal);
  return cheapest < 1 << 20;
}
