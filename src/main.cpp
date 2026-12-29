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
  dropMap(); me.present = 0; me.plan = Plan{};
  return finish(wait());
}

// ---- The other families: each gets the ant as soon as it is known, with a memory and limits of its own ----


inline void tooLate() { me.phase = LATE; me.why = NONE; me.plan = Plan{}; me.present = 0; }
// Walks about without a map, to meet others or to see what kind of board this is.
Action roam() { return finish(drift()); }
constexpr int MOST_INSIDE = 16;                   // no wall inside the board is longer, in tiles
// Without a map or a plan of use: agrees if there is a crew, and stays out of the way of crates.
Action stand(bool agrees) {
  if (me.family == PIANO && me.phase == LATE && !me.box.w) {
    // One that is not needed walks to the wall around the board, for there it is in nobody's way, and stays. Walls inside look just like it, but they end
    // soon: me.noticed counts the steps straight on along one. It gets out of the way of pieces and of whoever is at work, only
    // from a piece into a corridor, and all agree every now and then, whatever they do.
    if (!(me.T & 15) && agrees) return finish(done());
    int ax = 0, ay = 0, bx = 0, by_ = 0, near_ = 0, best = -9999, bd = -1;
    auto wall = [](int u, int v) { return u >= 0 && v >= 0 && u < 5 && v < 5 && view[v][u] == Object::Wall; };
    auto tight = [&](int u, int v) { return ((wall(u - 1, v) || wall(u - 2, v)) && (wall(u + 1, v) || wall(u + 2, v))) || ((wall(u, v - 1) || wall(u, v - 2)) && (wall(u, v + 1) || wall(u, v + 2))); };
    auto flee = [&](int u, int v, int much) { if (u) ax += u > 0 ? much : -much; if (v) ay += v > 0 ? much : -much; near_ = 1; };
    for (int i : upTo{nears}) if (near[i].s.phase != LATE) flee(near[i].u, near[i].v, 6);
    for (int i : upTo{25}) {
      if (view[i / 5][i % 5] == Object::BlockA) { flee(i % 5 - 2, i / 5 - 2, 1); bx += i % 5 - 2; by_ += i / 5 - 2; }
      if (ground[i / 5][i % 5] == Tile::Target) flee(i % 5 - 2, i / 5 - 2, 1);
    }
    if (near_) for (int i : upTo{25}) if (wall(i % 5, i / 5)) flee(i % 5 - 2, i / 5 - 2, 2);  // not into a dead end
    const int across = !bx && !by_ ? -1 : steps(bx, 0) > steps(by_, 0);  // the ways past a piece, 0: east and west, for whoever runs ahead of it ends up where it goes
    const int home_ = roll(me.id) >> 30, in = tight(2, 2);
    int &along = me.noticed, side = -1;
    for (int d : upTo{4}) if (wall(2 + DX[d], 2 + DY[d]) && (side < 0 || d == home_)) side = d;
    if (near_ || side < 0) along = 0;
    else if (along < MOST_INSIDE) {
      int d = side + (me.id & 1 ? 1 : 3) & 3;
      auto shut = [&](int d) { return view[2 + DY[d]][2 + DX[d]] != Object::Empty; };
      if (wall(2 + DX[d], 2 + DY[d]) || (!in && tight(2 + DX[d], 2 + DY[d]))) { along = 0; if (d = side ^ 2; shut(d)) d = me.dir ^ 2; }  // a corner, or a corridor
      else if (shut(d)) d ^= 2;
      along++;
      return finish(walk(d));
    }
    for (int d : upTo{4}) {
      const int u = 2 + DX[d], v = 2 + DY[d];
      const bool narrow = !in && tight(u, v);
      if (view[v][u] != Object::Empty || ground[v][u] > ground[2][2]) continue;  // and never onto the goals
      const bool past = across >= 0 && d % 2 != across && (me.T / 8 + me.id) % 3;  // one way until that is shut, and then the other, and now and then ahead, for it may stand between its arms
      const int sc = (past ? 200 + 100 * (d == me.dir) : -4 * (DX[d] * ax + DY[d] * ay) + 6 * (d == home_) - 9 * (d == (me.dir ^ 2))) + (roll(me.id * 17 + me.T / 8 * 5 + d) >> 29) - 500 * narrow;
      if (sc > best) { best = sc; bd = d; }
    }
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
#ifdef TEST_ROAM
  const int was = me.family;
#endif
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
#ifdef TEST_ROAM
    const int mid = me.family == ARC ? 2048 : MID;
    if (me.family != was) shift(me, mid - me.sx, mid - me.sy);
    int k = me.T / 40 % 8 < 7 ? me.id & 3 : me.id + 1 & 3;
    for (int i = 0; i < 4 && me.act == STAY; i++) walk((k + i) & 3);
    return finish(me.act == WALK ? move("NESW"[me.dir]) : wait());
#endif
    return halt(NOT_MAZE);
  }
  // From here on: mazes, and Sokoban until it has a plan.
  if (me.x < 8 || me.y < 8 || me.x > 1015 || me.y > 1015) return halt(MAP_FULL);
  if (me.id >= (me.family == PIANO ? 60 : IDS)) return me.family == UNKNOWN ? roam() : halt(NOT_MAZE);  // goes and finds out
  // A pusher can start sealed in by crates and walls. Before the crew scatters,
  // relay that fact (abort) up to three hops, starting again after each reset.
  if (int t = me.T - me.born * WINDOW; me.phase == EXPLORE && t >= 2 && t <= 10) {
    if (me.family == SOLIDS && me.roster < 16 && nears) {
      if (t <= 5) {
        bool shut = true, beside = false;
        for (int k : upTo{4}) {
          Object o = view[2 + DY[k]][2 + DX[k]];
          beside |= o == Object::BlockA;
          shut &= o == Object::BlockA || o == Object::Wall;
        }
        for (int i : upTo{nears}) shut |= near[i].s.abort;
        me.abort = shut && beside;
        if (beside && t < 5) return finish(wait());
      }
      // Only try pushes from the starting formation. A change underfoot tells
      // all four to stop at once. Nobody shares a map from before the push.
      if (me.abort && me.roster == 15 && t < 10 && !me.pushed) {
        if (t == 5) { dropMap(); return finish(paint(3)); }
        int k = t - 6;
        if (!crateAt(me.x + DX[k], me.y + DY[k])) return finish(wait());
        me.act = PUSH; me.dir = k; me.foot = foot + 1;
        return finish(go(k));
      }
    }
    if (me.pushed) me.trail = 1;
    me.abort = 0;
  }
  if (me.phase == SOKO && isMaze()) {              // a fifth ant: a maze after all
    if (soko.crates || soko.turn) soko.job = REST; else { me.phase = EXPLORE; me.last = me.T; me.born = me.T / WINDOW; }  // the map is still good, unless crates have moved
  }
  if (me.rough && (isMaze() || me.family != SOLIDS)) dropMap();
  if (me.phase == SOKO && me.family == PIANO && me.roster > FIVE && !isPackCrew()) { enterDepot(); return finish(wait()); }
  if (me.phase == SOKO && (soko.job || isPackCrew())) {
    if (joinsWindow()) return finish(takeWindow());
    if (soko.job) return finish(warehouse());
    if (!openMap()) { me.why = NO_ROUTE; return finish(leaveIt()); }
    return finish(me.wrong == INSPECTION ? inspect() : meet());
  }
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
    if (!isMaze() && !crewLeft()) return roam();  // it may still hear that this is a maze, and then it may vote
    return stand(crewLeft());
  };
  if (me.phase == LOST || (me.phase == EXPLORE && me.errors)) return lost();
  bool window = joinsWindow(), late = false;
  if (me.phase == LATE && !me.trail) crewLeft();
  // Paint of a crew is as good a sign as the crew itself: from now on crates may have moved, so what this
  // ant sees must not go into a map that others plan with. An ant that has the word to leave leaves below.
  if (me.phase == EXPLORE && isMaze() && !me.plan.go && !me.plan.pack) late = crewLeft() || (me.trail && (!me.why || me.why == MAP_FULL));
  if (late) tooLate();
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
    const int old = me.hash;
    bool fits = updateMap();
    if (opened) turnPins(true);
    if (me.errors) return lost();
    // Back onto the rough map, as if there were floor wherever I see no wall. If that takes long, it begins a new one.
    if (astray) { soko.since = me.T; if (!(me.T & 63)) dropMap(); return finish(towards(search(me.x, me.y, [](int x, int y) { return !inView(x, y) || seenAt(x, y) == Object::Empty; }, floorAt))); }
    if (me.phase == SOKO && changed && (!me.rough || me.hash != old)) me.last = me.T;  // still finding out. What a rough map leaves out is seen again each time
    if (!fits && (!me.why || me.why == MAP_FULL)) {
      if (isMaze()) { enterDepot(); return finish(wait()); }
      if (me.family <= SOLIDS && me.phase != SOKO && opened && !me.why && (me.id || me.rough)) { readMap(); observe(); storeNear(me.rough ? ROUGH_BITS : WANDER_BITS); fits = true; }
    }
    if (!fits && me.phase == SOKO) { soko.job = REST; return finish(wait()); }  // and asks for a reset from now on
    if (!fits && !me.why) me.why = MAP_FULL;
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
