// Maze solver. Design: docs/ideas/001-maze-design.md and stage A of docs/ideas/002-shared-maps-design.md.
// Every other kind of board is recognised or given up on, and then every ant only waits.
#include "warehouse.hpp"

// Writes everything back: state, then map. Positions count in the frame again.
Action finish(Action action) {
  unlay();
  Writer w;
  if (me.phase == DEPOT && !seated() && ex.role != CARRY && me.size * 8 > roomBits()) dropMap();  // the last resort: a load may go, what a seated ant keeps never
  fields(w, me);
  if (me.phase == DEPOT) extra(w, me, ex);
  if (me.phase == SOKO) sokoExtra(w, me, soko);
  for (int i : upTo{me.size}) { int b = raw[i]; w(b, 8); }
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

// ---- The other families: each gets the ant as soon as it is known, with a memory and limits of its own ----


inline void tooLate() { me.phase = LATE; me.why = NONE; me.plan = Plan{}; me.present = 0; }
// Walks about without a map, to meet others or to see what kind of board this is.
Action roam() {
  unsigned dice = roll(me.id * 31 + me.T / 24) >> 20;
  for (int i = 0; i < 4 && me.act == STAY; i++) walk((dice + i) & 3);
  return finish(acted());
}
// Without a map or a plan of use: agrees if there is a crew, and stays out of the way of crates.
Action stand(bool agrees) {
  if (me.family == PIANO && me.phase == LATE && !me.box.w) {
    int ax = 0, ay = 0, hot = 0, best = -999, bd = -1;
    for (int i : upTo{nears}) if (near[i].s.phase != LATE) { ax += near[i].u; ay += near[i].v; hot = 1; }
    if (!hot && by(me.x, me.y, me.sx, me.sy, 6)) { ax = me.sx - me.x; ay = me.sy - me.y; hot = 1; }
    for (int v : upTo{5}) for (int u : upTo{5}) if (!hot && view[v][u] == Object::BlockA) { ax += u - 2; ay += v - 2; hot = 1; }
    if (hot) for (int d : upTo{4}) if (view[2 + DY[d]][2 + DX[d]] == Object::Empty)
      if (int sc = -(DX[d] * ax + DY[d] * ay) * 2 - (d == (me.dir ^ 2)); sc > best) { best = sc; bd = d; }
    if (bd >= 0) return finish(walk(bd));
  } else if (openMap()) backOff();
  return finish(agrees && me.act != WALK ? done() : acted());
}

Action step() {
  Reader<ants::Memory> r{memory};
  fields(r, me);
  if (me.phase == DEPOT) extra(r, me, ex);
  if (me.phase == SOKO) sokoExtra(r, me, soko);
  if (me.phase == HALT) return wait();
  for (int i : upTo{me.size}) { int b; r(b, 8); raw[i] = b; }
  const bool first = !me.T;
  const int was = me.family;
  if (first) {
    me.x = me.y = me.sx = me.sy = MID;
    me.frame = me.id = player_id;
  }
  me.T++;
  look();
  settle();
  // One reset leaves the paint of the last attempt, which would look like a crew at work. A second one
  // in a row clears it. The first was joint, so everyone knows about it now and calls this one too.
  if (unsure) me.act = RESET;
  if (wasReset || unsure) return finish(reset());
  for (int v : upTo{5}) for (int u : upTo{5}) { if (ground[v][u] >= Tile::Input) me.family = ARC; if (view[v][u] == Object::BlockA && me.family == UNKNOWN) me.family = SOLIDS; }
  if (me.id < IDS) me.roster |= 1 << me.id;
  for (int i : upTo{nears}) { State &o = near[i].s; me.roster |= o.roster; if (o.family > me.family) me.family = o.family; if ((o.why == CRATE_SHAPE || o.why == NO_ROUTE) && me.phase == EXPLORE && o.phase == EXPLORE && o.epoch == me.epoch) me.why = o.why; }
  if (me.id >= IDS && me.family == PIANO) me.roster |= 32;
  bool other = me.family == ARC;                  // or whoever is near has given Piano up
#ifdef TEST_ROAM
  other |= me.family == PIANO;
#endif
  for (int i : upTo{nears}) other |= me.family == PIANO && near[i].s.phase == HALT;
  if (other) {
    const int mid = LIMITS[me.family].mid;
    if (me.family != was) shift(me, mid - me.sx, mid - me.sy);
#ifdef TEST_ROAM
    int k = me.T / 40 % 8 < 7 ? me.id & 3 : me.id + 1 & 3;
    for (int i = 0; i < 4 && me.act == STAY; i++) walk((k + i) & 3);
    return finish(me.act == WALK ? move("NESW"[me.dir]) : wait());
#endif
    return halt(NOT_MAZE);
  }
  // From here on: mazes, and Sokoban until it has a plan.
  if (me.x < 8 || me.y < 8 || me.x > 1015 || me.y > 1015) return halt(MAP_FULL);
  if (me.id >= (me.family == PIANO ? LIMITS[PIANO].ids : IDS)) return me.family == UNKNOWN ? roam() : halt(NOT_MAZE);  // goes and finds out
  if (me.phase == SOKO && isMaze()) {              // a fifth ant: a maze after all
    if (soko.crates) soko.job = REST; else me.phase = EXPLORE;  // the map is still good, unless crates have moved
  }
  if (me.phase == SOKO && me.family == PIANO && me.roster > FIVE && !isPackCrew()) { enterDepot(); return finish(wait()); }
  if (me.phase == SOKO && (soko.job || isPackCrew())) return finish(joinsWindow() ? takeWindow() : (soko.job ? warehouse() : (openMap() ? (reach(me.x, me.y, freeFloor), meet()) : wait())));
#ifdef TEST_CONFLICT
  if (me.T == TEST_CONFLICT && me.id == 2) me.errors = 1;
#endif
  // Conflicting maps: the position may be wrong. Touch no map, go where a reset can be noticed, and take part in it.
  auto lost = [] {
    me.phase = LOST; me.why = CONFLICT;
    for (int i : upTo{nears}) if (near[i].s.phase == DEPOT && near[i].s.epoch == me.epoch) {  // it can say where I am
      me.phase = DEPOT; me.why = NONE; relocate();
      return finish(wait());
    }
    if (joinsWindow()) return finish(takeWindow());
    if (!isMaze() && crewLeft() == false) return roam();  // it may still hear that this is a maze, and then it may vote
    return stand(crewLeft());
  };
  if (me.phase == LOST || (me.phase == EXPLORE && me.errors)) return lost();
  bool window = joinsWindow(), late = false;
  if (me.phase == LATE && !me.trail) crewLeft();
  // Paint of a crew is as good a sign as the crew itself: from now on crates may have moved, so what this
  // ant sees must not go into a map that others plan with. An ant that has the word to leave leaves below.
  if (me.phase == EXPLORE && isMaze() && !me.plan.go && !me.plan.pack) late = crewLeft() || (me.trail && (!me.why || me.why == MAP_FULL));
  if (late) { tooLate(); }
  if (window) return finish(me.T == 1 ? wait() : takeWindow());
#ifdef TEST_LATE
  if (me.id == 5 && me.T < TEST_LATE) { compareFrames(); return finish(wait()); }
#endif
  // done() only once there is a sign of a crew: then the crew decides when the puzzle is solved.
  if (me.phase == LATE) return stand(me.trail);
  // Once a pusher has given up, the whole team waits for the next reset.
  if (me.phase == SPARE) for (int i : upTo{nears}) me.abort |= near[i].s.epoch == me.epoch && near[i].s.abort;
  if (me.phase == SPARE && me.abort) return finish(wait());
  // One whose way to its place is barred for good agrees every fourth turn. That is enough, for all others always do.
  if (me.phase == SPARE && !me.plan.crates && me.T > me.last + 400 && !(me.T & 3)) return finish(done());
  if (me.phase == SPARE) return finish(parked() ? done() : openMap() ? spare() : done());
  if (me.phase == CREW) return finish(me.abort || !openMap() ? wait() : crew());

  if (me.phase == EXPLORE && me.plan.pack) return finish(muster());
  if (me.phase == DEPOT) return finish(depot());
  // To stage B: whoever meets it, and whoever has been without a plan for so long that stage A will not come to one.
  if (!me.plan.hash && me.T > 1) {
    bool enter = me.T > me.born * WINDOW + STALL_FROM - WINDOW / 2 && isMaze() && !me.present && (!me.why || me.why == MAP_FULL || me.why == NO_ROUTE);
    for (int i : upTo{nears}) enter |= near[i].s.phase == DEPOT && near[i].s.epoch == me.epoch;
    enter |= !me.id && me.why == MAP_FULL && isMaze();
    enter |= me.family == PIANO && (me.roster > FIVE || me.id >= 5);
    if (enter) { enterDepot(); return finish(wait()); }
  }
  // A full memory, and it may still be no maze. Ant 0 goes home while it knows the way: a depot can only begin there.
  auto full = [] { return !me.id && !me.frame && openMap() ? goTo(MID - baseX, MID - baseY, 1) : wait(); };
  compareFrames();
  // A seated ant has a finished map, so it only has to watch the others. The same for an ant that waits.
  bool calm = adopt == me.frame && me.whole && (me.present || me.why);
  if (!calm) {
    bool fits = updateMap();
    if (opened) turnPins(true);
    if (me.errors) return lost();
    if (me.phase == SOKO && changed) me.last = me.T;  // still finding out
    if (!fits && (!me.why || me.why == MAP_FULL)) {
      if (isMaze()) { enterDepot(); return finish(wait()); }
      if (me.family <= SOLIDS && me.phase != SOKO && opened && !me.why && me.id) { readMap(); observe(); storeNear(WANDER_BITS); fits = true; }
    }
    if (!fits && me.phase == SOKO) { soko.job = REST; return finish(wait()); }  // and asks for a reset from now on
    if (!fits) me.why = me.why ? me.why : MAP_FULL;
    if (moved) {                                  // only on mazes: a crew has pushed a crate
      tooLate();
      return finish(wait());
    }
    if (adopt != me.frame && openMap()) {         // move everything to the other frame at once
      baseX += shiftX; baseY += shiftY; me.frame = adopt;
      if (me.present) me.present = me.id < IDS ? 1 << me.id : 0;  // who was present in the old frame says nothing here
      if (me.box.w) me.hash = hashGrid(me.box, baseX, baseY);
      return finish(wait());
    }
    if (!fits) return finish(full());
  }
  if (me.T == 1) return finish(wait());           // nobody has published an ID yet
  // Stand still for up to two turns when an ant from another frame is in sight, then walk on.
  me.sync = stranger ? (me.sync + 1) % 7 : 0;
  if (me.sync == 1 || me.sync == 2) return finish(wait());
  if (me.present) return finish(agree());
  return finish(me.why == MAP_FULL ? full() : me.why ? wait() : gather());
}
