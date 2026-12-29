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
// The place in the diagram that covers tile (x, y), counted from the pivot. Less than 0: none, by so much.
inline int spotOf(int x, int y, int degrees) {
  const int c = sine(degrees + 90), s = sine(degrees), u = x * c + y * s + UNIT / 2 * body.w, v = y * c - x * s + UNIT / 2 * body.h;
  // The signs come before the divisions, which round towards zero.
  int out = 0;
  for (int o : {u, v, body.w * UNIT - 1 - u, body.h * UNIT - 1 - v}) if (o < out) out = o;
  return out < 0 ? out : v / UNIT * MOST_WIDE + u / UNIT;
}
// f gets every tile that the piece covers, as y * S + x from the pivot.
template <class F> void footprint(int degrees, F f) {
  if (body.listed) {
    List &l = ((List *)heap)[body.listed + degrees % 360];
    for (int i : upTo{l.n}) f(((int *)heap)[l.from + i]);
    return;
  }
  const int r = (body.w + body.h) / 2 + 1;
  for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) {
    if (const int at = spotOf(x, y, degrees); at < 0) x += (-at - 1) / UNIT;  // no step brings it nearer by more than a tile
    else if (body.on(at)) f(y * S + x);
  }
}
// f gets what a turn from this angle to the next one runs over: all that the piece covers at each degree on the way. Not once each, if there are no lists.
template <class F> void sweep(int angle, F f) {
  if (body.listed) { List &l = ((List *)heap)[body.listed + 360 + angle]; for (int i : upTo{l.n}) f(((int *)heap)[l.from + i]); }
  else for (int i : upTo{16}) footprint(angle * 15 + i, f);
}
static int high, tall = S;                        // the rows of the board, while there are lists
template <class T> void clean(T (&map)[S][S]) { __builtin_memset(map[high], 0, tall * sizeof map[0]); }
// Tile 0 for whatever is off the map: nobody ever takes that one for floor.
inline int clip(int spot) { return (unsigned)spot < S * S ? spot : 0; }
// Too much for a mask: then one tile of it is off the map, and nothing moves like that.
inline void put(Mask &m, int t) { if (m.n < MOST_AREA) m.at[m.n++] = t; else m.at[0] = 32767; }
inline Mask &sweepOf(int angle) {
  Mask &m = masks[ANGLES + angle];
  if (m.n) return m;
  wipe(ran);
  sweep(angle, [&](int t) {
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
    pieces, frees, small,                         // how many; the free ones come first, and then those that are pinned; those that are passive, as bits
    kindOf[MOST_PIECES],                          // the first one that is just like it, see passive()
    began[MOST_PIECES], pose[MOST_PIECES], goal[MOST_PIECES];  // of all of them: at first, now, in the end

inline Mask &maskOf(int pose) {
  Mask &m = masks[pose % ANGLES];
  if (!m.n) footprint(pose % ANGLES * 15, [&](int t) { put(m, t); });
  return m;
}
inline void layPiece(int pose, bool there) {           // the piece at hand, on the maps of what is in the way
  for (int i : upTo{maskOf(pose).n}) { const int t = clip(pose / ANGLES + maskOf(pose).at[i]); on(crateNow, t) = there; on(solid, t) = there || !floorAt(t % S, t / S); }
}
// f gets every tile of piece i in this pose. Another one is at hand after that.
template <class F> void tilesOf(int i, int pose, F f) {
  body = part[i];
  footprint(pose % ANGLES * 15, [&](int t) { f(clip(pose / ANGLES + t)); });
}
inline void clearMasks() { for (int a : upTo{2 * ANGLES}) masks[a].n = 0; }
// Takes piece c in hand. solid gets the walls and those of the set with, c among them; crateNow gets c alone.
inline void setDown(int c, int with = ~0) {
  wipe(crateNow);
  each([](int x, int y) { solid[y][x] = !floorAt(x, y); });
  for (int i : upTo{pieces}) if (with >> i & 1) tilesOf(i, pose[i], [](int t) { on(solid, t) = true; });
  body = part[hand = c];
  clearMasks();
  layPiece(pose[c], true);
}
// Turns that happen together, and slides of one tile, which happen at some moment in between: do they fit past each other? how: what each
// piece does. As in the kit: at each degree no two that turn may share a tile, and all that slide must be able to do so at once.
inline bool together(const int (&how)[MOST_PIECES]) {
  bool good = true;
  int first = 1, last = 15;                       // when they can slide
  clean(news);                                    // 1: a tile before the slide, 2: after it; from 4 on: when something turning was there
  for (int i : upTo{pieces}) if (how[i] < TURN) {
    tilesOf(i, pose[i], [](int t) { on(news, t) |= 1; });
    tilesOf(i, afterMove(pose[i], how[i]), [&](int t) { good &= !(on(news, t) & 2); on(news, t) |= 2; });
  }
  for (int k : upTo{16}) for (int i : upTo{pieces}) if (how[i] == TURN || how[i] == BACK) {
    body = part[i];
    footprint(pose[i] % ANGLES * 15 + 360 + k * spinFor(how[i]), [&](int t) {
      auto &was = on(news, clip(pose[i] / ANGLES + t));
      good &= was >> 2 != k + 1;
      if (was & 1 && k < last) last = k;
      if (was & 2 && k >= first) first = k + 1;
      was = (was & 3) | (k + 1) << 2;
    });
  }
  return good && first <= last;
}
// Piece c does m, and with it move all that it strikes, and what those strike, wave by wave: a free one slides the way that the force on it
// points to, and a pinned one turns. False: something is in the way, and nothing has moved. with: only these are there.
// mark: ran gets all tiles that they come to. No ant may be there.
inline bool shove(int c, int m, bool mark = false, int with = ~0) {
  bool good = true, turns = false, more = false;  // there is something else in the way
  int n = 1, list[MOST_PIECES] = {c}, how[MOST_PIECES];
  clean(news);
  for (int i : upTo{pieces}) {
    how[i] = LOOK;
    if (with >> i & 1) tilesOf(i, pose[i], [&](int t) { on(news, t) = i + 1; });
  }
  how[c] = m;
  for (int from = 0; good && from < n;) {
    int force[MOST_PIECES][4] = {};               // on what is struck: along x and y, the lever, and if there is any
    for (const int to = n; from < to; from++) {
      const int i = list[from], at = pose[i] / ANGLES, spin = spinFor(how[i]);
      turns |= spin;
      body = part[i];
      bool clear = false;
      auto run = [&](int s) {
        const int t = clip(at + s + stepTo(how[i])), x = t % S, y = t / S;
        auto &there = on(news, t);
        if (clear) there &= 127;
        if (clear || there & 128) return;         // each tile counts once
        const int o = there - 1;
        there |= 128;
        good &= (floorAt(x, y) || (i >= frees && inside(x, y) && y >= high && y < high + tall && !(grid[y][x] & 3)));  // a gate may open into what nobody has seen yet
        if (mark) on(ran, t) = true;
        if (o < 0 || how[o] != LOOK) return;
        more = true;
        const int fx = spin ? spin * (at / S - y) : DX[how[i]], fy = spin ? spin * (x - at % S) : DY[how[i]], p = pose[o] / ANGLES;
        force[o][0] += fx; force[o][1] += fy; force[o][2] += (x - p % S) * fy - (y - p / S) * fx; force[o][3] = 1;
      };
      do if (spin) sweep((pose[i] + (spin < 0) * (ANGLES - 1)) % ANGLES, run); else footprint(pose[i] % ANGLES * 15, run); while ((clear = !clear) && more);
    }
    for (int o : upTo{pieces}) if (auto &f = force[o]; f[3]) {
      const bool flat = steps(f[0], 0) >= steps(f[1], 0);
      good &= (o < frees ? f[!flat] : f[2]) != 0;
      how[o] = o >= frees ? f[2] > 0 ? TURN : BACK : flat ? f[0] > 0 ? 1 : 3 : f[1] > 0 ? 2 : 0;
      list[n++] = o;
    }
  }
  good &= (n < 2 || !turns || together(how));
  for (int i : upTo{good * n}) pose[list[i]] = afterMove(pose[list[i]], how[list[i]]);
  return good;
}
// Every tile that it needs on the way, from the pivot at the end.
inline Mask &pathOf(int pose, int m) { return m < TURN || m == LOOK ? maskOf(pose) : sweepOf((m == TURN ? pose : turned(pose, m)) % ANGLES); }
// Can the piece that is laid down do m? hit(tile, from the pivot): asked for everything that it strikes. For a turn the force on that is at
// right angles to the second number. k = 0: with a tile more on all sides.
template <class Hit> bool canMove(int pose, int m, Hit hit, int k = 4) {
  Mask &over = pathOf(pose, m);
  for (int i : upTo{over.n}) {
    for (int j = k; j < 5; j++) {                 // the last one is the tile itself
      const int t = pose / ANGLES + stepTo(m) + over.at[i] + stepTo(j);
      if ((unsigned)t >= S * S || (on(solid, t) && !on(crateNow, t) && !hit(t, over.at[i]))) return false;
    }
  }
  return true;
}
inline bool fixed(int, int) { return false; }     // a wall, or a piece that has to stay

// Piano: a tile that a piece hides at a wall that nobody can see either, with pieces on three sides, belongs to it.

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
  for (int i : upTo{n}) body.add(spotOf(order[i] % S - px, order[i] / S - py, k * 90));
  clearMasks();
  return (py * S + px) * ANGLES + k * 6;
}
// The four ideas of a piece, the likely one first, see know().
inline int quarter(const Rect &r, int idea) { return ((r.h > r.w) + 2 * idea + idea / 2) & 3; }
static int bare;                                  // HIDDEN: hidden tiles go with free pieces; 0: excluded
inline bool marked(int t, int piece) { return on(grid, t) & (piece ? CRATE | bare : +GOAL); }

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
  const bool pack = isPackCrew() || (me.phase == DEPOT && me.family == PIANO);
  for (int pass : upTo{2}) {
    const int own = pack ? 1 - pass : pass;
    const Rect r = box[own];
    if (!r.w || r.w > MOST_WIDE || r.h > MOST_WIDE || count[own] > MOST_AREA / 2 ||
        reach(first[own] % S, first[own] / S, [&](int x, int y) { return marked(y * S + x, own); }) != count[own]) return false;
    const int k = pack ? idea & 3 : quarter(r, idea & 3);
    draw(r, count[own], k);
    int skip = idea >> 2;
    startPose = ends = 0;
    for (int i : upTo{ANGLES}) {
      const int a = (i + k * 6) % ANGLES;         // a piece that looks the same from two sides: each idea begins with another one
      Mask &m = maskOf(a);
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
// A pinned bar, one tile wide: its diagram is twice as long, less one tile, for it turns about one end. end 0: the left or upper one. The bar can be the right or the left half of the diagram.
// It looks the same at first, but not at each angle. All bars of a board are taken for the same kind, the left half if the highest bit of me.wrong is set. That bit is of no use
// otherwise: if the last idea of the eighth piece alone is out, the others still come first.
constexpr unsigned LEFTIES = 1u << 31;
inline int hinged(Rect &r, int end) {
  const int n = r.w * r.h;
  wipe(body);
  body.w = 2 * n - 1; body.h = 1;
  for (int i : upTo{n}) body.add((me.wrong < 0 ? 0 : n - 1) + i);
  return ((r.y + end * (r.h - 1)) * S + r.x + end * (r.w - 1)) * ANGLES + (r.h > 1 ? 6 : 0) + 12 * (end ^ (me.wrong < 0));
}
// What the map says about which end is the hinge. NOW at an end: a gate has been turned about it, as far as someone knows. NOW on the tile next to
// that: someone has seen that it is not the other one. Maps are put together, so there may be both, and the second counts more. If they still do not
// agree, then each end has its turn, from one reset to the next. A bar of two or three tiles has no room for the second. -1: nothing.
inline int endTile(const Rect &r, int end, int in) {
  const int k = end ? r.w * r.h - 1 - in : in;
  return (r.y + (r.h > 1) * k) * S + r.x + (r.w > 1) * k;
}
inline int knownEnd(const Rect &r) {
  for (int in = r.w * r.h > 3; in >= 0; in--) {
    int found = 0;
    for (int e : upTo{2}) if (on(grid, endTile(r, e, in)) & NOW) found |= 1 << e;
    if (found && (found < 3 || !in)) return found < 3 ? found / 2 : !(me.epoch & 1);
  }
  return -1;
}
inline void prove(const Rect &r, int end) { for (int in : upTo{1 + (r.w * r.h > 3)}) on(grid, endTile(r, end, in)) |= NOW; }
inline bool proven(const Rect &r) { return r.w * r.h > 3 && (on(grid, endTile(r, 0, 1)) | on(grid, endTile(r, 1, 1))) & NOW; }
// The ants can never push a piece that is as small as this one: four find no room on a side, and two cannot turn it. Others have to push it.
inline bool passive(int i) { return small >> i & 1; }
// Which end of the bar is the hinge? The one that is known; or else the one about which it can turn further both ways, up to a quarter; or else
// the left or the lower one. If that is wrong, the first turn shows it to some of the ants, see failHaul(). A turned one lies on tiles with NOW.
inline void hang(Rect &r) {
  const int i = pieces++;
  int best = -1, sure = knownEnd(r), at[2];
  for (int e : upTo{2}) { at[e] = hinged(r, e); part[i] = body; }
  bar[i] = r;
  for (int k : upTo{sure < 0 ? 2 : 0}) {
    const int e = k ^ (r.h > 1);
    int room = small ? 12 : 6;             // where others have to be pushed by gates, those turn farther
    for (int m : {TURN, BACK}) {
      int n = 0;
      for (pose[i] = at[e]; n < room && shove(i, m, false, 1 << i);) n++;
      room = n;
    }
    if (room > best) { best = room; began[i] = at[e]; }
  }
  if (sure >= 0) {
    began[i] = at[sure];
    for (int a : upTo{ANGLES}) {                  // turned: all of it lies on a pin, and some of it where none was at the start
      int gone = 0, fresh = 0;
      tilesOf(i, a + began[i] / ANGLES * ANGLES, [&](int t) { gone |= !(on(grid, t) & CRATE); fresh |= (on(grid, t) & (PIN | NOW)) == NOW; });
      if (fresh && !gone) { began[i] += a - began[i] % ANGLES; break; }
    }
  }
  pose[i] = began[i];
}
// Pinned pieces with a body, such as gears, which may touch: the tiles in news. Each has a core, all that lies a tile deep, and turns about its middle.
// The first and the last in the row are the same on both sides of that, so their far sides tell whose the teeth in between are.
inline bool gears() {
  Rect core[MOST_PIECES];
  int n = 0;
  wipe(ran);
  each([](int x, int y) {
    int all = 0;
    if (news[y][x]) for (int i : upTo{9}) all += news[y - 1 + i / 3][x - 1 + i % 3];
    ran[y][x] = all == 9;
  });
  for (int at : upTo{S * S}) if (const int x = at % S, y = at / S; ran[y][x]) {
    if (n + pieces == MOST_PIECES) return false;
    core[n] = Rect{};
    for (int i : upTo{reach(x, y, [](int x, int y) { return ran[y][x]; })}) { core[n].add(order[i] % S, order[i] / S); on(ran, order[i]) = false; }
    if (!(core[n].w & core[n].h & 1)) return false;
    n++;
  }
  if (!n) return false;
  auto mid = [&](int i, bool down) { return down ? core[i].y + core[i].h / 2 : core[i].x + core[i].w / 2; };
  const bool down = steps(mid(0, true) - mid(n - 1, true), 0) > steps(mid(0, false) - mid(n - 1, false), 0);
  for (int i : upTo{n}) for (int j : upTo{i}) if (mid(j, down) > mid(i, down)) { const Rect r = core[i]; core[i] = core[j]; core[j] = r; }
  auto owner = [&](int x, int y) {
    const int a = down ? y : x;
    int i = 0;
    while (i < n - 1 && a > mid(i + 1, down)) i++;
    if (i == n - 1 || a <= mid(i, down)) return i;
    const int end = i ? i + 1 : i, in = 2 * i + 1 - end, off = steps(a - mid(in, down), 0), c = 2 * mid(end, down) - a;
    if (i && i < n - 2) return a - mid(i, down) > mid(i + 1, down) - a ? i + 1 : i;
    return off > (down ? core[in].h : core[in].w) / 2 + 1 && on(news, clip(down ? c * S + x : y * S + c)) ? end : in;
  };
  for (int i : upTo{n}) {
    const int px = mid(i, false), py = mid(i, true);
    int far = 0;
    for (bool fill : {false, true}) {
      if (far >= MOST_WIDE / 2) return false;
      if (fill) { wipe(body); body.w = body.h = 2 * far + 1; }
      each([&](int x, int y) {
        if (!news[y][x] || owner(x, y) != i) return;
        if (fill) body.add(spotOf(x - px, y - py, 0));
        else for (int d : {steps(x - px, 0), steps(y - py, 0)}) if (d > far) far = d;
      });
    }
    part[pieces] = body; bar[pieces] = Rect{};
    pose[pieces] = began[pieces] = (py * S + px) * ANGLES; pieces++;
  }
  return true;
}
// f(bar, hinge, angle) for each gate with a known hinge, between two plans.
template <class F> void eachGate(F f) {
  int n = 0;
  for (int at : upTo{S * S}) if (on(grid, at) & PIN && !(on(grid, at - 1) & PIN) && !(on(grid, at - S) & PIN) && n < soko.pins) {
    Rect r{};
    for (int d : {1, 2}) for (int t = at; on(grid, t) & PIN; t += stepTo(d)) r.add(t % S, t / S);
    int around = 0;                               // the tooth of a gear is no gate: a bar has nothing beside it
    for (int k : upTo{r.w * r.h}) for (int d : upTo{4}) if (const int t = endTile(r, 0, k) + stepTo(d); on(grid, t) & PIN) around += !r.has(t % S, t / S);
    if ((r.w > 1 && r.h > 1) || around) continue;
    if (const int e = knownEnd(r); e >= 0) { hinged(r, 0); f(r, endTile(r, e, 0), soko.at[n++]); }
  }
}
// Shows the gates in the grid as they are now, or as the map keeps them.
void turnPins(bool now) {
  if (me.family != PIANO || (now && (soko.job || !soko.pins))) return;
  if (!now) {
    each([](int x, int y) { auto &t = grid[y][x]; if (t & PIN) t |= CRATE; else if (t & NOW) t &= ~(CRATE | NOW); });
    return;
  }
  eachGate([](Rect &r, int hinge, int a) {
    for (int k : upTo{r.w * r.h}) on(grid, endTile(r, 0, k)) &= ~CRATE;
    footprint(a * 15, [&](int t) { auto &g = on(grid, clip(hinge + t)); g |= g & PIN ? +CRATE : CRATE | NOW; });  // what nobody has seen under it stays unknown
  });
}
// A tile is not what it should be, so the gate there hangs at its other end.
void doubtPins(int tile) {
  eachGate([&](Rect &r, int hinge, int a) {
    bool here = r.has(tile % S, tile / S);
    footprint(a * 15, [&](int t) { here |= hinge + t == tile; });
    if (!here || proven(r)) return;
    bool good = true, there = false;              // or are the bars of the other kind? See hinged()
    me.wrong ^= LEFTIES;
    hinged(r, 0);
    footprint(a * 15 + 180, [&](int t) { t += hinge; there |= t == tile; good &= (!inView(t % S, t / S) || crateAt(t % S, t / S)); });
    if (good && there == crateAt(tile % S, tile / S)) { me.noticed = me.T; return; }
    me.wrong ^= LEFTIES;
    prove(r, hinge == endTile(r, 0, 0));
  });
}
// A pinned bar that begins askew: tiles that touch only at their corners. It hangs in a slit, with a wall on two sides, and its diagram is as long as what there is
// to see says, a line about that tile. 1: it is one, 0: it is not.

// Pieces that touch look like one. Each patch of goals shows what a piece may look like, so a patch of pieces, the tiles in news with a 1, is cut into those, the
// largest first, each turned as it has to be. They get the numbers from first on. Only those of least to most tiles. False: there is no way.
static int moulds, mouldSize[MOST_FREE + 1], cutting,
    other;                                        // not 0: the likely way to cut and to pack them did not work, so this one is another, see findPieces()
inline Body *mould() { return (Body *)&scratch; }   // nothing is searched, and no map is coded meanwhile
inline bool cut(int first, int least, int most) {
  int at = 0;
  while (at < S * S && on(news, at) != 1) at++;
  if (at == S * S) return true;
  if (first > MOST_FREE + 2 || cutting-- < 0) return false;
  for (int k : upTo{4 * moulds}) if (const int i = (k + other) % (4 * moulds), size = mouldSize[i / 4]; size >= least && size <= most) {
    int from = S * S, n = 0, tiles[MOST_AREA];
    bool good = true;
    body = mould()[i / 4];
    footprint(i % 4 * 90, [&](int t) {            // in reading order, so the first tile comes first
      if (from == S * S) from = at - t;
      good &= (unsigned)(t += from) < S * S && on(news, t) == 1;
      tiles[n++] = t;
    });
    if (!good) continue;
    for (int k : upTo{n}) on(news, tiles[k]) = first;
    if (cut(first + 1, least, most)) return true;
    for (int k : upTo{n}) on(news, tiles[k]) = 1;
  }
  return false;
}
// A piece that begins askew: n tiles, those in news with a k, now in order[]. They look like a goal that has been turned by less than a quarter. Takes it in hand and returns its pose, or 0.
inline int askew(int n, int k, int idea) {
  const int at = order[0];
  for (int i : upTo{moulds}) {
    int size = 0;
    const Body b = mould()[i];
    for (int j : upTo{b.h * MOST_WIDE}) if (b.on(j)) order[size++] = (j / MOST_WIDE + MOST_WIDE) * S + j % MOST_WIDE + MOST_WIDE;
    const Rect r{MOST_WIDE, MOST_WIDE, b.w, b.h};
    draw(r, size, quarter(r, idea));
    for (int l : upTo{ANGLES}) if (Mask &m = maskOf(l = l / 4 + l % 4 * 6); m.n == n) {
      int good = 0;
      for (int j : upTo{n}) good += on(news, clip(at - m.at[0] + m.at[j])) == k;
      if (good == n) return l % 6 ? (at - m.at[0]) * ANGLES + l : 0;
    }
  }
  return 0;
}
// Finds the pieces, in reading order. With several each patch is one, turned by a multiple of 90 degrees, and me.wrong says which ideas of
// it are out, four bits for each. The first of the others counts. idea then says how to cut them, and how to pack them: only the likely way at first, and from 5 on others,
// too, for nobody has a second chance after done(). The pinned ones come last, where they were at the start or have been turned to.
inline bool findSlots();
inline bool findPieces(int idea, int mode = 0) {
  bool good = true, fork = false, hid = false;    // two of a kind side by side look like a goal for two of a kind side by side: then what covers the goals counts
  bare = !(mode & 2) * HIDDEN;
  if (me.roster == FIVE && bridge()) on(grid, lodge) = WALL;
  { auto pc = [](int t) { return on(grid, t) & (CRATE | HIDDEN); }; auto bey = [&](int t, int d) { do t += stepTo(d); while (inside(t % S, t / S) && !on(grid, t)); return pc(t); }; for (bool m = true; m;) { m = false; each([&](int x, int y) { int t = y * S + x; if (!grid[y][x] && inside(x, y)) for (int k : upTo{2}) if ((pc(t + stepTo(1 - k)) || pc(t - stepTo(1 - k))) && bey(t, k) && bey(t, k + 2)) { grid[y][x] = FLOOR | HIDDEN; m = true; } }); } }
  fillHoles();
  pieces = frees = small = 0;
  other = idea > 4 && idea & 1 ? idea : 0;
  wipe(crateNow);                                 // what has been looked at
  moulds = 0;
  each([&](int x, int y) {
    auto pad = [](int x, int y) { return grid[y][x] & GOAL; };
    if (!pad(x, y) || crateNow[y][x] || moulds > MOST_FREE) return;
    Rect r{};
    const int n = reach(x, y, pad);
    for (int i : upTo{n}) { r.add(order[i] % S, order[i] / S); on(crateNow, order[i]) = true; }
    if (r.w > MOST_WIDE || r.h > MOST_WIDE || n >= MOST_AREA / 2) return;
    draw(r, n, 0);
    for (int i : upTo{moulds}) if (!__builtin_memcmp(&mould()[i], &body, sizeof body)) return;  // one of each kind will do
    int at = moulds++;
    for (; at && mouldSize[at - 1] < n; at--) { mould()[at] = mould()[at - 1]; mouldSize[at] = mouldSize[at - 1]; }
    mould()[at] = body; mouldSize[at] = n;
  });
  wipe(crateNow);
  auto cutUp = [](int least, int most) { cutting = 500; return cut(2, least, most); };
  for (int pin : {0, +PIN}) {
    // A tile that nobody has seen goes with those around it.
    auto same = [&](int x, int y) { const int t = grid[y][x]; return pin ? t & (HIDDEN | PIN) : t & bare || (t & (CRATE | PIN | NOW)) == CRATE; };
    each([&](int x, int y) {
      if (!good || crateNow[y][x] || !same(x, y) || grid[y][x] & HIDDEN) return;
      Rect r{};
      const int n = reach(x, y, same);
      wipe(news);
      for (int i : upTo{n}) { r.add(order[i] % S, order[i] / S); on(crateNow, order[i]) = on(news, order[i]) = true; hid |= !pin && (on(grid, order[i]) & HIDDEN); }
      good = pieces < (pin ? MOST_PIECES : MOST_FREE);
      if (!good) return;
      if (pin) {
        if (n < 2) good = [&]{
  auto wall = [](int t, int d) { return on(grid, t + d) == WALL && on(grid, t - d) == WALL; };
  int n = 0, pin = 0, tiles[MOST_WIDE], list[2] = {MOST_WIDE};
  for (int t = y * S + x, d = on(grid, t + S + 1) & PIN ? S + 1 : S - 1; on(grid, t) & PIN && n < MOST_WIDE / 2; t += d) { on(crateNow, t) = true; tiles[n++] = t; if (wall(t, 1) || wall(t, S)) pin = t; }
  const int a = ((tiles[n > 1] % S > x ? 3 : 21) + 12 * (me.wrong < 0)) % ANGLES;  // see hinged()
  wipe(body);
  body.w = MOST_WIDE - 1; body.h = 1;
  for (int i : upTo{n}) { const int at = spotOf(tiles[i] % S - pin % S, tiles[i] / S - pin / S, a * 15); if (at < 0) return false; if (at < list[0]) list[0] = at; if (at > list[1]) list[1] = at; }
  for (int i = list[0]; i <= list[1]; i++) body.add(i);
  bar[pieces] = Rect{};
  part[pieces] = body;
  began[pieces] = pose[pieces] = pin * ANGLES + a;
  bool good = pin && n > 1;
  tilesOf(pieces++, pin * ANGLES + a, [&](int t) { good &= (on(grid, t) & PIN) != 0; n--; });
  return good && !n;
}(); else if ((r.w > 1 && r.h > 1) || n > MOST_WIDE / 2) good = gears(); else hang(r);
        return;
      }
      bool some = other % 4 < 3 && cutUp(1, n - 1);  // or not at all
      if (some && !(mode & 1)) {
        for (int i : upTo{S * S}) if (on(news, i)) on(news, i) = 1;
        if (cutUp(n, n)) fork = true; else cutUp(1, n - 1);
      }
      for (int k = some ? 2 : 1; good; k++) {     // the pieces of it, or all in one
        int n;
        auto take = [&] {
          n = 0; r = Rect{};
          each([&](int x, int y) { if (news[y][x] == k) { r.add(x, y); order[n++] = y * S + x; } });
        };
        take();
        if (!n) return;
        good = pieces < MOST_FREE && r.w <= MOST_WIDE && r.h <= MOST_WIDE && n < MOST_AREA / 2;
        if (!good) return;
        const int idea = ideaOf(me.wrong, pieces);
        int p = askew(n, k, idea);
        take();                                   // that has used order[]
        if (!p) p = draw(r, n, quarter(r, idea));
        pose[pieces] = began[pieces] = p;
        small |= (body.w < 4 && body.h < 4) << pieces;
        part[pieces++] = body;
      }
    });
    if (!pin) frees = pieces;
  }
  for (int i : upTo{pieces}) {
    kindOf[i] = i;
    for (int j : upTo{passive(i) * i}) if (began[j] % ANGLES == began[i] % ANGLES && !__builtin_memcmp(&part[i], &part[j], sizeof body)) { kindOf[i] = kindOf[j]; break; }
  }
  if (fork && !findSlots()) return findPieces(idea, mode | 1);
  bool ok = good && pieces;
  if (ok && pieces == 1 && frees && (ok = know(idea))) { part[0] = body; pose[0] = began[0] = startPose; }
  if (bare && !(mode < 2 && hid)) return ok;
  if (ok && frees && (pieces == 1 || findSlots())) return true;
  return bare && (findPieces(idea, 2) || (ok && findPieces(idea, mode | 4)));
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
  for (int i : upTo{frees}) {
    left |= (c < 0 || (i != c && pose[i] != goal[i])) << i;
    tilesOf(i, goal[i], [&](int t) { on(news, t) = i + 1; });
  }
  for (int i = 0; left && i < frees; i++) if (left >> i & 1) {
    body = part[i];
    clearMasks();
    Mask &m = maskOf(goal[i]);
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
static int quarters;                              // or by any other angle, if it is not 4
inline void cover(int used, int cost) {
  int at = 0;
  constexpr int MIDDLE = (S * S + S) / 2;
  while (at < S * S && (!marked(at, 0) || on(ran, at))) at++;
  if (cost >= cheapest || coverings-- < 0) return;
  if (at == S * S) {
    if (used != (1 << frees) - 1) return;
    if (other) for (int i : upTo{frees}) cost = roll(cost ^ goal[i] ^ other) >> 14;  // any
    if (!leavesRoom(-1)) cost += 1 << 19;         // only if there is no other: it may still work with turns
    if (cost < cheapest) { cheapest = cost; copy(bestGoal, goal); }
    return;
  }
  for (int i : upTo{frees}) if (!(used >> i & 1)) for (int k : upTo{quarters}) {
    const int a = k * ANGLES / quarters;
    int from = S * S;
    bool good = !passive(i) || a == began[i] % ANGLES;  // nobody can turn it, and those that are alike come one after the other
    for (int j : upTo{i}) good &= (kindOf[j] != kindOf[i] || used >> j & 1);
    if (!good) continue;
    auto look = [&](int t) {                      // in reading order, so the first tile comes first
      if (from == S * S) from = at - t;
      t += from;
      good &= (unsigned)t < S * S && marked(t, 0) && !on(ran, t);
    };
    tilesOf(i, MIDDLE * ANGLES + a, look);
    if (!good) continue;
    goal[i] = (MIDDLE + from) * ANGLES + a;
    tilesOf(i, goal[i], [](int t) { on(ran, t) = true; });
    cover(used | 1 << i, cost + apart(began[i], goal[i]));
    tilesOf(i, goal[i], [&](int t) { on(ran, t) = false; });
  }
}
inline unsigned trace(int i, int pose) {          // the same for all poses in which piece i covers the same tiles
  unsigned h = 0;
  tilesOf(i, pose, [&](int t) { const unsigned v = roll(t); h += v * (v >> 15); });
  return h;
}
// Finds out where each piece belongs. With one that is known already.
inline bool findSlots() {
  if (!frees) return false;                       // all that is in sight is pinned
  if (pieces == 1) return true;
  cheapest = 1 << 20;
  quarters = 4;
  do {                                            // and then with all 24 angles
    coverings = 80000 / quarters;
    wipe(ran);
    cover(0, 0);
  } while (cheapest == 1 << 20 && (quarters ^= 28) > 4);
  copy(goal, bestGoal);
  for (int i : upTo{frees}) if (trace(i, pose[i]) == trace(i, goal[i])) goal[i] = pose[i];  // it is at home, only another way round
  return cheapest < 1 << 20;
}
