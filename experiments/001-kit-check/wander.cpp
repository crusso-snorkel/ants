// Exercises movement, paint, memory and neighbour reads. Not a solver.
Action step() {
  unsigned s = (unsigned)(int)memory["s"];
  if (!s) s = 2463534242u + 977u * (unsigned)player_id;
  for (int y = -2; y <= 2; y++)
    for (int x = -2; x <= 2; x++)
      if ((x || y) && sense(x, y).object == Object::Player) s += (unsigned)sense(x, y).memory["s"];
  if (!s) s = 1;
  s ^= s << 13; s ^= s >> 17; s ^= s << 5;
  memory["s"] = (int)s;
  memory["n"]++;
  if (s % 11 == 0) return paint((s >> 8) % 10);
  return move("NESW"[(s >> 16) & 3]);
}
