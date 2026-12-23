// Unit checks of the solver under address and undefined-behaviour sanitizers. Run by tests/test_units.py.
#include "fake_engine.hpp"
#include "ants.hpp"
#include "../../src/main.cpp"
#include <random>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static std::mt19937 rng(1);
static int pick(int n) { return (int)(rng() % (unsigned)n); }

// Every turn starts with fresh C++ state in the engine.
static void forget() { me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; codeSize = 0; __builtin_memset(grid, 0, sizeof grid); }
static Action turn(int ant) { forget(); current = ant; return step(); }
static void clearView() { for (auto &t : tiles) t = FakeTile{}; tiles[12].object = 4; }
static void put(int ant, int dx, int dy) { tiles[12 + 5 * dy + dx].object = 4; tiles[12 + 5 * dy + dx].ant = ant; }
static void store(int ant, State s) {
  Writer w; fields(w, s);
  for (int i = 0; i < s.size; i++) { int b = raw[i]; w(b, 8); }
  memories[ant].clear();
  for (int i = 0; i * 31 < w.at && i < VALUES; i++) memories[ant][std::string(1, KEYS[i])] = (int)outgoing[i];
}
static State load(int ant) { State s{}; int was = current; current = ant; Reader<ants::Memory> r{memory}; fields(r, s); current = was; return s; }
static int bytes(int ant) { int n = 1; for (auto &[k, v] : memories[ant]) n += 5 + (int)std::to_string(v).size(); return n; }  // {"A":1,"B":2}
static bool legal(Action a) { return (unsigned)a <= (unsigned)paint(3) + 64; }
static State fresh(int id, int x, int y) {
  State s{};
  s.T = 10; s.x = x; s.y = y; s.sx = s.sy = MID; s.frame = s.id = id; s.family = SOLIDS; s.roster = 63;
  return s;
}

static void codec() {
  int kept = 0, full = 0;
  static unsigned char was[S][S];
  for (int n = 0; n < 1500; n++) {
    int w = 1 + pick(n % 3 ? 45 : SPAN), h = 1 + pick(n % 3 ? 45 : SPAN), noise = n % 5 ? pick(12) : pick(1000), kind = pick(4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
      int v = kind == 0 ? pick(16) : (x % 7 && y % 7) || (x * 7 + y * 3) % 11 == 0 ? 1 : 2;
      if (kind == 1 && (x + y) / 20 % 3 == 0) v = 0;
      if (kind == 2 && v == 1 && x % 13 < 4 && y % 17 < 4) v |= CRATE;
      if (pick(1000) < noise) v = pick(3);
      if ((v & 3) != FLOOR) v = (v & 3) == 3 ? WALL : v & 3;
      was[y][x] = cells[y][x] = v;
    }
    encode(w, h);
    if (codeSize < 0) { full++; continue; }
    CHECK(codeSize <= MAP_BYTES); kept++;
    __builtin_memset(cells, 0, sizeof cells);
    decode(w, h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) CHECK(cells[y][x] == was[y][x]);
  }
  CHECK(kept > 300 && full > 300);
  for (int n = 0; n < 1500; n++) {                 // any bytes must decode to something harmless
    codeSize = pick(MAP_BYTES + 1);
    for (int i = 0; i < codeSize; i++) code[i] = pick(256);
    int w = 1 + pick(S), h = 1 + pick(S);
    decode(w, h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) CHECK((cells[y][x] & 3) < 3 && ((cells[y][x] & 3) == FLOOR || cells[y][x] < 3));
  }
  printf("codec: %d maps came back equal, %d refused as too big, 1500 corrupt ones read\n", kept, full);
}

// The fullest memory the solver can write stays under the limit, and everything comes back.
static void storage() {
  State s = fresh(29, 1000, 1000);
  s.phase = CREW; s.T = 20000; s.box = {300, 300, 154, 154}; s.present = s.roster = (1 << IDS) - 1; s.act = WALK; s.rivals = 0xffffff;
  s.plan.hash = 0x3fffffff; s.plan.crates = 5; s.plan.parks = 10; s.legs = 20; s.size = 0; s.home = 0x1ffffff;
  for (int i = 0; i < 10; i++) s.plan.park[i] = 32767 - i;
  for (int i = 0; i < 20; i++) { s.stand[i] = 15 - i % 3; s.len[i] = 63 - i; }
  s.size = (CAPACITY - stateBits(s)) / 8;
  if (s.size > MAP_BYTES) s.size = MAP_BYTES;
  for (int i = 0; i < s.size; i++) raw[i] = 255;
  store(29, s);
  State t = load(29);
  CHECK(t.T == s.T && t.id == 29 && t.present == s.present && t.plan.hash == s.plan.hash && t.legs == 20 && t.home == s.home);
  for (int i = 0; i < 10; i++) CHECK(t.plan.park[i] == s.plan.park[i]);
  for (int i = 0; i < 20; i++) CHECK(t.stand[i] == s.stand[i] && t.len[i] == s.len[i]);
  int most = 1; for (int i = 0; i < VALUES; i++) most += 5 + 10;
  CHECK(most <= 1024 && bytes(29) <= most);
  printf("storage: at most %d bytes for %d values, map budget %d bytes\n", most, VALUES, MAP_BYTES);
}

// Whatever a neighbour's memory says, the ant acts legally and keeps a sound memory of its own.
static void neighbours() {
  int adopted = 0;
  for (int n = 0; n < 20000; n++) {
    clearView(); memories[0].clear(); memories[1].clear();
    for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) if (u || v) tiles[12 + 5 * v + u].object = pick(6) ? 0 : 1 + pick(2);
    State mine = fresh(1, MID + pick(300) - 150, MID + pick(300) - 150), other = fresh(0, pick(1024), pick(1024));
    if (n % 4) { other.x = mine.x + 1 + pick(200) - 100; other.y = mine.y + pick(200) - 100; }
    mine.T = 2 + pick(20000);
    store(1, mine);
    if (n % 2) turn(1);                             // now it has a map of its own
    other.phase = pick(6); other.act = pick(3) ? STAY : pick(4); other.frame = pick(3); other.why = pick(6);
    other.box = {pick(1024), pick(1024), pick(256), pick(256)};
    if (n % 3) other.box = {other.x - pick(150), other.y - pick(150), 3 + pick(150), 3 + pick(150)};
    other.whole = pick(2); other.size = pick(n % 5 ? MAP_BYTES + 1 : 512); other.hash = pick(1 << 20);
    if (other.size > MAP_BYTES) other.size = 0;
    for (int i = 0; i < other.size; i++) raw[i] = n % 7 ? pick(256) : pick(4);
    if (!pick(3)) { other.present = pick(1 << 30); other.plan.hash = pick(1 << 30); other.plan.crates = pick(16); other.plan.parks = pick(32); for (int &p : other.plan.park) p = pick(1 << 15); }
    if (n % 11 == 0) { for (int i = 0; i < VALUES; i++) memories[0][std::string(1, KEYS[i])] = pick(1 << 30) * 2 + pick(2); }
    else store(0, other);
    put(0, 1, 0);
    for (int k = 0; k < 3; k++) {
      CHECK(legal(turn(1)));
      State s = load(1);
      CHECK(s.phase == HALT || (s.size <= MAP_BYTES && s.box.w <= SPAN && s.box.h <= SPAN));
      CHECK(bytes(1) <= 1024);
      adopted += s.frame == 0;
    }
  }
  CHECK(adopted > 1000);
  printf("neighbours: 20000 odd neighbours, %d turns in their frame\n", adopted);
}

// The view after a reset window tells every ant whether the reset happened, whatever its team size.
static void resets() {
  for (int happens : {0, 1}) for (int ids : {4, 8, 14, 29}) {
    clearView(); tiles[0].object = 1; tiles[4].object = 1;       // walls that the start does not have
    State s = fresh(ids, MID + 9, MID);
    s.T = 14335; s.home = 1 << 3; s.roster = (1 << (ids + 1)) - 1; s.errors = 0; s.phase = LATE; s.trail = 1; s.epoch = 2;
    store(ids, s);
    CHECK(turn(ids) == reset());
    if (happens) { clearView(); tiles[3].object = 1; }
    turn(ids); s = load(ids);
    CHECK(s.epoch == 2 + happens && (s.phase == EXPLORE) == happens && s.x == (happens ? MID : MID + 9));
  }
  clearView();                                       // at a look-alike place it must not call reset()
  State s = fresh(3, MID + 9, MID);
  s.T = 14335; s.home = 0; s.phase = LATE; s.trail = 1; store(3, s);
  CHECK(turn(3) == wait());
  for (int why : {NONE, CRATE_SHAPE, NO_ROUTE, MAP_FULL}) {      // a board that is not supported is left alone
    clearView(); tiles[0].object = 1;
    s = fresh(3, MID + 9, MID); s.T = 14335; s.why = why; store(3, s);
    CHECK((turn(3) == reset()) == (why == NONE));
  }
  printf("resets: told apart for teams of 5 to 30, never called at a look-alike place\n");
}

// A crate that comes or goes shows that a crew exists, but done() waits for a real sign of one.
static void late() {
  clearView(); tiles[14].object = 2;
  State s = fresh(2, MID, MID); store(2, s); turn(2);
  tiles[14].object = 0;
  turn(2); CHECK(load(2).phase == LATE);
  CHECK(turn(2) == wait());
  tiles[7].paint = 1;
  CHECK(turn(2) == done());
  printf("late: waits, then agrees to done() after seeing crew paint\n");
}

int main() { codec(); storage(); neighbours(); resets(); late(); puts("ok"); }
