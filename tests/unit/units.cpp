// Unit checks of the solver under address and undefined-behaviour sanitizers. Run by tests/test_units.py.
#include "fake_engine.hpp"
#include "ants.hpp"
#include "../../src/main.cpp"
#include <random>
#include <vector>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static std::mt19937 rng(1);
static int pick(int n) { return (int)(rng() % (unsigned)n); }

// Every turn starts with fresh C++ state in the engine.
static void forget() { me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; codeSize = 0; wasReset = false; __builtin_memset(grid, 0, sizeof grid); }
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
  s.plan.hash = 0x3fffffff; s.plan.crates = 5; s.plan.parks = 10; s.legs = 20; s.size = 0;
  for (int i = 0; i < 10; i++) s.plan.park[i] = 32767 - i;
  for (int i = 0; i < 20; i++) { s.stand[i] = 15 - i % 3; s.len[i] = 63 - i; }
  s.size = (CAPACITY - stateBits(s)) / 8;
  if (s.size > MAP_BYTES) s.size = MAP_BYTES;
  for (int i = 0; i < s.size; i++) raw[i] = 255;
  store(29, s);
  State t = load(29);
  CHECK(t.T == s.T && t.id == 29 && t.present == s.present && t.plan.hash == s.plan.hash && t.legs == 20);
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
      // A parked ant holds the depot's parking map as it was shown. openMap() refuses one that is too wide.
      const bool shown = s.phase == SPARE && !s.plan.crates;
      CHECK(s.phase == HALT || (s.size <= MAP_BYTES && (shown || (s.box.w <= SPAN && s.box.h <= SPAN))));
      CHECK(bytes(1) <= 1024);
      adopted += s.frame == 0;
    }
  }
  CHECK(adopted > 1000);
  printf("neighbours: 20000 odd neighbours, %d turns in their frame\n", adopted);
}

// A vote: paint, call reset(), and see by the colour underfoot whether it happened. A start tile of the same colour takes one turn more.
static void resets() {
  for (int happens : {0, 1}) for (int same : {0, 1}) for (int ids : {4, 8, 14, 29}) {
    clearView(); State s = fresh(ids, MID + 9, MID);
    s.T = 14334; s.roster = (1 << (ids + 1)) - 1; s.errors = 0; s.phase = LATE; s.trail = 1; s.epoch = 2; store(ids, s);
    CHECK(turn(ids) == paint(VOTE)); tiles[12].paint = VOTE;
    CHECK(turn(ids) == reset());
    if (happens && !same) tiles[12].paint = -1;                  // back at a start without the colour: known at once
    CHECK(turn(ids) == reset());                                 // told: clears the paint. not told: the second try
    s = load(ids); CHECK(s.epoch == 2 + (happens && !same));
    if (happens) tiles[12].paint = -1;
    Action next = turn(ids); s = load(ids);
    CHECK(next != reset() && s.epoch == 2 + happens && (s.phase == EXPLORE) == happens && s.x == (happens ? MID : MID + 9));
  }
  clearView();                                       // whoever has not painted could not tell, and does not call
  State s = fresh(3, MID + 9, MID); s.T = 14335; s.phase = LATE; s.trail = 1; store(3, s);
  CHECK(turn(3) == wait());
  for (int why : {NONE, NO_ROUTE, CRATE_SHAPE, MAP_FULL}) for (int ants : {4, 6}) {  // only on a board known to be a maze that can be solved
    clearView(); s = fresh(3, MID + 9, MID); s.T = 14334; s.why = why; s.roster = (1 << ants) - 1; store(3, s);
    CHECK((turn(3) == paint(VOTE)) == (ants == 6 && (why == NONE || why == NO_ROUTE)));
  }
  s = fresh(3, MID + 9, MID); s.T = 510; s.why = NO_ROUTE; store(3, s);  // no plan: at the next window, not at a late one
  CHECK(turn(3) == paint(VOTE));
  printf("resets: told apart for teams of 5 to 30, also on a start of the same colour; nobody votes on other boards\n");
}
// What an ant writes is read back by any other, whatever the family; a place beyond a maze's limits only fits an ARC ant.
static void headers() {
  for (int family : {UNKNOWN, SOLIDS, PIANO, ARC}) {
    State s{}; s.T = 9; s.id = LIMITS[family].ids - 1; s.family = family; s.x = (1 << LIMITS[family].coord) - 1; s.y = 5; s.roster = 77;
    store(1, s); State t = load(1);
    CHECK(t.family == family && t.id == s.id && t.x == s.x && t.y == 5 && t.roster == 77);
  }
  printf("header: read the same in every family\n");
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

// ---- Regressions from the stage A code reviews ----
// Paint of an attempt that a reset has ended must not make anyone late or call done().
static void stalePaint() {
  for (int why : {NONE, MAP_FULL, NO_ROUTE}) {
    clearView(); tiles[0].object = 1; tiles[7].paint = 2;          // crew paint beside the start, too
    State s = fresh(3, MID + 9, MID);
    s.T = 512; s.act = RESET; s.phase = why == NONE ? SPARE : EXPLORE; s.why = why; s.trail = 1; s.last = 1;
    if (why == NONE) s.plan.hash = s.plan.crates = 1;               // a spare of stage A: without a crate it would be one of the depot's
    clearView(); tiles[3].object = 1; tiles[7].paint = 2;
    store(3, s);
    CHECK(turn(3) == reset());
    CHECK(load(3).epoch == 1 && !load(3).trail);
    tiles[7].paint = -1;
    CHECK(turn(3) != done()); CHECK(load(3).phase == EXPLORE && !load(3).trail);
  }
  clearView(); tiles[7].paint = 1;                   // not on a maze, or on one that is given up: paint means nothing
  for (int why : {NONE, NO_ROUTE, CRATE_SHAPE}) {
    State s = fresh(3, MID, MID); s.T = 5000; s.born = 5000 / WINDOW; s.last = 1; s.why = why; if (!why) s.roster = 15;
    store(3, s); CHECK(turn(3) != done()); CHECK(load(3).phase == EXPLORE);
  }
  printf("stale paint: cleared by a second reset, never leads to done()\n");
}
// An explorer that finds crew paint stops mapping at once: the crate beside it may have been moved.
static void quarantine() {
  clearView(); tiles[14].object = 2; tiles[10].paint = 1;
  store(2, fresh(2, MID, MID));
  turn(2); CHECK(load(2).phase == LATE && !load(2).box.w && load(2).act == WALK);  // out of the crate's way first
  tiles[14].object = 0; CHECK(turn(2) == done()); CHECK(load(2).phase == LATE);
  State s = fresh(2, MID, MID); s.present = 63; s.plan.hash = 5; s.plan.go = 300; s.T = 299;   // but not one about to leave
  s.plan.crew[0] = 2; store(2, s); turn(2); CHECK(load(2).phase == CREW);
  printf("quarantine: crew paint makes an explorer late before it maps anything\n");
}
static void adopting() {
  clearView(); put(0, 1, 0);
  State other = fresh(0, 601, 600), mine = fresh(3, MID, MID);
  other.act = STAY; other.box = {598, 598, 5, 5}; raw[0] = 0; other.size = 0; mine.present = 0b111100; mine.whole = 0;
  other.box = Rect{};
  store(0, other); store(3, mine); turn(3);
  State s = load(3); CHECK(s.frame == 0 && s.present == 1 << 3);
  printf("frames: old presence bits are dropped with the old frame\n");
}
static void lostWalk() {                             // a lost ant that does not know the board walks about and never paints; one on a maze votes
  clearView(); int walked = 0;
  State s = fresh(3, MID, MID); s.T = 200; s.errors = 1; s.roster = 15; store(3, s);
  for (int i = 0; i < 120; i++) { CHECK(turn(3) != paint(VOTE)); walked += load(3).act == WALK; }
  CHECK(walked > 60);
  for (int roster : {7, 63}) {
    clearView(); tiles[14].object = 2;
    s = fresh(2, MID, MID); s.T = 1022; s.phase = LOST; s.why = CONFLICT; s.errors = 1; s.roster = roster; store(2, s);
    CHECK((turn(2) == paint(VOTE)) == (roster == 63));
  }
  printf("lost: walks about until it knows the board, and votes only on a maze\n");
}
static void room(int x0, int y0, const std::vector<std::string> &rows) {
  forget();
  for (int y = 0; y < (int)rows.size(); y++) for (int x = 0; x < (int)rows[y].size(); x++) {
    char c = rows[y][x];
    grid[y0 + y][x0 + x] = c == '#' ? WALL : c == '?' ? 0 : FLOOR | (c == '$' ? CRATE : 0) | (c == '.' ? GOAL : 0);
  }
  me.box = {x0, y0, (int)rows[0].size(), (int)rows.size()};
}
// Two orders can leave the same crates but the crew on the other side of a crate that plugs a passage.
static void orderCache() {
  room(40, 40, {"######################", "#        $$$$        #", "#        $$$$   .... #", "#        $$$$   .... #", "#        $$$$   .... #", "######################"});
  for (int x = 56; x < 60; x++) grid[41][x] |= GOAL;                // the goal: 4 x 4 at (56, 41)
  CHECK(findCrates(me.box) && crates == 1 && findGoals(me.box));
  Plan p{}; nowX[0] = homeX[0]; nowY[0] = homeY[0];
  __builtin_memset(goalTaken, 0, sizeof goalTaken);
  Order o{me.box, p};
  CHECK(!o.go(58, 42, 1)); CHECK(o.known == 1);
  CHECK(o.go(43, 42, 1));
  printf("order cache: a failure on one side of a crate does not rule out the other side\n");
}
// Checks bounds only: the queue never overran here before the fix either.
// A lane that winds for more than 255 steps inside the window around a large crate.
static void windingLane() {
  std::vector<std::string> rows(44, std::string(44, '#'));
  auto dig = [&](int x, int y) { rows[y][x] = ' '; };
  for (int x = 5; x < 38; x++) for (int y = 5; y < 10; y++) dig(x, y);     // room around the top bar of an L
  for (int y = 5; y < 38; y++) for (int x = 5; x < 11; x++) dig(x, y);     // and around its left bar
  for (int k = 0; k < 12; k++) {
    for (int x = 12; x < 34; x++) dig(x, 11 + 2 * k);
    if (k < 11) dig(k % 2 ? 12 : 33, 12 + 2 * k);
  }
  dig(33, 10);
  for (int i = 0; i < 24; i++) { rows[7][7 + i] = '$'; rows[7 + i][7] = '$'; rows[7][6] = ' '; }
  room(30, 30, rows);
  CHECK(findCrates(me.box) && crates == 1);
  layObstacles(0);
  Shape &s = shapes[0]; int goal[1][2] = {{homeX[0], homeY[0] - 1}};
  planRoute(s, homeX[0], homeY[0], goal, 1, 36, 36, route);        // the sanitizer watches the queue
  goal[0][0] = homeX[0] + 1; goal[0][1] = homeY[0] + 1;
  bool found = planRoute(s, homeX[0], homeY[0], goal, 1, 36, 36, route);
  for (int i = 0; found && i < route.legs; i++) CHECK(route.len[i] > 0);
  printf("winding lane: searched within bounds, %s\n", found ? "route found" : "no route");
}
static void crampedAndWalls() {
  // Only a few places in reach: keep the best part of a team instead of nothing.
  room(40, 40, {"###########", "#$$$$     #", "#$$$$     #", "#$$$$     #", "#$$$$     #", "###########"});
  CHECK(findCrates(me.box));
  int all = findPlaces(12), some = findPlaces(all); CHECK(all > 0 && all < 12 && some == all);
  for (int i = 0; i < all; i++) CHECK(floorAt(places[i][0], places[i][1]) && !startCrate(places[i][0], places[i][1]));
  // The inside of a wide crate against a wall has never been seen, but crate lies on both sides of it.
  room(40, 40, {"##############", "#  $$$??$$$  #", "#  $$$??$$$  #", "#  $$$$$$$$  #", "#  $$$$$$$$  #", "#            #", "# ........   #", "# ........   #", "# ........   #", "# ........   #", "##############"});
  me.x = 41; me.y = 45; CHECK(finishMap()); CHECK(!me.why && crates == 1 && shapes[0].n == 32);
  printf("maps: %d of 12 places in a cramped room; a crate against a wall is whole\n", all);
}

int main() { codec(); storage(); neighbours(); headers(); resets(); late();
  stalePaint(); quarantine(); adopting(); lostWalk(); orderCache(); windingLane(); crampedAndWalls(); puts("ok"); }
