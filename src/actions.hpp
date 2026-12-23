// Walking, and the shared schedule for reset().
#pragma once
#include "world.hpp"

// One step in direction k, if the tile is free. Records rivals so that settle() can tell who got it.
inline Action walk(int k) {
  int x = me.x + DX[k], y = me.y + DY[k];
  if (seenAt(x, y) != Object::Empty) return wait();
  me.rivals = 0;
  for (int j = 0; j < 4; j++) {
    int a = x + DX[j], b = y + DY[j];
    if (a == me.x && b == me.y) continue;
    // Crates move only on even turns, so others step beside one only on odd turns.
    if (me.phase != CREW && !(me.T & 1) && crateAt(a, b)) return wait();
    for (int i = 0; i < nears; i++)               // a halted ant never moves
      if (near[i].s.phase != HALT && me.x + near[i].u == a && me.y + near[i].v == b) me.rivals |= (near[i].s.id + 1) << (6 * j);
  }
  me.act = WALK; me.dir = k;
  return move("NESW"[k]);
}

// Two ants that both step aside can dance forever. So in turn, one ant of the team keeps to the direct
// way for six turns and stands still if it is blocked, while the others walk around it. Ants that
// share a turn could still dance together, so the cycle must be longer than the team.
inline bool standsFirm() {
  int team = highest(me.roster | 128);  // at least 8
  return me.T / 6 % team == me.id % team;
}

// Walks to (gx, gy) over floor for which blocked() is false. taken() marks places assigned to others:
// an ant that planned only around the ants in sight would keep walking back into them. It goes around
// ants in sight, crosses assigned places if that helps, and otherwise queues. queue: never crosses them if
// there is a way without; that ant is the last to arrive, so assigned places are occupied.
template <class B, class R> Action walkTo(int gx, int gy, B blocked, R taken, bool queue = false) {
  auto goal = [&](int x, int y) { return x == gx && y == gy; };
  auto open = [&](int x, int y) { return floorAt(x, y) && !crateAt(x, y) && !blocked(x, y); };
  auto fair = [&](int x, int y) { return open(x, y) && (!taken(x, y) || goal(x, y)); };
  auto find = [&](auto pass) { return search(me.x, me.y, pass, goal) >= 0; };
  bool found = !standsFirm() && (find([&](int x, int y) { return fair(x, y) && !antAt(x, y); }) ||
                                 (queue && find(fair)) ||
                                 find([&](int x, int y) { return open(x, y) && !antAt(x, y); }));
  if (!found && !find(fair) && !find(open)) return wait();
  return way[gy][gx] < 4 ? walk(way[gy][gx]) : wait();
}

// Reset windows: every 256 turns, whoever wants a reset calls it. To notice whether it happened, an ant
// first goes where the walls around it look different from its start. Then the view tells: it looks like
// the start if and only if the reset happened. This needs no paint and nothing from other ants, so it
// holds for any number of ants. An ant that stands at a look-alike place does not call reset(), and that
// blocks the reset for everyone. A healthy crew always blocks it.
// Nobody takes part on a board the solver does not support.
constexpr int WINDOW = 256, PRELUDE = 10, FALLBACK1 = 8192, FALLBACK2 = 14336;
// Ten turns are enough almost everywhere. In a large open room they are not, so more is allowed where
// that cannot disturb a crew at work: an ant without a plan before a fallback reset, and a parked ant whose
// crew is long overdue.
constexpr int LONG_PRELUDE = 100, OVERDUE = 4000;
inline int windowEnd() { return (me.T + WINDOW - 1) / WINDOW * WINDOW; }
inline bool windowTurn() {
  int end = windowEnd();
  bool longer = me.phase == SPARE ? me.T - me.last > OVERDUE : me.phase == EXPLORE && !me.plan.hash && (end == FALLBACK1 || end == FALLBACK2);
  return end - me.T <= (longer ? LONG_PRELUDE : PRELUDE);
}
inline bool joinsWindow() {
  if (!windowTurn()) return false;
  int end = windowEnd();
  // A plan that someone never confirms, because they got lost, would hold the whole team for good.
  bool stalled = me.phase == EXPLORE && me.plan.hash && !me.plan.go && me.T - me.last > 64;
  bool joins = stalled || me.phase == SPARE || me.phase == LATE || me.phase == LOST || (me.phase == CREW && me.abort) ||
               end == FALLBACK1 || end == FALLBACK2;
  // A lost ant may not know yet that this is a maze: it may not have heard of more than four ants. It
  // cannot learn it, so it goes along with the others. On other boards nobody else asks for a reset.
  bool supported = (isMaze() || (me.phase == LOST && me.family <= SOLIDS)) && (me.why == NONE || me.why == CONFLICT);
  return joins && supported && !(me.phase == CREW && !me.abort);
}
inline bool crowded(int x, int y) {
  for (int k = 0; k < 4; k++) if (inView(x + DX[k], y + DY[k]) && antAt(x + DX[k], y + DY[k]) && (x + DX[k] != me.x || y + DY[k] != me.y)) return true;
  return false;
}
// Towards a place that does not look like the start. spread: and with no ant beside it, so that nobody
// stays boxed in.
inline Action stepClear(bool spread = false) {
  if (wallsInView() != me.home && !(spread && crowded(me.x, me.y))) return wait();
  auto open = [](int x, int y) { return floorAt(x, y) && !crateAt(x, y) && !antAt(x, y); };
  if (me.phase != LOST && openMap()) {
    int at = search(me.x, me.y, open, [&](int x, int y) {
      if (spread && crowded(x, y)) return false;
      int bits = 0;
      for (int i = 0; i < 25; i++) {
        int g = grid[y + i / 5 - 2][x + i % 5 - 2] & 3;
        if (!g && !me.whole) return false;
        bits |= (g != FLOOR) << i;
      }
      return bits != me.home;
    });
    if (at >= 0 && way[at / S][at % S] < 4) return walk(way[at / S][at % S]);
  }
  if (spread) return wait();
  for (int i = 0; i < 4 && me.act == STAY; i++) walk((me.id + me.T / 16 + i) & 3);
  return me.act == WALK ? move("NESW"[me.dir]) : wait();
}
inline Action takeWindow() {
  if (me.T % WINDOW) return stepClear();
  if (wallsInView() == me.home) return wait();
  me.act = RESET;
  return reset();
}
