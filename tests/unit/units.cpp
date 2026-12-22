// Unit checks of the solver under address and undefined-behaviour sanitizers. Run by tests/test_units.py.
#include "fake_engine.hpp"
#include "ants.hpp"
#include "../../src/main.cpp"
#include <fstream>
#include <vector>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static void clearView() { for (auto &t : tiles) t = FakeTile{}; }
static State read(int ant) { int was = current; current = ant; State s; load(memory, s); current = was; return s; }
static void write(int ant, State &s) { int was = current; current = ant; save(s); current = was; }
static void put(int ant, int dx, int dy) { tiles[12 + 5 * dy + dx].object = 4; tiles[12 + 5 * dy + dx].ant = ant; }
static State fresh(int id, int x, int y) {
  State s{};
  s.T = 10; s.x = x; s.y = y; s.sx = s.sy = MID; s.frame = s.id = id; s.family = SOLIDS;
  return s;
}

// Fix 1: boxes that leave the grid, both in a neighbour's memory and after our own frame change.
static void bounds() {
  int cases = 0, halts = 0;
  for (int x : {0, 3, 4, 100, 135, 150, 200, 255}) for (int y : {0, 3, 80, 140, 255}) for (int w : {0, 1, 3, 29, 60, 127}) {
    clearView(); memories[0].clear(); memories[1].clear();
    State other = fresh(0, 80, 80), mine = fresh(1, 80, 80);
    other.box = {x, y, w, 14}; other.crate = {x, y, 4, 4}; other.goal = {y, x, 4, 4};
    write(0, other); write(1, mine); put(0, 1, 0); current = 1;
    step();
    State s = read(1); cases++;
    CHECK(s.phase == HALT || s.box.w == 0 || validBox(s.box));
  }
  // Our own box is fine, but the frame to adopt moves its far corner, or its near corner, off the grid.
  for (int shift : {-120, -76, -73, -40, 0, 40, 60, 70, 76, 120}) for (int axis : {0, 1}) {
    clearView(); memories[0].clear(); memories[1].clear();
    State mine = fresh(1, 80, 80);
    write(1, mine); current = 1;
    step();                                         // stores the 5x5 view as a 7x7 box
    State other = fresh(0, 81 + (axis ? 0 : shift), 80 + (axis ? shift : 0));
    other.T = 11;
    if (other.x < 0 || other.x > 255 || other.y < 0 || other.y > 255) continue;
    write(0, other); put(0, 1, 0);
    step();
    State s = read(1); cases++;
    CHECK(s.phase == HALT || (s.frame == 0 && validBox(s.box) && s.x == 80 + (axis ? 0 : shift)));
    halts += s.phase == HALT;
    // The low edge must not be refused when it is legal: floor may start exactly at EDGE.
    if (shift == -73) CHECK(s.phase != HALT);
    if (shift == -76) CHECK(s.phase == HALT);
  }
  CHECK(halts >= 4);
  printf("bounds: %d cases, %d refused frame changes\n", cases, halts);
}

// Fix 2: a crate with holes must never look like a crate that a crew has moved.
static void shapes() {
  const char *odd[][4] = {{"####", "####", "##..", "##.."}, {"####", "#..#", "#..#", "#..#"}, {".##.", "####", "####", ".##."}, {"#...", "#...", "#...", "####"}, {"####", "####", "####", "####"}};
  for (int c = 0; c < 5; c++) {
    clearView(); memories[0].clear(); current = 0;
    bool late = false;
    State s = fresh(0, 0, 0);
    s.roster = 63; s.sx = 70;
    // Teleport all round the crate, looking from every free tile within two of it.
    for (int round = 0; round < 2; round++) for (int y = 77; y <= 85; y++) for (int x = 77; x <= 85; x++) {
      auto crate = [&](int a, int b) { return a >= 80 && b >= 80 && a < 84 && b < 84 && odd[c][b - 80][a - 80] == '#'; };
      if (crate(x, y)) continue;
      s.x = x; s.y = y; s.act = STAY; s.T = 11;
      write(0, s);
      for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) tiles[12 + 5 * v + u] = FakeTile{0, crate(x + u, y + v) ? 2 : 0};
      tiles[12].object = 4;
      step(); s = read(0);
      late |= s.phase == LATE;
      CHECK(s.phase != HALT);
    }
    CHECK(!late);
    if (c < 4) CHECK(s.why == CRATE_SHAPE);
    if (c == 4) {                                   // solid: once it has moved, the ant is late
      CHECK(!s.why && (s.solid & RIM) == RIM);
      s.x = 79; s.y = 81; write(0, s); clearView(); tiles[12].object = 4;
      step(); CHECK(read(0).phase == LATE);
    }
  }
  printf("shapes: 4 odd crates never late, 1 solid crate late after it moved\n");
}

// Fix 3: an ant with a conflict still answers resets, and starts afresh after one.
static void conflict() {
  clearView(); memories[0].clear(); current = 0;
  State s = fresh(0, 90, 90);
  s.T = 100; s.errors = 1; s.roster = 63; s.frame = 0;
  write(0, s); tiles[12].object = 4;
  CHECK(step() == wait()); CHECK(read(0).phase == LOST);
  s = read(0); s.T = 254; write(0, s);
  CHECK(step() == paint(3)); tiles[12].paint = 3;
  CHECK(step() == reset()); tiles[12].paint = -1;
  step(); s = read(0);
  CHECK(s.phase == EXPLORE && s.epoch == 1 && !s.errors && !s.why);
  printf("conflict: lost, resets, explores again\n");
}

// Fix 4: no paint and no reset at any window once the board is known to be unsupported.
static void windows() {
  for (int why : {NONE, CRATE_SHAPE, NO_ROUTE}) for (int T : {8190, 8191, 14334, 14335, 254, 255}) {
    clearView(); memories[0].clear(); current = 0;
    State s = fresh(0, 90, 90);
    s.T = T; s.roster = 63; s.why = why;
    write(0, s); tiles[12].object = 4; tiles[12].paint = T % 2 ? 3 : -1;
    Action a = step();
    if (why || T < 8000) CHECK(a != reset() && a < paint(0));
    else CHECK(a == (T % 2 ? reset() : paint(3)));
  }
  printf("windows: only supported boards use the fallback\n");
}

// Fix 5: a route that needs more than 15 legs, on a board given as text. Replays the legs.
static void route(const char *file) {
  std::ifstream in(file);
  std::vector<std::string> rows; std::string line;
  while (std::getline(in, line)) rows.push_back(line);
  me = State{};
  for (auto &row : grid) for (auto &t : row) t = 0;
  for (int y = 0; y < (int)rows.size(); y++) for (int x = 0; x < (int)rows[y].size(); x++) {
    char c = rows[y][x];
    grid[y + 20][x + 20] = c == '#' ? 2 : 1;
    if (c == '$') me.crate.add(x + 20, y + 20);
    if (c == '.') me.goal.add(x + 20, y + 20);
  }
  me.box = floorBox();
  int hx = 0, hy = 0;                               // any floor tile clear of the crate
  for (int y = 20; y < 140 && !hx; y++) for (int x = 20; x < 140 && !hx; x++)
    if (floorAt(x, y) && (abs(x - me.crate.x) > 7 || abs(y - me.crate.y) > 7)) { hx = x; hy = y; }
  CHECK(planRoute(me, hx, hy));
  int x = me.crate.x, y = me.crate.y, pushes = 0;
  alongRoute(me, [&](int a, int b) {
    x = a; y = b; pushes++;
    for (int i = 0; i < 16; i++) CHECK(floorAt(a + i % 4, b + i / 4));
  });
  CHECK(x == me.goal.x && y == me.goal.y);
  State keep = me; current = 0; write(0, keep); State back_ = read(0);
  CHECK(back_.legs == keep.legs);
  for (int i = 0; i < keep.legs; i++) CHECK(back_.side[i] == keep.side[i] && back_.len[i] == keep.len[i]);
  printf("route %s: %d legs, %d pushes\n", file, me.legs, pushes - 1);
}

int main(int argc, char **argv) {
  bounds(); shapes(); conflict(); windows();
  for (int i = 1; i < argc; i++) route(argv[i]);
  puts("ok");
}
