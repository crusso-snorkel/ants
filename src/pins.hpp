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
  for (int i : upTo{pieces}) h += roll(pose[i] * MOST_PIECES + i) >> 3;
  return (h * 8 + m) * 8 + (before & 7);
}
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
