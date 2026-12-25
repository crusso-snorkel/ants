// Piano Movers: pinned pieces. Those that turn together, such as gears, are one gate, and a gate has a row of states. The search for the moves
// of one or two free pieces and of up to two gates.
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
// pose: of the piece at hand; other: of its mate; move: 8 * piece + what it does; state: of the first gate + 24 * that of the second; next: in the queue.
struct Step { unsigned long long from : 20, next : 20, pose : 20, other : 20, crew : 15, state : 10, move : 7, cost : 17; } __attribute__((__packed__));
static Step *node;                                // from 1 on
static int nodes, wayCost, wayEnd, wayCrew, wayState;  // of the last way that was found: where it ends, and a tile of the ants' there
static int mate = -1;                             // a second free piece that moves along, or none
static int haste = 1;                             // 1: the next search finds the cheapest way, or nearly; more: any way, but sooner
static bool exhausted;                            // the last search has looked at all that there is
static int banned[64], bans;                      // moves that they could not get ready for, see edgeOf()

// This move of piece c, with all pieces where they are now, after that other move.
inline unsigned edgeOf(int c, int m, int before) {
  unsigned h = c;
  for (int i : upTo{pieces}) h += roll(pose[i] * MOST_PIECES + kindOf[i]) >> 3;
  return (h * 8 + m) * 8 + (before & 7);
}
static int failed[8][4], fails;                    // places for the move at hand that they could not walk to
inline bool notSolid(int x, int y) { return !solid[y][x]; }
inline int walkFrom(int at) { return reach(at % S, at / S, notSolid); }  // all that ants can get to from this tile
inline int takePlaces(int pose, int m, bool all, bool along = false);

// Works out the lists of all gates. If there is no room for all of it, then heapUsed stays too large, and nobody gets any more.
inline void listGates() {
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
    const Gate &g = gate[k];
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
template <class F> void inList(const List &l, F f) { for (int i : upTo{l.n}) f(((int *)heap)[l.from + i]); }

// The cheapest moves from this pose until done(), into chain[]; how many, or -1. done(step): asked for every step; seen and order[] are what the
// ants can reach then. The same poses count again if the ants are in another room. The gates are not on the map now, and neither is the piece
// at hand, unless it stays. With a mate both are to go home, and that one is not on the map either.
template <class Done> int seek(int pose, int crew, Done done, bool stays = false) {
  heap = added; heapSize = addedSize; heapUsed = 0;
  exhausted = false;
  const bool field = ends && pieces > frees, two = mate >= 0;  // with pinned pieces: how far it is without gates and ants
  const int one = hand;
  if (!need(4 * QUEUES + 4 * TABLE + 2 * POSES * (field + two) + two * (int)sizeof masks, true)) return -1;
  int waiting = 0, low = 0, found = 0, count = 0;
  const int fixedSize = heapUsed;
  __builtin_memset(heap, 0, fixedSize);
  auto queue = [](int i) -> int & { return ((int *)heap)[i % QUEUES]; };
  auto far = [](int p, bool second = false) -> unsigned short & { return ((unsigned short *)(heap + 4 * QUEUES + 4 * TABLE))[p + second * POSES]; };
  auto hold = [&](bool second) {                  // takes one of the two in hand
    body = part[hand = second ? mate : one];
    cache = second ? (Mask *)(heap + fixedSize) - 2 * ANGLES : masks;
  };
  for (int k : upTo{field + two}) {
    hold(k);
    if (!need(4 * POSES, true)) return -1;
    int *todo = (int *)(heap + fixedSize), n = 0;
    auto reached = [&](int p, int d) { if (!far(p, k)) { far(p, k) = d; todo[n++] = p; } };
    for (int i : upTo{k ? 1 : ends}) reached(k ? goal[mate] : endPose[i], 1);
    for (int i = 0; i < n; i++) for (int m : upTo{6}) if (canMove(todo[i], m, fixed)) reached(afterMove(todo[i], m), far(todo[i], k) + 1);
    heapUsed = fixedSize;
    if (!far(k ? ::pose[mate] : pose, k)) { exhausted = true; hold(false); return -1; }
  }
  listGates();
  hold(false);
  if (!need(sizeof(Step), true)) return -1;       // number 0 is nobody
  exhausted = true;
  node = (Step *)(heap + heapUsed) - 1;
  nodes = 0;
  // Sees where the ants can go in this step, with all on the map as it is then. False: there is another one just like it, that is, with the same poses, and they
  // can get to where the ants were in that one. With a mate this is asked before it goes into the queue, or there would be far too many.
  auto fresh = [&](const Step &n, int as) {
    int *table = (int *)heap + QUEUES, same[16], many = 0;
    unsigned slot = (roll((int)n.pose * 577 + (int)n.state * 31) ^ roll((int)n.other)) >> 7;
    for (; table[slot %= TABLE]; slot++) if (const Step &o = node[table[slot]]; o.pose == n.pose && o.other == n.other && o.state == n.state && many < 16) same[many++] = o.crew;
    if (search(n.crew % S, n.crew / S, notSolid, [&](int x, int y) { for (int i : upTo{many}) if (same[i] == y * S + x) return true; return false; }) >= 0) return false;
    table[slot] = as;
    return true;
  };
  auto stateOf = [](int state, int k) { return k ? state / ANGLES : state % ANGLES; };
  auto shut = [&](int state, bool there) {        // the gates, on the map of what is in the way
    for (int k : upTo{gates}) inList(lists[k][stateOf(state, k)][0], [&](int t) { on(solid, t) = there || !floorAt(t % S, t / S); });
  };
  auto show = [&](const Step &n, bool there) {    // and all that this step has moved
    if (two) { hold(true); lay(n.other, there); hold(false); }
    if (!stays) lay(n.pose, there);
    shut(n.state, there);
  };
  auto put = [&](int from, const int (&q)[6]) {              // pose, other, move, cost, crew, state
    int left = ends ? NONE_BEST : 0;
    if (field) left = 3 * (far(q[0]) + (two ? far(q[1], true) : 0)); else for (int i : upTo{ends}) if (const int h = apart(q[0], endPose[i]); h < left) left = h;
    left = left * haste + q[3];
    if (nodes > TABLE - 9 || !need(sizeof(Step), true)) { exhausted = false; return; }
    if (!from) low = left;
    if (left - low >= QUEUES) left = low + QUEUES - 1;  // the farthest that the queue can tell apart
    int &first = queue(left);
    Step &n = node[nodes + 1];
    n.from = from; n.next = first; n.pose = q[0]; n.other = q[1]; n.move = q[2]; n.cost = q[3]; n.crew = q[4]; n.state = q[5];
    if (two) {
      show(n, true);
      const bool good = fresh(n, nodes + 1);
      show(n, false);
      if (!good) { heapUsed -= sizeof(Step); return; }
    }
    first = ++nodes; waiting++;
    if (left < low) low = left;
  };
  put(0, {pose, two ? ::pose[mate] : 0, LOOK, 0, crew, gates ? gate[0].now + (gates > 1 ? ANGLES * gate[1].now : 0) : 0});
  while (waiting && !found && budget-- > 0) {
    while (!queue(low)) low++;
    const int i = queue(low);
    const Step n = node[i];
    const int at[2] = {(int)n.pose, (int)n.other};
    queue(low) = n.next; waiting--;
    show(n, true);
    int more[16][6], many = 0;                      // what can come next. It goes into the queue when the maps are not needed any more
    auto later = [&](int pose, int other, int move, int cost, int crew, int state) { for (int v : {pose, other, move, cost, crew, state}) more[many / 6][many % 6] = v, many++; };
    if (two ? walkFrom(n.crew) : fresh(n, i)) {
      if (done(n)) found = i;
      auto forbidden = [&](int c, int m) {
        if (!bans) return false;
        int was[MOST_PIECES];
        copy(was, ::pose);
        ::pose[one] = at[0];
        if (two) ::pose[mate] = at[1];
        for (int k : upTo{gates}) setGate(gate[k], stateOf(n.state, k));
        const unsigned edge = edgeOf(c, m, n.move);
        copy(::pose, was);
        for (int k : upTo{bans}) if ((unsigned)banned[k] == edge) return true;
        return false;
      };
      for (int k : upTo{stays ? 0 : 1 + two}) {
        const int p = at[k];
        for (int j : upTo{two * 2}) { hold(j); for (int t : upTo{maskOf(at[j]).n}) on(crateNow, clip(at[j] / ANGLES + maskOf(at[j]).at[t])) = j == k; }  // the other one is only in the way
        hold(k);
        const int off = (goal[hand] - p % ANGLES + ANGLES) % ANGLES;
        for (int m : upTo{6}) {
          if (two && m >= TURN && (!off || (off > 12) != (m == BACK))) continue;  // two that turn as they like: too much to look at
          if (forbidden(hand, m) || !canMove(p, m, fixed)) continue;
          int cost = n.cost + 2, crew = n.crew;
          if (hand * 8 + m != n.move || m >= TURN) {
            const int walk = takePlaces(p, m, false);
            if (walk == NONE_BEST) continue;
            cost += 3 + walk / 2; crew = to[0];
          }
          const int next = afterMove(p, m);
          later(k ? at[0] : next, k ? next : at[1], hand * 8 + m, cost, crew + stepTo(m), n.state);
        }
      }
      hold(false);
      for (int k : upTo{gates}) for (int back : upTo{2}) {
        const Gate &g = gate[k];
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
        if (best < NONE_BEST) later(at[0], at[1], move, n.cost + 5 + best / 2, q, k ? next * ANGLES + n.state % ANGLES : n.state - s + next);
      }
    }
    show(n, false);
    for (int k : upTo{many / 6}) put(i, more[k]);
  }
  exhausted &= !waiting;
  if (found) { wayCost = node[found].cost; wayEnd = node[found].pose; wayCrew = node[found].crew; wayState = node[found].state; }
  for (int i = found; i; i = node[i].from) if (count++ == MOST_CHAIN) return -1;
  for (int i = found, k = count - 1; k > 0; i = node[i].from) chain[--k] = node[i].move;
  return count - 1;
}
// To one of the poses in endPose[].
inline int findWay(int pose, int crew) {
  return seek(pose, crew, [](const Step &n) { for (int k : upTo{ends}) if (n.pose == endPose[k]) return true; return false; });
}

// ---- Pieces that only others can push ----
// Two maps that last while others are searched: tiles to keep off, and a bit for each pose.
using Flags = bool[S][S];
inline Flags &keepOff() { return *(Flags *)&scratch; }
inline unsigned char &roomy(int pose) { return ((unsigned char *)&scratch)[S * S + pose / 8]; }
static_assert(sizeof scratch >= S * S + POSES / 8);
// All pieces at once, those that are alike in order of their poses. What a move strikes goes along, so any piece can be a tool for another.
struct Joint { unsigned long long key[3], from : 20, next : 20, crew : 15, move : 7, : 2, cost : 16; } __attribute__((__packed__));
using Field = short[S][S];
static int ways, surveyed, roams;               // where in the grown memory the fields are, and what comes behind them; the most poses that a free pusher can get to
constexpr int FARTHEST = 999, SIDES = 1 << 18;
inline short &fieldAt(int j, int pose) { return on(((Field *)(heap + ways))[j], pose / ANGLES); }
// Is there a piece on goal j that fits it?
inline bool covered(int j) { for (int i : upTo{frees}) if (kindOf[i] == kindOf[j] && pose[i] == goal[j]) return true; return false; }
// Lists the tiles of all pieces at each degree, for that makes everything faster by far, until unlist(). Then a field for each goal of a passive piece: how many pushes it is
// away from there, if all else is off the board but one piece that pushes, from wherever that one can get to. What stands behind another one of its kind can be pushed by that.
// Free ones only slide here. FARTHEST: there is no way. False: no room.
inline void unlist() { for (Body &b : part) b.listed = 0; body.listed = 0; }
inline bool survey() {
  heap = added; heapSize = addedSize; heapUsed = sizeof(List);
  int start[MOST_PIECES];
  copy(start, pose);
  for (int i : upTo{pieces}) {
    if (!need(360 * sizeof(List), true)) return false;
    const int base = heapUsed / sizeof(List) - 360;
    body = part[i];
    for (int a : upTo{360}) {
      List &l = ((List *)heap)[base + a];
      l = {heapUsed / 4, 0};
      footprint(a, [&](int t) { if (need(4, true)) ((int *)heap)[l.from + l.n++] = t; });
    }
    need(heapUsed & 4, true);
    part[i].listed = base;
  }
  ways = heapUsed;
  roams = 0;
  if (!need(frees * sizeof(Field), true)) return false;
  surveyed = heapUsed;
  if (!need((SIDES + S * S * 4) * 4, true)) return false;
  int *pushes = (int *)(heap + surveyed), *todo = pushes + SIDES, many = 0;
  for (int j : upTo{frees}) if (passive(j)) {
    auto fits = [&](int at) { bool good = true; tilesOf(j, at * ANGLES + start[j] % ANGLES, [&](int t) { good = good && floorAt(t % S, t / S); }); return good; };
    if (kindOf[j] == j) many = 0;
    for (int c : upTo{kindOf[j] == j ? pieces : 0}) if (!passive(c)) {
      int n = 1;
      __builtin_memset(&roomy(0), 0, POSES / 8);
      todo[0] = start[c];
      for (int i = 0; i < n; i++) for (int m = c < frees ? 0 : TURN; m < (c < frees ? +TURN : +LOOK); m++) {
        const int now = pose[c] = todo[i];
        if (!shove(c, m, false, 1 << c)) continue;
        const int next = pose[c];
        if (auto &b = roomy(next); !(b >> next % 8 & 1) && n < 4 * S * S) { b |= 1 << next % 8; todo[n++] = next; }
        int spots = 0;                            // where the passive one can be so that this strikes it
        wipe(crateNow);
        for (int k : upTo{m < TURN ? 1 : 16}) {
          body = part[c];
          footprint((m < TURN ? next : now) % ANGLES * 15 + 360 + k * spinFor(m), [&](int t) {
            body = part[j];
            footprint(start[j] % ANGLES * 15, [&](int o) { const int u = clip(next / ANGLES + t - o); if (!on(crateNow, u)) order[spots++] = u; on(crateNow, u) = true; });
            body = part[c];
          });
        }
        wipe(ran);
        tilesOf(c, now, [](int t) { on(ran, t) = true; });
        for (int k : upTo{spots}) {
          const int u = order[k];
          bool good = fits(u);
          pose[c] = now; pose[j] = u * ANGLES + start[j] % ANGLES;
          tilesOf(j, pose[j], [&](int t) { good = good && !on(ran, t); });
          const int d = good && shove(c, m, false, 1 << c | 1 << j) ? pose[j] / ANGLES - u : 0;
          for (int at = u; d && many < SIDES && fits(at) && fits(at + d); at += d * (d % S ? part[j].w : part[j].h)) pushes[many++] = at << 15 | (at + d);
        }
      }
      if (c < frees && n > roams) roams = n;
      copy(pose, start);
    }
    for (int k : upTo{S * S}) fieldAt(j, k * ANGLES) = FARTHEST;
    fieldAt(j, goal[j]) = 0;
    for (bool more = true; more;) {
      more = false;
      for (int e : upTo{many}) {
        const int d = fieldAt(j, (pushes[e] & 32767) * ANGLES) + 1;
        if (short &old = fieldAt(j, (pushes[e] >> 15) * ANGLES); d < old) { old = d; more = true; }
      }
    }
  }
  return true;
}
// The moves until goal aim is covered and one more than now; or, ALL: until all are, or PUSHERS: those that are not passive. After survey(). Not to a state in traps[]. tier: 0: only the gates near that goal move, unless they
// are struck, and no free piece turns; 1: they may; 2: all that there is.
enum { ALL = -1, PUSHERS = -2 };
static unsigned traps[8];
static int trapsSet;
inline int seekGroup(int crew, int aim, int tier) {
  heapUsed = surveyed;
  int start[MOST_PIECES], length = 0, found = 0, waiting = 0, low = 0, idle = 0, want = -1;
  copy(start, pose);
  auto homes = [&] { int n = 0; for (int j : upTo{frees}) n += (aim == ALL || passive(j) == aim > PUSHERS) && (want < 0 || covered(j)); return n; };
  want = aim < 0 ? homes() : 0;
  if (aim >= 0) want = homes() + 1;
  auto end = [&](int n) { copy(pose, start); return n; };
  auto apart2 = [](int p, int q) { return apart(p - p % ANGLES, q - q % ANGLES) / 2; };
  for (int i = frees; i < pieces && tier < 2; i++) {
    int reach = 0;
    tilesOf(i, pose[i], [&](int t) { const int d = apart2(pose[i], t * ANGLES); if (d > reach) reach = d; });
    if (2 * reach + 3 < apart2(pose[i], goal[aim])) idle |= 1 << i;
  }
  const int base = heapUsed + sizeof dist + sizeof seen + 2;
  exhausted = false;
  if (!need(base - surveyed + 4 * QUEUES + 4 * TABLE, true)) return -1;
  auto &distThen = *(decltype(dist) *)(heap + surveyed);  // what the ants can get to before a move
  auto &seenThen = *(decltype(seen) *)(heap + surveyed + sizeof dist);
  int *queue = (int *)(heap + (base & ~3)), *table = queue + QUEUES;
  __builtin_memset(queue, 0, 4 * QUEUES + 4 * TABLE);
  Joint *node = (Joint *)(table + TABLE) - 1;     // from 1 on
  nodes = 0;
  exhausted = true;
  setDown(0, 0); lay(pose[0], false);
  copy(keepOff(), solid);                         // the walls
  auto lie = [&] { copy(solid, keepOff()); for (int i : upTo{pieces}) tilesOf(i, pose[i], [](int t) { on(solid, t) = true; }); };
  // How far it is, more or less: each passive piece goes to another goal. NONE_BEST: one of them is where nothing can push it home from.
  auto left = [&] {
    int h = 0, best[1 << MOST_FREE], n = 0, all = 0, close = NONE_BEST;
    for (int j : upTo{frees}) all |= passive(j) << j;
    for (int m : upTo{all + 1}) best[m] = m ? FARTHEST : 0;
    for (int i : upTo{frees}) if (passive(i)) {
      for (int m : upTo{all + 1}) if (count(m) == n && best[m] < FARTHEST)
        for (int j : upTo{frees}) if (all & ~m & 1 << j && kindOf[j] == kindOf[i]) { int &b = best[m | 1 << j]; const int v = best[m] + fieldAt(j, pose[i]); if (v < b) b = v; }
      n++;
      if (aim >= 0 && kindOf[i] == kindOf[aim]) for (int j : upTo{frees}) if (!passive(j)) { const int v = 20 * fieldAt(aim, pose[i]) + apart2(pose[i], pose[j]); if (v < close) close = v; }
    } else h += apart(pose[i], goal[i]) / 2;
    return best[all] >= FARTHEST ? NONE_BEST : aim == ALL ? h + 40 * best[all] : aim < 0 ? 20 * h : close;
  };
  auto word = [&](int i, int &at) {               // which bits of the key are for piece i
    const int bits = i < frees ? 20 : 5;
    if (at % 64 + bits > 64) at += 64 - at % 64;
    at += bits;
    return at - bits;
  };
  auto put = [&](int from, int move, int cost, int crew) {  // the last search says where the ants can go then
    unsigned long long key[3] = {};
    int at = 0, sorted[MOST_PIECES], f = left();
    if (f == NONE_BEST) return;
    copy(sorted, pose);
    for (int i : upTo{frees}) for (int j : upTo{i}) if (kindOf[i] == kindOf[j] && sorted[i] < sorted[j]) { const int v = sorted[i]; sorted[i] = sorted[j]; sorted[j] = v; }
    unsigned h = 0;
    for (int i : upTo{pieces}) {
      const int k = word(i, at);
      key[k / 64] |= (unsigned long long)(i < frees ? sorted[i] : sorted[i] % ANGLES) << k % 64;
      h = roll((h ^ sorted[i]) + (h >> 15));
    }
    unsigned slot = h >> 8;
    for (; table[slot %= TABLE]; slot++) if (const Joint &o = node[table[slot]]; !__builtin_memcmp(o.key, key, sizeof key) && on(seen, o.crew)) return;
    if (nodes > TABLE - 9 || !need(sizeof(Joint), true)) { exhausted = false; budget = 0; return; }
    f += cost;
    if (!from || f < low) low = f;
    if (f - low >= QUEUES) f = low + QUEUES - 1;
    table[slot] = ++nodes;
    Joint &n = node[nodes];
    __builtin_memcpy(&n, key, sizeof key);
    n.from = from; n.crew = crew; n.move = move; n.cost = cost;
    int &first = queue[f % QUEUES];
    n.next = first; first = nodes; waiting++;
  };
  lie();
  walkFrom(crew);
  put(0, LOOK, 0, crew);
  while (waiting && budget > 0) {
    budget -= 8;                                  // each takes longer than one in seek()
    while (!queue[low % QUEUES]) low++;
    const int i = queue[low % QUEUES];
    const Joint n = node[i];
    queue[low % QUEUES] = n.next; waiting--;
    int here[MOST_PIECES], at = 0;
    for (int k : upTo{pieces}) { const int w = word(k, at); here[k] = (n.key[w / 64] >> w % 64 & (k < frees ? (1 << 20) - 1 : 31)) + (k < frees ? 0 : start[k] / ANGLES * ANGLES); }
    copy(pose, here);
    bool good = homes() >= want && (aim < 0 || covered(aim));
    for (int k : upTo{trapsSet}) good = good && traps[k] != edgeOf(0, 0, 0);
    if (good) { found = i; break; }
    lie();
    wipe(crateNow);
    const int room = walkFrom(n.crew);
    copy(seenThen, seen); copy(distThen, dist);
    for (int c : upTo{pieces}) if (!passive(c) && !(idle >> c & 1)) {
      tilesOf(c, here[c], [](int t) { on(crateNow, t) = true; });
      hand = c;
      clearMasks();
      for (int m = c < frees ? 0 : TURN; m < (c < frees && !tier ? +TURN : +LOOK); m++) {
        const int move = c * 8 + m;
        bool good = false;
        for (int k : upTo{bans}) good |= (unsigned)banned[k] == edgeOf(c, m, n.move);
        for (fails = 0; !good && fails < 6; fails++) {  // from other places, if someone would be shut in after it
          const int walk = takePlaces(here[c], m, false, true);
          if (walk == NONE_BEST) break;
          copy(failed[fails], to);
          shove(c, m);
          lie();
          const int q = to[0] + stepTo(m);
          good = 4 * walkFrom(q) > room;
          for (int k : upTo{m < TURN ? 4 : 2}) good = good && on(seen, to[k] + stepTo(m));
          if (good) put(i, move, n.cost + 2 + (move != n.move || m >= TURN ? 3 + walk / 2 : 0), q);
          copy(pose, here);
          lie();
          copy(seen, seenThen); copy(dist, distThen);
          body = part[c];
        }
        fails = 0;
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
// The next moves if there are passive pieces: one more goal is covered. First those that lie behind others, and then the nearest. If no pusher has much room, then
// everything hangs together, and the last two and the pushers themselves go home in one search.
inline int pushHome(int crew) {
  int away = 0, n = -1, far[MOST_PIECES], start[MOST_PIECES];
  copy(start, pose);
  trapsSet = 0;
  bool good = survey();
  for (int j : upTo{frees}) if (passive(j)) {
    far[j] = covered(j) ? 0 : 1 << 20;
    away += far[j] > 0;
    for (int i : upTo{far[j] ? frees : 0}) if (kindOf[i] == kindOf[j]) {
      bool at = false;                            // is piece i home already?
      for (int k : upTo{frees}) at |= kindOf[k] == kindOf[j] && pose[i] == goal[k];
      if (const int d = apart(pose[i], goal[j]); !at && d < far[j]) far[j] = d;
    }
  } else far[j] = 0;
  for (int j : upTo{frees}) for (int k : upTo{far[j] ? frees : 0}) if (far[k] && kindOf[j] == kindOf[k])
    if (const int d = fieldAt(k, goal[j]); d < 8 && d < fieldAt(j, goal[k])) far[j] += 9999;
  int rest = budget;
  auto look = [&](int aim, int tier, int most) {
    budget = rest < most ? rest : most;
    rest -= budget;
    n = seekGroup(crew, aim, tier);
    rest += budget;
  };
  auto together = [&] { return !away || (away < 3 && roams < 99); };
  if (good && together()) look(ALL, 2, rest);
  else for (int tier = 0; good && tier < 3 && n < 0; tier++) for (int last = 0; n < 0;) {
    int aim = ALL;
    for (int j : upTo{frees}) if (far[j] > 0 && !(last >> j & 1) && (aim < 0 || far[j] < far[aim])) aim = j;
    if (aim < 0) break;
    last |= 1 << aim;
    for (bool trap = true; trap;) {               // each pusher must still have a way home from there
      look(aim, tier, 64000 << tier);
      trap = false;
      if (n < 0) break;
      const int moves = n, cost = wayCost, end = wayCrew;
      copy(kept, chain);
      for (int k : upTo{n}) shove(chain[k] >> 3, chain[k] & 7);
      away--;                                     // and if the rest is one search, then that has to work, and is part of the plan
      const bool all = together();
      if (all) look(ALL, 2, rest); else look(PUSHERS, 2, 64000);
      away++;
      if (trap = n < 0 && (all || exhausted) && trapsSet < 8) traps[trapsSet++] = edgeOf(0, 0, 0);
      copy(pose, start);
      if (all && n > 0 && moves + n <= MOST_CHAIN) {
        for (int k = n; k--;) chain[moves + k] = chain[k];
        n += moves; wayCost += cost;
        for (int k : upTo{moves}) chain[k] = kept[k];
        continue;
      }
      copy(chain, kept);
      n = moves; wayCost = cost; wayCrew = end;
    }
  }
  budget = rest;
  unlist();
  return n;
}
