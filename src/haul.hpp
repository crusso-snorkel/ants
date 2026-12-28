// Piano Movers: four ants, a few free pieces and pinned ones that are in the way. They meet like in Sokoban, and then all work out the same way for one piece after the
// other, the same places to stand and the same walks. A slide is counted by the paint, see pushCycle(). A turn moves no ant, so it happens in a turn
// that all four know, and the next one shows whether everything in sight is as it should be.
#pragma once
#include "pins.hpp"
#include "crew.hpp"

constexpr int SHOWN = 10, IDEAS = 16, HALF = 1 << 15, HAUL_BITS = 441;  // the most that anything but legs, poses and map can need, 32 of it for me.wrong
static int doubt,                                 // the pieces that a look is for. 0: that is for the fifth ant, which has to see one of them
    who,                                          // the piece that moves
    trapped;                                      // someone cannot get to the others any more

// Marks in news[], with bit k, what is in sight only if piece i is where it should be, and not a move k further.
inline void tells(int i, int k) {
  const int bit = 1 << k, p = pose[i];
  auto turn = [&](int t) { if (floorAt(t % S, t / S)) on(news, t) ^= bit; };
  tilesOf(i, p, turn);
  tilesOf(i, afterMove(p, k), turn);
  for (int j : upTo{pieces}) if (j != i) tilesOf(j, pose[j], [&](int t) { on(news, t) &= ~bit; });
  body = part[hand];
}
// ran gets the tiles where no ant may be when the piece at hand does m: all that something runs over, and those from which an ant that pushes would step to
// where another piece comes to lie, for it may turn in behind the first. False: it cannot do m.
inline bool runsOver(int m, bool stay) {
  int was[MOST_PIECES];
  copy(was, pose);
  clean(ran);
  const bool good = shove(hand, m, true);
  for (int i : upTo{m < TURN ? pieces : 0}) tilesOf(i, pose[i], [&](int t) { on(ran, clip(t - stepTo(m))) = true; });
  if (!stay) copy(pose, was);
  body = part[hand];
  return good;
}
inline bool solo() { return pieces == 1 && frees && !isPackCrew(); }
// Label the rooms after the move, starting at the edges of the piece. During
// replay and when setting off, scratch no longer holds the piece diagrams.
inline Field &rooms() { return *(Field *)&scratch; }
inline void labelRooms(int p, int m) {
  const int next = afterMove(p, m);
  layPiece(p, false); layPiece(next, true);
  wipe(rooms());
  tilesOf(0, next, [&](int t) {
    for (int d : upTo{4}) if (int q = t + stepTo(d); !on(solid, q) && !on(rooms(), q))
      for (int i : upTo{walkFrom(q)}) on(rooms(), order[i]) = q;
  });
  layPiece(next, false); layPiece(p, true);
}
inline bool sameRoom(const int *places, int n, int m) {
  for (int i : upTo{n}) if (on(rooms(), places[i] + stepTo(m)) != on(rooms(), places[0] + stepTo(m))) return false;
  return true;
}
// The best places for move m, into to[], and in me.fill which way they push. The last search says where the ants can go, and how far that is. Two for a turn, clear of all
// that it runs over. all: also the places for the other two, or for four that look. along: a slide may take other
// pieces with it, and none of them may run over an ant either. 2: ran has all that already.
inline int takePlaces(int pose, int m, bool all, int along) {
  int best = m == LOOK ? 0 : NONE_BEST, n, pick[4], spot[MOST_AREA];
  const bool slides = m < TURN, turns = !slides && m < LOOK;
  const bool check = all && along && solo() && m != LOOK;
  const int need = slides ? 4 : 2, at = pose / ANGLES;
  Mask &now = maskOf(pose);
  if (now.at[0] == 32767) return NONE_BEST;       // too large, see put()
  if (!along || m == LOOK) {
    Mask &over = pathOf(pose, m);           // first, for it may need ran, too
    wipe(ran);
    for (int i : upTo{turns ? over.n : 0}) on(ran, clip(at + over.at[i])) = true;
  } else if (along < 2 && !runsOver(m)) return NONE_BEST;
  for (int d : upTo{4}) {
    if (!turns && d != m) continue;
    n = 0;
    int low = 0, high_ = 0;                       // where it has its middle, if nobody knows on which of two tiles
    if (slides && (gentle || isPackCrew())) for (int i : upTo{now.n}) { const int l = leverOf(at, at + now.at[i], d); if (l < low) low = l; if (l > high_) high_ = l; }
    for (int i : upTo{now.n}) {
      const int q = at + now.at[i] - stepTo(d);
      // Not in a gap that the piece would run over.
      if (on(crateNow, q) || !on(seen, q) || on(ran, q) || (slides && on(crateNow, q - stepTo(d)))) continue;
      spot[n++] = q;
    }
    auto take = [&](auto &self, int left, int next, int lever, int cost) -> void {
      if (cost >= best) return;
      if (left) {
        for (int i = next; i < n; i++) { pick[left - 1] = spot[i]; self(self, left - 1, i + 1, lever + leverOf(at, spot[i], d), cost + on(dist, spot[i])); }
        return;
      }
      if (spinOf(lever, need, hand < frees) != spinFor(m)) return;
      if (check && !sameRoom(pick, need, m)) return;
      for (int f : upTo{fails}) { int same = 0; for (int i : upTo{need}) same += failed[f][i] == pick[i]; if (same == need) return; }
      // As far from the limit as can be, in case that the pivot is one tile off.
      const int off = lever < 0 ? -lever : lever;
      cost += slides ? 2 * off : off < 5 ? isPackCrew() ? 40 : 8 : 0;
      const bool risky = slides ? (gentle || isPackCrew()) && steps(2 * lever - 4 * (low + high_), 0) > 4 : off < 5;  // it would do something else if the middle is on the other tile
      if (risky && gentle) return;
      if (risky && slides) cost += 60;
      if (cost < best) { best = cost; me.fill = d; for (int i : upTo{need}) to[i] = pick[i]; }
    };
    take(take, need, 0, 0, 0);
  }
  if (!all || best == NONE_BEST || slides) return best;
  // The rest: near, out of the way, and if neither pusher sees a tile that changes, then the third one does.
  wipe(news);                                     // when they look: all that tells where the pieces are, else only what is new
  for (int i : upTo{turns ? 0 : frees}) if (doubt >> i & 1) for (int k : upTo{6}) tells(i, k);
  if (turns) tells(hand, m); else if (!doubt) on(news, lodge) = 1;
  auto sees = [&](int q, bool erase) {
    int all = 0;
    for (int i : upTo{25}) { auto &t = news[q / S - 2 + i / 5][q % S - 2 + i % 5]; all += !!t; if (erase) t = 0; }
    return all;
  };
  bool any = false;
  each([&](int x, int y) { any |= news[y][x]; });
  bool look = !turns || (any && !(sees(to[0], false) + sees(to[1], false)));
  for (int i = turns ? 2 : 0; i < 4; i++) {
    int most = -NONE_BEST;
    each([&](int x, int y) {
      const int q = y * S + x;
      if (!seen[y][x] || ran[y][x]) return;
      if (check && rooms()[y][x] != on(rooms(), to[0])) return;
      for (int j : upTo{i}) if (to[j] == q) return;
      for (int f : upTo{turns ? 0 : fails}) if (failed[f][f & 3] == q) return;
      if (const int v = (look ? 32 * sees(q, false) : 0) - dist[y][x]; v > most) { most = v; to[i] = q; }
    });
    if (most == -NONE_BEST) return NONE_BEST;
    if (look && !sees(to[i], true) && turns) return NONE_BEST;  // nobody would know whether it has turned
    look = !turns;
  }
  return best;
}
// The walk of all four from from[] to to[], past the piece that is laid down.
inline bool rehearseWalk() {
  int a[4][2] = {}, b[4][2] = {};
  for (int i : upTo{4}) { a[i][0] = from[i]; b[i][0] = to[i]; }  // whole tiles in place of x
  return rehearse(nobody, 0, 0, a, b, true);  // the piece is on solid already
}
inline bool getReady(int pose, int m) {
  bool good = false;
  if (solo() && m != LOOK) labelRooms(pose, m);
  for (fails = 0; !good && fails < 8; fails++) {  // if they cannot walk to the best places, then to others
    walkFrom(from[0]);
    trapped = false;
    for (int q : from) { trapped |= !on(seen, q); on(dist, q) = 0; }  // who is there already need not walk
    if (trapped || takePlaces(pose, m, true, true) == NONE_BEST) break;
    good = rehearseWalk();
    copy(failed[fails], to);
  }
  fails = 0;
  if (!good && m == LOOK && doubt) { copy(to, from); good = rehearseWalk(); }  // a piece at home may keep them apart: then from where they are
  return good;
}

// ---- One piece after the other ----
// Sets piece c down with its gates, those of the set with and all pinned ones for the next search; see seek(). Three gates or more are too many to turn at once.
inline void setLoose(int c, int with = ~0, int turning = 0) {
  setDown(c, (with | ~0u << frees) & ~turning);
  layPiece(pose[c], false);
}
// Goes on through chain[] from here, for n moves. ran gets all tiles that they run over; or, only: of the turns of gates just where those are when a free
// piece moves. False: some move does not work.
inline bool goThrough(int n, int with, bool only = false) {
  bool good = true;
  wipe(ran);
  for (int k : upTo{n}) {
    const int c = chain[k] >> 3;
    good &= shove(c, chain[k] & 7, !only || c < frees, with);
    if (only && c < frees) for (int i = frees; i < pieces; i++) tilesOf(i, pose[i], [](int t) { on(ran, t) = true; });
  }
  return good;
}
inline void solidHinges() { for (int i = frees; i < pieces; i++) on(solid, pose[i] / ANGLES) = true; }  // where a gate hangs nobody gets through, open or not
static int struck;                                // the pinned pieces, as bits, that were in the way of the last piece in gatesFor()
// All poses in which piece c covers its goal: a square looks the same from four sides.

inline int wayHome(int c, int crew, int with = ~0);
// The gates that may matter to piece c: all if there are only a few, or else those that would be in its way if it took the shortest.
// ran keeps that way. False: too many.
inline bool gatesFor(int c, int crew, int with) {
  ends = 0; for (int i : upTo{36}) if (int p = (goal[c] / ANGLES + i / 12 * S + i / 4 % 3 - S - 1) * ANGLES + (goal[c] + i % 4 * 6) % ANGLES; trace(c, p) == trace(c, goal[c])) endPose[ends++] = p;
  gates = crowd = 0;
  const int pins = (1 << pieces) - (1 << frees);
  for (int i = frees; i < pieces && gates < MOST_GATES; i++) if (!(crowd >> i & 1)) addGate(i);
  int all = crowd;
  for (int i = frees; i < pieces; i++) if (!(crowd >> i & 1)) all = 0;
  if (all == pins) return true;
  gates = crowd = 0;
  setLoose(c, with, pins);
  solidHinges();
  const int n = findWay(pose[c], crew);
  int was[MOST_PIECES];
  copy(was, pose);
  bool good = goThrough(n, 1 << c) && n >= 0;
  copy(pose, was);
  struck = 0;
  for (int i = frees; i < pieces; i++) {
    tilesOf(i, pose[i], [&](int t) { struck |= on(ran, t) << i; });
    if (!((struck & ~crowd) >> i & 1)) continue;
    if (gates < MOST_GATES) addGate(i); else good = false;
  }
  return good;
}
// The cheapest moves of piece c to its own goal. The others of the set with are in the way, the rest is not there. Pinned ones always are.
inline int wayHome(int c, int crew, int with) {
  if (pieces < 2 || !gatesFor(c, crew, with)) gates = crowd = 0;  // too many: then there may be a way round, with all of them as they are
  setLoose(c, with, crowd);
  const int was = haste;
  if (gates > 1 && was < 2) haste = 2;            // too many states to look at all of them
  const int n = findWay(pose[c], crew);
  haste = was;
  return n;
}
// Could it get home if it were alone, but for those in the set home?
inline bool freed(int c, int crew, int home = 0) {
  const int was = haste;
  haste = 4;
  const bool good = wayHome(c, crew, home | 1 << c) >= 0;
  haste = was;
  return good;
}
// Could all others but piece q get home one by one if they were alone, but for those that are there already? Those are in home.
static int home;
inline bool othersFree(int q, int crew) {
  bool good = true;
  home = 0;
  for (int j : upTo{frees}) home |= (pose[j] == goal[j]) << j;
  for (int j : upTo{frees}) good &= (j == q || home >> j & 1 || freed(j, crew, home));
  return good;
}
// The next piece that can go home, and leaves room for all that come later; if there is none, then one that may shut another out, and in the
// end one that could not even slide out again. After a
// reset another one comes first. Its moves are in chain[].
// strict: only one that leaves room.
inline int bringHome(int crew, bool strict = false) {
  for (int i : upTo{pieces > 1 ? (strict ? 1 : 3) * frees : 1}) {
    who = (i + me.epoch) % frees;
    if (pieces > 1) {
      if (pose[who] == goal[who] || (i < 2 * frees && !leavesRoom(who))) continue;
      const int was = pose[who];
      pose[who] = goal[who];
      const bool good = i >= frees || othersFree(who, crew);
      pose[who] = was;
      if (!good) continue;
    }
    if (const int n = wayHome(who, crew); n >= 0) return n;
  }
  return -1;
}
// Ants cannot push piece b out of where it is, or not at all. Another one can: it goes to where it touches b, and then on, as few tiles as
// it takes to set b free, or to bring it home. From there on the pieces must be able to go home one by one, b too.
// more: or it may take another push from there, round one corner, to bring it home. 0: there is no need to.
static int pushes;                                 // so many of its last moves push the other piece
inline int pushOut(int b, int crew, bool more = false) {
  int start[MOST_PIECES], free[4], blocked = 0;
  gates = 0;
  copy(start, pose);
  if (freed(b, crew)) return 0;
  for (int d : upTo{4}) free[d] = start[b];
  for (int k = 1; k < MOST_WIDE && blocked < 15; k++) for (int d : upTo{4}) {
    copy(pose, start);
    setDown(b);
    pose[b] = free[d];
    if (blocked >> d & 1 || !canMove(pose[b], d, fixed)) { blocked |= 1 << d; continue; }
    const int there = free[d] = pose[b] = afterMove(pose[b], d);
    const int t = there / ANGLES, g = goal[b] / ANGLES;
    if (more ? there % ANGLES != goal[b] % ANGLES || (t % S != g % S && t / S != g / S) : there != goal[b] && !freed(b, crew)) continue;
    int best = NONE_BEST, last = 0, helper = 0;
    haste = 2;
    for (int a : upTo{frees}) {
      if (a == b) continue;
      int list[MOST_ENDS], n = 0;
      copy(pose, start);
      setLoose(a);
      for (int i : upTo{4 * S * S}) {
        const int p = i / 4 * ANGLES + i % 4 * 6, x = i / 4 % S - start[b] / ANGLES % S, y = i / 4 / S - start[b] / ANGLES / S;
        if (n == MOST_ENDS || steps(x, y) > MOST_WIDE || !canMove(p, LOOK, fixed) || canMove(p, d, fixed)) continue;
        copy(pose, start);
        pose[a] = p;
        bool good = true;
        for (int j : upTo{bans}) good &= (unsigned)banned[j] >> 3 != edgeOf(a, d, 0) >> 3;
        for (int j = 0; good && j < k; j++) good = shove(a, d);
        for (int j : upTo{pieces}) good &= (j == a || pose[j] == (j == b ? there : start[j]));
        body = part[a];
        if (!good) continue;
        layPiece(p, true);
        walkFrom(crew);
        copy(pose, start);
        pose[a] = p;
        if (takePlaces(p, d, false, true) < NONE_BEST) list[n++] = p;
        layPiece(p, false);
      }
      while (n) {
        copy(pose, start);
        setLoose(a);
        ends = n;
        copy(endPose, list);
        if (findWay(pose[a], crew) < 0 || wayCost >= best) break;
        const int cost = wayCost, end = wayEnd;
        pose[a] = end;
        setDown(a);
        walkFrom(wayCrew);
        bool good = takePlaces(end, d, false, true) < NONE_BEST;
        int at = to[0] + k * stepTo(d);
        for (int j = 0; good && j < k; j++) good = shove(a, d);
        haste = 4;
        if (more) good &= pushOut(b, at) >= 0;
        else while (good && pose[b] != goal[b]) {
          good = bringHome(at) >= 0;
          pose[who] = goal[who]; at = wayCrew;
        }
        haste = 2;
        if (good) { best = cost; last = end; helper = a; break; }
        for (int j : upTo{n}) if (list[j] == end) { list[j] = list[--n]; break; }
      }
    }
    if (best == NONE_BEST) continue;
    copy(pose, start);
    who = helper;
    setLoose(who);
    ends = 1; endPose[0] = last;
    int n = findWay(pose[who], crew);
    if (n < 0 || n + k > MOST_CHAIN) break;
    pushes = k;
    for (int j = 0; j < k; j++) chain[n++] = who * 8 + d;
    return n;
  }
  copy(pose, start);
  return -1;
}
// No piece can go home without shutting another one out, or one is in the way: piece q makes room for piece c. It goes to the nearest pose that is
// off all that c runs over, gates too, and from which it can still get home when c is there. Good for that are the poses that it can get to from its goal
// then, the nearest ones if there are too many, and only a search from there tells for sure.
constexpr int PARKS = 1 << 15;                    // so many states at most
inline int park(int crew) {
  int start[MOST_PIECES];
  copy(start, pose);
  auto loose = [&](int q, int crew, int with) { const bool good = gatesFor(q, crew, with); setLoose(q, with, crowd); ends = 0; return good; };
  for (int i : upTo{2 * frees * frees}) {         // first where no gate would touch it either, and then where it may be up to it to turn them first
    const int c = (i / frees + me.epoch) % frees, q = i % frees;
    copy(pose, start);
    if (c == q || pose[c] == goal[c] || (pose[q] == goal[q] && !(me.epoch & 1))) continue;  // every other time one that is at home may be in the way, too
    int n = wayHome(c, crew, ~(1 << q)), tries = 0, out[8];
    const int there = wayCrew;
    if (n < 0 || !goThrough(n, ~(1 << q), i >= frees * frees)) continue;
    copy(keepOff(), ran);
    const bool good = othersFree(q, there);
    pose[q] = goal[q];
    if (!good || !loose(q, there, home)) continue;
    const int rest = budget > PARKS ? budget - PARKS : 0;
    budget -= rest;
    seek(goal[q], there, [](const Step &) { return false; });
    budget += rest;
    __builtin_memset(&roomy(0), nodes < 2 ? 255 : 0, POSES / 8);  // nobody can push it out of a pocket: then any pose may do
    for (int k = 1; k <= nodes; k++) roomy(node[k].pose) |= 1 << node[k].pose % 8;
    while (tries < 8) {
      copy(pose, start);
      if (!loose(q, crew, ~0)) break;
      n = seek(pose[q], crew, [&](const Step &s) {
        bool good = roomy(s.pose) >> s.pose % 8 & 1;
        for (int k : upTo{tries}) good &= out[k] != s.pose;
        for (int k : upTo{good * maskOf(s.pose).n}) good &= !on(keepOff(), clip(s.pose / ANGLES + maskOf(s.pose).at[k]));
        return good;
      });
      if (n < 1) break;
      copy(kept, chain);
      pose[q] = out[tries++] = wayEnd;
      for (int k : upTo{gates}) setGate(gate[k], k ? wayState / ANGLES : wayState % ANGLES);
      if (const int m = wayHome(c, wayCrew); m < 0 || !goThrough(m, ~0) || !freed(q, wayCrew, home | 1 << c)) continue;
      copy(chain, kept); copy(pose, start);
      return n;
    }
  }
  copy(pose, start);
  return -1;
}
// Pieces that must get past each other: all moves until all are at home. First they only turn towards their goals, and then any way. Half of the patience is for whatever comes after it.
inline int bothHome(int crew) {
  int n = -1;
  if (survey()) for (int tier : {3, 7}) if (n < 0) {
    const int half = budget / 2;
    budget -= half;
    n = seekGroup(crew, ALL, tier);
    budget += half;
  }
  unlist();
  return n;
}
// Can the ants get to where something is not known yet?
inline bool frontier() {
  bool any = false;
  each([&](int x, int y) { any = any || (seen[y][x] && edge(grid, x, y)); });
  return any;
}
// Turns one gate until done() while all free pieces stay: the cheapest of those in the set some.
template <class Done> int turnGate(int crew, int some, Done done) {
  int best = NONE_BEST, moves = -1;
  for (int i = frees; i < pieces; i++) {
    gates = crowd = ends = 0;
    if (!(some >> i & 1) || !addGate(i)) continue;
    setDown(0, ~crowd);
    if (crowd & 1) layPiece(pose[0], false);
    if (const int n = seek(pose[0], crew, done, true); n > 0 && wayCost < best) { best = wayCost; moves = n; copy(kept, chain); }
  }
  if (moves > 0) copy(chain, kept);
  return moves;
}
// Too many gates on the way of a piece: one of them off it.

// The ants know all that they can walk to, and it is not enough: the turns of a gate that let them on.
inline int openUp(int crew) {
  int some = 0;
  for (int i : upTo{frees}) if (pose[i] != began[i]) return -1;  // the map can only keep the turns of gates
  for (int i = frees; i < pieces; i++) some |= !!bar[i].w << i;  // and only those of bars
  const int n = turnGate(crew, some, [&](const Step &) { return on(seen, crew) && frontier(); });  // and nobody is shut out
  if (n > 0) return n;
  // It takes more than one: the first that shuts them in on the shortest way there, until they can get past it.
  setDown(0);
  walkFrom(crew);
  copy(keepOff(), seen);
  setDown(0, (1 << frees) - 1);
  if (!frees) layPiece(pose[0], false);
  solidHinges();
  walkFrom(crew);
  int at = 0, first = -1, past = 0;
  each([&](int x, int y) { if (seen[y][x] && edge(grid, x, y) && (!at || dist[y][x] < on(dist, at))) at = y * S + x; });
  for (int next = at, last = at; next && !on(keepOff(), next); last = at) {
    at = next; next = 0;
    for (int i = frees; i < pieces; i++) tilesOf(i, pose[i], [&](int t) { if (t == at) { if (first != i) past = last; first = i; } });
    for (int d : upTo{4}) if (const int q = at + stepTo(d); on(seen, q) && on(dist, q) < on(dist, at)) next = q;
  }
  return first < 0 ? -1 : turnGate(crew, some & 1 << first, [&](const Step &) { return on(seen, crew) && on(seen, past); });
}
static bool prelude;                              // first a crew takes the piece away from here, for someone may be shut in by it, and gets out when it has gone
// What to do next: how many moves in chain[], or -1. First those that could not get home if they were alone.
inline int nextMoves(int crew) {
  const bool pins = pieces > frees;
  int away = 0, n = -1;
  for (int i : upTo{frees}) away += !covered(i);
  who = 0;
  if (isPackCrew() && pieces > 1) {               // the first pushes the second
    int d = 0;
    const int x = goal[0] / ANGLES % S - pose[0] / ANGLES % S, y = goal[0] / ANGLES / S - pose[0] / ANGLES / S;
    while (d < 3 && (DX[d] * x > 0 || DY[d] * y > 0) == 0) d++;
    n = steps(x, y);
    for (int i : upTo{n}) chain[i] = d;
    return n;
  }
  if (isPackCrew() && prelude) {
    const int p = pose[0] / ANGLES;
    setDown(0); layPiece(pose[0], false); ends = 0;
    return seek(pose[0], crew, [&](const Step &n) { const int q = n.pose / ANGLES; return steps(q % S - p % S, q / S - p / S) > 7; });
  }
  if (pieces < 2) return bringHome(crew);
  if (!away) return 0;
  if (pins && small) return pushHome(crew);
  auto help = [&] {
    for (int i : upTo{frees}) if (n < 1 && pose[i] != goal[i]) { n = pushOut(i, crew); if (n < 0) n = pushOut(i, crew, true); }
    haste = 1;                                    // 0 moves: nobody needs any
  };
  if (!pins) help();
  if (n < 1) n = bringHome(crew, true);
  const bool last = away == 2 && !(me.epoch & 1);  // for the last two that looks at all there is; a place to park may be a dead end
  if (n < 0 && last) n = bothHome(crew);
  if (n < 0) n = park(crew);
  if (n < 0) n = [&]{
  for (int c : upTo{frees}) if (pose[c] != goal[c]) {
    if (gatesFor(c, crew, ~0)) continue;
    copy(keepOff(), ran);
    if (const int n = turnGate(crew, struck, [](const Step &s) {
      bool good = true;
      inList(lists[0][s.state][0], [&](int t) { good &= !on(keepOff(), t); });
      return good;
    }); n > 0) return n;
  }
  return -1;
}();
  if (n < 0 && !last) n = small ? pushHome(crew) : bothHome(crew);
  if (n < 0) n = bringHome(crew);
  if (n < 0 && pins) help();
  return n ? n : -1;
}
// Is there anything about piece i that somebody could see, but none of the four at to[] does?

// ---- Large packings: what a crew does with the map for its trip ----
// The tiles with these marks as piece i, in one of the four ideas of its middle; false: there are none.
inline bool drawPart(int i, int mask, int want, int idea) {
  int n = 0;
  Rect r{};
  each([&](int x, int y) { if ((grid[y][x] & mask) == want) { r.add(x, y); order[n++] = y * S + x; } });
  if (!n || r.w > MOST_WIDE || r.h > MOST_WIDE) return false;
  pose[i] = began[i] = goal[i] = draw(r, n, idea);
  part[i] = body;
  return true;
}
// All poses in which the piece at hand covers just the tiles with GOAL.
inline void aim() {
  int n = 0, first = 0;
  each([&](int x, int y) { if (grid[y][x] & GOAL && !n++) first = y * S + x; });
  ends = 0;
  for (int a : upTo{4}) {
    Mask &m = maskOf(a * 6);
    const int at = first - m.at[0];
    int same = 0;
    for (int j : upTo{m.n}) same += !!(on(grid, clip(at + m.at[j])) & GOAL);
    if (n == m.n && same == n) endPose[ends++] = at * ANGLES + a * 6;
  }
}
// What can be true of the piece is a number: its idea + 4 * how many turns it has made more or less than they think. me.wrong has a bit for each that is out.
constexpr int GUESSES = 24, FED_UP = 9;
constexpr int ASTRAY[6] = {0, 1, 23, 2, 22, 21};
inline int movedTo(int from, int moved, int more = 0) { return ((from / ANGLES % S + moved + 128 & 255) + (from / ANGLES / S + (moved >> 8) + 128 & 255) * S) * ANGLES + (from + (moved >> 16) + more) % ANGLES; }
// With a second piece, in front of the first, both only slide.
inline bool loadPack(int guess) {
  pieces = frees = 1; small = 0; kindOf[0] = 0; kindOf[1] = 1; hand = 0;
  if (!drawPart(0, CRATE | PIN, CRATE, guess + soko.first & 3)) return false;
  if (drawPart(1, CRATE | PIN, CRATE | PIN, 0)) {
    int by_ = 0;
    pieces = frees = 2;
    for (int i : upTo{S * S}) if (on(grid, i) & GOAL && by_ >= 0) by_ = -i;
    for (int i = S * S; i--;) if ((on(grid, i) & (CRATE | PIN)) == (CRATE | PIN)) order[0] = i;
    for (int i : upTo{2}) goal[i] += (-by_ - order[0]) * ANGLES;
  } else {
    body = part[0]; clearMasks(); aim();
    if (!ends) return false;
    goal[0] = endPose[0];
  }
  for (int i : upTo{pieces}) pose[i] = movedTo(began[i], soko.moved, ASTRAY[guess / 4]);
  if (pieces < 2 && soko.strikes >= FED_UP) {     // it only has to lie straight, for the host cannot tell others of anything else
    const int p = pose[0], a = p % ANGLES, x0 = p / ANGLES % S, y0 = p / ANGLES / S;
    if (a % 6 && soko.strikes % 2) for (int y = y0 - 14; y <= y0 + 14; y++) for (int x = x0 - 14; x <= x0 + 14; x++) if (inside(x, y) && !grid[y][x]) {  // and there may be more room than the map shows, so every other time they just try
      grid[y][x] = FLOOR | HIDDEN;
    }
    ends = 2; endPose[0] = goal[0] = p - a + a / 6 * 6; endPose[1] = p - a + (a / 6 + 1) * 6 % ANGLES;
  }
  return true;
}
inline bool fits();
inline int guess() { return me.wrong == (1 << GUESSES) - 1 ? 0 : __builtin_ctz(~me.wrong); }
// A pivot is known only if every remaining angle agrees on it.
inline int pivots() {
  int mask = 0;
  for (int i : upTo{GUESSES}) if (!(me.wrong >> i & 1)) mask |= 1 << (i & 3);
  return mask;
}
// Takes out all guesses that do not go with what is in sight. False: none does.
inline bool sift() {
  for (int again = 2; again--; me.wrong = 0) {    // then without what they took to be true before
    for (int i : upTo{GUESSES}) if (!(me.wrong >> i & 1)) { who = 0; if (!loadPack(i) || !fits()) me.wrong |= 1 << i; }
    if (me.wrong != (1 << GUESSES) - 1) return true;
  }
  me.noticed = 1;                                 // something else is not as it should be, and it may go away. Whoever has another version knows better
  return false;
}
// Not as planned: they meet again where the piece is now, and find out together what is true.
inline void noteMoved() {
  const int p = pose[0], b = began[0];
  soko.moved = (p / ANGLES % S - b / ANGLES % S + 128 & 255) | (p / ANGLES / S - b / ANGLES / S + 128 & 255) << 8 | (p % ANGLES + ANGLES - b % ANGLES) % ANGLES << 16;
}
inline Action failPack(bool stalled = false) {
  noteMoved();
  int spins = 0, places[4];
  copy(places, to);
  if (stalled && pieces < 2) for (int i : upTo{4}) if (!(me.wrong >> i & 1)) {  // in which of the ideas would the piece turn from there, and has no room to?
    int lever = 0;
    loadPack(i);
    for (int q : places) lever += leverOf(pose[0] / ANGLES, q, soko.stand[me.leg] & 3);
    if (spinOf(lever, 4)) spins |= 1 << i;
  }
  // Keep support for every pivot at every angle until the crew has looked again.
  me.wrong = (15 ^ (spins ?: pivots() ?: 15)) * 0x111111;
  if (const int m = soko.stand[me.leg] & 7; soko.strikes & 1 && (m == TURN || m == BACK)) me.wrong |= m == TURN ? 0x110100 : 0x1010;  // a second refused turn is evidence against this pivot
  soko.job = MEET; soko.crates = soko.plans = 0; soko.strikes += soko.strikes < 15;
  soko.since = me.last = me.noticed = me.T;
  sift();
  return wait();
}
// Report the corner and quarter turns. Only a unique pivot earns a vote at the depot.
inline void tell() {
  if (!openMap()) { me.why = NO_ROUTE; return; }
  readMap();
  if (!loadPack(guess())) { me.why = NO_ROUTE; return; }
  Rect r{};
  const int p = pose[0], a = p % ANGLES;
  if (a % 6) { me.why = NO_ROUTE; return; }  // the host can only reconstruct quarter turns
  tilesOf(0, p, [&](int t) { r.add(t % S, t / S); });
  const int turns = (soko.moved >> 16) + ASTRAY[guess() / 4];
  soko.contact |= (15 ^ (pivots() * 17 >> (4 - soko.first) & 15)) << 4;
  me.wrong = (pieces < 2 && (__builtin_popcount(pivots()) == 1)) << 25 | (guess() + soko.first & 3) << 23 | 1 << 22 | (turns / 6 & 3) << 20 | (r.y + baseY) << 10 | r.x + baseX;
}
// They give up.
inline Action leaveIt() { soko.job = REST; me.last = me.T; return wait(); }

// beginHaul may choose another pivot after planning. Reserve the full wrong mask
// for every packing plan. In the packing format the eight contact bits
// use four spare bits from wrong and the four bits otherwise used by how.
constexpr int HAUL_EXTRA = 21 + 4 + 2 + 15;
inline int haulRoom() {
  const int pack = isPackCrew();
  return (CAPACITY - HAUL_BITS - HAUL_EXTRA * pack + 31 * (!pack && !me.wrong) - 20 * frees - 5 * (pieces - frees) - 8 * me.size) / moveBits(pieces);
}
// Plans for the pieces as they are now, with the ants at from[], which stays. All four get the same legs. What does not fit is planned later. A leg
// is a move and how many times. A look: 1 at all pieces, or 2 + the one that the looks before it say too little about.
inline bool planHaul() {
  int start[4], was[MOST_PIECES];
  const int before = who;
  copy(start, from);
  copy(was, pose);
  const bool pack = isPackCrew(), known = pack || findSlots();
  const int pins = pieces - frees;
  if ((!known && !pins) || soko.plans++ > 30) return false;  // or they go round in circles
  dive = 0;
  budget = 3 << 20 >> me.epoch / (small ? 8 : 2);               // a board that cannot be solved must not use up the time of all the others
  for (bans = 0; bans < 64;) {
    int steps = known ? nextMoves(from[0]) : -1;
    if (steps < 0 && pins) steps = openUp(from[0]);
    const int fit = haulRoom();
    me.legs = me.leg = me.pushed = 0;
    if (steps < 0) break;
    if (!steps) chain[steps++] = LOOK;            // at piece 0, that is, at all
    int left = (1 << frees) - 1;
    doubt = left;
    for (int k = 0, last = 0; k < steps; k++) {
      const int m = chain[k] & 7;
      who = chain[k] >> 3;
      int &p = pose[who];
      setDown(who);
      bool same = k && chain[k] == chain[k - 1] && m != LOOK && soko.len[me.legs - 1] < 63;
      if (same && m < TURN) { same = runsOver(m); for (int q : from) same = same && !on(ran, q); }  // or they have to stand elsewhere for the rest
      if (same && m < TURN && solo()) { labelRooms(p, m); same = sameRoom(from, 4, m); }
      if (!same) {
        if (me.legs >= fit || me.legs == MOST_LEGS) break;
        soko.stand[me.legs] = chain[k]; soko.len[me.legs++] = 0;
      }
      unsigned char &n = soko.len[me.legs - 1];
      const int key = edgeOf(who, m, k ? chain[k - 1] : +LOOK);
      const bool ready = (m < TURN && n) || getReady(p, m);  // on a slide they stay as they are
      if (m == LOOK && (ready || k)) {            // a second look is worth a try, but not a must
        if (ready) for (int i : upTo{frees}) if (left >> i & 1) { int a = 0, td = 0; wipe(news); for (int k : upTo{6}) tells(i, k); each([&](int x, int y) { a |= news[y][x]; for (int q : to) if (by(x, y, q % S, q / S, 2)) td |= news[y][x]; }); if (a == td) left ^= 1 << i; }
        if (k) left &= ~doubt;
        if (ready) { n = !doubt ? SHOWN : k ? 2 + __builtin_ctz(doubt) : 1; copy(from, to); } else me.legs--;
        if (left || (doubt && me.roster == FIVE)) chain[steps++] = chain[k];
        doubt = left & -left;
        continue;
      }
      // Keep the rehearsed prefix and search from here, with the same budget and bans.
      // The new search starts with LOOK as its predecessor. Only send them down a viable route.
      if (!ready && solo() && me.legs > !n && bans < 62) {
        if (k) banned[bans++] = key;
        banned[bans++] = edgeOf(who, m, LOOK);
        steps = nextMoves(from[0]);
        if (steps > 0) { me.legs -= !n; k = -1; continue; }
        me.legs = 0;
        break;
      }
      if (!ready && small && pins) {              // all goes well up to here, and that took long to find out. The move before the one that shuts someone in is the last one
        me.legs -= !n;
        if (trapped && me.legs && !--soko.len[me.legs - 1]) me.legs--;
        if (me.legs) break;
      }
      if (!ready || !shove(who, m)) { banned[bans++] = trapped && k ? last : key; me.legs = 0; break; }
      last = key;
      n++;
      for (int i : upTo{4}) from[i] = to[i] += stepTo(m);
    }
    copy(from, start);
    copy(pose, was);
    if (me.legs) return true;
    if (fit < 1 || (chain[0] & 7) == LOOK) break;
  }
  who = before;
  return false;
}
// Sets the ants off to the places for the leg at hand. They are kept as seen from the pivot, so they go with the piece.
inline int moveOf(int leg) { return soko.stand[leg] & 7; }
inline bool setOff(int when) {
  who = soko.stand[me.leg] >> 3;
  const int at = pose[who] / ANGLES, len = soko.len[me.leg];
  doubt = moveOf(me.leg) < LOOK || len < 2 ? ~0 : len == SHOWN ? 0 : 1 << (len - 2);
  setDown(who);
  if (!getReady(pose[who], moveOf(me.leg))) return false;
  for (int i : upTo{4}) { soko.place[i] = from[i] - at + HALF; soko.place[4 + i] = to[i] - at + HALF; }
  me.cx = at % S; me.cy = at / S;
  me.begun = when; me.last = when + dance.length;
  return true;
}
// Notes where the pieces are now.
inline Action noted(Action out) {
  for (int i : upTo{pieces}) soko.at[i] = i < frees ? pose[i] - (me.box.y * S + me.box.x) * ANGLES : pose[i] % ANGLES;
  soko.crates = pieces; soko.pins = pieces - frees;
  return out;
}

// All pieces and their goals in sight, or a gate that leads on, and nothing that is out of reach for us? 2: yes, and there is no pinned one.
inline int isPiece() {
  budget = MOST_OPENED; bans = 0;
  for (int i : upTo{6}) if (findPieces(i) && (findSlots() || (pieces > frees && openUp(me.y * S + me.x) > 0))) return 1 + (pieces == frees);
  return 0;
}
// All four see each other, and have the same map. False: nothing to be done with this board.
inline bool beginHaul() {
  const bool pack = isPackCrew();
  int ids[4] = {me.id}, n = 1, crew = me.roster & FIVE;
  if (pack) {
    for (int i : upTo{nears}) if (near[i].s.phase == SOKO && near[i].s.frame == me.frame && near[i].s.hash == me.hash && n < 4) ids[n++] = near[i].s.id;
    if (n != 4) return false;
  } else {
    if (crew == FIVE) {
      reach(me.x, me.y, freeFloor);
      crew = 1 << me.id;
      for (int i : upTo{nears}) if (near[i].s.id < IDS) crew |= on(seen, (me.y + near[i].v) * S + me.x + near[i].u) << near[i].s.id;
    }
    if (count(crew) != 4 || me.id > 4) return false;
  }
  auto slotOf = [&](int id) { if (!pack) return count(crew & ((1 << id) - 1)); int s = 0; for (int i : upTo{4}) s += ids[i] < id; return s; };
  for (int i : upTo{nears}) if (const int id = near[i].s.id; pack ? near[i].s.phase == SOKO && near[i].s.frame == me.frame && near[i].s.hash == me.hash : id < 5 && crew >> id & 1)
    from[slotOf(id)] = (me.y + near[i].v) * S + me.x + near[i].u;
  from[me.slot = slotOf(me.id)] = me.y * S + me.x;
  if (!pack) me.noticed = 0;
  vague = pack && __builtin_popcount(pivots()) > 1;
  const int twice = pack && !vague && (soko.strikes & 3) == 2 ? GUESSES : 0;
  for (int j : upTo{twice + (pack ? GUESSES : IDEAS)}) {
    const int i = j >= twice ? j - twice : j, idea = pack ? i : (i + me.epoch) % IDEAS;
    prelude = j < twice;
    if (pack ? me.wrong >> i & 1 || !loadPack(i) : !findPieces(idea)) continue;
    if (!pack) {
      if (pieces > 1 || !frees) { if (i) break; }
      else if (me.wrong >> idea & 1) continue;
      if (small && me.slot) { soko.crates = 1; return true; }
    }
    if (!planHaul()) continue;
    if (pack) {                                   // they take it that it has moved like that, and all that is open then is the idea
      // Rotate the four pivot bits so the planned pivot comes first. A failed
      // search for a different pivot is no evidence against that pivot.
      const int possible = pivots() * 17 >> (i & 3) & 15;
      soko.first = soko.first + i & 3;
      me.wrong = (15 ^ possible) * 0x111111;
      if (i > 3) { soko.moved += ASTRAY[i / 4] << 16; if (soko.moved >> 16 >= ANGLES) soko.moved -= ANGLES << 16; }
    }
    me.trail = 1; soko.how = pack ? 0 : idea; soko.job = PUSHING; noted(wait());
    return setOff(me.T + 1);
  }
  if (pack || !(me.wrong & ~LEFTIES)) return false;
  me.wrong &= LEFTIES;
  return beginHaul();
}
// Is everything in sight as it should be?
inline bool fits() {
  setDown(who);
  wipe(crateNow);
  for (int i : upTo{pieces}) tilesOf(i, pose[i], [](int t) { on(crateNow, t) = true; });
  // Behind a gate that opens there may be more pieces, and nobody has them on the map yet.
  for (int i : upTo{pieces > frees || isPackCrew() ? 25 : 0}) if (const int x = me.x - 2 + i % 5, y = me.y - 2 + i / 5; !floorAt(x, y) && (isPackCrew() ? view[i / 5][i % 5] == Object::BlockA : crateAt(x, y))) crateNow[y][x] = true;
  body = part[who];
  unsigned char was[25];                          // where loadPack() has only guessed that there is floor, there may be anything
  for (int i : upTo{25}) {
    auto &t = grid[me.y - 2 + i / 5][me.x - 2 + i % 5];
    was[i] = t;
    if (isPackCrew() && t & HIDDEN && view[i / 5][i % 5] != Object::Empty) { t = WALL; crateNow[me.y - 2 + i / 5][me.x - 2 + i % 5] |= view[i / 5][i % 5] == Object::BlockA; }
  }
  const bool good = asExpected();
  for (int i : upTo{25}) grid[me.y - 2 + i / 5][me.x - 2 + i % 5] = was[i];
  wipe(crateNow);
  layPiece(pose[who], true);
  return good;
}
// Something is not as planned: a reset, and then another idea. Those that do not go with what is in sight are out, too, if there is one
// that does. After a turn a piece may also be as it was before. Whoever notices last may count on moves that never were, so the word of the first one holds; see meet().
// stalled: they stand and push, and nothing moves. Then the piece would turn, for its middle is not where they think, and has no room to.
// Writes the hinge of gate i into the map as the ants keep it, and those of all gates that have been turned. sure: someone has seen that it is not the other one.
inline bool keepHinge(int i, int end, bool sure) {
  readMap();
  if (sure) prove(bar[i], end); else on(grid, endTile(bar[i], end, 0)) |= NOW;
  soko.pins = 0;
  for (int j = frees; j < pieces; j++) if (bar[j].w) {
    if (pose[j] != began[j]) on(grid, pose[j] / ANGLES) |= NOW;
    if (knownEnd(bar[j]) >= 0) soko.at[soko.pins++] = pose[j] % ANGLES;
  }
  return keepMap();
}
// Which end does piece i turn about?
inline int endOf(int i) { return pose[i] / ANGLES != endTile(bar[i], 0, 0); }
inline Action failHaul(bool stalled = false) {
  if (isPackCrew()) return failPack(stalled && !me.pushed);
  int was[MOST_PIECES], right = 0;
  copy(was, pose);
  if (pieces > frees && !fits()) {                // the bars may be of the other kind, see hinged()
    int old[MOST_PIECES];
    copy(old, began);
    for (bool good : {true, false}) {
      me.wrong ^= LEFTIES;
      findPieces(soko.how);
      for (int i : upTo{pieces}) pose[i] = i < frees ? was[i] : began[i] - began[i] % ANGLES + (was[i] + began[i] % ANGLES + ANGLES - old[i] % ANGLES) % ANGLES;
      if (good && fits()) {
        soko.job = REST; me.noticed = me.last = me.T;
        return wait();
      }
    }
  }
  if (who >= frees) {                             // a gate that has not turned as it should have: it may hang at the other end
    if (began[who] % 6 == 0 && bar[who].w && !proven(bar[who]) && !fits()) {
      const int p = pose[who], end = !endOf(who), a = (p - began[who] + ANGLES) % ANGLES, n = a > 12 ? ANGLES - a : a;
      bool good = false;                          // then they have turned it the other way, or not that far
      for (int k = 1; k <= n && !good; k++) {
        pose[who] = endTile(bar[who], end, 0) * ANGLES + (began[who] + 12 + (a > 12 ? k : ANGLES - k)) % ANGLES;
        good = fits();
      }
      pose[who] = began[who];
      // If it still is as it was, then something was in the way, and maybe only so if it hangs at the other end. That proves nothing, but that end has a try.
      if (good || fits()) keepHinge(who, end, good);
    }
    soko.job = REST; me.last = me.T;
    return wait();
  }
  const bool one = pieces < 2, sure = one || !fits();  // if all is as it should be, the plan or the walk has failed, and not the idea
  const int c = who, m = moveOf(me.leg), by = was[c] / ANGLES - began[c] / ANGLES, turns = (was[c] - began[c]) % ANGLES + ANGLES;
  const int at = one ? 0 : 4 * c, mine = one ? soko.how : ideaOf(me.wrong, c);
  const unsigned all = one ? 0xFFFF : 15;
  unsigned old = me.wrong;
  if (!one && (old >> at & all) == all) old ^= all << at;
  for (int i : upTo{one ? IDEAS : 4}) {
    if (!one) me.wrong = (old & ~(all << at)) | ((1 << i) - 1) << at;
    if (!findPieces(one ? i : soko.how)) continue;
    const int now = (began[c] / ANGLES + by) * ANGLES + (began[c] + turns) % ANGLES;
    int lever = 0;
    for (int q : to) lever += leverOf(now / ANGLES, q, m & 3);
    if (stalled && !spinOf(lever, 4)) continue;
    copy(pose, was);
    // A turn may not have happened, and a slide may have been a turn.
    for (int p : {now, m < TURN ? turned(now, TURN) : m == LOOK ? now : turned(now, 9 - m), m < TURN ? turned(now, BACK) : now}) { pose[c] = p; if (fits()) right |= 1 << i; }
  }
  right &= ~(old >> at | 1 << mine);
  me.wrong = sure || (stalled && right) ? old | (right ? ~right & all : 1 << mine) << at : old;
  if (!one && (me.wrong >> at & all) == all) me.wrong ^= all << at;  // the right one was among them
  me.noticed = me.T;
  soko.job = REST; me.last = me.T;
  return wait();
}
// A turn may sweep a second piece along even if the tile it vacates
// is never visible. For each possible pivot replay the push against the
// stationary obstacles, including the swept intermediate angles. Low
// bits record possible contact, high bits contrary observations. Both
// sets use the original piece frame throughout the trip.
inline void contacts(int m) {
  if (!isPackCrew()) return;
  const int saved = soko.moved;
  noteMoved();
  for (int i : upTo{4}) if (!(me.wrong >> i & 1)) {
    const int bit = 1 << (soko.first + i & 3);
    if (!loadPack(i)) { me.why = NO_ROUTE; break; }
    // Only a missing tile of the mover rules a pivot out. Extra occupied
    // tiles could themselves be the result of an earlier contact.
    tilesOf(0, pose[0], [&](int t) {
      if (inView(t % S, t / S) && !crateAt(t % S, t / S)) soko.contact |= bit << 4;
    });
    int lever = 0, n = m < TURN ? 4 : 2;
    for (int j : upTo{n}) lever += leverOf(pose[0] / ANGLES, to[j], m < TURN ? m : me.fill);
    const int spin = spinOf(lever, n);
    if ((spin || n == 4) && !shove(0, spin ? spin > 0 ? TURN : BACK : m)) soko.contact |= bit;
  }
  soko.moved = saved;
}
inline Action haul() {
  if (soko.job == PUSHING) for (int i : upTo{nears}) if (nearSoko[i].job == REST && !lodger(i) && !isPackCrew()) soko.job = REST;
  if (soko.job != PUSHING) return wait();
  if (!openMap() || !(isPackCrew() ? loadPack(0) : findPieces(soko.how))) { soko.job = REST; return wait(); }
  const int at = me.cy * S + me.cx, here = me.y * S + me.x, m = moveOf(me.leg), len = soko.len[me.leg];
  for (int i : upTo{pieces}) pose[i] = i < frees ? soko.at[i] + (me.box.y * S + me.box.x) * ANGLES : began[i] / ANGLES * ANGLES + soko.at[i];
  who = soko.stand[me.leg] >> 3;
  for (int i : upTo{4}) { from[i] = at + soko.place[i] - HALF; to[i] = at + soko.place[4 + i] - HALF; }
  if (pose[who] / ANGLES != at && !shove(who, m)) return failHaul();  // the last push worked
  for (int i : upTo{nears}) if (isPackCrew() && near[i].s.phase == SOKO && nearSoko[i].job == MEET) { failPack(); me.noticed = 2; return wait(); }  // and whoever saw it knows better
  setDown(who);
  bool next = !me.begun && me.pushed >= len;
  if (me.begun) {
    for (int i : upTo{4}) if (me.T == me.begun && from[i] == here) me.slot = i;
    if (!rehearseWalk()) return failHaul();
    if (me.T > me.last) {                         // the piece was turned in the last turn, or they have looked
      if (m < LOOK && !shove(who, m)) return failHaul();
      setDown(who);
      me.pushed = m < LOOK ? me.pushed + 1 : len;
      me.slot = dance.to[me.slot];
      next = true;
    }
  }
  if (!fits()) return failHaul();
  if (me.T > me.last + (isPackCrew() ? STUCK / 2 : STUCK)) return failHaul(m < TURN && !me.begun);
  if (next) {
    copy(from, to);
    if (me.pushed >= len) { me.pushed = 0; me.leg++; }
    if (me.leg == me.legs) {
      const int last = who;
      bool lk = pieces != frees; for (int i : upTo{pieces}) if (pose[i] != began[i] && (i < frees || !bar[i].w)) lk = false; if (lk && (reach(me.x, me.y, notSolid), frontier())) {                            // the gates are open: they go and see
        soko.job = keepHinge(last, endOf(last), false) ? MEET : REST;
        soko.since = me.last = me.T;
        return wait();
      }
      if (!planHaul()) return failHaul();
    }
    if (!setOff(me.T)) return failHaul();
  }
  noted(wait());
  const int now = moveOf(me.leg);
  if (me.begun) {
    const unsigned short *path = dance.at[me.slot] + (me.T - me.begun);
    if (*path != here) return failHaul();
    if (me.T < me.last) {
      for (int k : upTo{4}) if (here + stepTo(k) == path[1]) return walk(k);
      return wait();
    }
    if (now == LOOK) { if (me.leg + 1 == me.legs) { soko.job = SOLVED; if (isPackCrew()) { noteMoved(); if (soko.moved >> 16) sift(); me.last = me.T; if (soko.strikes >= FED_UP && pieces < 2) return leaveIt(); } } return wait(); }
    const int place = dance.to[me.slot];
    if (now >= TURN) { contacts(now); return place < 2 ? move("NESW"[me.fill]) : wait(); }
    me.slot = place; me.begun = 0;
    if (here == to[place] && !(me.T & 1) && !isPackCrew()) return wait();  // paint first: if only some of them push, that can turn the piece
  }
  if (here != to[me.slot]) return failHaul();
  Action out = pushCycle(now + 2 & 3);
  if (me.act == PUSH) contacts(now);
  return out;
}
