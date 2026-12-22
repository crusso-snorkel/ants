// Maze solver for one 4x4 crate. Design: docs/ideas/001-maze-design.md.
// Every other kind of board is recognised or given up on, and then every ant only waits.
#include "crew.hpp"

// Give up for good. The map in memory stays as it was, so neighbours can still read it.
Action halt(int why) {
  me.phase = HALT; me.why = why; me.act = STAY;
  save(me);
  return wait();
}

Action choose(bool stranger) {
  Action out;
  if (me.T == 1) return wait();  // nobody has published an ID yet
  if (windowAction(out)) return out;
#ifdef TEST_LATE
  if (me.id == 5 && me.T < TEST_LATE) return wait();
#endif
  if (me.phase == CREW) return crew();
  if (me.phase == SPARE) return spare();
  if (me.phase == LATE) return done();
  // Stand still for up to two turns when an ant from another frame is in sight, then walk on.
  me.sync = stranger ? (me.sync + 1) % 7 : 0;
  if (me.sync == 1 || me.sync == 2) return wait();
  return gather();
}

Action step() {
  load(memory, me);
  if (me.phase == HALT) return wait();
  if (!me.T) {
    me.x = me.y = me.sx = me.sy = MID;
    me.frame = me.id = player_id;
  }
  me.T++;
  look();
  settle();
  identify();
  if (me.family == PIANO || me.family == ARC) return halt(NOT_MAZE);
  if (!inside(me.x - 2, me.y - 2) || !inside(me.x + 2, me.y + 2)) return halt(MAP_FULL);
  unpack(memory, me.box, grid);
  bool stranger = merge();
  observe();
  if (me.phase == EXPLORE && me.errors) return halt(CONFLICT);
  Rect box = floorBox();
  if (!fits(box)) return halt(MAP_FULL);
  me.box = box;
  Action action = wait();
  if (adopt == me.frame) action = choose(stranger);
  pack(box);
  if (adopt != me.frame) {  // move everything to the other frame at once
    for (int *x : {&me.x, &me.sx, &me.box.x, &me.crate.x, &me.goal.x}) *x += shiftX;
    for (int *y : {&me.y, &me.sy, &me.box.y, &me.crate.y, &me.goal.y}) *y += shiftY;
    me.frame = adopt;
    if (!inside(me.x, me.y) || !inside(me.sx, me.sy) || !inside(me.box.x, me.box.y)) return halt(MAP_FULL);
  }
  save(me);
  return action;
}
