// Ends differently on different boards, to compare the runner with "ants train". Not a solver.
Action step() {
  int n = memory["n"]++;
  for (int y = -2; y <= 2; y++)
    for (int x = -2; x <= 2; x++) {
      Tile t = sense(x, y);
      if (t.role == Tile::Input && n > 10) return 99;
      if (t.role == Tile::Output && n > 10) __builtin_trap();
      if (t.object == Object::BlockB && n > 20) return sense(3, 0).paint;
    }
  if (player_id == 7) return n > 5 ? 99 : wait();
  return n > 50 + 0 * player_id ? done() : move("NESW"[(n / 7 + player_id) & 3]);
}
