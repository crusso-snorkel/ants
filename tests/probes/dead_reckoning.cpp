// Probe, not a solver: can an ant always know its own position from local sight alone?
// Ants crowd together on purpose to provoke contested tiles. x,y is the believed position at the
// start of the turn. tests/check_probes.py compares it with the replay.
constexpr int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
Action step() {
  // Settle last turn's move. d = direction + 1, or 0 if we stayed on purpose.
  int d = memory["d"];
  if (d) {
    int k = d - 1;
    bool failed = false;
    Tile t = sense(DX[k], DY[k]);
    // We failed only if a lower ID that stood beside our tile also claimed it. Then some lower
    // ID is standing on it now, one tile ahead of us.
    if (t.object == Object::Player && t.memory["i"] - 1 < player_id && t.memory["d"]) {
      int id = t.memory["i"] - 1, e = t.memory["d"] - 1;
      // Rivals seen last turn, five bits each, by the side of our tile they stood on.
      int from = (e + 2) & 3;  // it entered moving e, so it stood on the opposite side
      failed = ((memory["r"] >> (6 * from)) & 63) == id + 1;
    }
    if (failed) memory["f"]++;
    else { memory["x"] += DX[k]; memory["y"] += DY[k]; }
  }
  unsigned s = (unsigned)(int)memory["s"];
  if (!s) s = 88172645u + 7919u * (unsigned)player_id;
  s ^= s << 13; s ^= s >> 17; s ^= s << 5;
  memory["s"] = (int)s;
  memory["i"] = player_id + 1;
  int k = (s >> 8) & 3;
  // Half the time, head for another ant in sight.
  if (s & 1)
    for (int y = -2; y <= 2; y++)
      for (int x = -2; x <= 2; x++)
        if ((x || y) && sense(x, y).object == Object::Player && ((s >> 12) & 1))
          k = x > 0 ? 1 : x < 0 ? 3 : y > 0 ? 2 : 0;
  memory["d"] = 0;
  if (sense(DX[k], DY[k]).object != Object::Empty) return wait();
  int rivals = 0;
  for (int j = 0; j < 4; j++) {
    int x = DX[k] + DX[j], y = DY[k] + DY[j];
    if (!x && !y) continue;
    Tile t = sense(x, y);
    // On the first turn no neighbour has published an ID yet, so nobody moves then.
    if (t.object == Object::Player) rivals |= t.memory["i"] << (6 * j);
  }
  if (memory["n"]++ == 0) return wait();
  memory["d"] = k + 1;
  memory["r"] = rivals;
  return move("NESW"[k]);
}
