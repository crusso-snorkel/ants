// Walking, and the shared schedule for reset().
#pragma once
#include "world.hpp"

#ifndef STALL_FROM
#define STALL_FROM 4096                           // from here on stage B asks for resets
#endif
inline bool healthy();
inline int hostInSight();
inline Action nextPack();
inline Action goTo(int gx, int gy, int close = 0);
inline Action toPack(int close = 1);
inline void enterDepot();
inline void makeRoom();

// One step in direction k, if the tile is free. Records rivals so that settle() can tell who got it.
inline Action acted() { return me.act == WALK ? move("NESW"[me.dir]) : wait(); }  // after walk() or backOff()
inline Action walk(int k) {
  int x = me.x + DX[k], y = me.y + DY[k];
  if (seenAt(x, y) != Object::Empty) return wait();
  me.rivals = 0;
  for (int j : upTo{4}) {
    int a = x + DX[j], b = y + DY[j];
    if (a == me.x && b == me.y) continue;
    // Crates move only on even turns, so others step beside one only on odd turns.
    if (me.phase != CREW && me.phase != SOKO && !(me.T & 1) && crateAt(a, b)) return wait();
    for (int i : upTo{nears})               // a halted ant never moves
      if (near[i].s.phase != HALT && me.x + near[i].u == a && me.y + near[i].v == b) me.rivals |= (near[i].s.id + 1) << (6 * j);
  }
  me.act = WALK; me.dir = k;
  return move("NESW"[k]);
}

// The first step towards a tile that the last search reached; at < 0: it found none.
inline Action towards(int at) {
  int k = at < 0 ? 4 : way[at / S][at % S];
  return k < 4 ? walk(k) : wait();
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
  return towards(gy * S + gx);
}

// Reset windows: every 256 turns, whoever wants a reset calls it, wherever it stands. To notice whether it happened, an ant
// paints the tile under it in a colour that nobody else uses, one turn before. If that colour is gone, the reset happened. If it
// is still there, either no reset happened or the start tile has the same colour, and the ant calls reset() once more: a second
// joint reset in a row clears all paint, so then the colour tells for sure. See settle().
// Nobody takes part on a board the solver does not support.
constexpr int SETUP = 4;                          // windows that a new depot has before anyone may ask for a reset because there is none
constexpr int FALLBACK1 = 8192, FALLBACK2 = 14336;
constexpr int SLOW = 4000;                        // turns for a map of a Sokoban board
inline int windowEnd() { return (me.T + WINDOW - 1) / WINDOW * WINDOW; }
inline bool joinsWindow() {
  int end = windowEnd();
  if (end - me.T > 1) return false;
  // Stage B: whoever is not at a healthy depot asks. A crew at work does not take part, and that is enough to stop it.
  if (me.phase == DEPOT) return ex.role == CARRY ? ex.at == ex.legs || waited() > 200 : (end >= (me.epoch ? 0 : STALL_FROM) && end >= (me.born + SETUP) * WINDOW && !healthy()) || me.why;
  // Sokoban: no plan, or four that have not come to agree for a long time, because one of them is lost. They do not know why. The same
  // if only some think that all is done, or if one cannot finish its map, also after a push: a reset takes all four.
  // Four in a line: the two in the middle hear of it a turn later, and nobody counts on in the turn of the paint. So 1 to 3.
  // Piano: only where there was a plan, for only then it is sure that this board can be solved.
  if (me.phase == SOKO) return (me.family == PIANO ? me.trail || me.epoch : me.family == SOLIDS) && (soko.job == REST || (!soko.job && (me.T - soko.since < 4 || me.T - soko.since > FIFTH + 200) && me.T - me.last > (me.trail || me.epoch ? 700 : 1200)) || (soko.job == SOLVED && me.T - me.last > 600));
  if (me.phase == EXPLORE && me.family == SOLIDS && me.roster == 15 && me.T - me.born * WINDOW > SLOW) return true;
  // A plan that someone never confirms, because they got lost, would hold the whole team for good.
  bool stalled = me.phase == EXPLORE && me.plan.hash && !me.plan.go && me.T - me.last > (me.plan.pack ? 800 : 64);
  // Only a crew that has moved a crate lately holds a reset up. Whatever else goes wrong with one, it ends here.
  bool atWork = me.phase == CREW && !me.abort && me.T - me.last < 1200;
  bool joins = stalled || me.phase == SPARE || me.phase == LATE || me.phase == LOST || (me.phase == CREW && !atWork) || me.why == NO_ROUTE ||
               (!me.plan.pack && (end == FALLBACK1 || end == FALLBACK2));  // four that are about to leave with a pack hold it up
  // Voting paints, and paint can be an answer. So nobody votes who does not know for sure that this is a maze; see lost(). Piano: as above.
  bool supported = (isMaze() || (me.phase == LOST && (me.family == SOLIDS ? me.roster == 15 : me.family == PIANO && (me.trail || me.epoch)))) && (me.why == NONE || me.why == CONFLICT || me.why == NO_ROUTE);
  return joins && supported && !atWork;
}
inline bool crowded(int x, int y) {
  for (int k : upTo{4}) if (inView(x + DX[k], y + DY[k]) && antAt(x + DX[k], y + DY[k]) && (x + DX[k] != me.x || y + DY[k] != me.y)) return true;
  return false;
}
inline Action takeWindow() {
  if (me.T % WINDOW) return paint(VOTE);
  if (foot != VOTE) return wait();                 // made up its mind too late: it could not tell what happened
  me.act = RESET;
  return reset();
}
