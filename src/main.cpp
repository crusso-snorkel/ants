// Maze solver. Design: docs/ideas/001-maze-design.md and stage A of docs/ideas/002-shared-maps-design.md.
// Every other kind of board is recognised or given up on, and then every ant only waits.
#include "crew.hpp"

// Writes everything back: state, then map. Positions count in the frame again.
Action finish(Action action) {
  shift(me, baseX, baseY);
  baseX = baseY = 0;
  Writer w;
  fields(w, me);
  for (int i = 0; i < me.size; i++) { int b = raw[i]; w(b, 8); }
  if (w.at > CAPACITY) {                          // cannot happen while plans are checked for size
    me = State{}; me.T = 1; me.phase = HALT; me.why = MAP_FULL;
    w = Writer{}; fields(w, me);
    action = wait();
  }
  memory.clear();
  for (int i = 0; i * 31 < w.at; i++) { char k[2] = {KEYS[i], 0}; memory[k] = (int)outgoing[i]; }
  return action;
}
// Give up for good.
Action halt(int why) {
  me.phase = HALT; me.why = why; me.act = STAY;
  me.box = Rect{}; me.size = me.whole = me.hash = 0; me.present = 0; me.plan = Plan{};
  return finish(wait());
}

Action step() {
  Reader<ants::Memory> r{memory};
  fields(r, me);
  if (me.phase == HALT) return wait();
  for (int i = 0; i < me.size; i++) { int b; r(b, 8); raw[i] = b; }
  bool first = !me.T;
  if (first) {
    me.x = me.y = me.sx = me.sy = MID;
    me.frame = me.id = player_id;
  }
  me.T++;
  look();
  if (first) me.home = wallsInView();
  settle();
  // One reset leaves the paint of the last attempt, which would look like a crew at work. A second one
  // in a row clears it. The first was joint, so everyone knows about it now and calls this one too.
  if (wasReset) return finish(reset());
  identify();
  if (me.family == PIANO || me.family == ARC || me.id >= IDS) return halt(NOT_MAZE);
  if (me.x < 8 || me.y < 8 || me.x > 1015 || me.y > 1015) return halt(MAP_FULL);
#ifdef TEST_CONFLICT
  if (me.T == TEST_CONFLICT && me.id == 2) me.errors = 1;
#endif
  // Conflicting maps: the position may be wrong. Touch no map, go where a reset can be noticed, and take part in it.
  auto lost = [] {
    me.phase = LOST; me.why = CONFLICT;
    if (joinsWindow()) return finish(takeWindow());
    return finish(crewLeft() ? done() : stepClear());
  };
  if (me.phase == LOST || (me.phase == EXPLORE && me.errors)) return lost();
  bool window = joinsWindow(), late = false;
  if (me.phase == LATE && !me.trail) crewLeft();
  // Paint of a crew is as good a sign as the crew itself: from now on crates may have moved, so what this
  // ant sees must not go into a map that others plan with. An ant that has the word to leave leaves below.
  if (me.phase == EXPLORE && isMaze() && !me.plan.go) late = crewLeft() || (me.trail && (!me.why || me.why == MAP_FULL));
  if (late) { me.phase = LATE; me.why = NONE; me.plan = Plan{}; me.present = 0; }
  if (window) return finish(me.T == 1 ? wait() : takeWindow());
#ifdef TEST_LATE
  if (me.id == 5 && me.T < TEST_LATE) { compareFrames(); return finish(wait()); }
#endif
  // done() only once there is a sign of a crew: then the crew decides when the puzzle is solved.
  if (me.phase == LATE) return finish(me.trail ? done() : wait());
  // Once a pusher has given up, the whole team spreads out until the next reset.
  if (me.phase == SPARE) for (int i = 0; i < nears; i++) me.abort |= near[i].s.epoch == me.epoch && near[i].s.abort;
  if (me.phase == SPARE && me.abort) return finish(openMap() ? stepClear(true) : wait());
  if (me.phase == SPARE) return finish(parked() ? done() : openMap() ? spare() : done());
  if (me.phase == CREW) return finish(!openMap() ? wait() : me.abort ? stepClear(true) : crew());

  compareFrames();
  if (windowTurn()) adopt = me.frame;             // changing frame now would miss a reset
  // A seated ant has a finished map, so it only has to watch the others. The same for an ant that waits.
  bool calm = adopt == me.frame && me.whole && (me.present || me.why);
  if (!calm) {
    bool fits = updateMap();
    if (me.errors) return lost();
    if (!fits) me.why = me.why ? me.why : MAP_FULL;
    if (moved) {                                  // only on mazes: a crew has pushed a crate
      me.phase = LATE; me.why = NONE; me.plan = Plan{}; me.present = 0;
      return finish(wait());
    }
    if (adopt != me.frame && openMap()) {         // move everything to the other frame at once
      baseX += shiftX; baseY += shiftY; me.frame = adopt;
      if (me.present) me.present = 1 << me.id;    // who was present in the old frame says nothing here
      if (me.box.w) me.hash = hashGrid(me.box, baseX, baseY);
      return finish(wait());
    }
    if (!fits) return finish(wait());
  }
  if (me.T == 1) return finish(wait());           // nobody has published an ID yet
  // Stand still for up to two turns when an ant from another frame is in sight, then walk on.
  me.sync = stranger ? (me.sync + 1) % 7 : 0;
  if (me.sync == 1 || me.sync == 2) return finish(wait());
  if (me.present) return finish(agree());
  return finish(me.why ? wait() : gather());
}
