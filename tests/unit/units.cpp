// Unit checks of the solver under address and undefined-behaviour sanitizers. Run by tests/test_units.py.
#include "fake_engine.hpp"
#include <algorithm>
#include "ants.hpp"
#include "../../src/main.cpp"
#include <map>
#include <random>
#include <set>
#include <vector>
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#endif
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static std::mt19937 rng(1);
static int pick(int n) { return (int)(rng() % (unsigned)n); }

// Every turn starts with fresh C++ state in the engine.
static void forget() { grownPages = addedSize = forms = 0; added = nullptr; soko = Soko{}; for (auto &k : nearSoko) k = Soko{}; me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; codeSize = 0; wasReset = false; __builtin_memset(grid, 0, sizeof grid); }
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
  for (int why : {NONE, NO_ROUTE, CRATE_SHAPE, MAP_FULL}) for (int ants : {4, 6}) for (int T : {1534, 14334}) for (int family : {UNKNOWN, SOLIDS}) {
    // On a maze that can be solved, and with four ants on a board with crates if there is still no map after a very long time.
    clearView(); s = fresh(3, MID + 9, MID); s.T = T; s.why = why; s.roster = (1 << ants) - 1; s.family = family; store(3, s);
    CHECK((turn(3) == paint(VOTE)) == (family == SOLIDS && (ants == 6 ? why == NO_ROUTE || (why == NONE && T > 14000) : T > 14000)));
  }
  s = fresh(3, MID + 9, MID); s.T = 510; s.why = NO_ROUTE; store(3, s);  // no plan: at the next window, not at a late one
  CHECK(turn(3) == paint(VOTE));
  printf("resets: told apart for teams of 5 to 30, also on a start of the same colour; nobody votes on boards of unknown kind\n");
}
// What an ant writes is read back by any other, whatever the family; a place beyond a maze's limits only fits an ARC ant.
static void headers() {
  for (int family : {UNKNOWN, SOLIDS, PIANO, ARC}) {
    State s{}; s.T = 9; s.id = (family == PIANO ? 60 : IDS) - 1; s.family = family; s.x = (1 << (family == ARC ? 12 : 10)) - 1; s.y = 5; s.roster = 77;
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
static void lostWalk() {                             // a lost ant that does not know the board walks about and never paints; one on a maze votes, and so does one of four on a board with crates
  clearView(); int walked = 0;
  State s = fresh(3, MID, MID); s.T = 200; s.errors = 1; s.roster = 11; store(3, s);
  for (int i = 0; i < 120; i++) { CHECK(turn(3) != paint(VOTE)); walked += load(3).act == WALK; }
  CHECK(walked > 60);
  for (int roster : {7, 15, 63}) {
    clearView(); tiles[14].object = 2;
    s = fresh(2, MID, MID); s.T = 1022; s.phase = LOST; s.why = CONFLICT; s.errors = 1; s.roster = roster; store(2, s);
    CHECK((turn(2) == paint(VOTE)) == (roster != 7));
  }
  printf("lost: walks about until it knows the board, and votes only on a maze\n");
}
static void room(int x0, int y0, const std::vector<std::string> &rows) {
  budget = MOST_OPENED;
  forget();
  for (int y = 0; y < (int)rows.size(); y++) for (int x = 0; x < (int)rows[y].size(); x++) {
    char c = rows[y][x];
    grid[y0 + y][x0 + x] = c == '#' ? WALL : c == '?' ? 0 : FLOOR | (c == '$' || c == '*' ? CRATE : 0) | (c == '.' || c == '*' ? GOAL : 0);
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

// ---- Sokoban ----
static void sokoban() {
  CHECK(MAP_BYTES == 227 && SOKO == 7 && sizeof(State) == 708);   // near[24] holds 24 of them
  // Phase 7 comes back whole, with the largest map behind it, and never needs more room than an explorer.
  for (int n = 0; n < 2000; n++) {
    State s = fresh(pick(IDS), pick(1024), pick(1024));
    s.phase = SOKO; s.family = pick(2); s.T = pick(1 << 15); s.frame = pick(IDS); s.act = pick(4); s.dir = s.act ? pick(4) : 0; s.rivals = s.act == WALK ? pick(1 << 24) : 0;
    s.foot = s.act == PUSH ? pick(16) : 0; s.sync = pick(8); s.epoch = pick(16); s.sx = pick(1024); s.sy = pick(1024); s.errors = pick(4); s.roster = pick(1 << 30); s.last = pick(1 << 15); s.trail = pick(2);
    if (pick(4)) { s.box = {pick(1024), pick(1024), 1 + pick(255), pick(256)}; s.hash = pick(1 << 20); s.whole = pick(2); s.size = pick(3) ? pick(MAP_BYTES + 1) : MAP_BYTES; s.rough = s.family == SOLIDS ? pick(8) : 0; }
    Soko k{}, l{}; k.job = pick(4); k.plans = n < 26 ? n : pick(32);
    if (k.job == PUSHING && CAPACITY - SOKO_BITS - 8 * s.size < legBits(MAX_CRATES)) k.job = REST;  // planLegs() makes no plan of no legs
    if (k.job != PUSHING) k.crates = pick(MAX_CRATES + 1);
    else k.how = pick(512);
    if (k.job == MEET) k.since = pick(1 << 15);
    if (k.job == PUSHING) {
      k.crates = 1 + pick(MAX_CRATES);
      s.slot = pick(4); s.begun = pick(1 << 15); s.fill = pick(512); s.acks = pick(16); s.pushed = pick(64);
      int bits = SOKO_BITS + 8 * s.size, any = pick(2);                    // as planLegs() counts it
      while (true) {
        const int stand = pick(k.crates) << 4 | (any ? pick(16) : pick(4) << 2 | pick(OWN)), own = (stand & 3) == OWN;
        if ((bits += legBits(k.crates) + 28 * own) > CAPACITY) break;
        CHECK(s.legs < MOST_LEGS);
        k.stand[s.legs] = stand; k.len[s.legs] = pick(64); k.own[s.legs++] = own ? 1 + pick((1 << 28) - 1) : 0;
      }
      if (s.legs) s.leg = pick(s.legs);
    }
    memories[1].clear(); Writer w; fields(w, s); sokoExtra(w, s, k);
    for (int i = 0; i < s.size; i++) { raw[i] = pick(256); int b = raw[i]; w(b, 8); }
    CHECK(w.at <= CAPACITY);
    for (int i = 0; i * 31 < w.at; i++) memories[1][std::string(1, KEYS[i])] = (int)outgoing[i];
    State t{}; current = 1; Reader<ants::Memory> r{memory}; fields(r, t); sokoExtra(r, t, l);
    CHECK(!__builtin_memcmp(&s, &t, sizeof s) && !__builtin_memcmp(&k, &l, sizeof k));
    for (int i = 0; i < s.size; i++) { int b; r(b, 8); CHECK(b == raw[i]); }
  }
  // A closed lane of two tiles with a crate in sight: nothing is left to explore after the first look, and there is nowhere to meet.
  auto closed = [](int roster) {
    clearView();
    for (int i = 0; i < 25; i++) if (i % 5 == 0 || i % 5 == 4 || i < 5 || i > 19) tiles[i].object = 1;
    for (int i : {7, 8, 11, 16, 17, 18}) tiles[i].object = 1;
    tiles[6].object = 2;
    State s = fresh(2, MID, MID); s.roster = roster; s.last = 9; store(2, s);
  };
  closed(63); turn(2); CHECK(load(2).phase == EXPLORE && load(2).whole);   // six ants: a maze, with its map finished
  for (int roster : {4, 7, 15}) {                                          // up to four: never finishMap(), never a verdict on the crates
    closed(roster); CHECK(turn(2) == wait());
    State s = load(2); CHECK(s.phase == SOKO && !s.why && !s.whole && s.box.w == 5 && s.size && s.act == STAY);
    for (int i = 0; i < 300; i++) CHECK(turn(2) == wait());
    State u = load(2); CHECK(u.phase == SOKO && u.T == s.T + 300 && u.hash == s.hash && u.size == s.size && u.box.x == s.box.x && u.x == s.x && u.y == s.y);
    // A fifth ant comes by: a maze after all, and the map is still there.
    State other = fresh(4, 700, 700); other.roster = 16; store(4, other); tiles[13] = FakeTile{}; put(4, 1, 0);
    turn(2); s = load(2); CHECK(s.phase == EXPLORE && s.roster == (roster | 16) && s.box.w == 5);
    // Pieces of another kind: a board of another family.
    closed(roster); turn(2); CHECK(load(2).phase == SOKO); tiles[8].role = (int)Tile::Input; turn(2); CHECK(load(2).phase == HALT && load(2).why == NOT_MAZE);
    // A pinned piece is one of Piano. There is nothing to do with it alone.
    State p = fresh(2, MID, MID); p.roster = roster; tiles[8] = FakeTile{}; tiles[8].object = 3; store(2, p); CHECK(turn(2) == wait() && load(2).family == PIANO && load(2).phase == HALT);
  }
  // The walk over the whole board between two legs, on random boards: the engine's rules hold for every step, and all four arrive.
  int walks = 0, longest = 0;
  for (int n = 0; n < 3000; n++) {
    __builtin_memset(solid, 1, sizeof solid);
    int w = 12 + pick(30), h = 12 + pick(30);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) solid[40 + y][40 + x] = pick(100) < n % 30;
    Shape s{}; s.n = 16; s.w = s.h = 4;
    for (int i = 0; i < 16; i++) { s.x[i] = i % 4; s.y[i] = i / 4; s.on[i / 4][i % 4] = true; }
    findStands(s);
    int cx = 41 + pick(w - 6), cy = 41 + pick(h - 6), a = pick(4), b = pick(4);
    for (int side : {a, b}) for (int i = 0; i < 4; i++) solid[cy + s.slot[side][0][i][1]][cx + s.slot[side][0][i][0]] = false;
    if (!rehearse(s, cx, cy, s.slot[a][0], s.slot[b][0], true)) continue;
    walks++; if (dance.length > longest) longest = dance.length;
    int taken = 0;
    for (int i = 0; i < 4; i++) {
      const int *to = s.slot[b][0][dance.to[i]]; taken |= 1 << dance.to[i];
      CHECK(dance.at[i][0] == (cy + s.slot[a][0][i][1]) * S + cx + s.slot[a][0][i][0]);
      for (int t = dance.arrive[i]; t <= STROLL; t++) CHECK(dance.at[i][t] == (cy + to[1]) * S + cx + to[0]);
      for (int t = 1; t <= STROLL; t++) {
        int p = dance.at[i][t - 1], q = dance.at[i][t];
        CHECK(p == q || steps(p % S - q % S, p / S - q / S) == 1);
        CHECK(!solid[q / S][q % S] && !s.has(q % S - cx, q / S - cy));
        for (int j = 0; j < 4; j++) if (j != i) CHECK(q != dance.at[j][t] && q != dance.at[j][t - 1]);
      }
    }
    CHECK(taken == 15);
  }
  CHECK(walks > 1000 && longest > 48);
  printf("sokoban: %d shared walks kept to the rules, the longest %d turns\n", walks, longest);
  printf("sokoban: phase 7 read back 2000 times, tables shared, entered only by teams that may be four\n");
}

// Follows the legs on the grid, by the rules: a free way for the crate, four free places in one area. Returns whether all crates end at home.
static bool follow(int hx, int hy) {
  int x[MAX_CRATES], y[MAX_CRATES];
  copy(x, homeX); copy(y, homeY);
  auto full = [&](int a, int b) { if (!floorAt(a, b)) return true; for (int c = 0; c < crates; c++) if (shapes[c].has(a - x[c], b - y[c])) return true; return false; };
  for (int l = 0; l < me.legs; l++) {
    const int stand = useLeg(l) & 15, c = soko.stand[l] >> 4, d = pushDir(stand / 4);
    for (int i = 0; i < 4; i++) for (int j = 0; j < i; j++) CHECK(__builtin_memcmp(shapes[c].group(stand)[i], shapes[c].group(stand)[j], sizeof(int[2])));
    const Shape &s = shapes[c];
    reach(hx, hy, [&](int a, int b) { return !full(a, b); });
    for (auto &q : s.group(stand)) CHECK(seen[y[c] + q[1]][x[c] + q[0]]);
    for (int n = 0; n < soko.len[l]; n++) {
      for (auto &q : s.group(stand)) CHECK(!full(x[c] + q[0], y[c] + q[1]));
      for (int i = 0; i < s.n; i++) { int a = x[c] + s.x[i] + DX[d], b = y[c] + s.y[i] + DY[d]; CHECK(s.has(a - x[c], b - y[c]) || !full(a, b)); }
      x[c] += DX[d]; y[c] += DY[d];
    }
    // Wherever the four are now, they are together.
    hx = x[c] + s.group(stand)[0][0]; hy = y[c] + s.group(stand)[0][1];
    reach(hx, hy, [&](int a, int b) { return !full(a, b); });
    for (auto &q : s.group(stand)) CHECK(seen[y[c] + q[1]][x[c] + q[0]]);
  }
  for (int c = 0; c < crates; c++) for (int i = 0; i < shapes[c].n; i++) if (!(grid[y[c] + shapes[c].y[i]][x[c] + shapes[c].x[i]] & GOAL)) return false;
  return true;
}
// The planner counts tiles; the tests have a place.
static bool solve(int &x, int &y, int mine, bool more, bool grown = false) { int at = y * S + x; const bool found = solve(at, mine, more, grown); x = at % S; y = at / S; return found; }
static bool nextStep(int x, int y, int round) { lap = round; return nextStep(y * S + x); }
static bool deliver(int x, int y, int round) { return deliver(y * S + x, round); }
// All crates from where they stand, as one group. The start is where they stand, before and after.
static bool solveAll(int hx, int hy, bool grown) {
  copy(startX, homeX); copy(startY, homeY); me.legs = 0; soko = Soko{}; budget = MOST_OPENED;
  for (int &m : group) m = (1 << crates) - 1;
  const bool found = solve(hx, hy, (1 << crates) - 1, false, grown);
  copy(startX, homeX); copy(startY, homeY);
  return found;
}
static void severalCrates() {
  // Touching squares, with tiles that nobody can see: one hidden column splits the patch in two.
  room(40, 40, {"####################", "#                  #", "#  $??$            #", "#  $??$$$$$        #", "#  $??$$$$$        #", "#  $?$$$$$$        #", "#      $$$$        #",
                "#                  #", "#                  #", "#   ........       #", "#   ........       #", "#   ........       #", "#   ........       #", "#                  #", "####################"});
  CHECK(tellApart() && crates == 2 && kind[0] == 0 && kind[1] == 0);
  CHECK(homeX[0] + homeX[1] == 43 + 47 && homeY[0] + homeY[1] == 42 + 43 && shapes[0].n == 16 && shapes[1].n == 16);
  CHECK(startCrate(44, 42) && floorAt(44, 42));                    // what was hidden is floor under a crate
  CHECK(findHomes() && goalY[0] == 49 && goalY[1] == 49 && goalX[0] + goalX[1] == 44 + 48);
  int pushes[2];
  for (int grown : {0, 1}) {                                       // the same plan in either memory
    grownPages = addedSize = 0;
    CHECK(solveAll(41, 41, grown) && follow(41, 41));
    CHECK((heapSize == (int)sizeof scratch) == !grown && grownPages == 32 * grown);
    pushes[grown] = 0; for (int l = 0; l < me.legs; l++) pushes[grown] += soko.len[l];
  }
  CHECK(pushes[0] == pushes[1]);
  grownMost = grownPages = addedSize = 0; CHECK(!solveAll(41, 41, true)); grownMost = 224;  // the engine gives nothing
  // Two shapes, goals that touch: the first tile cannot be the corner of the square, so it is the other one's.
  room(40, 40, {"##################", "#                #", "# $$$$    $$$$   #", "# $$$$    $$$$   #", "# $$$$    $      #", "# $$$$    $      #", "#         $      #", "#                #",
                "#   ........     #", "#   ........     #", "#   .   ....     #", "#   .   ....     #", "#   .            #", "#                #", "#                #", "##################"});
  CHECK(tellApart() && crates == 2 && kind[1] == 1);
  CHECK(findHomes() && goalX[1] == 44 && goalX[0] == 48);
  copy(startX, homeX); copy(startY, homeY); me.legs = 0; soko = Soko{};
  grid[41][41] |= GOAL; CHECK(!findHomes()); grid[41][41] = FLOOR;  // a goal tile too many: no plan
  // A crate in a corner cannot get out.
  room(40, 40, {"############", "#$$$$      #", "#$$$$      #", "#$$$$      #", "#$$$$      #", "#          #", "#     .... #", "#     .... #", "#     .... #", "#     .... #", "############"});
  CHECK(tellApart()); CHECK(findHomes());
  CHECK(!solveAll(48, 43, false));
  printf("sokoban: touching crates and goals told apart; two crates pushed home by the rules, in either memory\n");
}

// Which crates belong together, and one group after the other.
static void groupsOfCrates() {
  auto split = [](int hx, int hy) {
    CHECK(tellApart()); CHECK(findHomes());
    copy(startX, homeX); copy(startY, homeY); wipe(group); me.legs = 0; soko = Soko{};
    CHECK(solve(hx, hy, (1 << crates) - 1, false));
    CHECK(!me.legs && !__builtin_memcmp(startX, homeX, crates * sizeof *homeX));  // nothing is pushed yet
  };
  // Two that touch, and one far from them. All are squares, and each goes to the goals on its own side.
  const std::vector<std::string> hall = {"##############################################", "#                                            #", "#                                            #",
    "#  $$$$$$$$                 ....    $$$$     #", "#  $$$$$$$$                 ....    $$$$     #", "#  $$$$$$$$                 ....    $$$$     #", "#  $$$$$$$$                 ....    $$$$     #",
    "#                                            #", "#  ........                                  #", "#  ........                                  #", "#  ........                                  #", "#  ........                                  #",
    "#                                            #", "##############################################"};
  room(20, 20, hall); split(21, 21);
  CHECK(crates == 3);
  int alone = -1;
  for (int c = 0; c < 3; c++) if (homeX[c] == 56) alone = c;
  CHECK(alone >= 0);
  for (int c = 0; c < 3; c++) CHECK(group[c] == (c == alone ? 1 << c : 7 ^ 1 << alone));
  // Only the crates of the group move, though the others look the same; then the next group goes on from there.
  int x = 21, y = 21; CHECK(solve(x, y, group[alone], false) && startX[alone] == 48 && me.legs);
  for (int c = 0; c < 3; c++) if (c != alone) CHECK(startX[c] == homeX[c] && startY[c] == homeY[c]);
  copy(startX, homeX); copy(startY, homeY); me.legs = 0;
  budget = 0; CHECK(!deliver(21, 21, 0) && !me.legs);
  for (int round : {-1, 0}) { budget = MOST_OPENED; me.legs = 0; copy(startX, homeX); copy(startY, homeY); CHECK(deliver(21, 21, round) && follow(21, 21)); }
  // They do not touch, but the way of the left one leads over the other.
  room(40, 40, {"############################", "#                          #", "#                          #", "#  $$$$    $$$$     ....   #", "#  $$$$    $$$$     ....   #", "#  $$$$    $$$$     ....   #", "#  $$$     $$$$     ...    #",
                "#                          #", "#          ....            #", "#          ....            #", "#          ....            #", "#          ....            #", "#                          #", "############################"});
  split(41, 41); CHECK(crates == 2 && kind[1] == 1 && group[0] == 3 && group[1] == 3);
  // Four change sides, and one of them stands on a place that the others cannot get past: it has to stay there.
  room(40, 40, {"####################", "#                  #", "#                  #", "#            $$$ ###", "#           $$$ ####", "#            $$  ###", "#            $$   ##", "#                 ##", "####################"});
  CHECK(findCrates(me.box) && crates == 1);
  copy(nowX, homeX); copy(nowY, homeY); layObstacles(0);
  const int from[4][2] = {{2, 4}, {1, 4}, {0, 2}, {3, 1}}, to[4][2] = {{4, 0}, {3, 1}, {3, 2}, {3, 3}};
  CHECK(homeX[0] == 52 && homeY[0] == 43);
  CHECK(rehearse(shapes[0], 52, 43, from, to, true) && dance.to[3] == 1 && !dance.arrive[3]);
  for (int n = 1; n <= dance.length; n++) for (int i = 0; i < 4; i++) {
    const int a = dance.at[i][n - 1], b = dance.at[i][n];
    CHECK(steps(a % S - b % S, a / S - b / S) <= 1 && !solid[b / S][b % S] && !startCrate(b % S, b / S));
    if (a != b) for (int j = 0; j < 4; j++) CHECK(j == i || (dance.at[j][n - 1] != b && dance.at[j][n] != b));
  }
  int places = 0; for (int i = 0; i < 4; i++) { places |= 1 << dance.to[i]; auto &q = to[dance.to[i]]; CHECK(dance.at[i][dance.length] == (43 + q[1]) * S + 52 + q[0]); }
  CHECK(places == 15);
  forget();
  printf("sokoban: crates that touch or cross go together, the others one group after the other\n");
}
// Not everything is known yet: what a patch may be, a push that shows more, and a push that fails.
static void lookingForMore() {
  // Of the upper crate only the bottom row is in sight, and not all of it. The lower one is whole.
  room(40, 40, {"??????????", "??????????", "??????????", "??????????", "###$?$$###", "#  $$$$  #", "#  $$$$  #", "#  $$$$  #", "#  $$$$  #", "#        #", "##########"});
  CHECK(tellApart() && crates == 2 && shapes[0].n == 16 && shapes[1].n == 16 && kind[1] == 0);
  CHECK(homeX[0] == 43 && homeX[1] == 43 && homeY[0] + homeY[1] == 41 + 45 && startCrate(44, 42));
  // A shape of its own stays one, whole or not.
  room(40, 40, {"########", "#$$$$  #", "#$     #", "#$     #", "#      #", "########"});
  CHECK(tellApart() && crates == 1 && shapes[0].n == 6);
  // Goals that nobody has seen, behind a crate in a passage of which only one side is known.
  auto passage = [] {
    room(40, 40, {"######????????", "#    #????????", "#    $????????", "#    $????????", "#    $????????", "#    $????????", "#    #????????", "######????????"});
    me.x = 42; me.y = 43; me.T = 2000; me.phase = SOKO; soko = Soko{};
    CHECK(keepMap());
  };
  passage();
  CHECK(tellApart() && crates == 1 && shapes[0].n == 16);
  CHECK(!findHomes());
  CHECK(planLegs(42, 43) && soko.job == PUSHING && me.legs == 1 && soko.len[0] <= 2);
  const int side = soko.stand[0] >> 2 & 3; CHECK(pushDir(side) == 1);  // to the right, into the unknown
  // The push fails. All that is known of the crate stays; the way ahead of it counts as wall, and nobody tries it again.
  memories[0].clear(); openMap();
  clearView(); look();
  for (int v = 1; v < 5; v++) view[v][4] = Object::Player;          // all four are in their places
  me.T = me.last + 1000; me.pushed = 0; warehouse();
  CHECK(soko.job == MEET && !me.abort && me.trail && !me.errors);
  openMap();                                       // which may lay the grid elsewhere: positions count from the ant, at (42, 43)
  auto at = [](int x, int y) -> unsigned char & { return grid[me.y + y - 43][me.x + x - 42]; };
  for (int y = 42; y < 46; y++) CHECK(at(45, y) == (FLOOR | CRATE) && !at(46, y) && at(49, y) == WALL);
  CHECK(tellApart() && !planLegs(me.x, me.y));
  readMap(); mark(me.x + 7, me.y, FLOOR); CHECK(at(49, 43) == FLOOR && !me.errors);  // it was none: what is seen counts
  mark(me.x + 7, me.y, WALL); CHECK(at(49, 43) == FLOOR && !me.errors);
  me.trail = 0; mark(me.x + 7, me.y, WALL); CHECK(me.errors);      // before the first push a conflict is a conflict
  // The plan ends where a crate is not at home: it is drawn where it stands now, and only on tiles that somebody has seen.
  passage(); CHECK(tellApart() && planLegs(42, 43));
  me.pushed = soko.len[0]; const int far = 45 + soko.len[0]; warehouse();
  CHECK(soko.job == MEET && !me.abort && !me.errors); openMap();
  for (int y = 42; y < 46; y++) CHECK(at(45, y) == FLOOR && !at(far, y));
  forget();
  printf("sokoban: hidden crates told apart, a push that shows more, a failed push remembered\n");
}

// ---- Sokoban: what the reviews of 2026-12-23 found ----
// The sanitizer watches every index in here.
static void edgesOfTheMap() {
  // A shape whose first tile is far to the right in its box, and goals at the very edge of the grid.
  room(EDGE, EDGE, {"#########################", "#.                      #", "#           $$$$        #", "#   $$$$$$$$$           #", "#   $                   #", "#                       #", "#########################"});
  CHECK(tellApart() && crates == 1 && shapes[0].x[0] == 8);
  CHECK(!findHomes());
  room(S - EDGE - 12, S - EDGE - 7, {"############", "# $$$$     #", "# $        #", "# $        #", "# $        #", "#         .#", "############"});
  CHECK(tellApart()); CHECK(!findHomes());
  // The bottom of a crate at the upper edge of what is known: it reaches out of the box of the map, and so do its distances.
  room(40, 40, {"##$?$$####", "#        #", "#        #", "#        #", "#        #", "#        #", "#   .... #", "#   .... #", "#   .... #", "#   .... #", "#        #", "##########"});
  CHECK(tellApart() && crates == 1 && homeY[0] == 37 && homeY[0] < me.box.y && knownBox().y == 37);
  me.x = 41; me.y = 42; me.phase = SOKO; me.T = 2000; planLegs(41, 42);
  // The same where the grid ends: no square can lie there, so it is a shape of its own.
  room(40, EDGE, {"##$?$$####", "#        #", "##########"});
  CHECK(tellApart() && crates > 0); for (int c = 0; c < crates; c++) CHECK(homeY[c] >= EDGE);
  // No wall in sight on any side: the walk along the distances must stay inside.
  room(40, 40, {" $$$$      ....", " $$$$      ....", " $$$$      ....", " $$$$      ....", "               ", " $$$$      ....", " $$$$      ....", " $$$$      ....", " $$$$      ...."});
  CHECK(tellApart() && crates == 2); CHECK(findHomes());
  copy(startX, homeX); copy(startY, homeY); wipe(group); int x = 45, y = 44; CHECK(solve(x, y, 3, false) && group[0] && group[1]);
  // A push into the unknown ends at the edge of the grid, and never on another crate.
  room(40, S - EDGE - 7, {"########", "#      #", "#      #", "#$$$$  #", "#$$$$  #", "#$$$$  #", "#$$$$  #"});
  me.x = 41; me.y = S - EDGE - 6; me.phase = SOKO; me.T = 2000; CHECK(tellApart()); planLegs(me.x, me.y);
  // Ten crates, of which two touch. That needs one place more while they are told apart.
  std::vector<std::string> many(26, std::string(42, ' '));
  for (int c = 0; c < 10; c++) { int a = c < 9 ? 1 + 8 * (c % 5) : 5, b = c < 9 ? 1 + 8 * (c / 5) : 1; for (int i = 0; i < 16; i++) many[b + i / 4][a + i % 4] = '$'; }
  room(40, 40, many); CHECK(tellApart() && crates == 10); for (int c = 0; c < 10; c++) CHECK(shapes[c].n == 16);
  forget();
  printf("sokoban: crates and goals at the edge of map and grid; ten crates of which two touch\n");
}
// One ant in the middle of a room with a plan at work: what makes it stop, and what it keeps.
static void stopping() {
  auto start = [] {
    clearView();
    room(40, 40, {"####################", "#                  #", "#     $$$$   ....  #", "#     $$$$   ....  #", "#     $$$$   ....  #", "#     $$$$   ....  #", "#                  #", "####################"});
    me.x = 43; me.y = 44; me.T = 2000; me.phase = SOKO; me.family = SOLIDS; me.roster = 15; CHECK(keepMap());
    look(); CHECK(tellApart() && planLegs(43, 44) && soko.job == PUSHING && me.legs > 0);
    opened = false; openMap(); tellApart();       // which may lay the grid elsewhere
  };
  auto neighbour = [](int phase, int job) { nears = 1; near[0].s = me; near[0].s.id = 1; near[0].s.phase = phase; near[0].u = 0; near[0].v = -1; nearSoko[0] = Talk{job, 0, 0}; };
  start(); neighbour(SOKO, PUSHING); warehouse(); CHECK(soko.job == PUSHING && !me.abort);
  CHECK(!useful(near[0])); near[0].s.hash++; CHECK(!useful(near[0]));  // its map is older than the crates
  nearSoko[0].job = MEET; CHECK(useful(near[0]));
  start(); neighbour(SOKO, MEET); warehouse(); CHECK(soko.job == MEET && !me.abort && me.trail);  // one has given up: so do all
  start(); neighbour(LOST, MEET); warehouse(); CHECK(soko.job == MEET);
  start(); view[2][1] = Object::BlockA; warehouse(); CHECK(soko.job == MEET && !me.errors);       // a crate where floor should be
  start(); grid[me.y][me.x - 1] = 0; view[2][1] = Object::BlockA; warehouse(); CHECK(soko.job == PUSHING);  // one that nobody knew
  // Giving up for any other reason than a push that fails marks no wall; and a push has not failed while a place is free.
  for (int late : {0, 1}) for (int full : {0, 1}) {
    start();
    const int stand = soko.stand[0] & 15, d = pushDir(stand / 4); CHECK(d == 1);
    auto &places = shapes[0].group(stand);
    me.x = homeX[0] + places[1][0]; me.y = homeY[0] + places[1][1];
    const int ax = homeX[0] + 4, ay = homeY[0]; grid[ay][ax] = 0; CHECK(keepMap());
    for (auto &q : places) if (full) view[homeY[0] + q[1] - me.y + 2][homeX[0] + q[0] - me.x + 2] = Object::Player;
    if (late) me.T = me.last + 1000; else neighbour(SOKO, MEET);
    for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (startCrate(me.x + u - 2, me.y + v - 2)) view[v][u] = Object::BlockA;
    warehouse(); CHECK(soko.job == MEET);
    CHECK(grid[ay][ax] == (late && full ? WALL : 0));
  }
  // Whoever stands at one end cannot see that the place at the other end is free: no wall. In the middle all four are in sight, see above.
  start();
  { auto &places = shapes[0].group(soko.stand[0] & 15);
    me.x = homeX[0] + places[0][0]; me.y = homeY[0] + places[0][1];
    const int ax = homeX[0] + 4, ay = homeY[0]; grid[ay][ax] = 0; CHECK(keepMap());
    for (int i : {0, 1, 2}) view[homeY[0] + places[i][1] - me.y + 2][homeX[0] + places[i][0] - me.x + 2] = Object::Player;
    for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (startCrate(me.x + u - 2, me.y + v - 2)) view[v][u] = Object::BlockA;
    me.T = me.last + 1000; warehouse(); CHECK(soko.job == MEET && !grid[ay][ax]); }
  // Whoever does not even get to the first places counts it as four plans; once the crate has moved it is one.
  start(); CHECK(soko.plans == 1); neighbour(SOKO, MEET); warehouse(); CHECK(soko.job == MEET && soko.plans == 4);
  start(); me.pushed = 1; neighbour(SOKO, MEET); warehouse(); CHECK(soko.job == MEET && soko.plans == 1);
  // No room for a single leg beside the largest map: no plan, no search, and never one of no legs.
  start(); me.size = MAP_BYTES; soko = Soko{}; budget = -5; CHECK(!planLegs(43, 44) && soko.job != PUSHING && budget == -5);
  forget();
  printf("sokoban: all give up together, maps of a plan at work stay out, only a failed push marks walls, no plan without legs\n");
}
// done() if and only if every crate is home and nothing is left to explore; and then in every turn.
static void solvedBoards() {
  const std::vector<std::string> board = {"############", "#          #", "#   $$$$   #", "#   $$$$   #", "#   $$$$   #", "#   $$$$   #", "#          #", "############"};
  auto goals = [] { for (int y = 42; y < 46; y++) for (int x = 44; x < 48; x++) grid[y][x] |= GOAL; };
  room(40, 40, board); CHECK(!allHome()); goals(); CHECK(allHome());
  grid[41][41] |= GOAL; CHECK(!allHome()); grid[41][41] = FLOOR | CRATE; CHECK(!allHome());
  room(40, 40, {"####", "#  #", "####"}); CHECK(!allHome());        // no goal at all is no solved board
  // Nothing to do from the start: the four meet, wait, and say so.
  room(40, 40, board); goals(); me.x = 42; me.y = 42; me.T = 3000; me.phase = SOKO; me.family = SOLIDS; me.roster = 15; CHECK(keepMap());
  reach(42, 42, freeFloor); nears = 3; soko.since = 3000 - FIFTH;
  for (int i = 0; i < 3; i++) { near[i].s = me; near[i].s.id = i + 1; near[i].u = i ? 0 : -1; near[i].v = i - 1; nearSoko[i] = Talk{MEET, soko.since, 0}; }
  meet(); CHECK(soko.job == SOLVED && me.last == me.T);              // the clock for a vote starts here
  for (int i = 0; i < 3; i++) nearSoko[i].job = SOLVED;
  for (int i = 0; i < 5; i++) { me.T++; CHECK(warehouse() == done() && soko.job == SOLVED); }
  // One of the others knows better: no more done(), but a reset.
  for (int job : {MEET, PUSHING, REST}) { soko.job = SOLVED; nearSoko[1].job = job; CHECK(warehouse() == wait() && soko.job == REST); }
  // The last push of a plan. If there is something left to explore, that comes first.
  for (int hidden : {0, 1}) {
    room(40, 40, {"################", "#              #", "#   $$$$ ....  #", "#   $$$$ ....  #", "#   $$$$ ....  #", "#   $$$$ ....  #", "#              #", "################"});
    if (hidden) grid[46][54] = 0;
    me.x = 42; me.y = 42; me.T = 3000; me.phase = SOKO; CHECK(keepMap() && tellApart() && planLegs(42, 42) && me.legs == 1 && soko.len[0] == 5);
    opened = false; openMap(); me.pushed = 5;
    CHECK(warehouse() == wait() && soko.job == (hidden ? MEET : SOLVED));
    if (!hidden) for (int i = 0; i < 5; i++) CHECK(warehouse() == done());
  }
  // Two crates were one: 8 x 4, taken for two squares. One half seemed to be home, and the last push has moved both.
  for (int wrong : {0, 1}) {
    room(40, 40, {"##################", "#                #", "#   $$$$$$$$     #", "#   $$$$$$$$     #", "#   $$$$$$$$     #", "#   $$$$$$$$     #", "#                #", "##################"});
    for (int y = 42; y < 46; y++) for (int x : {44, 45, 46, 47, 53, 54, 55, 56}) grid[y][x] |= GOAL;
    me.x = 48; me.y = 46; me.T = 3000; me.phase = SOKO; CHECK(keepMap() && tellApart() && crates == 2);
    const int c = homeX[0] == 48 ? 0 : 1; CHECK(homeX[c] == 48 && homeX[!c] == 44);
    soko.job = PUSHING; soko.crates = 2; soko.stand[0] = c << 4 | 4; soko.len[0] = me.pushed = 5; me.legs = 1; me.leg = 0;
    int stand = 0; while (pushDir(stand / 4) != 1) stand++;
    soko.stand[0] = c << 4 | stand;
    clearView(); __builtin_memset(view, 0, sizeof view);
    // What is in sight of (48, 46) after the push: the crate that stays, or nothing of it, for it has moved along.
    for (int v = 0; v < 2; v++) for (int u = 0; u < 2; u++) if (!wrong) view[v][u] = Object::BlockA;
    opened = false; warehouse();
    CHECK(soko.job == (wrong ? REST : SOLVED) && me.last == me.T);
  }
  forget();
  printf("sokoban: solved boards need no plan, unseen corners come before done(), and done() is said until all agree\n");
}
// The third way out: reset, with a new map, a new search and nothing left of the old plan.
static void sokobanResets() {
  auto put = [](int phase, int job, int T, int last, int since) {
    clearView(); State s = fresh(2, MID + 9, MID); s.roster = 15; s.phase = phase; s.T = T; s.last = last; s.trail = 1; s.epoch = 1; s.sx = MID;
    s.box = {MID, MID - 2, 5, 5}; s.hash = 77; s.size = 9;
    if (phase == LOST) { s.why = CONFLICT; s.errors = 1; }
    Soko k{}; k.job = job; k.since = since; k.crates = 1; if (job == PUSHING) { s.legs = 1; k.len[0] = 9; }
    current = 2; memories[2].clear(); Writer w; fields(w, s); if (phase == SOKO) sokoExtra(w, s, k);
    for (int i = 0; i < s.size; i++) { int b = 0; w(b, 8); }
    for (int i = 0; i * 31 < w.at; i++) memories[2][std::string(1, KEYS[i])] = (int)outgoing[i];
  };
  auto votes = [] { return turn(2) == paint(VOTE); };
  put(SOKO, REST, 2558, 2000, 0); CHECK(votes());
  put(LOST, MEET, 2558, 2000, 0); CHECK(votes());
  put(SOKO, MEET, 2558, 1000, 2558); CHECK(votes());                // four that never come to agree
  put(SOKO, MEET, 2558, 1000, 2000); CHECK(!votes());               // these agree and only wait
  put(SOKO, MEET, 2558, 2000, 2558); CHECK(!votes());
  // Four in a line. The clocks of the two in the middle are a turn behind those of the ends, and all must vote and then reset together.
  for (int since : {2558, 2557}) { put(SOKO, MEET, 2558, 1000, since); CHECK(votes()); tiles[12].paint = VOTE; CHECK(turn(2) == reset()); }
  for (int T : {2558, FALLBACK1 - 2, FALLBACK2 - 2}) { put(SOKO, PUSHING, T, T - 9, 0); CHECK(!votes()); put(SOKO, SOLVED, T, T - 9, 0); CHECK(turn(2) == done()); put(SOKO, SOLVED, T, 0, 0); CHECK(votes()); }
  for (int phase : {SOKO, LOST}) for (int happens : {0, 1}) {
    put(phase, phase == SOKO ? REST : MEET, 2558, 2000, 0);
    CHECK(turn(2) == paint(VOTE)); tiles[12].paint = VOTE; CHECK(turn(2) == reset());
    if (happens) tiles[12].paint = -1;
    CHECK(turn(2) == reset());                                     // once more: clears the paint, or tries again
    tiles[12].paint = happens ? -1 : VOTE; turn(2);
    State s = load(2);
    CHECK(s.epoch == 1 + happens && (s.phase == EXPLORE) == happens);
    if (happens) CHECK(!s.trail && !s.errors && s.why == NONE && s.x == MID && s.y == MID && s.hash != 77);
  }
  // A fifth ant after the first push. The map is no longer good, and nobody may take the paint for that of a crew and say done().
  for (int job : {MEET, PUSHING, REST, SOLVED}) {
    put(SOKO, job, 2300, 2290, 2290); State other = fresh(4, 700, 700); other.roster = 16; store(4, other); ::put(4, 1, 0);
    CHECK(turn(2) != done()); State s{}; Soko k{}; Reader<ants::Memory> r{memory}; fields(r, s); sokoExtra(r, s, k);
    CHECK(s.phase == SOKO && k.job == REST);
  }
  // A map that no longer fits after a push, too early for a rough one: nobody walks on without one. It gives up, votes, gets its reset and begins again.
  {
    put(SOKO, MEET, 300, 299, 299);
    auto job = [] { State s{}; Soko k{}; Reader<ants::Memory> r{memory}; fields(r, s); sokoExtra(r, s, k); return s.phase == SOKO ? k.job : -1; };
    State s = load(2); s.box = {MID - 60, MID - 60, 121, 121}; s.size = MAP_BYTES; s.hash = 5;
    Soko k{}; k.since = 299; k.crates = 1;
    memories[2].clear(); Writer w; fields(w, s); sokoExtra(w, s, k);
    for (int i = 0; i < s.size; i++) { int b = pick(256); w(b, 8); }    // noise, and nothing more goes in
    for (int i = 0; i * 31 < w.at; i++) memories[2][std::string(1, KEYS[i])] = (int)outgoing[i];
    CHECK(turn(2) == wait() && job() == REST);
    bool voted = false, asked = false;
    for (int i = 0; i < 4 * WINDOW && !asked; i++) { Action a = turn(2); if (a == paint(VOTE)) { voted = true; tiles[12].paint = VOTE; } asked = a == reset(); }
    CHECK(voted && asked && turn(2) == reset()); tiles[12].paint = -1; turn(2);
    CHECK(load(2).phase == EXPLORE && load(2).epoch == 2 && load(2).why == NONE);
  }
  // One that has met nobody for a long time votes as well, though its clock stands still.
  put(SOKO, MEET, 2558, 1000, 1300); CHECK(votes());
  // Every attempt searches in another way, and each finds one.
  for (int epoch : {0, 1, 2, 15}) {
    room(40, 40, {"####################", "#                  #", "#  $$$$  $$$$      #", "#  $$$$  $$$$      #", "#  $$$$  $$$$      #", "#  $$$$  $$$$      #", "#                  #", "#     ....  ....   #", "#     ....  ....   #", "#     ....  ....   #", "#     ....  ....   #", "#                  #", "####################"});
    me.epoch = epoch; CHECK(tellApart() && crates == 2); CHECK(findHomes() && solveAll(41, 41, false) && follow(41, 41));
  }
  forget();
  printf("sokoban: no plan, a lost ant or no agreement end in a reset; a new start with nothing left over; a late fifth ant\n");
}

// ---- Sokoban: boards unlike the development boards ----
static int tilesOf(int mark) { int n = 0; each([&](int x, int y) { n += (grid[y][x] & mark) != 0; }); return n; }
// Sorted sizes of the crates that tellApart() finds, and whether the goals can be cut into them.
static std::vector<int> cutBoard(const std::vector<std::string> &rows, int epoch = 0) {
  room(40, 40, rows); me.epoch = epoch;
  CHECK(tellApart()); CHECK(findHomes());
  int covered = 0; std::vector<int> out;
  for (int c = 0; c < crates; c++) { out.push_back(shapes[c].n); covered += shapes[c].n; for (int i = 0; i < shapes[c].n; i++) CHECK(startCrate(homeX[c] + shapes[c].x[i], homeY[c] + shapes[c].y[i])); }
  CHECK(covered == tilesOf(CRATE) && !tilesOf(LEFT));
  std::sort(out.begin(), out.end()); return out;
}
static void manyShapes() {
  using V = std::vector<int>;
  // An L and a T that touch; the goals show the two shapes. For each reset another form comes first, and all find the same two.
  const std::vector<std::string> pair = {"########################", "#                      #", "#  $                   #", "#  $                   #", "#  $                   #", "#  $    $$$$$$         #", "#  $$$$$$$$$$$         #", "#  $$$$$  $$           #",
    "#         $$           #", "#         $$           #", "#                      #", "#  .                   #", "#  .          ......   #", "#  .          ......   #", "#  .            ..     #", "#  .....        ..     #", "#  .....        ..     #", "#                      #", "########################"};
  for (int e = 0; e < 6; e++) CHECK((cutBoard(pair, e) == V{14, 18}));
  for (int e = 0; e < 6; e++) { cutBoard(pair, e); CHECK(solveAll(41, 41, false) && follow(41, 41)); }
  // The same, but the goals touch as well, in another way: no patch shows a shape, only both together do.
  const std::vector<std::string> both = {"########################", "#                      #", "#  $                   #", "#  $                   #", "#  $                   #", "#  $    $$$$$$         #", "#  $$$$$$$$$$$         #", "#  $$$$$  $$           #",
    "#         $$           #", "#         $$           #", "#                      #", "#       ......         #", "#       ......         #", "#         ..           #", "#      .  ..           #", "#      .  ..           #", "#      .               #", "#      .               #", "#      .....           #", "#      .....           #", "#                      #", "########################"};
  CHECK((cutBoard(both) == V{14, 18}));
  auto joined = both;
  joined[11] = joined[12] = joined[10]; joined[13] = "#       ......         #"; joined[14] = "#      .......         #"; joined[15] = joined[16] = joined[17] = "#      .  ..           #";
  for (int e : {0, 1, 2, 5}) { CHECK((cutBoard(joined, e) == V{14, 18})); findCrates(me.box, GOAL); CHECK(crates == 1); }
  // A goal tile under crate tiles that nobody has seen counts, wherever a crate would need it.
  const std::vector<std::string> hidden = {"################", "#              #", "#    $$$$      #", "#    %%%%      #", "#    %??%      #", "#    %??%      #", "#    %??%      #", "#    $$$$      #", "#    $$$$      #", "#    $$$$      #", "#              #", "#        ....  #", "#        ....  #", "#        ....  #", "#        ....  #", "#              #", "################"};
  { auto b = hidden; for (auto &l : b) for (char &c : l) if (c == '%') c = '$';
    room(40, 40, b); for (int y = 43; y < 47; y++) for (int x : {45, 48}) grid[y][x] |= GOAL; for (int x : {46, 47}) grid[43][x] |= GOAL;
    CHECK(tilesOf(GOAL) == 26 && tellApart() && crates == 2 && tilesOf(HIDDEN) == 6 && shapes[0].n == 16 && shapes[1].n == 16); CHECK(findHomes()); }
  // A solid 5 x 5, whose middle nobody can see.
  CHECK((cutBoard({"###############", "#             #", "# $$$$$ ..... #", "# $$$$$ ..... #", "# $$?$$ ..... #", "# $$$$$ ..... #", "# $$$$$ ..... #", "#             #", "###############"}) == V{25}));
  // 8 x 4 can be two squares or one long crate. Squares come first, and the other after a reset.
  const std::vector<std::string> bar = {"############", "#          #", "# $$$$$$$$ #", "# $$$$$$$$ #", "# $$$$$$$$ #", "# $$$$$$$$ #", "#          #", "# ........ #", "# ........ #", "# ........ #", "# ........ #", "#          #", "############"};
  CHECK((cutBoard(bar) == V{16, 16})); CHECK((cutBoard(bar, 1) == V{32}));
  // Two shapes with one corner: a square goes into the notch of a crate that is home. Whatever their numbers are, the last push is that of the square.
  for (int e = 0; e < 4; e++) for (int swap : {0, 1}) {
    room(40, 40, {"####################", "#                  #", "#  $$$$        $$  #", "#  $$$$        $$  #", "#  $$$$        $$  #", "#  $$$$        $$  #", "#              $$  #", "#         $$$$$$$  #", "#         $$$$$$$  #", "#                  #", "#                  #", "####################"});
    for (int y = 42; y < 49; y++) for (int x = 50; x < 57; x++) if (startCrate(x, y) || (x < 54 && y < 46)) grid[y][x] |= GOAL;
    me.epoch = e; CHECK(tellApart() && crates == 2);
    if (swap) { std::swap(shapes[0], shapes[1]); std::swap(homeX[0], homeX[1]); std::swap(homeY[0], homeY[1]); kind[0] = 0; kind[1] = 1; }
    CHECK(findHomes() && goalX[0] == 50 && goalX[1] == 50 && goalY[0] == 42 && goalY[1] == 42);
    CHECK(solveAll(41, 41, false) && follow(41, 41));
  }
  // Too large for one crate, and all of them touch: squares and goals still cut it.
  {
    std::vector<std::string> wide = {"##################################", "#                                #"};
    for (int i = 0; i < 4; i++) wide.push_back("#  $$$$$$$$$$$$$$$$$$$$$$$$$$$$  #");
    wide.push_back("#                                #");
    for (int i = 0; i < 4; i++) wide.push_back("#  ............................  #");
    wide.push_back("#                                #"); wide.push_back("##################################");
    room(40, 40, wide); CHECK(!findCrates(me.box) && !crates); CHECK(tellApart() && crates == 7);
  }
  // A plan at work finds the same cut again at once, also one that took long.
  for (auto &b : {both, joined, bar}) {
    cutBoard(b); int x[MAX_CRATES], y[MAX_CRATES]; copy(x, homeX); copy(y, homeY); const int n = crates, how = soko.how;
    soko.job = PUSHING; CHECK(tellApart() && crates == n && soko.how == how && !__builtin_memcmp(x, homeX, n * sizeof(int)) && !__builtin_memcmp(y, homeY, n * sizeof(int)));
  }
  // What does not fit any goals still comes to an end, and gives crates that cover the patch.
  room(40, 40, {"##############", "#            #", "# $$$ $$$$$  #", "# $ $$$ $ $  #", "# $$$ $$$ $  #", "# $ $$$ $$$  #", "#            #", "#   ......   #", "#   ......   #", "#    .....   #", "#            #", "##############"});
  CHECK(tellApart() && crates == 1);
  // Two touching crates (L of 14 + 5x5 of 25) + separate third crate (T of 18), with all three goals touching in one patch.
  // Subtracting the lone crate from the goal patch leaves a remainder that splits the touching pair in stage 20.
  const std::vector<std::string> threeGoals = {
    "######################",
    "#                    #",
    "# $           $$$$$$ #",
    "# $    $$$$$  $$$$$$ #",
    "# $    $$$$$    $$   #",
    "# $    $$$$$    $$   #",
    "# $$$$$$$$$$    $$   #",
    "# $$$$$$$$$$         #",
    "#                    #",
    "# ...........        #",
    "# ...........        #",
    "# .....  ..          #",
    "# .....  ..          #",
    "# .....  ..          #",
    "# .                  #",
    "# .                  #",
    "# .                  #",
    "# .                  #",
    "# .....              #",
    "# .....              #",
    "#                    #",
    "######################"};
  auto threeGoalsHidden = threeGoals;
  threeGoalsHidden[5][9] = '?';                    // center tile of the 5x5 crate in the touching pair is unseen
  auto orient = [](const std::vector<std::string> &rows, int t) {
    const int h = (int)rows.size(), w = (int)rows[0].size();
    std::vector<std::string> out(t & 4 ? w : h, std::string(t & 4 ? h : w, ' '));
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
      int a = x, b = y; flip(a, b, t & 3, 0); if (t & 1) a += w - 1; if (t & 2) b += h - 1; if (t & 4) std::swap(a, b);
      out[b][a] = rows[y][x];
    }
    return out;
  };
  for (const auto &base : {threeGoals, threeGoalsHidden}) {
    for (int t = 0; t < 8; t++) {
      const auto shown = orient(base, t);
      for (int e = 0; e < 6; e++) {
        CHECK((cutBoard(shown, e) == V{14, 18, 25}) && (soko.how >> 4) == 20);
        int x[MAX_CRATES], y[MAX_CRATES]; copy(x, homeX); copy(y, homeY); const int n = crates, how = soko.how;
        soko.job = PUSHING;
        CHECK(tellApart() && crates == n && soko.how == how && !__builtin_memcmp(x, homeX, n * sizeof(int)) && !__builtin_memcmp(y, homeY, n * sizeof(int)));
      }
    }
  }
  // Dual case: 3 touching crates + 1 lone goal + 2 touching goals.
  auto dualThree = threeGoals;
  for (auto &row : dualThree) for (char &c : row) if (c == '$') c = '.'; else if (c == '.') c = '$';
  CHECK((cutBoard(dualThree) == V{14, 18, 25}) && (soko.how >> 4) == 20);
  // Smaller goal remainder (g.n < c.n): 1 hidden goal tile under a 4x4 crate's unseen corner exercises reverse addPairs(p.form[g], p.form[c]).
  auto smallerGoalRem = threeGoals;
  smallerGoalRem[13][6] = '?'; smallerGoalRem[13][7] = '$'; smallerGoalRem[13][8] = '$'; smallerGoalRem[13][9] = '*';
  for (int y = 14; y < 17; y++) for (int x = 6; x < 10; x++) smallerGoalRem[y][x] = '$';
  for (int y = 14; y < 18; y++) for (int x = 15; x < 19; x++) smallerGoalRem[y][x] = '.';
  CHECK((cutBoard(smallerGoalRem) == V{14, 16, 18, 25}) && (soko.how >> 4) == 20 && tilesOf(HIDDEN) == 1);
  // mazeCrates() on the touching-3-goals layout (both visible and with unseen 5x5 center).
  for (const auto &base : {threeGoals, threeGoalsHidden}) {
    room(40, 40, base); soko.how = 77;
    CHECK(mazeCrates(me.box) && crates == 3 && !forms && soko.how == 77 && !tilesOf(HIDDEN));
    V sizes; for (int c = 0; c < crates; c++) sizes.push_back(shapes[c].n);
    std::sort(sizes.begin(), sizes.end()); CHECK((sizes == V{14, 18, 25}));
  }
  forget();
  printf("sokoban: touching crates of any shape, goals that touch too, hidden goal tiles, 5 x 5, and 8 x 4 both ways\n");
}
// While some crates stand still, they take no room in the search and are walls for the others.
static void standingStill() {
  const std::vector<std::string> lane = {"######################", "#          #         #", "#  $$$$    #         #", "#  $$$$    #         #", "#  $$$$ $$$$   ....  #", "#  $$$$ $$$$   ....  #", "#       $$$$   ....  #", "#       $$$$   ....  #", "#          #  ....   #",
    "#          #  ....   #", "#          #  ....   #", "#          #  ....   #", "######################"};
  room(40, 40, lane); CHECK(tellApart() && crates == 2); CHECK(findHomes());
  const int left = homeX[0] < homeX[1] ? 0 : 1;
  budget = MOST_OPENED; copy(startX, homeX); copy(startY, homeY); me.legs = 0; soko = Soko{}; group[0] = 1; group[1] = 2;
  int x = 41, y = 41; CHECK(!solve(x, y, 1 << left, false) && budget > MOST_OPENED - 10);  // the other one is in the only door: no search at all
  copy(startX, homeX); copy(startY, homeY); x = y = 41; CHECK(solve(x, y, 2 >> left, false));
  CHECK(heapUsed <= 4 * ((1 << 12) + QUEUES) + 2 * 22 * 13 * 2 + 60 * (int)(sizeof(Node) + 4));  // one crate and the crew, for each state
  budget = 0; copy(startX, homeX); copy(startY, homeY); x = y = 41; CHECK(!solve(x, y, 2 >> left, false)); budget = MOST_OPENED;
  forget();
  printf("sokoban: crates that stand still are walls, and cost no memory; the budget holds\n");
}
// What a reset keeps, and who asks for one.
static void goalsRemembered() {
  auto attempt = [](int epoch, int errors, int roster = 15) {
    room(40, 40, {"##############", "#            #", "#  $$$$ .... #", "#  $$$$ .... #", "#  $$$$ .... #", "#  $$$$ .... #", "#            #", "##############"});
    me.x = 41; me.y = 41; me.sx = 42; me.sy = 41; me.frame = 0; me.id = 1; me.phase = SOKO; me.family = SOLIDS; me.roster = roster; me.epoch = epoch; soko.job = REST; soko.plans = 7;
    baseX = baseY = 400; CHECK(keepMap()); opened = true; unlay();
    me.x += 200;                                 // far from the start, so that map and ant do not fit on one grid
    clearView(); me.errors = errors; me.act = RESET; me.T = 2561; foot = -1; settle();
    CHECK(wasReset && me.epoch == (epoch == 15 ? roster == 15 ? 4 : 0 : epoch + 1) && me.phase == EXPLORE && !soko.job && !soko.plans && !me.errors);
  };
  attempt(0, 0); CHECK(me.box.w && me.x == 442 && me.y == 441 && me.frame == 0 && openMap());
  CHECK(tilesOf(GOAL) == 16 && !tilesOf(CRATE) && tilesOf(WALL) == 2 * 14 + 2 * 6);
  int floor = 0; each([&](int x, int y) { floor += grid[y][x] == FLOOR; }); CHECK(!floor);  // is seen again
  // A crate may stand on a goal that it had left: that is no conflict now. Without a reset it is one.
  int gx = 0, gy = 0; each([&](int x, int y) { if (grid[y][x] & GOAL) { gx = x; gy = y; } });
  mark(gx, gy, FLOOR | GOAL | CRATE); CHECK(!me.errors && grid[gy][gx] == (FLOOR | GOAL | CRATE));
  me.epoch = 0; mark(gx, gy, WALL); CHECK(me.errors);
  // The middle of a 5 x 5 on remembered goals: nobody sees that it is there again.
  room(40, 40, {"###############", "#             #", "# $$$$$ ..... #", "# $$$$$ ..... #", "# $$,$$ ..... #", "# $$$$$ ..... #", "# $$$$$ ..... #", "#             #", "###############"});
  grid[44][44] = FLOOR | GOAL; me.epoch = 1; CHECK(unseen(44, 44)); CHECK(tellApart() && crates == 1 && shapes[0].n == 25);
  me.epoch = 0; CHECK(!unseen(44, 44));
  // A square at home with floor beside it: after a reset only a corner of it is looked at, for the other goals are known already.
  room(40, 40, {"##########", "#        #", "# ****   #", "# ****   #", "# ****   #", "# ****   #", "##########"});
  for (int y = 42; y < 46; y++) for (int x = 42; x < 46; x++) if (x < 44 && y > 42) grid[y][x] = FLOOR | GOAL;
  me.epoch = 1; CHECK(tellApart() && crates == 1 && shapes[0].n == 16 && homeX[0] == 42 && homeY[0] == 42 && findHomes());
  // Goals that nobody can see: only a guess finds them, and it takes them for floor. What is known not to be a goal stays that.
  room(40, 40, {"##############", "#            #", "# $$$$  .... #", "# $$$$  .... #", "# $$$$  .... #", "# $$$$  .... #", "##############"});
  me.epoch = 0; grid[42][48] = grid[43][48] = 0;
  CHECK(tellApart() && !findHomes() && !grid[42][48] && findHomes(PIN) && goalX[0] == 48 && goalY[0] == 42 && grid[42][48] == (FLOOR | GOAL));
  grid[43][48] = FLOOR; CHECK(!findHomes(PIN));
  attempt(1, 0); CHECK(!me.box.w && !me.size);     // every other time nothing is kept
  attempt(15, 0); attempt(15, 0, 31);               // the count of attempts goes round, but on Sokoban not to the first ones
  attempt(0, 1); CHECK(!me.box.w && !me.size && me.frame == 1 && me.x == MID);  // and never after a conflict
  attempt(0, 0, 31); CHECK(!me.box.w && !me.size);  // nor on a maze, if a fifth ant has turned up
  // Votes: whoever is alone in thinking that all is done, or cannot finish its map. Never on a maze, and not at once.
  auto votes = [](int phase, int job, int T, int last, int born, int roster) {
    clearView(); me = fresh(2, MID, MID); me.phase = phase; me.family = SOLIDS; me.roster = roster; me.T = T; me.last = last; me.born = born; soko = Soko{}; soko.job = job; soko.since = T; return joinsWindow();
  };
  CHECK(votes(SOKO, SOLVED, 2559, 1900, 0, 15)); CHECK(!votes(SOKO, SOLVED, 2559, 2300, 0, 15));
  CHECK(votes(EXPLORE, 0, 4351, 4350, 0, 15)); CHECK(!votes(EXPLORE, 0, 4351, 4350, 2, 15));
  CHECK(!votes(EXPLORE, 0, 4351, 4350, 0, 31)); CHECK(!votes(EXPLORE, 0, 2559, 2550, 0, 15));
  CHECK(votes(SOKO, MEET, 2559, 1300, 0, 15)); CHECK(!votes(SOKO, MEET, 2559, 1700, 0, 15)); me.epoch = 1; CHECK(joinsWindow());  // less patient after a reset
  // So many plans in one attempt, and no more. The number is remembered, and gone after a reset.
  room(40, 40, {"##############", "#            #", "#  $$$$ .... #", "#  $$$$ .... #", "#  $$$$ .... #", "#  $$$$ .... #", "#            #", "##############"});
  CHECK(tellApart()); soko = Soko{}; int made = 0; while (planLegs(41, 41)) made++; CHECK(made == MOST_PLANS);
  forget();
  printf("sokoban: walls and goals kept over every other reset; who asks for one; no endless planning\n");
}

// ---- Sokoban: what the reviews of 2026-12-24 found ----
static const std::vector<std::vector<std::string>> OUTLINES = {
  {"####", "#..#", "#..#", "####"}, {"#####", "#...#", "#...#", "#...#", "#####"}, {"######", "#....#", "#....#", "#....#", "#....#", "######"}, {"####", "#..#", "#..#", "#..#"}, {"#..#..#", "#######"},
  std::vector<std::string>(4, "########"), std::vector<std::string>(4, "############")};
static Shape outline(const std::vector<std::string> &rows) {
  Shape s{}; s.h = (int)rows.size(); s.w = (int)rows[0].size();
  for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) if (rows[y][x] == '#') { s.on[y][x] = true; s.x[s.n] = x; s.y[s.n++] = y; }
  return s;
}
static void pushPlaces() {
  forget();
  // Mazes: as ever.
  auto asEver = [](Shape &s) {
    for (int side = 0; side < 4; side++) {
      int d = pushDir(side), n = 0, px[MOST_TILES], py[MOST_TILES];
      for (int a = -1; a <= REACH; a++) for (int b = -1; b <= REACH; b++) {
        int u = DX[d] ? b : a, v = DX[d] ? a : b;
        if (s.has(u, v) || !s.has(u + DX[d], v + DY[d]) || s.has(u - DX[d], v - DY[d])) continue;
        if (n < MOST_TILES) { px[n] = u; py[n++] = v; }
      }
      int groups = n < 4 ? 0 : n - 3 < STANDS ? n - 3 : STANDS; s.stands[side] = groups;
      for (int g = 0; g < groups; g++) {
        int first = groups == n - 3 ? ((n - 4) / 2 + g) % groups : ((n - 4) * (2 * ((g + 1) % STANDS) + 1)) / (2 * STANDS);
        for (int i = 0; i < 4; i++) { s.slot[side][g][i][0] = px[first + i]; s.slot[side][g][i][1] = py[first + i]; }
      }
    }
  };
  for (int n = 0; n < 4000; n++) {
    Shape s{}; s.w = 1 + pick(14); s.h = 1 + pick(14);
    for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w && s.n < MOST_TILES; x++) if (pick(5)) { s.on[y][x] = true; s.x[s.n] = x; s.y[s.n++] = y; }
    Shape t = s; findStands(s); asEver(t); CHECK(!__builtin_memcmp(&s, &t, sizeof s));
  }
  // Sokoban: the first group of every side can be reached from outside, and no place is used twice. The number after the last group is free for useLeg().
  forms = 1;
  for (auto &rows : OUTLINES) {
    Shape s = outline(rows); findStands(s);
    reach(40, 40, [&](int x, int y) { return x < 80 && y < 80 && !s.has(x - 50, y - 50); });
    for (int side = 0; side < 4; side++) {
      const int d = pushDir(side), most = DX[d] ? s.h : s.w; int good = 0; CHECK(s.stands[side] <= OWN);
      for (int g = 0; g < s.stands[side]; g++) {
        int here = 0;
        for (int i = 0; i < 4; i++) {
          auto &q = s.slot[side][g][i];
          CHECK(s.has(q[0] + DX[d], q[1] + DY[d]) && !s.has(q[0], q[1]) && !s.has(q[0] - DX[d], q[1] - DY[d]));
          for (int j = 0; j < i; j++) CHECK(q[0] != s.slot[side][g][j][0] || q[1] != s.slot[side][g][j][1]);
          here += seen[50 + q[1]][50 + q[0]];
        }
        good += here == 4;
      }
      if (most >= 4) CHECK(good);
    }
  }
  forget();
  printf("places: as ever for mazes; hollow crates pushed from outside\n");
}
// ---- Sokoban: any four places, and crates that are all in each other's way ----
// Can one crate get from its corner to a goal, by the rules, with any four places? Tries everything: a state is its corner and the area of the crew.
static int splits;                                  // pushes after which the places are no longer in one area
static bool canPush(const Shape &s, int x0, int y0, int hx, int hy, int gx, int gy) {
  std::map<std::vector<int>, bool> done; std::vector<std::vector<int>> todo;
  auto area = [&](int x, int y, int a, int b) {                // its first tile
    reach(a, b, [&](int u, int v) { return floorAt(u, v) && !s.has(u - x, v - y); });
    int first = S * S; each([&](int u, int v) { if (seen[v][u] && v * S + u < first) first = v * S + u; }); return first;
  };
  auto add = [&](int x, int y, int a, int b) { std::vector<int> t{x, y, area(x, y, a, b)}; if (!done[t]) { done[t] = true; todo.push_back(t); } };
  add(x0, y0, hx, hy);
  for (size_t n = 0; n < todo.size(); n++) {
    const int x = todo[n][0], y = todo[n][1], home = todo[n][2];
    if (x == gx && y == gy) return true;
    for (int d = 0; d < 4; d++) {
      std::vector<std::pair<int, int>> at;
      area(x, y, home % S, home / S);
      bool open = true;
      for (int i = 0; i < s.n; i++) {
        const int u = x + s.x[i], v = y + s.y[i], a = u - DX[d], b = v - DY[d];
        open = open && floorAt(u + DX[d], v + DY[d]);
        if (!s.has(a - x, b - y) && !s.has(a - DX[d] - x, b - DY[d] - y) && seen[b][a]) at.push_back({u, v});  // stands on the crate's tile afterwards
      }
      if (open) for (auto &p : at) {
        area(x + DX[d], y + DY[d], p.first, p.second);
        int together = 0; for (auto &q : at) together += seen[q.second][q.first];
        splits += together < (int)at.size();
        if (together > 3) add(x + DX[d], y + DY[d], p.first, p.second);
      }
    }
  }
  return false;
}
static void anyFour() {
  // Twelve, ten and eight places, with walls on all but four that are no neighbours. The lane has no room to push from anywhere else.
  const std::vector<std::vector<std::string>> boards = {
    {"################", "#              #", "#              #", "#  ## #### ##  #", "# $$$$$$$$$$$$ #", "# $$$$$$$$$$$$ #", "# $$$$$$$$$$$$ #", "#              #", "#              #", "# ............ #", "# ............ #", "# ............ #", "################"},
    {"##############", "#            #", "#            #", "#            #", "# $$      $$ #", "# $$######$$ #", "# $$$$$$$$$$ #", "# $$$$$$$$$$ #", "# $$      $$ #", "# $$      $$ #", "#            #", "# ..      .. #", "# ..      .. #", "# .......... #", "# .......... #", "# ..      .. #", "# ..      .. #", "##############"},
    {"############", "#          #", "#          #", "#  # ## #  #", "# $$$$$$$$ #", "# $      $ #", "# $      $ #", "# $      $ #", "# $      $ #", "# $      $ #", "# $      $ #", "# $$$$$$$$ #", "#          #", "# ........ #", "# .      . #", "# .      . #", "# .      . #", "# .      . #", "# .      . #", "# .      . #", "# ........ #", "############"}};
  for (auto &rows : boards) {
    room(40, 40, rows); CHECK(tellApart() && crates == 1 && findHomes());
    reach(41, 41, freeFloor);                                      // none of the groups will do
    for (int g = 0; g < shapes[0].stands[0]; g++) { bool shut = false; for (auto &q : shapes[0].slot[0][g]) shut |= !seen[homeY[0] + q[1]][homeX[0] + q[0]]; CHECK(shut); }
    CHECK(solveAll(41, 41, false) && me.legs == 1 && (soko.stand[0] & 15) == OWN && soko.own[0] && follow(41, 41));
    CHECK(solveAll(41, 41, true) && follow(41, 41));               // the same in the larger memory
    // The ants know the same four places when they carry it out, from what they remember alone.
    int four[4][2]; copy(four, shapes[0].group(OWN));
    me.x = me.y = 41; me.phase = SOKO; me.T = 2000; CHECK(keepMap() && tellApart() && planLegs(41, 41)); const int own = soko.own[0], fill = me.fill;
    tellApart(); CHECK(useLeg(0) == OWN && soko.own[0] == own && !__builtin_memcmp(four, shapes[0].group(OWN), sizeof four));
    int order = 0; for (int i = 0; i < 4; i++) order |= 1 << (fill >> 2 * i & 3); CHECK(order == 15);
  }
  // Random crates between random pillars: there is a plan if and only if there is a way.
  int ways = 0, none = 0, own = 0;
  for (int n = 0; n < 1500; n++) {
    std::vector<std::string> rows(17, std::string(17, ' '));
    for (int i = 0; i < 17; i++) rows[0][i] = rows[16][i] = rows[i][0] = rows[i][16] = '#';
    for (int i = pick(45); i--;) rows[1 + pick(15)][1 + pick(15)] = '#';
    std::vector<std::string> form(2 + pick(5), std::string(5 + pick(5), '#'));
    for (int i = pick(4); i--;) { int a = pick((int)form[0].size()), b = pick((int)form.size()); for (int y = b; y < b + 2 && y < (int)form.size(); y++) for (int x = a; x < a + 3 && x < (int)form[0].size(); x++) form[y][x] = '.'; }
    Shape s = outline(form); if (s.n < 8) continue;
    const int d = pick(4), far = 1 + pick(2), x = 4 + pick(2), y = 5 + pick(3), gx = x + far * DX[d], gy = y + far * DY[d];
    for (int i = 0; i < s.n; i++) { rows[y + s.y[i]][x + s.x[i]] = '$'; rows[gy + s.y[i]][gx + s.x[i]] = ' '; }
    room(40, 40, rows);
    for (int i = 0; i < s.n; i++) grid[40 + gy + s.y[i]][40 + gx + s.x[i]] |= GOAL;
    if (!tellApart() || crates != 1 || shapes[0].n != s.n || !findHomes() || goalX[0] != 40 + homeX[0] - 40 + far * DX[d] || goalY[0] != homeY[0] + far * DY[d]) continue;
    int hx, hy; do hx = 41 + pick(15), hy = 41 + pick(15); while (!freeFloor(hx, hy));
    const bool way = canPush(shapes[0], homeX[0], homeY[0], hx, hy, goalX[0], goalY[0]), found = solveAll(hx, hy, n & 1);
    CHECK(way == found);
    if (found) { ways++; for (int i = 0; i < me.legs; i++) own += (soko.stand[i] & 3) == OWN; CHECK(follow(hx, hy)); } else none++;
  }
  CHECK(ways > 100 && none > 100 && own > 20);
  // The first push shuts the way around the crate, and a wall in its recess parts the places from then on; behind a flat side they would stay
  // together. Four in one room will do, and no mixed four; two and two will not.
  for (int gap : {3, 5}) {
    std::vector<std::string> rows = {"###############"};
    for (int y = 1; y < 12; y++) rows.push_back(y == 1 || y == 11 ? "#        ######" : y > 3 && y < 4 + gap ? "#######$      #" : "#    $$$      #");
    rows.push_back(rows[0]); room(40, 40, rows);
    CHECK(findCrates(me.box) && crates == 1); for (int i = 0; i < shapes[0].n; i++) grid[homeY[0] + shapes[0].y[i]][homeX[0] + shapes[0].x[i] + 1] |= GOAL;
    CHECK(tellApart() && crates == 1 && shapes[0].w == 3 && findHomes() && goalX[0] == homeX[0] + 1);
    splits = 0; const bool way = canPush(shapes[0], homeX[0], homeY[0], 41, 41, goalX[0], goalY[0]);
    CHECK(splits && way == (gap == 3) && solveAll(41, 41, false) == way);
    if (way) { CHECK(follow(41, 41) && me.legs == 1 && soko.len[0] == 1); for (auto &q : shapes[0].group(useLeg(0) & 15)) CHECK(q[1] > 4); }
  }
  // Room for a leg with one of the groups, but not for one with places of its own: no plan.
  for (int fits : {0, 1}) {
    room(40, 40, boards[0]); me.x = me.y = 41; me.phase = SOKO; me.T = 2000; CHECK(keepMap() && tellApart());
    me.size = (CAPACITY - SOKO_BITS - legBits(1) - 28 * fits) / 8; CHECK(planLegs(41, 41) == fits);
  }
  // The next leg is on the same side with four other places: the ants have to walk there first. With the same four they do not.
  for (int other : {0, 1}) {
    room(40, 40, boards[0]); me.x = me.y = 41; me.phase = SOKO; me.T = 2000; CHECK(keepMap() && tellApart() && planLegs(41, 41));
    me.legs = 2; soko.len[0] = soko.len[1] = 2; soko.stand[1] = soko.stand[0]; soko.own[1] = soko.own[0] ^ other; me.pushed = 2;
    clearView(); look(); warehouse(); CHECK((me.begun == me.T) == other);
  }
  // What nobody sees in the hole of a wide crate counts as floor, and only there; the map that is kept does not change.
  room(40, 40, {"#####################", "#                   #", "# $$$$$$$$          #", "# $  ??  $          #", "# $ ???? $          #", "# $ ???? $          #", "# $ ???? $          #", "# $ ???? $          #", "# $  ??  $          #", "# $$$$$$$$          #", "#                   #", "#####################"});
  for (int i = 0; i < 28; i++) { const int x = i < 8 ? i : i < 16 ? i - 8 : i < 22 ? 0 : 7, y = i < 8 ? 0 : i < 16 ? 7 : i < 22 ? i - 15 : i - 21; grid[42 + y][51 + x] |= GOAL; }
  me.x = me.y = 41; me.phase = SOKO; me.T = 2000; CHECK(keepMap() && tellApart() && planLegs(41, 41) && me.legs == 1 && soko.len[0] == 9);
  readMap(); CHECK(!grid[45][45]);
  // It may also be a goal: a frame that has to move by one, with the goals for its right side in its own hole, where nobody has seen the middle one.
  room(40, 40, {"##########", "#        #", "# $$$$$$ #", "# $    $ #", "# $  ? $ #", "# $    $ #", "# $$$$$$ #", "#        #", "##########"});
  for (int x = 41; x < 47; x++) for (int y : {42, 46}) grid[y][x] |= GOAL;
  for (int y = 43; y < 46; y++) for (int x : {41, 46}) grid[y][x] |= GOAL;
  grid[44][46] = 0; grid[44][45] = FLOOR;
  me.x = me.y = 41; me.phase = SOKO; me.T = 2000; CHECK(keepMap() && tellApart() && planLegs(41, 41) && me.legs == 1 && soko.len[0] == 1 && pushDir(soko.stand[0] >> 2 & 3) == 3);
  forget();
  printf("any four: %d pushes past pillars found and %d ruled out, as by trying everything; %d legs with places of their own\n", ways, none, own);
}
static void inEachOthersWay() {
  // An ell and a tee change places: each goal is under the other crate.
  const std::vector<std::string> rows = {"############################", "#                          #", "#                          #", "#                          #", "#     $$$$        $$$$     #", "#     $$$$        $$$$     #", "#     $$            $$     #", "#     $$            $$     #", "#                          #", "#                          #", "#                          #", "#                          #", "############################"};
  auto start = [&] { room(40, 40, rows); each([](int x, int y) { if (startCrate(x, y)) grid[y][x] |= GOAL; });
    for (int y = 46; y < 48; y++) { grid[y][46] &= ~GOAL; grid[y][47] &= ~GOAL; grid[y][48] |= GOAL; grid[y][49] |= GOAL; grid[y][60] &= ~GOAL; grid[y][61] &= ~GOAL; grid[y][58] |= GOAL; grid[y][59] |= GOAL; }
    CHECK(tellApart() && crates == 2 && kind[1] == 1 && findHomes()); copy(startX, homeX); copy(startY, homeY); me.legs = 0; soko = Soko{}; group[0] = 1; };
  start();
  for (int c = 0; c < 2; c++) { budget = MOST_OPENED; int x = 41, y = 41; CHECK(!solve(x, y, 1 << c, false) && !me.legs); }  // neither alone
  budget = MOST_OPENED; CHECK(deliver(41, 41, 0) && follow(41, 41));
  // One of them at home is enough, if the other still has a way there.
  start(); budget = MOST_OPENED; wanted = 3; int x = 41, y = 41; CHECK(solve(x, y, 3, false)); wanted = 0;
  int home = 0; for (int c = 0; c < 2; c++) home += startX[c] == goalX[c] && startY[c] == goalY[c]; CHECK(home == 1);
  // No way at all: it ends soon, within the budget, and leaves everything as it was.
  room(40, 40, {"##################", "#$$$$   $$$$     #", "#$$$$   $$$$     #", "#$$$$   $$$$     #", "#$$$$   $$$$     #", "#                #", "#    ........    #", "#    ........    #", "#    ........    #", "#    ........    #", "#                #", "##################"});
  CHECK(tellApart() && findHomes()); copy(startX, homeX); copy(startY, homeY); me.legs = 0; group[0] = 1; budget = MOST_OPENED;
  CHECK(!deliver(49, 46, 0) && !me.legs && !__builtin_memcmp(startX, homeX, crates * sizeof(int)) && !__builtin_memcmp(startY, homeY, crates * sizeof(int)) && total <= 0 && total > -MOST_OPENED / 4);
  // One can go home, the other never: what was done for the first is taken back.
  room(40, 40, {"##################", "#$$$$            #", "#$$$$   $$$$     #", "#$$$$   $        #", "#$$$$   $        #", "#       $        #", "#       $        #", "#                #", "# ....  ....     #", "# ....  .        #", "# ....  .        #", "# ....  .        #", "#       .        #", "#                #", "##################"});
  CHECK(tellApart() && crates == 2 && findHomes()); copy(startX, homeX); copy(startY, homeY); me.legs = 0; group[0] = 1;
  int alone = 0; for (int c = 0; c < 2; c++) { budget = MOST_OPENED; int a = 47, b = 41; alone += solve(a, b, 1 << c, false); copy(startX, homeX); copy(startY, homeY); me.legs = 0; } CHECK(alone == 1);
  budget = MOST_OPENED; CHECK(!deliver(47, 41, 0) && !me.legs && !__builtin_memcmp(startX, homeX, crates * sizeof(int)) && !__builtin_memcmp(startY, homeY, crates * sizeof(int)));
  forget();
  printf("in each other's way: two change places, one goes home while the other waits, and no way ends within the budget\n");
}
// ---- Sokoban: what the review of any four places and of the delivery step by step found ----
static void stepByStep() {
  auto begin = [] { CHECK(tellApart() && findHomes()); copy(startX, homeX); copy(startY, homeY); me.legs = 0; soko = Soko{}; for (int c : upTo{crates}) group[c] = 1 << c; budget = MOST_OPENED; wanted = 0; tries = 9; };
  auto same = [] { return !me.legs && !__builtin_memcmp(startX, homeX, crates * sizeof(int)) && !__builtin_memcmp(startY, homeY, crates * sizeof(int)); };
  // From a side with twelve places to one with four, of another crate: the numbers of the twelve say nothing about the four. The lane is as wide as
  // the first crate, and only its push opens the doors to the second one. What is not a place would be read from anywhere.
  room(40, S - EDGE - 16, {"##########################", "###########            ###", "###########            ###", "#          $$$$$$$$$$$$###", "#          $$$$$$$$$$$$###", "#         #            ###", "#   $$$$  #............###", "#   $$$$  #............###", "#   $$$$  #            ###", "#   $$$$  #            ###", "#         ################", "#   ....  ################", "#   ....  ################", "#   ....  ################", "#   ....  ################", "##########################"});
  begin(); CHECK(crates == 2);
#if __has_feature(address_sanitizer)
  { const int small = shapes[0].n == 16 ? 0 : 1, was = startY[small] * S + startX[small]; short bad = 0;  // what was never written leads to a byte that the sanitizer guards, behind the tables: so the board lies far down
    for (int k = -32768; k < 32768 && !bad; k++) if (__asan_address_is_poisoned((char *)&open_ + was + k)) bad = k;
    CHECK(bad); for (size_t i = 0; i < sizeof spare_ / 2; i++) ((short *)&spare_)[i] = bad; }
#endif
  CHECK(solveAll(55, S - EDGE - 15, false) && me.legs >= 2 && soko.stand[0] >> 4 != soko.stand[1] >> 4 && follow(55, S - EDGE - 15));

  // Two together, though one of them is at home already: it steps aside and comes back. In this order they are the last two that round 1 looks at.
  const std::vector<std::string> niche = {"######################", "######               #", "######               #", "#     $$$$   $$$$    #", "#     $$$$   $$$$    #", "#     $$$$   $$$$    #", "#     $$$$   $$$$    #", "######$$$$           #", "######               #", "######               #", "######               #", "######               #", "######               #", "######               #", "######               #", "######################"};
  auto shut = [&] { room(40, 40, niche); for (int y = 43; y < 47; y++) for (int x = 41; x < 45; x++) grid[y][x] |= GOAL; for (int y = 43; y < 48; y++) for (int x = 46; x < 50; x++) grid[y][x] |= GOAL; begin(); };
  shut(); CHECK(crates == 2 && kind[1] == 1);
  int away = startX[0] == goalX[0] && startY[0] == goalY[0]; CHECK(startX[!away] == goalX[!away] && startX[away] != goalX[away]);
  { int x = 58, y = 41; CHECK(!solve(x, y, 1 << away, false)); }
  begin(); total = MOST_OPENED; CHECK(nextStep(58, 41, 1) && follow(58, 41));

  // The glance at the rest. It solves the rest: then this is the way, and no further step is needed.
  auto row = [&](int n, int w, int h, bool stuck) {                // n squares, each one push from home; the last one may be in a corner
    std::vector<std::string> rows(h, std::string(w, ' '));
    for (int x = 0; x < w; x++) rows[0][x] = rows[h - 1][x] = '#';
    for (int y = 0; y < h; y++) rows[y][0] = rows[y][w - 1] = '#';
    for (int c = 0; c < n; c++) for (int i = 0; i < 16; i++) rows[(stuck && c == n - 1 ? 1 : 3) + i / 4][(stuck && c == n - 1 ? w - 5 : 3 + 7 * c) + i % 4] = '$';
    room(EDGE, EDGE, rows);
    for (int c = 0; c < n; c++) for (int i = 0; i < 16; i++) grid[EDGE + (stuck && c == n - 1 ? 7 : 4) + i / 4][EDGE + (stuck && c == n - 1 ? w - 5 : 3 + 7 * c) + i % 4] |= GOAL;
    begin(); CHECK(crates == n); for (int c = 0; c < n && !stuck; c++) CHECK(goalX[c] == startX[c] && goalY[c] == startY[c] + 1);
  };
  row(2, 20, 14, false); total = MOST_OPENED; tries = 5; CHECK(nextStep(EDGE + 1, EDGE + 1, 0) && tries == 5 && follow(EDGE + 1, EDGE + 1));
  // It shows that there is no way: the step is not taken, and all is as before.
  row(2, 20, 14, true); total = MOST_OPENED; tries = 5; CHECK(!nextStep(EDGE + 1, EDGE + 1, 0) && tries == 5 && same());
  // It ends without patience: that says nothing, and the step is taken.
  row(4, 40, 16, false); total = MOST_OPENED; tries = 5; CHECK(nextStep(EDGE + 1, EDGE + 1, 0) && tries < 5 && follow(EDGE + 1, EDGE + 1));
  // It ends without room, for the engine gives nothing: that says nothing either. The board is so large that there is just enough for one crate at a time.
  int w = 0, h = 0;
  for (int a = 60; a <= SPAN; a++) for (int b = 20; b <= SPAN; b++) if (const int rest = (int)sizeof scratch - 4 * ((1 << 12) + QUEUES) - 10 * a * b; rest >= 160 && rest < 200 && !w) { w = a; h = b; }
  CHECK(w);
  row(5, w, h, false); const int away_ = 31 ^ 1; { int x = EDGE + 1, y = EDGE + 1; grownMost = 0; CHECK(solve(x, y, 1, false)); budget = 1; CHECK(!solve(x, y, away_, false) && budget < 0); }
  begin(); total = MOST_OPENED; tries = 5; CHECK(nextStep(EDGE + 1, EDGE + 1, 0) && tries < 5 && follow(EDGE + 1, EDGE + 1)); grownMost = 224;
  // To begin costs 50, every state 1, and the glance is paid for, too.
  row(4, 40, 16, false); { int x = EDGE + 1, y = EDGE + 1; budget = 1000; CHECK(solve(x, y, 1, false)); } const int cost = 1000 - budget;
  begin(); total = 9000; tries = 1; CHECK(!nextStep(EDGE + 1, EDGE + 1, 0) && !tries && same() && total == 9000 - 50 - cost - 2);
  // No search gets more than what is left for all of them: the way is too long for 30 states.
  room(40, 40, {"##############################################################", "#                                                            #", "#  $$$$                                               ....   #", "#  $$$$                                               ....   #", "#  $$$$                                               ....   #", "#  $$$$                                               ....   #", "#                                                            #", "##############################################################"});
  for (int most : {30, 3000}) { begin(); total = most; CHECK(nextStep(41, 41, 0) == (most > 30)); CHECK(most > 30 || (total <= 0 && total >= -51)); }

  // Five that belong together, and one more: they go home as a group. All six at once are left to others, and so are five when there are no more.
  row(6, 60, 16, false); for (int c = 0; c < 6; c++) group[c] = c < 5 ? 31 : 32; CHECK(deliver(EDGE + 1, EDGE + 1, -1) && follow(EDGE + 1, EDGE + 1));
  for (int n : {4, 5, 6}) { row(n, 60, 16, false); for (int &m : group) m = (1 << n) - 1; CHECK(!deliver(EDGE + 1, EDGE + 1, -1) && same() && total == MOST_OPENED); }

  // The first push parts the places into four and four, and from one of the two rooms there is no way on. Upside down it is the other room.
  for (int turn_ : {0, 1}) {
    std::vector<std::string> rows = {"############", "#          #"};
    for (int y = 2; y < 6; y++) rows.push_back("#    $$$$$ #");
    for (int y = 6; y < 9; y++) rows.push_back("#########$ #");
    for (int y = 9; y < 12; y++) rows.push_back("#    $$$$$ #");
    rows.push_back("#          #"); rows.push_back("############");
    rows[8] = "#        $ #";                                       // here the lower part goes up afterwards; a fourth place for the lower room
    if (turn_) std::reverse(rows.begin(), rows.end());
    room(40, 40, rows); CHECK(findCrates(me.box) && crates == 1); const int up = turn_ ? 1 : -1;
    for (int i = 0; i < shapes[0].n; i++) grid[homeY[0] + shapes[0].y[i] + up][homeX[0] + shapes[0].x[i] + 1] |= GOAL;
    CHECK(tellApart() && crates == 1 && findHomes() && goalX[0] == homeX[0] + 1 && goalY[0] == homeY[0] + up);
    int at[MOST_TILES][2], open = 0, upper = 0; const int n = beside(shapes[0], 1, at);
    for (int i = 0; i < n; i++) if (floorAt(homeX[0] + at[i][0], homeY[0] + at[i][1])) { open++; upper += at[i][1] < 5; } CHECK(open == 8 && upper == 4);
    splits = 0; CHECK(canPush(shapes[0], homeX[0], homeY[0], 41, 41, goalX[0], goalY[0]) && splits);
    CHECK(solveAll(41, 41, false) && me.legs == 2 && follow(41, 41));
    for (auto &q : shapes[0].group(useLeg(0) & 15)) CHECK((q[1] < 5) == turn_);
  }

  // A frame goes right and then down. For the second leg the four walk through where nobody has seen the middle of its hole: it counts as floor in
  // every turn, not only while they plan. A wall that somebody sees there meanwhile does not stop them, for they need not go that way.
  for (int wall : {0, 1}) {
    room(40, 40, {"####################", "#                  #", "# $$$$$$$$         #", "# $      $         #", "# $ ???? $         #", "# $ ???? $         #", "# $ ???? $         #", "# $ ???? $         #", "# $      $         #", "# $$$$$$$$         #", "#                  #", "#                  #", "#                  #", "#                  #", "#                  #", "####################"});
    for (int i = 0; i < 64; i++) if (const int x = i % 8, y = i / 8; !(x % 7 && y % 7)) grid[46 + y][48 + x] |= GOAL;
    me.x = me.y = 41; me.phase = SOKO; me.T = 2000; me.id = 0; me.roster = 15; me.family = SOLIDS; CHECK(keepMap() && tellApart() && crates == 1 && planLegs(41, 41) && me.legs == 2);
    const int stand = useLeg(0) & 15, d = pushDir(stand / 4), len = soko.len[0]; auto q = shapes[0].group(stand)[0];
    bool inside_ = false; for (auto &p : shapes[0].group(stand)) { const int x = homeX[0] + p[0] + len * DX[d], y = homeY[0] + p[1] + len * DY[d]; inside_ |= x > 43 && x < 48 && y > 43 && y < 48; } CHECK(inside_);
    me.slot = 0; me.x = homeX[0] + q[0] + len * DX[d]; me.y = homeY[0] + q[1] + len * DY[d]; me.pushed = len;
    const int cx = homeX[0] + len * DX[d] - me.x, cy = homeY[0] + len * DY[d] - me.y;
    memories[0].clear(); opened = false; clearView(); look();
    for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (shapes[0].has(u - 2 - cx, v - 2 - cy)) view[v][u] = Object::BlockA;
    CHECK(openMap()); int hidden = 0; for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (!grid[me.y + v - 2][me.x + u - 2] && view[v][u] == Object::Empty) { hidden++; if (wall && hidden == 1) view[v][u] = Object::Wall; } CHECK(hidden);
    warehouse(); CHECK(soko.job == PUSHING && me.leg == 1 && !me.abort && dance.length > 0);
  }

  // A push that fails after others have worked: all four are in their places, seen or not. But one that is seen to be free is free.
  for (int moved : {0, 1}) for (int free_ : {0, 1}) {
    room(40, 40, {"######################", "#                    #", "#  $$$$$$$$          #", "#  $$$$$$$$          #", "#  $$$$$$$$          #", "#                    #", "#                    #", "#                    #", "#                    #", "#                    #", "######################"});
    for (int y = 45; y < 48; y++) for (int x = 43; x < 51; x++) grid[y][x] |= GOAL;
    me.x = me.y = 41; me.phase = SOKO; me.T = 2000; me.id = 0; me.roster = 15; me.family = SOLIDS; CHECK(keepMap() && tellApart() && planLegs(41, 41) && me.legs == 1);
    int at[MOST_TILES][2]; CHECK(beside(shapes[0], 2, at) == 8); soko.stand[0] = 0 << 2 | OWN; soko.own[0] = 0 | 1 << 7 | 6 << 14 | 7 << 21; useLeg(0);
    me.pushed = moved; me.slot = 0; me.x = homeX[0]; me.y = homeY[0] - 1 + moved;
    const int ax = homeX[0] + 3, ay = homeY[0] + 3 + moved; grid[ay][ax] = 0; opened = true; CHECK(keepMap());
    clearView(); look(); for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (startCrate(me.x + u - 2, me.y + v - 2 - moved)) view[v][u] = Object::BlockA;
    if (!free_) view[2][3] = Object::Player;
    me.last = me.T; me.T += 1000; const int ox = ax - me.x, oy = ay - me.y; memories[0].clear(); warehouse(); CHECK(soko.job == MEET);
    openMap(); CHECK(grid[me.y + oy][me.x + ox] == (moved && !free_ ? WALL : 0));
  }
  forget();
  printf("step by step: from wide to narrow crates, one steps aside, three ends of a glance, groups of five, places in two rooms, a frame around a corner, a wall behind a wide crate\n");
}
// ---- Sokoban: dead ends ----
// What is easy to bring home can shut out the rest, and nobody sees that at a glance.
static void deadEnds() {
  auto start = [](int epoch) { me.epoch = epoch; CHECK(tellApart() && findHomes()); copy(startX, homeX); copy(startY, homeY); me.legs = 0; soko = Soko{}; group[0] = 1; };
  auto home = [](int c) { for (int g : upTo{crates}) if (kind[g] == kind[c] && startX[c] == goalX[g] && startY[c] == goalY[g]) return true; return false; };
  // Four squares, each one short push from home, where it shuts the hall for good; and at its end two crates that have to change places.
  room(40, 40, {"###############################################################", "####     ###     ###     ###     ###                          #", "#### $$$$### $$$$### $$$$### $$$$###                          #", "#### $$$$### $$$$### $$$$### $$$$###                          #", "#### $$$$### $$$$### $$$$### $$$$###     ****        ****     #", "#### $$$$### $$$$### $$$$### $$$$###     ****        ****     #", "####     ###     ###     ###     ###     $$..        ..$$     #", "#    ....    ....    ....    ....        $$..        ..$$     #", "#    ....    ....    ....    ....                             #", "#    ....    ....    ....    ....                             #", "#    ....    ....    ....    ....                             #", "####################################                          #", "####################################                          #", "####################################                          #", "####################################                          #"});
  start(0); CHECK(crates == 6);
  int first = 0, near = 0; for (int c : upTo{crates}) { if (homeX[c] == 45) first = c; if (homeX[c] == 53) near = c; }
  int x = 41, y = 47; CHECK(solve(x, y, 1 << near, false) && home(near));
  budget = 1; CHECK(!solve(x, y, 63 ^ 1 << near, false) && budget < 0);                // a glance finds nothing wrong: one can still be pushed
  for (int c : upTo{crates}) if (homeX[c] > homeX[near]) { int a = x, b = y; budget = MOST_OPENED; CHECK(!solve(a, b, 1 << c, false) && budget >= 0); }  // but none of those beyond it has a way
  { int a = x, b = y; budget = MOST_OPENED; CHECK(!solve(a, b, 63 ^ 1 << near, false) && budget > 0); }  // nor have all of them together
  // The first attempt finds the right order: a round that ends like this tells the next one with whom to begin.
  start(0); budget = MOST_OPENED / 2; CHECK(deliver(41, 47, 0) && follow(41, 47));
  CHECK(shapes[soko.stand[0] >> 4].n != 16 && soko.stand[me.legs - 1] >> 4 == first); int learned = 0; for (int s : stuck) learned += s != 0; CHECK(lap > 0 && learned >= lap);
  start(0); budget = MOST_OPENED / 2; deliver(41, 47, 0); const int legs = me.legs, laps = lap; start(0); budget = MOST_OPENED / 2; CHECK(deliver(41, 47, 0) && me.legs == legs && lap == laps);  // nothing is left over from the plan before

  // A cork: the bar is at home in the only door, with the crew inside and three squares outside. Once it is back nobody gets it out again. So one that is
  // at home has to leave and to stay away while the others go home, which only every other attempt allows.
  const std::vector<std::string> cork = {"################################################", "#                #####                         #", "#  ....          #####      $$$$   $$$$        #", "#  ....          #####      $$$$   $$$$        #", "#  ....          #####      $$$$   $$$$        #", "#  ....          #####      $$$$   $$$$        #", "#                #####                         #", "#                #####                         #", "#  ....          *****                         #", "#  ....    #     *****                         #", "#  ....          *****                         #", "#  ....          *****                         #", "#                #####                         #", "#                #####                         #", "#  ....          #####      $$$$               #", "#  ....          #####      $$$$               #", "#  ....          #####      $$$$               #", "#  ....          #####      $$$$               #", "#                #####                         #", "################################################"};
  for (int epoch : {0, 1}) {
    room(40, 40, cork); start(epoch); CHECK(crates == 4); int bar = 0; for (int c : upTo{crates}) if (shapes[c].n == 20) bar = c;
    CHECK(home(bar)); budget = MOST_OPENED / 32; const bool found = deliver(48, 48, 0); CHECK(found == epoch);
    if (!found) { CHECK(!me.legs && home(bar)); continue; }
    CHECK(follow(48, 48) && soko.stand[0] >> 4 == bar && soko.stand[me.legs - 1] >> 4 == bar);
    int others = 0; for (int l = 0; l < me.legs; l++) others |= 1 << (soko.stand[l] >> 4); CHECK(others == 15);
  }
  // One stands on the goal of another, and a third shuts its own way home, but only for now. In every other attempt it may step aside all the same.
  const std::vector<std::string> aside = {"##########################################", "#                  #########             #", "#                  #########      ....   #", "#                  #########      ....   #", "#                  #########      ...    #", "#       ****         $$$$         ...    #", "#       ****         $$$$                #", "#       **$          $$$$                #", "#       **$          $$$$                #", "#  $$$$            #########      ....   #", "#  $$$$            #########      ....   #", "#  $$              #########      ....   #", "#  $$              #########      ....   #", "#                  #########             #", "#                  #########             #", "##########################################"};
  for (int epoch : {0, 1}) {
    room(40, 40, aside); start(epoch); CHECK(crates == 3);
    int guest = 0, owner = 0; for (int c : upTo{crates}) { if (homeX[c] == 48) guest = c; if (homeX[c] == 43) owner = c; }
    CHECK(shapes[guest].n == 14 && shapes[owner].n == 12 && goalX[owner] == homeX[guest] && goalY[owner] == homeY[guest]);
    int x = 41, y = 41; CHECK(!solve(x, y, 1 << owner, false));
    budget = MOST_OPENED; wanted = 1 << owner; const bool found = solve(x, y, 1 << owner | 1 << guest, false); wanted = 0;
    CHECK(found == epoch && home(owner) == found && !home(guest));
    start(epoch); budget = MOST_OPENED / 2; CHECK(deliver(41, 41, 0) && follow(41, 41));
  }
  // Two that cannot move at all: in every other attempt such a round leaves no mark.
  for (int epoch : {0, 1}) {
    room(40, 40, {"##################", "#$$$$   $$$$     #", "#$$$$   $$$$     #", "#$$$$   $$$$     #", "#$$$$   $$$$     #", "#                #", "#    ........    #", "#    ........    #", "#    ........    #", "#    ........    #", "#                #", "##################"});
    start(epoch); wipe(stuck); total = MOST_OPENED; tries = 5; CHECK(!nextStep(49, 46, 0) && stuck[1] == (epoch ? 0 : 3));
  }
  forget();
  printf("dead ends: what shuts the hall goes home last, a cork stays out until all others are in, and one steps aside though its way home is shut for now\n");
}
// Four ants in a room, all of them with meet() alone. The turn in which all four stop waiting for each other, or -1.
static int gathered(const std::vector<std::string> &rows, std::vector<std::pair<int, int>> at, int *cx = nullptr) {
  int since[4] = {}, old[4]; std::vector<std::pair<int, int>> next;
  for (int T = 1; T < 600; T++) {
    copy(old, since); next = at; int over = 0;
    for (int i = 0; i < 4; i++) {
      room(40, 40, rows); clearView(); __builtin_memset(view, 0, sizeof view);
      me.T = T; me.id = i; me.x = at[i].first; me.y = at[i].second; me.phase = SOKO; me.family = SOLIDS; me.roster = 15; me.trail = 1; soko.since = old[i]; soko.plans = MOST_PLANS;  // no room for a second try
      for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (!floorAt(me.x + u - 2, me.y + v - 2)) view[v][u] = Object::Wall;
      view[2][2] = Object::Player;
      for (int j = 0; j < 4; j++) if (int u = at[j].first - me.x, v = at[j].second - me.y; j != i && u * u < 5 && v * v < 5) {
        view[v + 2][u + 2] = Object::Player; near[nears].s = me; near[nears].s.id = j; near[nears].u = u; near[nears].v = v; nearSoko[nears++] = Talk{MEET, old[j], 0};
      }
      reach(me.x, me.y, freeFloor); meet(); since[i] = soko.since; over += soko.job == REST;    // no crate, so no plan
      if (me.act == WALK) next[i] = {me.x + DX[me.dir], me.y + DY[me.dir]};
    }
    if (over) { if (cx) *cx = at[0].first + at[1].first + at[2].first + at[3].first; return over == 4 ? T : -2; }
    for (int i = 0; i < 4; i++) { bool free = true; for (int j = 0; j < 4; j++) free = free && (j == i || (next[i] != at[j] && (next[i] != next[j] || j > i))); if (!free) next[i] = at[i]; }
    at = next;
  }
  return -1;
}
// A board looks the same to all planning, however it is shown; and what an ant sees and does fits the turned map.
static void eightWays() {
  const std::vector<std::string> rows = {"###########", "#   ## .  #", "#      #  #", "##    ##  #", "#  $$     #", "#  $$  # ##", "###########"};
  const int w = 11, h = 7;
  std::vector<std::vector<int>> first(8); std::set<int> chosen;
  for (int t = 0; t < 8; t++) {
    std::vector<std::string> shown(t & 4 ? w : h, std::string(t & 4 ? h : w, ' '));
    int px = 1, py = 1;                           // where the ant is
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int a = x, b = y; flip(a, b, t & 3, 0); if (t & 1) a += w - 1; if (t & 2) b += h - 1; if (t & 4) std::swap(a, b); shown[b][a] = rows[y][x]; if (x == 1 && y == 1) { px = a; py = b; } }
    for (int seed = 0; seed < 8; seed++) {
      room(41, 43, shown); soko = Soko{}; me.x = me.sx = me.cx = 41 + px; me.y = me.sy = me.cy = 43 + py; baseX = 7; baseY = 9;
      reach(me.x, me.y, freeFloor); soko.turn = facing(seed); if (!t) chosen.insert(soko.turn);
      unsigned char was[S][S]; copy(was, grid);
      const int q = soko.turn, x0 = me.x, y0 = me.y;
      spin(q % 7 > 4 ? 11 - q : q);
      std::vector<int> now{me.x - knownBox().x, me.y - knownBox().y, knownBox().w};
      each([&](int x, int y) { if (knownBox().has(x, y)) now.push_back(grid[y][x]); });
      if (!t) first[seed] = now;
      CHECK(now == first[seed]);                  // the same map from all eight sides
      CHECK((grid[me.y][me.x] & 3) == FLOOR && me.sx == me.x && me.cy == me.y);
      for (int k : upTo{4}) {                     // a step on the map is the same step on the board
        int x = me.x + DX[k], y = me.y + DY[k]; flip(x, y, q, S - 1);
        int d = 0; while (go(k) != move("NESW"[d])) d++;
        CHECK(x == x0 + DX[d] && y == y0 + DY[d]);
        clearView(); tiles[12 + 5 * DY[d] + DX[d]].object = 1; CHECK(peek(DX[k], DY[k]).object == Object::Wall);
      }
      spin(q); CHECK(!__builtin_memcmp(was, grid, sizeof was) && me.x == x0 && me.y == y0 && me.sx == x0 && baseX == 7 && baseY == 9);
    }
  }
  CHECK(chosen.size() > 2);                       // another seed, another side
  soko = Soko{}; baseX = baseY = 0;
}
// The last one stands behind those who are seated, and the free place is before them: one of them moves on. Then it can take that one's place.
static void shutIn() {
  room(40, 40, {"########", "#      #", "# $$ # #", "# $$   #", "# $$$$##", "# $$$$ #", "#      #", "#      #", "#      #", "#      #", "########"});
  CHECK(findCrates(me.box) && crates == 1); copy(nowX, homeX); copy(nowY, homeY);
  int stand = 0; Shape &s = shapes[0]; const int want[4][2] = {{0, -1}, {1, -1}, {2, 1}, {3, 1}};
  s.stands[0] = 1; copy(s.slot[0][0], want);
  me.phase = SOKO; me.family = SOLIDS; me.roster = 15; me.cx = homeX[0]; me.cy = homeY[0]; me.x = 43; me.y = 41; me.fill = 0x1b; me.last = 1000; layCrateNow();
  auto turn = [&](int T) { clearView(); put(1, 1, 0); tiles[12 - 1 - 5].object = tiles[12 - 5].object = tiles[12 + 1 - 5].object = 1; look(); me.T = T; me.act = STAY; me.abort = 0; carry(s, stand, s.group(stand), true); return me.act == WALK ? me.dir : -1; };
  CHECK(turn(1100) == -1 && turn(1130) == 3);
}
static void smallRooms() {
  CHECK(gathered({"##########", "#        #", "######  ##", "######  ##", "##########"}, {{41, 41}, {42, 41}, {43, 41}, {48, 41}}) > 0);      // a room of 2 x 2 off a lane, and more
  CHECK(gathered({"###########", "#         #", "##### #####", "##### #####", "###########"}, {{41, 41}, {42, 41}, {43, 41}, {44, 41}}) > 0);   // where three lanes meet
  CHECK(gathered({"###########", "#         #", "##### #####", "##### #####", "##### #####", "###########"}, {{45, 44}, {42, 41}, {49, 41}, {48, 41}}) > 0);  // from all sides
  CHECK(gathered({"############", "#          #", "#          #", "############"}, {{41, 41}, {42, 42}, {49, 41}, {50, 42}}) > 0);                // two wide
  CHECK(gathered({"##########", "#        #", "#    #   #", "#        #", "#        #", "##########"}, {{41, 41}, {48, 41}, {41, 44}, {48, 44}}) > 0);    // 3 x 3: as ever
  CHECK(gathered({"##############", "#            #", "##############"}, {{41, 41}, {42, 41}, {43, 41}, {44, 41}}) == -1);                             // one wide and straight: a reset, see joinsWindow()
  // Which place: that of 3 x 3 as ever, wherever a smaller one comes first.
  room(40, 40, {"##########", "#  ####  #", "#  ####  #", "##      ##", "##      ##", "##      ##", "##########"}); me.x = 43; me.y = 44; me.phase = SOKO; me.roster = 7; clearView(); look();
  reach(me.x, me.y, freeFloor); CHECK(meet() == wait() && me.act == STAY);                                                                    // the middle of the first 3 x 3
  // Someone knows that this attempt has failed. Before the first plan that says nothing.
  for (int crates_ : {0, 1}) for (int lost : {0, 1}) {
    room(40, 40, {"######", "#    #", "#    #", "#    #", "######"}); me.x = me.y = 42; me.T = 2000; me.phase = SOKO; me.roster = 15; clearView(); look(); reach(42, 42, freeFloor);
    soko.crates = crates_; nears = 1; near[0].s = me; near[0].s.phase = lost ? LOST : SOKO; near[0].u = 1; near[0].v = 0; nearSoko[0] = Talk{lost ? MEET : REST, 0, 0};
    meet(); CHECK(soko.job == (crates_ ? REST : MEET));
  }
  // All that is in sight is at home before anything was pushed: there is more behind that crate. After a plan it is the end.
  for (int unseen_ : {0, 1}) for (int planned : {0, 1}) {
    room(40, 40, {"##################", "#    $$$$        #", "#    $$$$        #", "#    $$$$        #", "#    $$$$        #", "##################"});
    for (int y = 41; y < 45; y++) for (int x = 45; x < 57; x++) if (x < 49) grid[y][x] |= GOAL; else if (unseen_) grid[y][x] = 0;
    me.x = me.y = 42; me.T = 3000; me.phase = SOKO; me.roster = 15; me.trail = 1; soko.crates = planned; soko.since = 2900; CHECK(keepMap());
    nears = 3; for (int i = 0; i < 3; i++) { near[i].s = me; near[i].s.id = i + 1; near[i].u = i - 1; near[i].v = 1; nearSoko[i] = Talk{MEET, 2900, 0}; }
    meet(); CHECK(soko.job == (unseen_ && !planned ? PUSHING : SOLVED));
  }
  // Nothing unseen that anyone could ever get to: no search for it. One tile that nobody has seen, behind the crate: there is.
  for (int unseen_ : {0, 1}) {
    room(40, 40, {"############", "#$$$$      #", "#$$$$      #", "#$$$$      #", "#$$$$      #", "#     .... #", "#     .... #", "#     .... #", "#     .... #", "############"});
    if (unseen_) grid[42][40] = 0;
    me.x = me.y = 46; me.T = 3000; me.phase = SOKO; CHECK(keepMap() && tellApart()); CHECK(!planLegs(46, 46) && (budget == MOST_OPENED) == !unseen_);
  }
  forget();
  printf("meeting: places of 4 to 9 tiles, a straight lane has none; who knows of a failure says so; a hidden room is no end\n");
}
// The way to the first places, and a change of sides.
static void detours() {
  int walked = 0;
  for (int locked : {0, 1}) {
    forget(); clearView();
    // A lane with the four places, x = 59 and y = 50 to 53, open at both ends, which a way of 96 tiles joins.
    auto open = [&](int x, int y) { return (x == 59 && y > 48 && y < 71) || (y == 49 && x > 29 && x < 60) || (x == 30 && y > 48 && y < 71) || (y == 70 && x > 29 && x < 60); };
    each([&](int x, int y) { grid[y][x] = open(x, y) ? FLOOR : x > 59 && x < 64 && y > 49 && y < 54 ? FLOOR | CRATE : WALL; });
    if (locked) grid[49][58] = WALL;
    me.box = knownBox(); me.phase = SOKO; me.family = SOLIDS; me.roster = 15; me.id = 3; me.x = 59; me.y = 49; me.T = me.last = 1000; soko.job = PUSHING; soko.crates = 1;
    crates = 1; shapes[0] = outline(std::vector<std::string>(4, "####")); findStands(shapes[0]); nowX[0] = me.cx = 60; nowY[0] = me.cy = 50; layCrateNow(); layObstacles(0);
    const int stand = 12; CHECK(pushDir(3) == 1); auto &q = shapes[0].group(stand);
    for (int i = 0; i < 4; i++) { CHECK(q[i][0] == -1 && q[i][1] == i); }
    me.slot = 3; me.fill = 256 | 3 << 6 | 2 << 4 | 1 << 2 | 0; me.acks = 3;          // whoever saw two of them taken
    int changes = 0; const int from[4][2] = {};
    for (int n = 0; n < 250 && !me.abort; n++) {
      me.T++; settle(); if (me.x == 59 && me.y == 53) break;
      for (auto &r : view) for (auto &v : r) v = Object::Empty;
      each([&](int x, int y) { if (inView(x, y)) view[y - me.y + 2][x - me.x + 2] = grid[y][x] == WALL ? Object::Wall : startCrate(x, y) ? Object::BlockA : (x == me.x && y == me.y) || (x == 59 && y > 49 && y < 53) ? Object::Player : Object::Empty; });
      const int was = me.slot;
      carry(shapes[0], stand, from, true); changes += me.slot != was; walked += !locked && me.act == WALK;
      if (locked && n == 30) break;
    }
    if (locked) CHECK(changes > 0); else CHECK(me.x == 59 && me.y == 53 && !changes && walked < 200);     // who cannot move at all tries another
  }
  // Three have taken the other places, and the free one is on the wrong side of them for the fourth: later they move over.
  for (int late : {100, 129}) {
    forget(); clearView(); each([](int x, int y) { grid[y][x] = x == 59 && y > 48 && y < 55 ? FLOOR : x > 59 && x < 64 && y > 49 && y < 54 ? FLOOR | CRATE : WALL; });
    me.phase = SOKO; me.roster = 15; me.id = 1; me.x = 59; me.y = 52; me.last = 1000; me.T = 1000 + late; soko.job = PUSHING; crates = 1; shapes[0] = outline(std::vector<std::string>(4, "####")); findStands(shapes[0]);
    nowX[0] = me.cx = 60; nowY[0] = me.cy = 50; layCrateNow(); layObstacles(0); __builtin_memset(view, 0, sizeof view); view[2][2] = view[1][2] = view[0][2] = Object::Player;
    me.slot = 2; me.fill = 256 | 3 << 6 | 2 << 4 | 1 << 2; const int from[4][2] = {}; carry(shapes[0], 12, from, true);
    CHECK((me.act == WALK) == (late > 128) && me.slot == (late > 128 ? 3 : 2));
  }
  // A change of sides in narrow places: whoever goes first matters, and so each may. By the rules, and hardly ever none.
  int asked = 0, none = 0; forms = 1;
  int kind_ = 0; for (auto &rows : std::vector<std::vector<std::string>>{{"####", "##..", "####", "##.."}, {"#...", "#...", "####", "####"}, {"..##", "####", "##..", "####"}}) findStands(shapes[kind_++] = outline(rows));
  for (int n = 0; n < 40000; n++) {
    const int w = 9 + pick(8), h = 9 + pick(8), share = 10 + pick(45), a = pick(4), b = pick(4), cx = 42 + pick(w - 7), cy = 42 + pick(h - 7);
    const Shape &s = shapes[pick(3)]; if (!s.stands[a] || !s.stands[b]) continue;
    const int from_ = pick(s.stands[a]), to_ = pick(s.stands[b]); if (a == b && from_ == to_) continue;
    auto &first = s.slot[a][from_], &last = s.slot[b][to_];
    __builtin_memset(solid, 1, sizeof solid);
    for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) solid[40 + y][40 + x] = pick(100) < share;
    for (auto *side : {&first, &last}) for (auto &q : *side) solid[cy + q[1]][cx + q[0]] = false;
    reach(cx + first[0][0], cy + first[0][1], [&](int x, int y) { return !solid[y][x] && !s.has(x - cx, y - cy); });
    bool joined = true; for (auto *side : {&first, &last}) for (auto &q : *side) joined = joined && seen[cy + q[1]][cx + q[0]];
    if (!joined) continue;
    asked++;
    if (!rehearse(s, cx, cy, first, last, true)) { none++; continue; }
    int taken = 0;
    for (int i = 0; i < 4; i++) {
      auto &q = last[dance.to[i]]; taken |= 1 << dance.to[i]; CHECK(dance.at[i][dance.length] == (cy + q[1]) * S + cx + q[0]);
      for (int t = 1; t <= dance.length; t++) {
        const int p = dance.at[i][t - 1], r = dance.at[i][t]; CHECK(p == r || steps(p % S - r % S, p / S - r / S) == 1); CHECK(!solid[r / S][r % S] && !s.has(r % S - cx, r / S - cy));
        for (int j = 0; j < 4; j++) if (j != i) CHECK(r != dance.at[j][t] && r != dance.at[j][t - 1]);
      }
    }
    CHECK(taken == 15);
  }
  printf("  %d of %d changes of sides fail\n", none, asked);
  CHECK(asked > 10000 && none * 1000 < asked);
  forget();
  printf("detours: %d steps to the last free place without a change of mind; the others move over later; whoever has to go first does\n", walked);
}
// Whoever still finds out something is not stuck.
static void findingOut() {
  auto look_ = [](bool news) {
    room(100, 100, {"###    ", "# $    ", "#      ", "#      ", "###    "}); each([](int x, int y) { if (x > 102) grid[y][x] = 0; });
    if (!news) for (int y = 100; y < 105; y++) for (int x = 103; x < 105; x++) grid[y][x] = WALL;
    me = fresh(2, 102, 102); me.roster = 15; me.phase = SOKO; me.T = 2000; me.last = 1500; me.trail = 1; me.frame = 2; soko.since = 1500; soko.crates = 1; baseX = baseY = 400;
    CHECK(keepMap()); opened = true; unlay(); current = 2; memories[2].clear();
    Writer w; fields(w, me); sokoExtra(w, me, soko); for (int i = 0; i < me.size; i++) { int b = raw[i]; w(b, 8); }
    for (int i = 0; i * 31 < w.at; i++) memories[2][std::string(1, KEYS[i])] = (int)outgoing[i];
    clearView(); const char *see[5] = {"#####", "#$###", "#  ##", "#  ##", "#####"};
    for (int i = 0; i < 25; i++) tiles[i].object = see[i / 5][i % 5] == '#' ? 1 : 0;
    tiles[12].object = 4; if (news) for (int i : {13, 18}) tiles[i].object = 0;
  };
  look_(false); turn(2); const int still = load(2).last;
  look_(true); turn(2);
  CHECK(still == 1500 && load(2).phase == SOKO && load(2).last == 2001);
  forget();
  printf("finding out: what is new on the map sets the clock back, and nothing else\n");
}

// 12 to 15 crates: tellApart(), grouping, planning, and 9-bit soko.how round-trip.
static void manyCrates() {
  // 15 crates (two touching) in a hall, each pushed 4 tiles south onto its goal.
  std::vector<std::string> rows(48, "#" + std::string(48, ' ') + "#");
  rows.front() = rows.back() = std::string(50, '#');
  for (int c = 0; c < 15; c++) {
    int col = c % 5, row = c / 5;
    int x = c == 1 ? 6 : 2 + 9 * col, y = 2 + 14 * row;
    for (int i = 0; i < 16; i++) rows[y + i / 4][x + i % 4] = '$';
  }
  room(20, 20, rows);
  for (int c = 0; c < 15; c++) {
    int col = c % 5, row = c / 5;
    int x = c == 1 ? 6 : 2 + 9 * col, y = 6 + 14 * row;
    for (int i = 0; i < 16; i++) grid[20 + y + i / 4][20 + x + i % 4] |= GOAL;
  }
  CHECK(tellApart() && crates == 15 && findHomes());
  copy(startX, homeX); copy(startY, homeY); wipe(group); me.legs = 0; soko = Soko{};
  { int hx = 21, hy = 21; CHECK(solve(hx, hy, (1 << crates) - 1, false)); }
  // The two touching crates (c==0 and c==1) share a group of size 2; the others are singletons.
  int pairs = 0, singles = 0;
  for (int c = 0; c < 15; c++) { pairs += count(group[c]) == 2; singles += count(group[c]) == 1; }
  CHECK(pairs == 2 && singles == 13);
  budget = MOST_OPENED;
  CHECK(deliver(21, 21, 0) && follow(21, 21));
  // 15 separated 2x4 crates with no goals: reaches stage 18 (soko.how == 303), exercises bit 8, and round-trips through sokoExtra.
  std::vector<std::string> noGoals(34, "#" + std::string(48, ' ') + "#");
  noGoals.front() = noGoals.back() = std::string(50, '#');
  for (int c = 0; c < 15; c++) {
    int x = 2 + 9 * (c % 5), y = 2 + 10 * (c / 5);
    for (int i = 0; i < 8; i++) noGoals[y + i / 2][x + i % 2] = '$';
  }
  room(20, 20, noGoals); soko = Soko{};
  CHECK(tellApart() && crates == 15 && soko.how == 303);
  {
    State s = fresh(0, 21, 21), t{}; s.phase = SOKO; s.family = SOLIDS;
    Soko k = soko, l{}; k.job = PUSHING; k.crates = crates;
    memories[1].clear(); Writer w; fields(w, s); sokoExtra(w, s, k);
    CHECK(w.at <= CAPACITY);
    for (int i = 0; i * 31 < w.at; i++) memories[1][std::string(1, KEYS[i])] = (int)outgoing[i];
    current = 1; Reader<ants::Memory> r{memory}; fields(r, t); sokoExtra(r, t, l);
    CHECK(l.how == 303);
    soko = l;
  }
  CHECK(tellApart() && crates == 15 && soko.how == 303);
  // Regression for split() looks budget when own == 0: 11 small 4x1 goals + 4 distinct 9-tile goals (5 known forms
  // including 4x4 square) + 14 visible 4x2 crates above unknown rows + 1 2x4 crate surrounded by floor.
  std::vector<std::string> budgetMap(44, "#" + std::string(54, ' ') + "#");
  budgetMap.front() = budgetMap.back() = std::string(56, '#');
  for (int c = 0; c < 14; c++) {
    int x = 2 + 7 * (c % 7), y = 2 + 8 * (c / 7);
    for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 4; dx++) budgetMap[y + dy][x + dx] = '$';
    for (int dy = 2; dy < 4; dy++) for (int dx = 0; dx < 4; dx++) budgetMap[y + dy][x + dx] = '?';
  }
  for (int dy = 0; dy < 4; dy++) for (int dx = 0; dx < 2; dx++) budgetMap[20 + dy][2 + dx] = '$';
  for (int g = 0; g < 4; g++) {
    int x = 2 + 7 * g, y = 28;
    for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 4; dx++) budgetMap[y + dy][x + dx] = '.';
    budgetMap[y + 2][x + g] = '.';
  }
  for (int g = 0; g < 11; g++) {
    int x = 2 + 7 * (g % 7), y = 34 + 3 * (g / 7);
    for (int dx = 0; dx < 4; dx++) budgetMap[y][x + dx] = '.';
  }
  room(20, 20, budgetMap); soko = Soko{};
  CHECK(tellApart() && crates == 15);
  forget();
  printf("many crates: 15 crates told apart, grouped, delivered, 9-bit soko.how round-tripped, and split() budget held\n");
}

// A SOKO ant discovering a fifth ant, and a seated maze ant unseating for one, both refresh born so they do not trip the DEPOT fallback.
static void sokoToExploreBorn() {
  auto storeSoko = [](int ant, State s, Soko k = Soko{}) {
    Writer w; fields(w, s); sokoExtra(w, s, k);
    for (int i = 0; i < s.size; i++) { int b = raw[i]; w(b, 8); }
    memories[ant].clear();
    for (int i = 0; i * 31 < w.at && i < VALUES; i++) memories[ant][std::string(1, KEYS[i])] = (int)outgoing[i];
  };
  // Edit A: SOLIDS ant in SOKO at T=4245 with roster=11, no moved crates, meeting an EXPLORE ant with roster=31.
  clearView(); memories[1].clear(); memories[4].clear();
  State s = fresh(1, MID, MID); s.T = 4245; s.phase = SOKO; s.roster = 11; s.last = 4000;
  storeSoko(1, s);
  State other = fresh(4, MID + 1, MID); other.T = 4245; other.phase = EXPLORE; other.roster = 31; other.frame = 1;
  store(4, other); put(4, 1, 0);
  turn(1);
  State t = load(1);
  CHECK(t.phase == EXPLORE && t.born == 4246 / WINDOW && t.roster == 31);
  // Fallback control: an unseated EXPLORE maze ant past born * WINDOW + STALL_FROM - WINDOW / 2 enters DEPOT.
  clearView(); memories[1].clear();
  s = fresh(1, MID, MID); s.T = 4245; s.phase = EXPLORE; s.roster = 31; s.born = 0; s.present = 0;
  store(1, s);
  turn(1);
  CHECK(load(1).phase == DEPOT);
  // Edit B: a seated maze ant (id=4) at T=4200 (born=0, last=4000) next to a SOKO ant unseats only if !(roster >> 4), and refreshes born.
  for (int sokoRoster : {11, 31}) {
    clearView(); memories[1].clear(); memories[4].clear();
    s = fresh(4, MID, MID); s.T = 4200; s.phase = EXPLORE; s.roster = 31; s.frame = 0; s.whole = 1; s.present = 1 << 4; s.born = 0; s.last = 4000;
    store(4, s);
    other = fresh(1, MID + 1, MID); other.T = 4200; other.phase = SOKO; other.roster = sokoRoster; other.frame = 0;
    Soko k{}; if (sokoRoster == 31) k.job = REST;
    storeSoko(1, other, k); put(1, 1, 0);
    turn(4);
    t = load(4);
    if (sokoRoster == 11) {
      CHECK(t.phase == EXPLORE && t.present == 0 && t.born == t.T / WINDOW);
      turn(4);
      CHECK(load(4).phase == EXPLORE);
    } else {
      CHECK(t.phase == EXPLORE && t.present == (1 << 4) && t.born == 0);
    }
  }
  forget();
  printf("soko->explore born: refreshed on SOKO exit and on unseat, fallback still enters DEPOT, REST SOKO with fifth ant does not unseat\n");
}

int main() { eightWays(); shutIn(); codec(); storage(); neighbours(); headers(); resets(); late();
  stalePaint(); quarantine(); adopting(); lostWalk(); orderCache(); windingLane(); crampedAndWalls(); sokoban(); severalCrates(); groupsOfCrates(); lookingForMore(); edgesOfTheMap(); stopping(); solvedBoards(); sokobanResets(); manyShapes(); standingStill(); goalsRemembered(); pushPlaces(); anyFour(); inEachOthersWay(); stepByStep(); deadEnds(); smallRooms(); detours(); findingOut(); manyCrates(); sokoToExploreBorn(); puts("ok"); }
