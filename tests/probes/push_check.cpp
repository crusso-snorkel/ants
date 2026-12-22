// Probe, not a solver: paint-checked pushing on featureless floor, abort relay and joint reset.
// Synthetic board from tests/check_protocol.py: ants 0-3 push east, ants 4 and 5 stand in the
// crate's lane out of the pushers' sight and leave later. Ant 3 starts a few tiles from its slot.
// Even turns push, odd turns paint. x,y is the believed position at the start of the turn.
constexpr int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
#ifndef PUSHES
#define PUSHES 24
#endif
Action step() {
  int T = ++memory["T"], kind = memory["k"], d = memory["d"];
  int here = sense(0, 0).paint;
  if (kind == 1) { memory["x"] += DX[d]; memory["y"] += DY[d]; }  // walk, uncontested here
  if (kind == 2) {  // push: we moved exactly if the paint underfoot is no longer the old one
    if (here != memory["was"]) { memory["x"] += DX[d]; memory["y"] += DY[d]; memory["n"]++; }
    else memory["fail"]++;
  }
  if (kind == 3) {  // reset: we went home exactly if we do not stand on our own colour
    if (here != 3 + player_id) { memory["x"] = 0; memory["y"] = 0; memory["n"] = 0; memory["e"]++; memory["ab"] = 0; }
    else memory["veto"]++;
  }
  memory["k"] = 0;
  // Abort relay: copy it from anyone in sight.
  if (player_id < 4) {
    bool seen = T == 60 && player_id == 0;
    for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++)
      if ((u || v) && sense(u, v).object == Object::Player && sense(u, v).memory["ab"]) seen = true;
    if (seen && !memory["ab"] && !memory["e"]) { memory["ab"] = 1; memory["at"] = T; }
  }
  auto walk = [&](int k) { memory["k"] = 1; memory["d"] = k; return move("NESW"[k]); };
  // Reset window: paint on 255, reset on 256. Ant 5 vetoes the first one.
  bool idle = player_id >= 4 || memory["ab"];
  if (idle && T % 256 == 255) return paint(3 + player_id);
  if (idle && T % 256 == 0 && !(player_id == 5 && T == 256)) { memory["k"] = 3; return reset(); }
  if (player_id >= 4) {
    int left = memory["y"];
    int base = memory["e"] ? 512 : 0;
    if (T - base > (player_id == 4 ? 40 : 90) && left != (player_id == 4 ? -4 : 4)) return walk(player_id == 4 ? 0 : 2);
    return done();
  }
  if (memory["ab"]) return wait();
  if (player_id == 3 && memory["x"] < 6 && memory["n"] == 0) return walk(1);  // walk to the slot
  if (memory["n"] >= PUSHES) return done();
  Tile next = sense(1, 0);
  if (next.object != Object::BlockA) return -1;  // the belief is broken: fail loudly
  if (T & 1) return here == next.paint ? paint(next.paint == 1 ? 2 : 1) : wait();
  memory["k"] = 2; memory["d"] = 1; memory["was"] = here;
  return move('E');
}
