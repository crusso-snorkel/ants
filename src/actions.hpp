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
    for (int i = 0; i < nears; i++)
      if (me.x + near[i].u == a && me.y + near[i].v == b) me.rivals |= (near[i].s.id + 1) << (6 * j);
  }
  me.act = WALK; me.dir = k;
  return move("NESW"[k]);
}

// Two ants that both step aside can dance forever. So in turn, one ant in eight keeps to the direct
// way for six turns and stands still if it is blocked, while the others walk around it. Ants that
// share a turn could still dance together, so the cycle must be longer than the team.
inline bool standsFirm() { return me.T / 6 % 8 == me.id % 8; }

// Walks to (gx, gy) over floor for which blocked() is false. taken() marks places assigned to others:
// an ant that planned only around the ants in sight would keep walking back into them. It goes around
// ants in sight, crosses assigned places if that helps, and otherwise queues.
template <class B, class R> Action walkTo(int gx, int gy, B blocked, R taken) {
  auto goal = [&](int x, int y) { return x == gx && y == gy; };
  auto open = [&](int x, int y) { return floorAt(x, y) && !crateAt(x, y) && !blocked(x, y); };
  auto fair = [&](int x, int y) { return open(x, y) && (!taken(x, y) || goal(x, y)); };
  auto find = [&](auto pass) { return search(me.x, me.y, pass, goal) >= 0; };
  bool found = !standsFirm() && (find([&](int x, int y) { return fair(x, y) && !antAt(x, y); }) ||
                                 find([&](int x, int y) { return open(x, y) && !antAt(x, y); }));
  if (!found && !find(fair) && !find(open)) return wait();
  return way[gy][gx] < 4 ? walk(way[gy][gx]) : wait();
}

// Reset windows: paint your own colour on turn 255 of every 256, reset on turn 256. Afterwards an ant
// that still stands on its colour knows the reset was refused. A healthy crew always refuses.
constexpr int WINDOW = 256, FALLBACK1 = 8192, FALLBACK2 = 14336;
inline bool windowAction(Action &out) {
  int t = me.T % WINDOW, end = me.T + (WINDOW - t) % WINDOW;
  if (t && t < WINDOW - 6) return false;
  bool healthy = me.phase == CREW && !me.abort;
  bool joins = me.phase == SPARE || me.phase == LATE || (me.phase == CREW && me.abort) ||
               end == FALLBACK1 || end == FALLBACK2;
  if (!isMaze() || healthy || !joins) return false;
  out = wait();
  if (!t) {
    if (!atStart() && foot == ownColour()) { me.act = RESET; out = reset(); }
  } else if (atStart()) {
    // From the start tile a reset could not be noticed: step off it, or miss this window.
    if (t < WINDOW - 1) for (int k = 0; k < 4 && me.act == STAY; k++) out = walk(k);
  } else if (t == WINDOW - 1 && foot != ownColour()) out = paint(ownColour());
  return true;
}
