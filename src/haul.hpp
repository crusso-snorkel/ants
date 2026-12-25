// Piano Movers: four ants and a few free pieces. They meet like in Sokoban, and then all work out the same way for one piece after the
// other, the same places to stand and the same walks. A slide is counted by the paint, see pushCycle(). A turn moves no ant, so it happens in a turn
// that all four know, and the next one shows whether everything in sight is as it should be.
#pragma once
#include "piano.hpp"
#include "crew.hpp"

constexpr int NONE_BEST = 99999, IDEAS = 16, HALF = 1 << 15, HAUL_BITS = 531, LEG_BITS = legBits(1);  // the most that anything but legs, poses and map can need
static int from[4], to[4];                        // tiles: where the four stand by slot; the places for the next move
static int banned[64], bans,                      // moves that they could not get ready for, see edgeOf()
    failed[8][4], fails,                          // places for the move at hand that they could not walk to
    doubt,                                        // the pieces that a look is for
    who,                                          // the piece that the plan is for
    haste = 1,                                    // 1: the next search finds the cheapest way, or nearly; more: any way, but sooner
    trapped,                                      // someone cannot get to the others any more
    exhausted,                                    // the last search has looked at all that there is
    wayCost, wayEnd, wayCrew;                     // of the last way that was found: where it ends, and a tile of the ants' there

// Marks in news[], with bit k, what is in sight only if piece i is where it should be, and not a move k further.
inline void tells(int i, int k) {
  const int bit = 1 << k, p = pose[i];
  auto turn = [&](int t) { if (floorAt(t % S, t / S)) on(news, t) ^= bit; };
  tilesOf(i, p, turn);
  tilesOf(i, afterMove(p, k), turn);
  for (int j : upTo{pieces}) if (j != i) tilesOf(j, pose[j], [&](int t) { on(news, t) &= ~bit; });
  body = part[hand];
}
// The best places for move m, into to[], and in me.fill which way they push. The last search says where the ants can go, and how far that is. Two for a turn, clear of all
// that it runs over. all: also the places for the other two, or for four that look. along: a slide may take other
// pieces with it, and none of them may run over an ant either. Only the first push can do that: later on all that moves keeps its distance to the
// ants, and what is struck then lies where they have not been yet.
inline int takePlaces(int pose, int m, bool all, bool along = false) {
  int best = m == LOOK ? 0 : NONE_BEST, n, pick[4], spot[MOST_AREA];
  const bool slides = m < TURN, turns = !slides && m < LOOK;
  const int need = slides ? 4 : 2, at = pose / ANGLES;
  const Mask &over = pathOf(pose, m), &now = maskOf(pose);  // first, for it may need ran, too
  wipe(ran);
  for (int i : upTo{turns ? over.n : 0}) on(ran, at + over.at[i]) = true;
  if (slides && along && pieces > 1) {
    int was[MOST_PIECES];
    copy(was, ::pose);
    const bool good = shove(hand, m, true);
    copy(::pose, was);
    body = part[hand];
    if (!good) return NONE_BEST;
  }
  for (int d : upTo{4}) {
    if (!turns && d != m) continue;
    n = 0;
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
      if (spinOf(lever, need) != spinFor(m)) return;
      for (int f : upTo{fails}) { int same = 0; for (int i : upTo{need}) same += failed[f][i] == pick[i]; if (same == need) return; }
      // As far from the limit as can be, in case that the pivot is one tile off.
      const int off = lever < 0 ? -lever : lever;
      cost += slides ? 2 * off : off < 5 ? 8 : 0;
      if (cost < best) { best = cost; me.fill = d; for (int i : upTo{need}) to[i] = pick[i]; }
    };
    take(take, need, 0, 0, 0);
  }
  if (!all || best == NONE_BEST || slides) return best;
  // The rest: near, out of the way, and if neither pusher sees a tile that changes, then the third one does.
  wipe(news);                                     // when they look: all that tells where the pieces are, else only what is new
  for (int i : upTo{turns ? 0 : pieces}) if (doubt >> i & 1) for (int k : upTo{6}) tells(i, k);
  if (turns) tells(hand, m);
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
  static Shape none;                              // the piece is on solid already
  int a[4][2] = {}, b[4][2] = {};
  for (int i : upTo{4}) { a[i][0] = from[i]; b[i][0] = to[i]; }  // whole tiles in place of x
  return rehearse(none, 0, 0, a, b, true);
}
inline bool notSolid(int x, int y) { return !solid[y][x]; }
inline bool getReady(int pose, int m) {
  bool good = false;
  for (fails = 0; !good && fails < 8; fails++) {  // if they cannot walk to the best places, then to others
    reach(from[0] % S, from[0] / S, notSolid);
    trapped = false;
    for (int q : from) { trapped |= !on(seen, q); on(dist, q) = 0; }  // who is there already need not walk
    if (trapped || takePlaces(pose, m, true, true) == NONE_BEST) break;
    good = rehearseWalk();
    copy(failed[fails], to);
  }
  fails = 0;
  if (!good && m == LOOK) { copy(to, from); good = rehearseWalk(); }  // a piece at home may keep them apart: then from where they are
  return good;
}

// ---- The way of the piece ----
constexpr int POSES = S * S * ANGLES;
// A move that comes after another one, of the piece at hand: from there they walk to their places.
inline int edgeOf(int pose, int m, int before) { return ((pose * 7 + m) * MOST_PIECES + hand) * 8 + before; }
struct Step { int from, next, pose, m, cost, crew; };
// The cheapest moves from this pose to the goal, into chain[]; how many, or -1. The same pose counts again if the ants are in another room.
inline int findWay(int pose, int crew) {
  heap = added; heapSize = addedSize; heapUsed = 0;
  exhausted = false;
  if (!need(4 * QUEUES + 4 * POSES, true)) return -1;
  exhausted = true;
  int *queue = (int *)heap, states = 0, waiting = 0, low = 0, found = 0, steps = 0;
  auto rooms = (unsigned short(*)[2])(queue + QUEUES);
  Step *node = (Step *)(rooms + POSES) - 1;
  __builtin_memset(heap, 0, 4 * QUEUES + 4 * POSES);
  auto put = [&](int from, int pose, int m, int cost, int crew) {
    int left = NONE_BEST;
    for (int i : upTo{ends}) if (const int h = apart(pose, endPose[i]); h < left) left = h;
    left = left * haste + cost;
    if (!need(sizeof(Step), true)) { exhausted = false; return; }
    if (!from) low = left;
    if (left - low >= QUEUES) left = low + QUEUES - 1;  // the farthest that the queue can tell apart
    int &first = queue[left % QUEUES];
    node[++states] = {from, first, pose, m, cost, crew};
    first = states; waiting++;
    if (left < low) low = left;
  };
  put(0, pose, LOOK, 0, crew);
  while (waiting && !found && budget-- > 0) {
    while (!queue[low % QUEUES]) low++;
    const int i = queue[low % QUEUES];
    const Step n = node[i];
    queue[low % QUEUES] = n.next; waiting--;
    auto &room = rooms[n.pose];
    if (room[1]) continue;
    lay(n.pose, true);
    int area = S * S;
    for (int k : upTo{reach(n.crew % S, n.crew / S, notSolid)}) if (order[k] < area) area = order[k];
    if (room[0] != area) {
      room[!!room[0]] = area;
      for (int k : upTo{ends}) if (n.pose == endPose[k]) found = i;
      for (int m : upTo{6}) {
        bool no = false;
        for (int k : upTo{bans}) no |= banned[k] == edgeOf(n.pose, m, n.m);
        if (no || !canMove(n.pose, m, fixed)) continue;
        int cost = n.cost + 2, crew = n.crew;
        if (m != n.m || m >= TURN) {
          const int walk = takePlaces(n.pose, m, false);
          if (walk == NONE_BEST) continue;
          cost += 3 + walk / 2; crew = to[0];
        }
        put(i, afterMove(n.pose, m), m, cost, crew + stepTo(m));
      }
    }
    lay(n.pose, false);
  }
  exhausted &= !waiting;
  if (found) { wayCost = node[found].cost; wayEnd = node[found].pose; wayCrew = node[found].crew; }
  for (int i = found; i; i = node[i].from) if (steps++ == MOST_CHAIN) return -1;
  for (int i = found, k = steps - 1; k > 0; i = node[i].from) chain[--k] = node[i].m;
  return steps - 1;
}
// The same for piece c to its own goal. The others of the set with are in the way, the rest is not there.
inline int wayHome(int c, int crew, int with = ~0) {
  if (pieces > 1) { ends = 1; endPose[0] = goal[c]; }
  setDown(c, with);
  lay(pose[c], false);
  return findWay(pose[c], crew);
}
// Could it get home if it were alone, but for those in the set home?
inline bool freed(int c, int crew, int home = 0) {
  const int was = haste;
  haste = 4;
  const bool good = wayHome(c, crew, home | 1 << c) >= 0;
  haste = was;
  return good;
}
// The next piece that can go home, and leaves room for all that come later; if there is none, then one that may shut another out, and in the
// end one that could not even slide out again. After a
// reset another one comes first. Its moves are in chain[].
inline int bringHome(int crew) {
  for (int i : upTo{pieces > 1 ? 3 * pieces : 1}) {
    who = (i + me.epoch) % pieces;
    if (pieces > 1) {
      if (pose[who] == goal[who] || (i < 2 * pieces && !leavesRoom(who))) continue;
      const int was = pose[who];
      pose[who] = goal[who];
      int home = 0;
      bool good = true;
      for (int j : upTo{pieces}) home |= (pose[j] == goal[j]) << j;
      for (int j : upTo{pieces}) good = good && (i >= pieces || home >> j & 1 || freed(j, crew, home));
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
inline int pushOut(int b, int crew, bool more = false) {
  int start[MOST_PIECES], free[4], hopeless[4] = {}, blocked = 0;
  copy(start, pose);
  // A search that has failed has been to all poses from which there is no way either.
  auto stays = [&] {
    if (freed(b, crew)) return false;
    if (!exhausted) return true;                  // no patience or no room left: that says nothing about where it was
    auto rooms = (unsigned short(*)[2])(heap + 4 * QUEUES);
    for (int d : upTo{4}) for (int k : upTo{MOST_WIDE}) if (const int p = start[b] + k * stepTo(d) * ANGLES; (unsigned)p < POSES && rooms[p][0]) hopeless[d] |= 1 << k;
    return true;
  };
  if (!stays()) return 0;
  for (int d : upTo{4}) free[d] = start[b];
  for (int k = 1; k < MOST_WIDE && blocked < 15; k++) for (int d : upTo{4}) {
    copy(pose, start);
    setDown(b);
    pose[b] = free[d];
    if (blocked >> d & 1 || !canMove(pose[b], d, fixed)) { blocked |= 1 << d; continue; }
    const int there = free[d] = pose[b] = afterMove(pose[b], d);
    const int t = there / ANGLES, g = goal[b] / ANGLES;
    if (more ? there % ANGLES != goal[b] % ANGLES || (t % S != g % S && t / S != g / S) : there != goal[b] && (hopeless[d] >> k & 1 || stays())) continue;
    int best = NONE_BEST, last = 0, helper = 0;
    haste = 2;
    for (int a : upTo{pieces}) {
      if (a == b) continue;
      int list[MOST_ENDS], n = 0;
      copy(pose, start);
      setDown(a);
      lay(pose[a], false);
      for (int i : upTo{4 * S * S}) {
        const int p = i / 4 * ANGLES + i % 4 * 6, x = i / 4 % S - start[b] / ANGLES % S, y = i / 4 / S - start[b] / ANGLES / S;
        if (n == MOST_ENDS || steps(x, y) > MOST_WIDE || !canMove(p, LOOK, fixed) || canMove(p, d, fixed)) continue;
        copy(pose, start);
        pose[a] = p;
        bool good = true;
        for (int j = 0; good && j < k; j++) good = shove(a, d);
        for (int j : upTo{pieces}) good = good && (j == a || pose[j] == (j == b ? there : start[j]));
        for (int j : upTo{bans}) good = good && banned[j] >> 3 != edgeOf(p, d, 0) >> 3;
        body = part[a];
        if (!good) continue;
        lay(p, true);
        reach(crew % S, crew / S, notSolid);
        copy(pose, start);
        pose[a] = p;
        if (takePlaces(p, d, false, true) < NONE_BEST) list[n++] = p;
        lay(p, false);
      }
      while (n) {
        copy(pose, start);
        setDown(a);
        lay(pose[a], false);
        ends = n;
        copy(endPose, list);
        if (findWay(pose[a], crew) < 0 || wayCost >= best) break;
        const int cost = wayCost, end = wayEnd;
        pose[a] = end;
        setDown(a);
        reach(wayCrew % S, wayCrew / S, notSolid);
        bool good = takePlaces(end, d, false, true) < NONE_BEST;
        int at = to[0] + k * stepTo(d);
        for (int j = 0; good && j < k; j++) good = shove(a, d);
        haste = 4;
        if (more) good = good && pushOut(b, at) >= 0;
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
    setDown(who);
    lay(pose[who], false);
    ends = 1; endPose[0] = last;
    int n = findWay(pose[who], crew);
    if (n < 0 || n + k > MOST_CHAIN) break;
    for (int j = 0; j < k; j++) chain[n++] = d;
    return n;
  }
  copy(pose, start);
  return -1;
}
// What to do next, for one piece: how many moves in chain[], or -1. First those that could not get home if they were alone.
inline int nextMoves(int crew) {
  bool all = pieces > 1;
  for (int i : upTo{pieces}) if (pieces > 1 && pose[i] != goal[i]) {
    all = false;
    int n = pushOut(i, crew);
    if (n < 0) n = pushOut(i, crew, true);
    haste = 1;
    if (n > 0) return n;
  }
  who = 0;
  return all ? 0 : bringHome(crew);
}
// Is there anything about piece i that somebody could see, but none of the four at to[] does?
inline bool untold(int i) {
  int all = 0, told = 0;
  wipe(news);
  for (int k : upTo{6}) tells(i, k);
  each([&](int x, int y) { all |= news[y][x]; for (int q : to) if (by(x, y, q % S, q / S, 2)) told |= news[y][x]; });
  return all != told;
}
// Plans for the pieces as they are now, with the ants at from[], which stays. All four get the same legs. What does not fit is planned later. A leg
// is a move and how many times. A look: 1 at all pieces, or 2 + the one that the looks before it say too little about.
inline bool planHaul() {
  int start[4], was[MOST_PIECES];
  const int before = who;
  copy(start, from);
  copy(was, pose);
  if (!findSlots()) return false;
  budget = 3 << 20 >> me.epoch / 2;               // a board that cannot be solved must not use up the time of all the others
  for (bans = 0; bans < 64;) {
    int steps = nextMoves(from[0]);
    const int fit = (CAPACITY - HAUL_BITS - 20 * pieces - 8 * me.size) / LEG_BITS;
    me.legs = me.leg = me.pushed = 0;
    if (steps < 0) break;
    if (!steps) chain[steps++] = LOOK;
    int left = (1 << pieces) - 1;
    doubt = left;
    for (int k = 0, last = 0; k < steps; k++) {
      const int m = chain[k];
      if (!k || m != chain[k - 1] || m == LOOK || soko.len[me.legs - 1] == 63) {
        if (me.legs >= fit) break;
        soko.stand[me.legs] = m << 2; soko.len[me.legs++] = 0;
      }
      unsigned char &n = soko.len[me.legs - 1];
      int &p = pose[who];
      setDown(who);
      const int key = edgeOf(p, m, k ? chain[k - 1] : +LOOK);
      const bool ready = (m < TURN && n) || getReady(p, m);  // on a slide they stay as they are
      if (m == LOOK && (ready || k)) {            // a second look is worth a try, but not a must
        if (ready) for (int i : upTo{pieces}) if (left >> i & 1 && !untold(i)) left ^= 1 << i;
        if (k) left &= ~doubt;
        if (ready) { n = k ? 2 + __builtin_ctz(doubt) : 1; copy(from, to); } else me.legs--;
        if (left) chain[steps++] = LOOK;
        doubt = left & -left;
        continue;
      }
      if (!ready || (m < TURN && !shove(who, m))) { banned[bans++] = trapped && k ? last : key; me.legs = 0; break; }
      last = key;
      if (m >= TURN) p = turned(p, m);
      n++;
      for (int i : upTo{4}) from[i] = to[i] += stepTo(m);
    }
    copy(from, start);
    copy(pose, was);
    if (me.legs) return true;
    if (fit < 1 || chain[0] == LOOK) break;
  }
  who = before;
  return false;
}
// Sets the ants off to the places for the leg at hand. They are kept as seen from the pivot, so they go with the piece.
inline bool setOff(int when) {
  const int at = pose[who] / ANGLES, len = soko.len[me.leg];
  doubt = len > 1 ? 1 << (len - 2 & 7) : ~0;
  setDown(who);
  if (!getReady(pose[who], soko.stand[me.leg] >> 2)) return false;
  for (int i : upTo{4}) { soko.place[i] = from[i] - at + HALF; soko.place[4 + i] = to[i] - at + HALF; }
  me.cx = at % S; me.cy = at / S;
  me.begun = when; me.last = when + dance.length;
  return true;
}
// Notes where the pieces are now, and which one the plan is for.
inline Action noted(Action out) {
  for (int i : upTo{pieces}) soko.at[i] = pose[i] - (me.box.y * S + me.box.x) * ANGLES;
  if (pieces > 1) soko.how = who;
  soko.crates = pieces;
  return out;
}

// All pieces and their goals in sight, and nothing that is out of reach for us?
inline bool isPiece() {
  for (int i : upTo{4}) if (findPieces(i) && findSlots()) return true;
  return false;
}
// All four see each other, and have the same map. False: nothing to be done with this board.
inline bool beginHaul() {
  if (me.id > 3) return false;                    // four of them, and nobody else
  from[me.id] = me.y * S + me.x;
  for (int i : upTo{nears}) if (near[i].s.id < 4) from[near[i].s.id] = (me.y + near[i].v) * S + me.x + near[i].u;
  me.noticed = 0;
  for (int i : upTo{IDEAS}) {
    const int idea = (i + me.epoch) % IDEAS;      // the next one first after each reset, but none that has been wrong
    if (!findPieces(idea)) continue;
    if (pieces > 1) { if (i) break; }
    else if (me.wrong >> idea & 1) continue;
    if (!planHaul()) continue;
    me.slot = me.id; me.trail = 1;
    soko.how = idea; soko.job = PUSHING;
    noted(wait());
    return setOff(me.T + 1);
  }
  if (!me.wrong) return false;
  me.wrong = 0;                                   // the right one was among them
  return beginHaul();
}
// Is everything in sight as it should be?
inline bool fits() {
  setDown(who);
  each([](int x, int y) { crateNow[y][x] = solid[y][x] && floorAt(x, y); });  // all pieces
  const bool good = asExpected();
  wipe(crateNow);
  lay(pose[who], true);
  return good;
}
// Something is not as planned: a reset, and then another idea. Those that do not go with what is in sight are out, too, if there is one
// that does. After a turn a piece may also be as it was before. Whoever notices last may count on moves that never were, so the word of the first one holds; see meet().
// stalled: they stand and push, and nothing moves. Then the piece would turn, for its middle is not where they think, and has no room to.
inline Action failHaul(bool stalled = false) {
  int was[MOST_PIECES], right = 0;
  copy(was, pose);
  const bool one = pieces < 2, sure = one || !fits();  // if all is as it should be, the plan or the walk has failed, and not the idea
  const int c = who, m = soko.stand[me.leg] >> 2, by = was[c] / ANGLES - began[c] / ANGLES, turns = (was[c] - began[c]) % ANGLES + ANGLES;
  const int at = one ? 0 : 4 * c, mine = one ? soko.how : ideaOf(me.wrong, c);
  const unsigned all = one ? 0xFFFF : 15;
  unsigned old = me.wrong;
  if (!one && (old >> at & all) == all) old ^= all << at;
  for (int i : upTo{one ? IDEAS : 4}) {
    if (!one) me.wrong = (old & ~(all << at)) | ((1u << i) - 1) << at;
    if (!findPieces(i)) continue;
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
inline Action haul() {
  if (soko.job == PUSHING) for (int i : upTo{nears}) if (nearSoko[i].job == REST) soko.job = REST;
  if (soko.job != PUSHING) return wait();
  if (!openMap() || !findPieces(soko.how)) { soko.job = REST; return wait(); }
  const int at = me.cy * S + me.cx, here = me.y * S + me.x, m = soko.stand[me.leg] >> 2, len = soko.len[me.leg];
  for (int i : upTo{pieces}) pose[i] = soko.at[i] + (me.box.y * S + me.box.x) * ANGLES;
  who = pieces > 1 ? soko.how : 0;
  for (int i : upTo{4}) { from[i] = at + soko.place[i] - HALF; to[i] = at + soko.place[4 + i] - HALF; }
  if (pose[who] / ANGLES != at && !shove(who, m)) return failHaul();  // the last push worked
  setDown(who);
  bool next = !me.begun && me.pushed >= len;
  if (me.begun) {
    if (!rehearseWalk()) return failHaul();
    if (me.T > me.last) {                         // the piece was turned in the last turn, or they have looked
      if (m < LOOK) pose[who] = turned(pose[who], m);
      me.pushed = m < LOOK ? me.pushed + 1 : len;
      me.slot = dance.to[me.slot];
      next = true;
    }
  }
  if (!fits()) return failHaul();
  if (me.T > me.last + STUCK) return failHaul(m < TURN && !me.begun);
  if (next) {
    copy(from, to);
    if (me.pushed >= len) { me.pushed = 0; me.leg++; }
    if ((me.leg == me.legs && !planHaul()) || !setOff(me.T)) return failHaul();
  }
  noted(wait());
  const int now = soko.stand[me.leg] >> 2;
  if (me.begun) {
    const unsigned short *path = dance.at[me.slot] + (me.T - me.begun);
    if (*path != here) return failHaul();
    if (me.T < me.last) {
      for (int k : upTo{4}) if (here + stepTo(k) == path[1]) return walk(k);
      return wait();
    }
    if (now == LOOK) { if (me.leg + 1 == me.legs) soko.job = SOLVED; return wait(); }
    const int place = dance.to[me.slot];
    if (now >= TURN) return place < 2 ? move("NESW"[me.fill]) : wait();
    me.slot = place; me.begun = 0;
    if (here == to[place] && !(me.T & 1)) return wait();  // paint first: if only some of them push, that can turn the piece
  }
  return here == to[me.slot] ? pushCycle(now + 2 & 3) : failHaul();
}
