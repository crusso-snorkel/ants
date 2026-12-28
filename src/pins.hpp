// Piano Movers: pinned pieces. Those that turn together, such as gears, are one gate, and a gate has a row of states. The search for the moves
// of a free piece and of up to two gates.
#pragma once
#include "piano.hpp"

constexpr int NONE_BEST = 99999;
static int from[4], to[4];                        // tiles: where the four stand by slot; the places for the next move
static int gates, crowd;                          // gates that may turn while the next search is on; all pieces of theirs
inline void setGate(const Gate &g, int state) { for (int i : upTo{pieces}) if (g.all >> i & 1) pose[i] = pose[i] / ANGLES * ANGLES + g.angle[state][i]; }
// The gate that piece p belongs to, in all states that p can turn it to if nothing but walls is in the way. False: it cannot turn, or does not come
// back to where it is now, for some of it has lost hold on the way.
inline bool addGate(int p) {
  Gate &g = gate[gates];
  const int still = (1 << frees) - 1;
  int was[MOST_PIECES];
  copy(was, pose);
  g.all = g.n = 0; g.now = -1; g.by = p;
  for (int m : {TURN, BACK}) {
    shove(p, m, false, ~still);
    for (int i : upTo{pieces}) g.all |= (pose[i] != was[i]) << i;
    copy(pose, was);
  }
  if (!g.all) return false;
  for (int k = 1; k < ANGLES && shove(p, BACK, false, g.all);) k++;
  do {
    if (__builtin_memcmp(pose, was, sizeof was) == 0) g.now = g.n;
    for (int i : upTo{pieces}) g.angle[g.n][i] = pose[i] % ANGLES;
    g.ring = shove(p, TURN, false, g.all);
  } while (++g.n < ANGLES && g.ring);
  for (int i : upTo{pieces}) g.ring &= pose[i] % ANGLES == g.angle[0][i];
  copy(pose, was);
  if (g.now < 0) return false;
  crowd |= g.all;
  gates++;
  return true;
}

// ---- The way of the piece ----
constexpr int POSES = S * S * ANGLES, TABLE = 1 << 19;
// pose: of the piece at hand; move: 8 * piece + what it does; state: of the first gate + 24 * that of the second; next: in the queue.
struct Step { unsigned long long from : 20, next : 20, pose : 20, crew : 15, state : 10, move : 7, cost : 20; } __attribute__((__packed__));
static Step *node;                                // from 1 on
static int nodes, wayCost, wayEnd, wayCrew, wayState;  // of the last way that was found: where it ends, and a tile of the ants' there
static bool gentle;                               // no turns, and only slides that go well wherever the middle of the piece is
static bool vague;                               // nobody knows yet where that is, so rather turn it where there is a tile more on all sides
static int haste = 1;                             // 1: the next search finds the cheapest way, or nearly; more: any way, but sooner
static bool exhausted;                            // the last search has looked at all that there is
static int banned[64], bans;                      // moves that they could not get ready for, see edgeOf()

// This move of piece c, with all pieces where they are now, after that other move.
inline unsigned lying(int some) {                 // where the pieces of a set are, and those that are alike count as one
  unsigned h = 0;
  for (int i : upTo{pieces}) if (some >> i & 1) { const unsigned v = roll(pose[i] * MOST_PIECES + kindOf[i]); h += v * (v >> 15); }  // no sum that stays the same if two of them move apart
  return h;
}
inline unsigned edgeOf(int c, int m, int before) { return ((lying(~0) + c) * 8 + m) * 8 + (before & 7); }
static int failed[8][4], fails;                    // places for the move at hand that they could not walk to
inline bool notSolid(int x, int y) { return !solid[y][x]; }
inline int walkFrom(int at) { return reach(at % S, at / S, notSolid); }  // all that ants can get to from this tile
inline int takePlaces(int pose, int m, bool all, int along = 0);
inline bool runsOver(int m, bool stay = false);

// Works out the lists of all gates. If there is no room for all of it, then heapUsed stays too large, and nobody gets any more.

template <class F> void inList(List &l, F f) { for (int i : upTo{l.n}) f(((int *)heap)[l.from + i]); }

// The cheapest moves from this pose until done(), into chain[]; how many, or -1. done(step): asked for every step; seen and order[] are what the
// ants can reach then. The same poses count again if the ants are in another room. The gates are not on the map now, and neither is the piece
// at hand, unless it stays.
template <class Done> int seek(int p, int crew, Done done, bool stays = false) {
  openHeap();
  exhausted = false;
  const bool field = ends && pieces > frees;  // with pinned pieces: how far it is without gates and ants
  if (!need(4 * QUEUES + 4 * TABLE + 2 * POSES * field, true)) return -1;
  int waiting = 0, low = 0, found = 0, count = 0;
  const int fixedSize = heapUsed;
  __builtin_memset(heap, 0, fixedSize);
  auto queue = [](int i) -> int & { return ((int *)heap)[i % QUEUES]; };
  auto far = [](int p) -> unsigned short & { return ((unsigned short *)(heap + 4 * QUEUES + 4 * TABLE))[p]; };
  if (field) {
    if (!need(4 * POSES, true)) return -1;
    int *todo = (int *)(heap + fixedSize), n = 0;
    auto reached = [&](int p, int d) { if (!far(p)) { far(p) = d; todo[n++] = p; } };
    for (int i : upTo{ends}) reached(endPose[i], 1);
    for (int i = 0; i < n; i++) for (int m : upTo{6}) if (canMove(todo[i], m, fixed)) reached(afterMove(todo[i], m), far(todo[i]) + 1);
    heapUsed = fixedSize;
    if (!far(p)) { exhausted = true; return -1; }
  }
  {
  int was[MOST_PIECES], want[MOST_PIECES];
  copy(was, pose);
  auto add = [&](List &l, int v) {
    if (!need(4, true)) return;
    const int n = heapUsed / 4 - 1;
    if (!l.n++) l.from = n;
    ((int *)heap)[n] = v;
  };
  __builtin_memset(lists, 0, sizeof lists);
  for (int k : upTo{gates}) for (int s : upTo{gate[k].n}) {
    Gate &g = gate[k];
    const int to = (s + 1) % g.n;
    setGate(g, s);
    for (int i : upTo{pieces}) if (g.all >> i & 1) tilesOf(i, pose[i], [&](int t) { add(lists[k][s][0], t); });
    if (!to && !g.ring) continue;
    wipe(ran);
    shove(g.by, TURN, true, g.all);
    each([&](int x, int y) { if (ran[y][x]) add(lists[k][s][1], y * S + x); });
    for (int back : upTo{2}) {
      const int now = back ? to : s, then = back ? s : to;
      setGate(g, then);
      copy(want, pose);
      for (int i : upTo{pieces}) if (g.all >> i & 1) {
        setGate(g, now);
        const int m = turned(pose[i], TURN) == want[i] ? TURN : BACK;
        if (i != g.by && (!shove(i, m, false, g.all) || __builtin_memcmp(pose, want, sizeof want))) continue;  // it does not take all the others along
        setGate(g, now);
        for (int d : upTo{4}) tilesOf(i, pose[i], [&](int t) {
          const int q = t - stepTo(d), lever = leverOf(pose[i] / ANGLES, q, d);
          if (lever && (lever > 0) == (m == TURN) && !on(ran, q)) add(lists[k][now][2 + back], q | d << 15 | (i * 8 + m) << 17);
        });
      }
    }
  }
  copy(pose, was);
}
  body = part[hand];
  if (!need(sizeof(Step), true)) return -1;       // number 0 is nobody
  exhausted = true;
  node = (Step *)(heap + heapUsed) - 1;
  nodes = 0;
  // Sees where the ants can go in this step, with all on the map as it is then. False: there is another one just like it, that is, with the same poses, and they
  // can get to where the ants were in that one.
  auto fresh = [&](const Step &n, int as) {
    int *table = (int *)heap + QUEUES, same[16], many = 0;
    unsigned slot = roll((int)n.pose * 577 + (int)n.state * 31) >> 7;
    for (; table[slot %= TABLE]; slot++) if (Step &o = node[table[slot]]; o.pose == n.pose && o.state == n.state && many < 16) same[many++] = o.crew;
    if (search(n.crew % S, n.crew / S, notSolid, [&](int x, int y) { for (int i : upTo{many}) if (same[i] == y * S + x) return true; return false; }) >= 0) return false;
    table[slot] = as;
    return true;
  };
  auto stateOf = [](int state, int k) { return k ? state / ANGLES : state % ANGLES; };
  auto shut = [&](int state, bool there) {        // the gates, on the map of what is in the way
    for (int k : upTo{gates}) inList(lists[k][stateOf(state, k)][0], [&](int t) { on(solid, t) = there || !floorAt(t % S, t / S); });
  };
  auto show = [&](const Step &n, bool there) {    // and all that this step has moved
    if (!stays) layPiece(n.pose, there);
    shut(n.state, there);
  };
  auto put = [&](int from, const int (&q)[5]) {  // pose, move, cost, crew, state
    int left = ends ? NONE_BEST : 0;
    if (field) left = 3 * far(q[0]); else for (int i : upTo{ends}) if (const int h = apart(q[0], endPose[i]); h < left) left = h;
    left = left * haste + q[2];
    if (nodes > TABLE - 9 || !need(sizeof(Step), true)) { exhausted = false; return; }
    if (!from) low = left;
    if (left - low >= QUEUES) left = low + QUEUES - 1;  // the farthest that the queue can tell apart
    int &first = queue(left);
    Step &n = node[nodes + 1];
    n.from = from; n.next = first; n.pose = q[0]; n.move = q[1]; n.cost = q[2]; n.crew = q[3]; n.state = q[4];
    first = ++nodes; waiting++;
    if (left < low) low = left;
  };
  put(0, {p, LOOK, 0, crew, gates ? gate[0].now + (gates > 1 ? ANGLES * gate[1].now : 0) : 0});
  while (waiting && !found && budget-- > 0) {
    while (!queue(low)) low++;
    const int i = queue(low);
    const Step n = node[i];
    const int p = n.pose;
    queue(low) = n.next; waiting--;
    show(n, true);
    int more[16][5], many = 0;                      // what can come next. It goes into the queue when the maps are not needed any more
    auto later = [&](int pose, int move, int cost, int crew, int state) { for (int v : {pose, move, cost, crew, state}) more[many / 5][many % 5] = v, many++; };
    if (fresh(n, i)) {
      if (done(n)) found = i;
      auto forbidden = [&](int c, int m) {
        if (!bans) return false;
        int was[MOST_PIECES];
        copy(was, ::pose);
        ::pose[hand] = p;
        for (int k : upTo{gates}) setGate(gate[k], stateOf(n.state, k));
        const unsigned edge = edgeOf(c, m, n.move);
        copy(::pose, was);
        for (int k : upTo{bans}) if ((unsigned)banned[k] == edge) return true;
        return false;
      };
      for (int m : upTo{stays ? 0 : 6}) {
        if ((gentle && m >= TURN) || forbidden(hand, m) || !canMove(p, m, fixed)) continue;
        int cost = n.cost + 2, crew = n.crew;
        if (hand * 8 + m != n.move || m >= TURN) {
          const int walk = takePlaces(p, m, false);
          if (walk == NONE_BEST) continue;
          if (vague && m >= TURN && !canMove(p, m, fixed, 0)) {
            // The first turn reveals the pivot. Leave space for a different sweep.
            if (isPackCrew() && p % ANGLES == began[0] % ANGLES && p != began[0]) continue;
            cost += 20;
          }
          cost += 3 + walk / 2; crew = to[0];
        }
        later(afterMove(p, m), hand * 8 + m, cost, crew + stepTo(m), n.state);
      }
      for (int k : upTo{gates}) for (int back : upTo{2}) {
        Gate &g = gate[k];
        const int s = stateOf(n.state, k), next = (s + (back ? g.n - 1 : 1)) % g.n;
        if (!g.ring && s == (back ? 0 : g.n - 1)) continue;
        // The other gate, the free pieces and all else must be out of the way.
        bool free = true;
        inList(lists[k][s][0], [&](int t) { on(solid, t) = false; });
        inList(lists[k][back ? next : s][1], [&](int t) { free = free && !(on(solid, t) && on(grid, t) & 3); });
        shut(n.state, true);
        if (!free) continue;
        // The two nearest places that push the same way at the same piece.
        int best = NONE_BEST, last = -1, near[2] = {}, q = 0, move = 0;
        inList(lists[k][s][2 + back], [&](int v) {
          const int t = v & 32767, a = on(dist, t);
          if (!on(seen, t)) return;
          if (v >> 15 != last) { last = v >> 15; near[0] = near[1] = NONE_BEST; }
          if (a < near[0]) { near[1] = near[0]; near[0] = a; } else if (a < near[1]) near[1] = a;
          if (near[0] + near[1] < best && !forbidden(v >> 20, v >> 17 & 7)) { best = near[0] + near[1]; q = t; move = v >> 17; }
        });
        if (best < NONE_BEST) later(p, move, n.cost + 5 + best / 2, q, k ? next * ANGLES + n.state % ANGLES : n.state - s + next);
      }
    }
    show(n, false);
    for (int k : upTo{many / 5}) put(i, more[k]);
  }
  exhausted &= !waiting;
  if (found) { wayCost = node[found].cost; wayEnd = node[found].pose; wayCrew = node[found].crew; wayState = node[found].state; }
  for (int i = found; i; i = node[i].from) if (count++ == MOST_CHAIN) return -1;
  for (int i = found, k = count - 1; k > 0; i = node[i].from) chain[--k] = node[i].move;
  return count - 1;
}
static int wayOut;                                // Large packings: a tile that they must be able to get to in the end, or 0
// To one of the poses in endPose[].
inline int findWay(int pose, int crew) {
  if (me.phase == SOKO) wayOut = 0;
  if (isPackCrew()) for (int i : upTo{49}) if (const int x = me.sx - 3 + i % 7, y = me.sy - 3 + i / 7; floorAt(x, y)) wayOut = y * S + x;
  return seek(pose, crew, [](const Step &n) { for (int k : upTo{ends}) if (n.pose == endPose[k]) return !wayOut || on(seen, wayOut); return false; });
}

// ---- Pieces that only others can push ----
// Two maps that last while others are searched: tiles to keep off, and a bit for each pose.
using Flags = unsigned char[S][S];
inline Flags &keepOff() { return *(Flags *)&scratch; }
inline unsigned char &roomy(int pose) { return ((unsigned char *)&scratch)[S * S + pose / 8]; }
static_assert(sizeof scratch >= S * S + POSES / 8);
// All pieces at once, those that are alike in order of their poses. What a move strikes goes along, so any piece can be a tool for another. key: 20 bits for a free one, 15 if it is
// passive, for that never turns, and 5 for a pinned one, without gaps: 190 at most.
struct Joint { unsigned char key[25]; unsigned long long from : 20, next : 20, crew : 15, move : 7, cost : 18; } __attribute__((__packed__));
using Field = short[S][S];
static int ways, surveyed, roams;               // where in the grown memory the fields are, and what comes behind them; the most poses that a free pusher can get to
constexpr int FARTHEST = 999;
inline short &fieldAt(int j, int pose) { return on(((Field *)(heap + ways))[j], pose / ANGLES); }
// Is there a piece on goal j that fits it?
inline bool covered(int j) { for (int i : upTo{frees}) if (kindOf[i] == kindOf[j] && pose[i] == goal[j]) return true; return false; }
// Lists the tiles of all pieces at each degree, for that makes everything faster by far, until unlist(). Then a field for each goal of a passive piece: how many pushes it is
// away from there, if all else is off the board but one piece that pushes, from wherever that one can get to. What stands behind another one of its kind can be pushed by that.
// Free ones only slide here, as they lie, and if the likely ways did not work, then also after each quarter turn. FARTHEST: there is no way. False: no room.
inline void unlist() { for (Body &b : part) b.listed = 0; body.listed = high = 0; tall = S; }
inline bool survey() {
  heap = added; heapSize = addedSize; heapUsed = sizeof(List);
  int start[MOST_PIECES];
  copy(start, pose);
  const Rect board = knownBox();
  high = board.y; tall = board.h;
  for (int i : upTo{pieces}) {
    const int base = heapUsed / sizeof(List);
    if (!need((360 + ANGLES) * sizeof(List), true)) return false;
    body = part[i];
    clearMasks();
    for (int a : upTo{360 + ANGLES}) {
      List &l = ((List *)heap)[base + a];
      l = {heapUsed / 4, 0};
      auto add = [&](int t) { if (need(4, true)) ((int *)heap)[l.from + l.n++] = t; };
      if (a < 360) footprint(a, add); else for (int k : upTo{sweepOf(a - 360).n}) add(sweepOf(a - 360).at[k]);
    }
    heapUsed += heapUsed & 4;
    part[i].listed = base;
  }
  ways = heapUsed;
  roams = 0;
  surveyed = heapUsed + frees * sizeof(Field);
  if (!need(surveyed - ways + S * S * 4, true)) return false;
  int *todo = (int *)(heap + surveyed);
  for (int j : upTo{frees}) if (passive(j) && kindOf[j] == j) {
    const int turn = start[j] % ANGLES;
    auto fits = [&](int at) { bool good = true; tilesOf(j, at * ANGLES + turn, [&](int t) { good &= floorAt(t % S, t / S); }); return good; };
    wipe(keepOff());                              // the directions that one of this kind can be pushed in from each tile, as bits
    for (int c : upTo{pieces}) for (int k : upTo{passive(c) ? 0 : c < frees && other ? 4 : 1}) {
      int n = 1;
      const int first = c < frees ? 0 : TURN;
      wipe(crateNow);                             // where it has been; a pinned one: at which angles
      todo[0] = start[c] / ANGLES * ANGLES + (start[c] + k * 6) % ANGLES;
      tilesOf(c, todo[0], [&](int t) { n &= !k || floorAt(t % S, t / S); });
      for (int i = 0; i < n; i++) for (int m = first; m < first + 4 - first / 2; m++) {
        const int now = pose[c] = todo[i];
        if (!shove(c, m, false, 1 << c)) continue;
        const int next = pose[c];
        if (bool &b = on(crateNow, first ? next % ANGLES : next / ANGLES); !b) { b = true; todo[n++] = next; }
        int spots = 0;                            // where the passive one can be so that this strikes it
        wipe(ran);
        for (int k : upTo{first ? 16 : 1}) {
          body = part[c];
          footprint((first ? now : next) % ANGLES * 15 + 360 + k * spinFor(m), [&](int t) {
            body = part[j];
            footprint(turn * 15, [&](int o) { const int u = clip(next / ANGLES + t - o); if (!on(ran, u)) order[spots++] = u; on(ran, u) = true; });
            body = part[c];
          });
        }
        wipe(ran);
        tilesOf(c, now, [](int t) { on(ran, t) = true; });
        for (int k : upTo{spots}) {
          const int u = order[k];
          bool good = first || !(on(keepOff(), u) >> m & 1);
          if (!good || !fits(u)) continue;
          pose[c] = now; pose[j] = u * ANGLES + turn;
          tilesOf(j, pose[j], [&](int t) { good &= !on(ran, t); });
          if (!good || !shove(c, m, false, 1 << c | 1 << j)) continue;
          const int d = pose[j] / ANGLES - u;
          int bit = 0;
          while (bit < 4 && stepTo(bit) != d) bit++;
          for (int at = u; bit < 4 && !(on(keepOff(), at) >> bit & 1) && fits(at) && fits(at + d); at += d * (bit & 1 ? part[j].w : part[j].h)) on(keepOff(), at) |= 1 << bit;
        }
      }
      if (c < frees && n > roams) roams = n;
      copy(pose, start);
    }
    for (int g : upTo{frees}) if (kindOf[g] == j) {
      for (int k : upTo{S * S}) fieldAt(g, k * ANGLES) = FARTHEST;
      int n = 1;
      fieldAt(g, goal[g]) = 0; order[0] = goal[g] / ANGLES;
      for (int i = 0; i < n; i++) for (int d : upTo{4}) {
        const int q = clip(order[i] - stepTo(d));
        if (short &old = fieldAt(g, q * ANGLES); old == FARTHEST && on(keepOff(), q) >> d & 1) { old = fieldAt(g, order[i] * ANGLES) + 1; order[n++] = q; }
      }
    }
  }
  return true;
}
// The moves until goal aim is covered and one more than now; or, ALL: until all are. After survey(). No other end for the passive pieces than those in traps[]. tier: 0 and 1: only the gates near
// that goal move, unless they are struck; 1 and 3: free pieces may turn, and 7: also away from their goals. dive: every other one makes straight for the goal, and each prefers other ways among those that are about as good.
constexpr int ALL = -1;
static unsigned traps[32];
static int trapsSet, dive, seed;
inline int seekGroup(int crew, int aim, int tier) {
  heapUsed = surveyed;
  int start[MOST_PIECES], here[MOST_PIECES], length = 0, found = 0, waiting = 0, low = 0, idle = 0, want = aim >> 31, floods = 0;
  copy(start, pose); copy(here, pose);
  auto homes = [&] { int n = 0; for (int j : upTo{frees}) n += (aim == ALL || passive(j)) && (want < 0 || covered(j)); return n; };
  want = homes() + (aim >= 0);
  auto end = [&](int n) { copy(pose, start); return n; };
  auto apart2 = [](int p, int q) { return apart(p - p % ANGLES, q - q % ANGLES) / 2; };
  for (int i = frees; i < pieces && !(tier & 2); i++) {
    int reach = 0;
    tilesOf(i, pose[i], [&](int t) { const int d = apart2(pose[i], t * ANGLES); if (d > reach) reach = d; });
    if (2 * reach + 3 < apart2(pose[i], goal[aim])) idle |= 1 << i;
  }
  exhausted = false;
  if (!need(4 * (QUEUES + TABLE + S * S), true)) return -1;
  int *queue = (int *)(heap + surveyed), *table = queue + QUEUES, *tide = table + TABLE;  // tide: the last flood that came to a tile
  __builtin_memset(queue, 0, heapUsed - surveyed);
  Joint *node = (Joint *)(heap + heapUsed) - 1;     // from 1 on
  nodes = 0;
  exhausted = true;
  setDown(0); layPiece(pose[0], false);
  for (int i : upTo{pieces}) tilesOf(i, pose[i], [](int t) { on(solid, t) = true; });
  auto shift = [&](const int (&a)[MOST_PIECES], const int (&b)[MOST_PIECES]) {  // all pieces, from where they are to where they come, on the map of what is in the way
    for (bool there : {false, true}) for (int i : upTo{pieces}) if (a[i] != b[i]) tilesOf(i, there ? b[i] : a[i], [&](int t) { on(solid, t) = there || !floorAt(t % S, t / S); });
  };
  // How many tiles the ants can get to from q, but not many more than most. 0: also to where they were in a state just like this one.
  int many = 0, same[64], room = 0;
  auto flood = [&](int q, int most) {
    int n = 1;
    floods++;
    for (int k : upTo{many}) tide[same[k]] = -floods;
    if (tide[order[0] = q] == -floods) return 0;
    tide[q] = floods;
    for (int i = 0; i < n && n <= most; i++) for (int d : upTo{4}) if (const int t = order[i] + stepTo(d); !on(solid, t) && tide[t] != floods) {
      if (tide[t] == -floods) return 0;
      tide[t] = floods; order[n++] = t;
    }
    return n;
  };
  // How far it is, more or less: each passive piece goes to another goal. NONE_BEST: one of them is where nothing can push it home from, as far as survey() knows.
  auto left = [&] {
    int h = 0, best[1 << MOST_FREE], n = 0, close = NONE_BEST;
    for (int m : upTo{small + 1}) best[m] = m ? FARTHEST : 0;
    for (int i : upTo{frees}) if (passive(i)) {
      for (int m : upTo{small + 1}) if (count(m) == n && best[m] < FARTHEST)
        for (int j : upTo{frees}) if (small & ~m & 1 << j && kindOf[j] == kindOf[i]) { int &b = best[m | 1 << j]; const int v = best[m] + fieldAt(j, pose[i]); if (v < b) b = v; }
      n++;
      if (aim >= 0 && kindOf[i] == kindOf[aim] ) for (int j : upTo{frees}) if (!passive(j)) { const int v = 20 * fieldAt(aim, pose[i]) + apart2(pose[i], pose[j]); if (v < close) close = v; }
    } else h += apart(pose[i], goal[i]) / 2;
    return best[small] >= FARTHEST && dive < 6 ? NONE_BEST : aim < 0 ? h * (small ? 1 : 30) + 40 * best[small] : close << 2 * (seed & 1);
  };
  auto bits = [&](Joint &n, int &at, int i, unsigned v) {  // puts v where piece i is in the key, or, 0: what is there
    unsigned w;
    unsigned char *p = n.key + at / 8;
    const int size = i >= frees ? 5 : passive(i) ? 15 : 20;
    __builtin_memcpy(&w, p, 4); w |= v << at % 8; __builtin_memcpy(p, &w, 4);
    w = w >> at % 8 & ((1 << size) - 1);
    at += size;
    return (int)w;
  };
  // Piece c has done m, with all that goes along, but the map of what is in the way is still as before.
  auto put = [&](int from, int c, int m) {
    Joint n{};
    int at = 0, sorted[MOST_PIECES], f = left(), cost = 0, q = crew;
    if (f == NONE_BEST) return;
    copy(sorted, pose);
    for (int i : upTo{frees}) for (int j : upTo{i}) if (kindOf[i] == kindOf[j] && sorted[i] < sorted[j]) { const int v = sorted[i]; sorted[i] = sorted[j]; sorted[j] = v; }
    unsigned h = 0;
    for (int i : upTo{pieces}) {
      bits(n, at, i, i >= frees ? sorted[i] % ANGLES : passive(i) ? sorted[i] / ANGLES : sorted[i]);
      h = roll((h ^ sorted[i]) + (h >> 15));
    }
    unsigned slot = h >> 8;
    many = 0;
    for (; table[slot %= TABLE]; slot++) if (Joint &o = node[table[slot]]; many < 64 && !__builtin_memcmp(o.key, n.key, sizeof n.key)) same[many++] = o.crew;
    if (from) {
      q = 0;
      for (fails = 0; !q && fails < 6; fails++) {  // from other places, if someone would be shut in after it
        body = part[c];
        const int walk = takePlaces(here[c], m, false, 2);
        if (walk == NONE_BEST) break;
        if (!fails) shift(here, pose);
        int size = 0;
        for (int most : {many ? S * S : room / 4, S * S}) if (!q && size >= 0) {  // most often the nearest quarter will do
          q = to[0] + stepTo(m);
          size = flood(q, most);
          if (!size) { shift(pose, here); fails = 0; return; }
          for (int k : upTo{m < TURN ? 4 : 2}) if ((small && dive < 6 && 4 * size <= room) || tide[to[k] + stepTo(m)] != floods) q = 0;
          if (size <= most) size = -1;
        }
        copy(failed[fails], to);
        cost = node[from].cost + 2 + (c * 8 + m != node[from].move || m >= TURN ? 3 + walk / 2 : 0);
      }
      if (fails) shift(pose, here);
      fails = 0;
      if (!q) return;
    }
    if (nodes > TABLE - 9 || !need(sizeof(Joint), true)) { exhausted = false; budget = 0; return; }
    f += cost + (roll(h + seed * 7777) >> 30);
    if (!from || f < low) low = f;
    if (f - low >= QUEUES) f = low + QUEUES - 1;
    table[slot] = ++nodes;
    int &first = queue[f % QUEUES];
    n.from = from; n.crew = q; n.move = c * 8 + m; n.cost = cost; n.next = first;
    node[nodes] = n;
    first = nodes; waiting++;
  };
  put(0, 0, LOOK);
  while (waiting && budget > 0) {
    budget -= 8;                                  // each takes longer than one in seek()
    while (!queue[low % QUEUES]) low++;
    const int i = queue[low % QUEUES];
    Joint n = node[i];
    queue[low % QUEUES] = n.next; waiting--;
    int at = 0;
    copy(pose, here);
    for (int k : upTo{pieces}) { const int v = bits(n, at, k, 0); here[k] = k >= frees ? start[k] / ANGLES * ANGLES + v : passive(k) ? v * ANGLES + start[k] % ANGLES : v; }
    shift(pose, here);
    copy(pose, here);
    bool good = homes() >= want && (aim < 0 || covered(aim));
    for (int k : upTo{trapsSet}) good &= traps[k] != lying(small);
    if (good) { found = i; break; }
    room = walkFrom(n.crew);
    for (int c : upTo{pieces}) if (!passive(c) && !(idle >> c & 1)) {
      tilesOf(c, here[c], [](int t) { on(crateNow, t) = true; });
      hand = c;
      clearMasks();
      for (int m = c < frees ? 0 : TURN; m < (c < frees && !(tier & 1) ? +TURN : +LOOK); m++) {
        bool good = true;
        const int off = (goal[c] - here[c] % ANGLES + ANGLES) % ANGLES;
        if (!small && !(tier & 4) && c < frees && m >= TURN) good = off && (off > 12) == (m == BACK);  // else there is too much to look at
        for (int k : upTo{bans}) good &= (unsigned)banned[k] != edgeOf(c, m, n.move);
        body = part[c];
        if (good && runsOver(m, true)) put(i, c, m);
        copy(pose, here);
      }
      tilesOf(c, here[c], [](int t) { on(crateNow, t) = false; });
    }
  }
  exhausted &= !waiting;
  if (!found) return end(-1);
  wayCrew = node[found].crew; wayCost = node[found].cost;
  for (int i = found; i; i = node[i].from) if (length++ == MOST_CHAIN) return end(-1);
  for (int i = found, k = length - 1; k > 0; i = node[i].from) chain[--k] = node[i].move;
  return end(length - 1);
}
// The moves if there are passive pieces, all of them until everything is at home, or none: one goal after the other, first those that lie behind others, and then the nearest. If no
// pusher has much room, then everything hangs together, and the last two and the pushers themselves go home in one search. If there is no way on from where a goal is covered, then the small
// ones have to lie elsewhere then, or another goal comes first; and after a few of these it begins again as another dive. base: so many moves are in kept[] already.
static int rest;
inline int pushOn(int crew, int base) {
  int away = 0, n = -1, ends = 0, far[MOST_PIECES], start[MOST_PIECES];
  copy(start, pose);
  for (int j : upTo{frees}) {
    far[j] = !passive(j) || covered(j) ? 0 : 1 << 20;
    away += far[j] > 0;
    for (int i : upTo{far[j] ? frees : 0}) if (kindOf[i] == kindOf[j]) {
      bool at = false;                            // is piece i home already?
      for (int k : upTo{frees}) at |= kindOf[k] == kindOf[j] && pose[i] == goal[k];
      if (const int d = apart(pose[i], goal[j]); !at && d < far[j]) far[j] = d;
    }
  }
  for (int j : upTo{frees}) for (int k : upTo{far[j] ? frees : 0}) if (far[k] && kindOf[j] == kindOf[k])
    if (const int d = fieldAt(k, goal[j]); d < 8 && d < fieldAt(j, goal[k])) far[j] += 9999;
  auto look = [&](int aim, int tier, int most) {
    budget = rest < most ? rest : most;
    rest -= budget;
    n = seekGroup(crew, aim, tier);
    rest += budget;
    if (n >= 0 && (n += base) <= MOST_CHAIN) for (int k = base; k < n; k++) kept[k] = chain[k - base]; else n = -1;
  };
  if (!away || (away < 3 && roams < 99)) look(ALL, 3, rest);
  else for (int tier = 0; tier < 4; tier++) for (int last = 0;;) {
    int aim = ALL;
    for (int j : upTo{frees}) if (far[j] > 0 && !(last >> j & 1) && (aim < 0 || far[j] < far[aim])) aim = j;
    if (aim < 0) break;
    last |= 1 << aim;
    for (int tries = 0; tries < 3; tries++) {
      look(aim, tier, tier ? 32000 : 32000 >> (seed & 1));
      if (n < 0) break;
      for (int k = base; k < n; k++) shove(kept[k] >> 3, kept[k] & 7);
      n = pushOn(wayCrew, n);
      if (trapsSet < 32) traps[trapsSet++] = lying(small);
      copy(pose, start);
      if (n >= 0 || (tries == 2 && ends++ && dive < 6)) return n;
      if (exhausted && nodes > 9999) break;       // it has seen all that there is from there, and that is much the same from the next end
    }
  }
  return n;
}
inline int pushHome(int crew) {
  int n = -1, all = budget;
  if (survey()) for (; n < 0 && all > 0 && dive < 9; dive += n < 0) {
    seed = (dive + 8 * me.epoch) << (roams < 99);  // the straight ones are of no use there
    trapsSet = 0;
    rest = roams < 99 || all < 400000 ? all : 400000;
    all -= rest;
    n = pushOn(crew, 0);
    all += rest;
  }
  unlist();
  copy(chain, kept);
  budget = all;
  return n;
}
