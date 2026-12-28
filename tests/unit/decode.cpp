// Reads what the ants stored in a replay, with the solver's own code, and compares it with the real board.
// stdin: "W H N", H rows of tiles (a + code of src/codec.hpp), N starts "x y", then one line per memory:
// "ant count v0 v1 ...", the values in the order of KEYS. Prints one line per memory:
// T id x y (on the board) phase why epoch abort errors turn whole mapBits planned tilesWrong marksWrong unsure (whether a reset has just happened)
#include "fake_engine.hpp"
#include "ants.hpp"
#include "../../src/main.cpp"
#include <vector>
struct Values { const std::vector<int> &v; mutable size_t at = 0; int operator[](const char *) const { return at < v.size() ? v[at++] : 0; } };
int main() {
  int w, h, n, ant, count_;
  if (scanf("%d %d %d", &w, &h, &n) != 3) return 1;
  std::vector<std::string> rows(h);
  static char line[4096];
  for (auto &r : rows) { if (scanf("%4095s", line) != 1) return 1; r = line; }
  std::vector<int> sx(n), sy(n);
  for (int i = 0; i < n; i++) if (scanf("%d %d", &sx[i], &sy[i]) != 2) return 1;
  auto real = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? (int)WALL : rows[y][x] - 'a'; };
  std::vector<std::vector<long>> last(n);
  std::vector<int> tiles_(n), marks(n);
  // Floor that nobody can walk to: a finished map shows it as wall.
  std::vector<std::vector<char>> reach(h, std::vector<char>(w));
  std::vector<std::pair<int, int>> todo;
  if (sx[0] < w && sy[0] < h) { todo.push_back({sx[0], sy[0]}); reach[sy[0]][sx[0]] = 1; }  // ARC boards come without walls
  while (!todo.empty()) {
    auto [x, y] = todo.back(); todo.pop_back();
    for (int k = 0; k < 4; k++) {
      int a = x + DX[k], b = y + DY[k];
      if ((real(a, b) & 3) == FLOOR && !(real(a, b) & CRATE) && !reach[b][a]) { reach[b][a] = 1; todo.push_back({a, b}); }
    }
  }
  while (scanf("%d %d", &ant, &count_) == 2) {
    std::vector<int> v(count_);
    for (int &i : v) if (scanf("%d", &i) != 1) return 1;
    Values m{v};
    State s{};
    Reader<Values> r{m};
    fields(r, s);
    Extra x{};
    if (s.phase == DEPOT) extra(r, s, x);              // stands between the state and the map
    Soko k{};
    if (s.phase == SOKO) sokoExtra(r, s, k);
    flip(s.x, s.y, k.turn, 1023);                      // a turned map, see spin(): back to how the board is shown
    int ox = sx[s.frame < n ? s.frame : 0] - MID, oy = sy[s.frame < n ? s.frame : 0] - MID;
    std::vector<long> key{s.plan.pack, s.plan.parks, s.plan.crates, s.frame, s.box.x, s.box.y, s.box.w, s.box.h, s.hash, s.size, s.whole};
    if (key != last[ant]) {
      last[ant] = key; tiles_[ant] = marks[ant] = 0;
      for (int i = 0; i < s.size; i++) { int b; r(b, 8); code[i] = b; }
      codeSize = s.size;
      me.family = s.family;
      me.rough = s.rough; if (s.box.w) decode(s.box.w, s.box.h);
      // A map that the depot hands out is cut to what its readers may use: everything else in it is wall. Its floor must be real.
      const bool cut = s.rough || s.plan.hash && (s.plan.pack || (s.plan.parks && !s.plan.crates));
      for (int y = 0; y < s.box.h; y++) for (int x = 0; x < s.box.w; x++) {
        int c = cells[y][x], bx = s.box.x + x, by = s.box.y + y;
        flip(bx, by, k.turn, 1023); bx += ox; by += oy;
        const int t = real(bx, by);
        if (!c || (cut && (c & 3) == WALL)) continue;
        if ((c & 3) != (t & 3)) tiles_[ant] += !(s.whole && (c & 3) == WALL && !reach[by][bx]);
        else if (c != t && !(s.whole && (c & 3) == WALL)) marks[ant]++;
      }
      if (s.whole && !cut) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (reach[y][x]) {
        int a = x - ox - s.box.x, b = y - oy - s.box.y;
        if (a < 0 || b < 0 || a >= s.box.w || b >= s.box.h || (cells[b][a] & 3) != FLOOR) tiles_[ant]++;
      }
    }
    printf("%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", s.T, s.id, s.x + ox, s.y + oy, s.phase, s.why, s.epoch, s.abort, s.errors, s.phase == CREW ? s.turn : -1,
           s.whole, s.size * 8, s.plan.hash != 0, tiles_[ant], marks[ant], s.act == RESET && s.T % WINDOW == 1);
  }
}
