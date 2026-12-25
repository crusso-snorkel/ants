// Piano Movers, natively under sanitizers. Without arguments: reads what tests/piano_reference.mjs prints, and compares the solver's
// geometry and rules with it. With one: plays games, with an engine of its own for free pieces, which push each other when they slide. stdin, per game:
// "name W H N TURNS", H rows of map, N starts "x y", "P PACKING", and for each of P pieces "w h", the h rows of the shape, its start "x y angle" and its goal.
// PACKING 1: the pieces only have to fill the goal tiles, square to the grid.
// A name can end in @quit400: in the first turn of a plan from then on, ant 1 gives up alone. They have to begin again.
// Prints per game: name, could it be solved at all?, solved?, turns, most bytes of memory, painted turns, done() calls, resets, moves of the piece, slowest call in ms.
#include "fake_engine.hpp"
#define player_id kit_player_id
#include "ants.hpp"
#undef player_id
#define player_id current
#include "../../src/main.cpp"
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <set>
#include <vector>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
using Patch = std::set<std::pair<int, int>>;
struct Pose { int x, y, a; bool operator==(const Pose &o) const { return x == o.x && y == o.y && a == o.a; } };

static Patch readTiles() { int n, x, y; Patch t; CHECK(std::cin >> n); while (n--) { std::cin >> x >> y; t.insert({x, y}); } return t; }
static std::vector<std::string> readShape() { int w, h; std::cin >> w >> h; std::vector<std::string> s(h); for (auto &r : s) std::cin >> r; return s; }
static void useBody(const std::vector<std::string> &s) {
  body = Body{}; body.w = (int)s[0].size(); body.h = (int)s.size();
  for (int y = 0; y < body.h; y++) for (int x = 0; x < body.w; x++) body.on[y * MOST_WIDE + x] = s[y][x] == '#';
  for (int a = 0; a < ANGLES; a++) { still[a].n = swept[a].n = 0; footprint(a * 15, [&](int t) { still[a].at[still[a].n++] = t; }); }
}
static Patch tilesOf(const Mask &m) { Patch t; for (int i = 0; i < m.n; i++) { int at = m.at[i] + 80 * S + 80; t.insert({at % S - 80, at / S - 80}); } CHECK((int)t.size() == m.n); return t; }
static void several(); static void reviewed();
static int rules() {
  std::string word; int shapes_ = 0, pushes = 0, slid = 0, spun = 0;
  while (std::cin >> word && word != "end") {
    useBody(readShape());
    if (word == "shape") {
      shapes_++;
      for (int a = 0; a < 360; a++) { Patch t; footprint(a, [&](int at) { at += 80 * S + 80; t.insert({at % S - 80, at / S - 80}); }); CHECK(t == readTiles()); }
      for (int m : {TURN, BACK}) for (int a = 0; a < ANGLES; a++) CHECK(tilesOf(pathOf(a, m)) == readTiles());
      continue;
    }
    int angle, x, y, d; std::cin >> angle >> x >> y; const Patch ants = readTiles(); std::cin >> d; const Patch walls = readTiles();
    Pose now{x, y, angle}, after; std::cin >> after.x >> after.y >> after.a;
    const int at = (y + 60) * S + x + 60, n = (int)ants.size(); int lever = 0;   // 60: the solver's grid is larger
    wipe(solid); wipe(crateNow);
    for (auto &p : walls) solid[p.second + 60][p.first + 60] = true;
    for (int v = 0; v < S; v++) for (int u = 0; u < S; u++) if (u < 60 || v < 60 || u >= 100 || v >= 100) solid[v][u] = true;
    const int pose = at * ANGLES + angle / 15;
    lay(pose, true);
    for (auto &p : ants) lever += leverOf(at, (p.second + 60) * S + p.first + 60, d);
    const int spin = spinOf(lever, n), m = spin > 0 ? (int)TURN : spin ? (int)BACK : d;
    bool goes = n >= (spin ? 2 : 4) && canMove(pose, m, fixed);
    if (goes) { const int go = spin ? 0 : stepTo(d); auto &over = pathOf(pose, m); for (int i = 0; i < over.n; i++) { int t = at + go + over.at[i]; goes = goes && !ants.count({t % S - 60, t / S - 60}); } }
    if (goes && spin) { now.a = turned(pose, m) % ANGLES * 15; spun++; } else if (goes) { now.x += DX[d]; now.y += DY[d]; slid++; }
    pushes++;
    CHECK(now == after);
  }
  CHECK(shapes_ > 10 && slid > 100 && spun > 500);
  for (int a = 0; a < 720; a++) CHECK(sine(a) == (int)std::floor(std::sin(a * M_PI / 180) * 1e6 + .5));
  CHECK(!spinOf(4, 4) && spinOf(5, 4) == 1 && spinOf(-5, 4) == -1 && !spinOf(2, 2) && spinOf(3, 2) == 1 && spinOf(1, 2, 0) == 1 && !spinOf(0, 2, 0));
  printf("piano: %d shapes at 360 angles and 48 turns, %d pushes (%d slides, %d turns), as in the kit\n", shapes_, pushes, slid, spun);
  several();
  reviewed();
  // The memory: what a mover writes is read back, and never needs more than planned for.
  for (int legs : {0, 1, 60}) {
    State s{}, r{}; Soko a{}, c{}; s.family = PIANO; s.phase = SOKO; s.act = WALK; s.box = {400, 401, 60, 50}; s.cx = 412; s.cy = 477; const int count = legs ? 5 : 1; s.wrong = (int)0x9000d00b; s.begun = 19999; s.slot = 3; s.leg = legs / 2; s.legs = legs; s.pushed = 30;
    a.job = PUSHING; a.crates = count; a.how = 3; for (int i = 0; i < count; i++) a.at[i] = 599999 - i; for (int i = 0; i < 8; i++) a.place[i] = i * 8001; for (int i = 0; i < legs; i++) { a.stand[i] = i % 7 * 4; a.len[i] = 31 - i % 30; }
    Writer w; fields(w, s); sokoExtra(w, s, a); CHECK(w.at <= HAUL_BITS + 20 * count + LEG_BITS * legs);
    memories[0].clear(); current = 0; for (int i = 0; i * 31 < w.at; i++) memories[0][std::string(1, KEYS[i])] = (int)outgoing[i];
    Reader<ants::Memory> q{memory}; fields(q, r); sokoExtra(q, r, c);
    CHECK(r.cx == s.cx && r.cy == s.cy && r.wrong == s.wrong && r.begun == s.begun && r.slot == 3 && r.leg == s.leg && r.legs == legs && r.pushed == 30 && c.how == 3 && c.crates == count);
    for (int i = 0; i < count; i++) CHECK(c.at[i] == a.at[i]);
    for (int i = 0; i < 8; i++) CHECK(c.place[i] == a.place[i]);
    for (int i = 0; i < legs; i++) CHECK(c.stand[i] == a.stand[i] && c.len[i] == a.len[i]);
  }
  return 0;
}

// The engine's formula, with doubles.
static Patch covered(const std::vector<std::string> &s, Pose p, int more = 0) {
  Patch t; const int a = ((p.a + more) % 360 + 360) % 360, r = 24; const double c = std::floor(std::cos(a * M_PI / 180) * 1e6 + .5), n = std::floor(std::sin(a * M_PI / 180) * 1e6 + .5);
  for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) {
    const double u = std::floor((x * c + y * n) / 1e6 + (s[0].size() - 1) / 2. + .5), v = std::floor((y * c - x * n) / 1e6 + (s.size() - 1) / 2. + .5);
    if (u >= 0 && v >= 0 && u < s[0].size() && v < s.size() && s[(int)v][(int)u] == '#') t.insert({p.x + x, p.y + y});
  }
  return t;
}
// Could the piece get there, if the ants could push it from anywhere? Then it is worth a look why they did not.
template <class W> static bool possible(const std::vector<std::string> &shape, Pose begin, const Patch &pad, W wall) {
  std::vector<Patch> at(24), over(24); for (int a = 0; a < 24; a++) { at[a] = covered(shape, {0, 0, a * 15}); for (int i = 0; i <= 15; i++) for (auto &q : covered(shape, {0, 0, a * 15}, i)) over[a].insert(q); }
  auto free = [&](const Patch &m, int x, int y) { for (auto &q : m) if (wall(x + q.first, y + q.second)) return false; return true; };
  std::set<std::vector<int>> been; std::vector<Pose> todo{{begin.x, begin.y, begin.a / 15}}; been.insert({begin.x, begin.y, begin.a / 15});
  while (!todo.empty()) {
    const Pose p = todo.back(); todo.pop_back(); bool home = at[p.a].size() == pad.size(); for (auto &q : at[p.a]) home = home && pad.count({p.x + q.first, p.y + q.second});
    if (home) return true;
    for (int m = 0; m < 6; m++) {
      Pose q = p; if (m < 4) { q.x += DX[m]; q.y += DY[m]; } else q.a = (p.a + (m == 4 ? 1 : 23)) % 24;
      if (free(m < 4 ? at[q.a] : over[m == 4 ? p.a : q.a], q.x, q.y) && been.insert({q.x, q.y, q.a}).second) todo.push_back(q);
    }
  }
  return false;
}
static int games(bool loud) {
  std::string name; int w, h, n, turns; bool bad = false;
  while (std::cin >> name >> w >> h >> n >> turns) {
    const size_t fault = name.find("@quit"); int quits = fault == std::string::npos ? 1 << 30 : atoi(name.c_str() + fault + 5);
    std::vector<std::string> rows(h); std::cin >> std::ws; for (auto &r : rows) std::getline(std::cin, r);
    std::vector<std::pair<int, int>> starts(n), at; for (auto &p : starts) std::cin >> p.first >> p.second;
    int count, packing; std::cin >> count >> packing; Patch pad;
    std::vector<std::vector<std::string>> shapes_; std::vector<Pose> begins, nows; std::vector<Patch> pads_;
    for (int i = 0; i < count; i++) {
      shapes_.push_back(readShape()); Pose b, g; std::cin >> b.x >> b.y >> b.a >> g.x >> g.y >> g.a;
      begins.push_back(b); pads_.push_back(covered(shapes_[i], g)); pad.insert(pads_[i].begin(), pads_[i].end());
    }
    auto bodies = [&](int but = -1) { Patch t; for (int i = 0; i < count; i++) if (i != but) for (auto &p : covered(shapes_[i], nows[i])) t.insert(p); return t; };
    auto wall = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h || rows[y][x] == '#'; };
    nows = begins; for (auto &p : bodies()) CHECK(!wall(p.first, p.second));
    for (auto &p : pad) CHECK(!wall(p.first, p.second));
    std::vector<std::vector<int>> colour(h, std::vector<int>(w, -1));
    at = starts; for (auto &m : memories) m.clear();
    int peak = 0, paints = 0, dones = 0, epochs = 0, moves = 0, t; bool solved = false, before = false, joint = false; double slowest = 0;
    for (t = 1; t <= turns && !joint; t++) {
      const Patch piece = bodies(); const Patch taken(at.begin(), at.end());
      std::vector<std::map<std::string, int>> old(memories, memories + n), next(n); std::vector<Action> act(n); std::vector<int> dir(n, -1);
      for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) memories[j] = old[j];
        for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
          const int x = at[i].first + u, y = at[i].second + v; FakeTile &f = tiles[12 + 5 * v + u]; f = FakeTile{};
          if (wall(x, y)) { f.object = 1; continue; }
          f.role = pad.count({x, y}); f.paint = colour[y][x]; f.object = piece.count({x, y}) ? 6 : 0;
          for (int j = 0; j < n; j++) if (at[j] == std::make_pair(x, y)) { f.object = 4; f.ant = j; }
        }
        current = i; grownPages = addedSize = forms = 0; added = nullptr; soko = Soko{}; for (auto &k : nearSoko) k = Soko{}; me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; wipe(grid);
        const auto t0 = std::chrono::steady_clock::now();
        act[i] = step();
        if (i == 1 && t >= quits && soko.job == PUSHING) { quits = 1 << 30; soko.job = REST; me.act = STAY; act[i] = finish(wait()); }
        slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        next[i] = memories[i]; int size = 1; for (auto &[k, v] : next[i]) size += 4 + (int)k.size() + (int)std::to_string(v).size();
        peak = std::max(peak, size);
        if (loud) { static std::map<int, std::string> last; char line[200]; snprintf(line, sizeof line, "phase %d why %d job %d idea %d wrong %d leg %d of %d epoch %d", me.phase, me.why, soko.job, soko.how, me.wrong, me.leg, me.legs, me.epoch); if (last[i] != line) printf("  %d: ant %d at %d %d: %s; piece %d %d %d\n", t, i, at[i].first, at[i].second, line, nows[pieces > 1 ? soko.how % count : 0].x, nows[pieces > 1 ? soko.how % count : 0].y, nows[pieces > 1 ? soko.how % count : 0].a); last[i] = line; }
      }
      for (int j = 0; j < n; j++) memories[j] = next[j];
      int resets = 0, all = 0;
      for (int i = 0; i < n; i++) {
        for (int k = 0; k < 4; k++) if (act[i] == move("NESW"[k])) dir[i] = k;
        for (int c = 0; c < 10; c++) if (act[i] == paint(c)) { colour[at[i].second][at[i].first] = c; paints++; }
        resets += act[i] == reset(); all += act[i] == done();
      }
      dones += all;
      if (resets == n) { if (before) for (auto &r : colour) for (int &c : r) c = -1; epochs += !before; before = true; at = starts; nows = begins; continue; }
      before = false;
      if (all == n) { joint = true; solved = !packing || bodies() == pad;
        for (int i = 0; i < count; i++) { bool on = packing && nows[i].a % 90 == 0; for (auto &p : pads_) on = on || covered(shapes_[i], nows[i]) == p; solved = solved && on; }
        break;
      }
      // The pieces first: one team of two or more at each. A slide takes along what it strikes.
      std::vector<int> pushers;
      for (int c = 0; c < count; c++) {
      const std::vector<std::string> &shape = shapes_[c]; Pose &now = nows[c]; const Patch piece = covered(shape, now), others = bodies(c);
      int teams = 0, side = 0; std::vector<int> team;
      for (int k = 0; k < 4; k++) { std::vector<int> who; for (int i = 0; i < n; i++) if (dir[i] == k && piece.count({at[i].first + DX[k], at[i].second + DY[k]})) who.push_back(i); if (who.size() > 1) { teams++; team = who; side = k; } }
      if (teams == 1) {
        int lever = 0; for (int i : team) lever += (at[i].first - now.x) * DY[side] - (at[i].second - now.y) * DX[side];
        const int spin = std::abs(lever) > (int)team.size() ? (lever > 0 ? 1 : -1) : 0; Pose p = now; Patch over; bool free = spin || team.size() >= 4;
        if (spin) { for (int i = 0; i <= 15; i++) for (auto &q : covered(shape, now, spin * i)) over.insert(q); p.a = (p.a + 360 + 15 * spin) % 360; }
        else { p.x += DX[side]; p.y += DY[side]; over = covered(shape, p); }
        if (spin) for (auto &q : over) free = free && !others.count(q);
        std::vector<int> along; bool more = !spin;
        while (more) {
          more = false;
          for (int j = 0; j < count; j++) if (j != c && !std::count(along.begin(), along.end(), j)) {
            const Patch tiles = covered(shapes_[j], nows[j]); bool hit = false; for (auto &q : tiles) hit = hit || over.count(q);
            if (hit) { along.push_back(j); more = true; for (auto &q : tiles) over.insert({q.first + DX[side], q.second + DY[side]}); }
          }
        }
        for (auto &q : over) free = free && !wall(q.first, q.second) && !taken.count(q);
        if (free) { now = p; moves++; for (int j : along) { nows[j].x += DX[side]; nows[j].y += DY[side]; } if (!spin) for (int i : team) { at[i].first += DX[side]; at[i].second += DY[side]; } }
      }
      pushers.insert(pushers.end(), team.begin(), team.end());
      }
      const Patch after = bodies(); Patch full(at.begin(), at.end()); full.insert(taken.begin(), taken.end());
      for (int i = 0; i < n; i++) if (dir[i] >= 0) {
        const std::pair<int, int> q{at[i].first + DX[dir[i]], at[i].second + DY[dir[i]]};
        if (std::count(pushers.begin(), pushers.end(), i) || piece.count({at[i].first + DX[dir[i]], at[i].second + DY[dir[i]]}) || wall(q.first, q.second) || after.count(q) || full.count(q)) continue;
        at[i] = q; full.insert(q);
      }
    }
    printf("%s %d %d %d %d %d %d %d %d %.0f\n", name.c_str(), count > 1 || possible(shapes_[0], begins[0], pad, wall), solved, std::min(t, turns), peak, paints, dones, epochs, moves, slowest); fflush(stdout);
    bad = bad || peak > 1024 || (joint && !solved);
  }
  return bad;
}
// A little board for the solver's own functions, 40 tiles from the edge of its grid. '#' wall, '.' goal, A to H the pieces, a to h a piece on a goal.
static void draw(const std::vector<std::string> &rows) {
  wipe(grid); me = State{}; me.family = PIANO;
  for (int y = 0; y < (int)rows.size(); y++) for (int x = 0; x < (int)rows[y].size(); x++) {
    const char c = rows[y][x];
    grid[40 + y][40 + x] = c == '#' ? WALL : FLOOR | (isalpha(c) ? CRATE : 0) | (c == '.' || islower(c) ? GOAL : 0);
  }
}
static Patch lies(int i, int p) { Patch t; tilesOf(i, p, [&](int at) { t.insert({at % S - 40, at / S - 40}); }); return t; }
static Patch at(const std::vector<std::string> &rows, char c) { Patch t; for (int y = 0; y < (int)rows.size(); y++) for (int x = 0; x < (int)rows[y].size(); x++) if (rows[y][x] == c) t.insert({x, y}); return t; }
static Patch shifted(const Patch &p, int dx, int dy) { Patch t; for (auto &q : p) t.insert({q.first + dx, q.second + dy}); return t; }
static void several() {
  // Each piece is found, in reading order, under every idea of it; and each idea stands for a different middle.
  const std::vector<std::string> room{"##################", "#                #", "#  AAAA   BB     #", "#  AAAA   BB     #", "#  AA            #", "#  AA    CC      #", "#        CC      #", "#                #", "##################"};
  for (int wrong : {0, 1, 3, 7}) {
    draw(room); me.wrong = wrong * 0x111; CHECK(findPieces(0) && pieces == 3);
    for (int i = 0; i < 3; i++) CHECK(lies(i, pose[i]) == at(room, 'A' + i) && pose[i] == began[i]);
  }
  std::set<int> middles; for (int wrong : {0, 1, 3, 7}) { draw(room); me.wrong = wrong; findPieces(0); middles.insert(pose[0]); }
  CHECK(middles.size() == 4);
  // A slide takes along what it strikes, and what that strikes, and stops at a wall. Pieces that touch stay two pieces.
  draw(room); findPieces(0);
  for (int i = 0; i < 3; i++) CHECK(shove(0, 1) && lies(1, pose[1]) == at(room, 'B'));
  CHECK(lies(0, pose[0]) == shifted(at(room, 'A'), 3, 0) && shove(0, 1) && lies(1, pose[1]) == shifted(at(room, 'B'), 1, 0) && lies(2, pose[2]) == at(room, 'C'));
  CHECK(shove(1, 1) && lies(0, pose[0]) == shifted(at(room, 'A'), 4, 0));      // they part again
  for (int i = 0; i < 3; i++) CHECK(shove(1, 1));
  CHECK(pose[1] == began[1] + 5 * ANGLES && !shove(1, 1));                    // the wall
  draw({"##########", "#AABB  CC#", "#AABB  CC#", "##########"}); CHECK(findPieces(0) && pieces == 2);  // A and B look like one: no way to tell yet
  draw({"############", "#AA BB CC  #", "#AA BB CC  #", "############"}); CHECK(findPieces(0) && shove(0, 1) && shove(0, 1) && shove(0, 1));
  CHECK(pose[0] == began[0] + 3 * ANGLES && pose[1] == began[1] + 2 * ANGLES && pose[2] == began[2] + ANGLES && shove(0, 1) && !shove(0, 1));
  // Exact cover: a square of five fives, a ring, and what does not fit.
  auto packed = [&](std::vector<std::string> rows) {
    for (auto &r : rows) r += std::string(12, ' ');       // floor to slide out to
    rows.resize(rows.size() + 12, std::string(rows[0].size(), ' '));
    draw(rows); CHECK(findPieces(0)); if (!findSlots()) return false;
    Patch all; size_t sum = 0;
    for (int i = 0; i < pieces; i++) { const Patch t = lies(i, goal[i]); sum += t.size(); all.insert(t.begin(), t.end()); CHECK(goal[i] % 6 == 0); }
    Patch pads = at(rows, '.'); CHECK(all == pads && sum == all.size() && leavesRoom(-1));
    return true;
  };
  CHECK(packed({"AAAA  BB  ....", "AAAA  BB  ....", "AA    BB  ....", "AA    BB  ....", "      BB  ....", "CCCC  BB  ....", "CCCC      ....", "CCCC      ....", "CCCC          "}) == false);  // 12 + 12 + 16 on 32
  CHECK(packed({"AAAA    BB    ......", "AAAA    BB    ......", "AA      BB    ......", "AA      BB    ......", "        BB    ......", "        BB    ......", "CC            ......", "CC            ......", "CCCC          ......",
                "CCCC          ......", "CC              ....", "CC              ....", "              ......", "              ......"}) == false);
  const std::vector<std::string> ring{"AAAAAAAA  ............", "AAAAAAAA  ............", "AA        ..        ..", "AA        ..        ..", "          ..        ..", "BBBBBBBB  ..        ..", "BBBBBBBB  ..        ..", "BB        ..        ..",
    "BB        ..        ..", "          ..        ..", "CCCCCCCC  ............", "CCCCCCCC  ............", "CC                    ", "CC                    ", "                      ", "DDDDDDDD              ", "DDDDDDDD              ", "DD                    ", "DD                    "};
  CHECK(packed(ring));
  std::set<int> ways; for (int i = 0; i < 4; i++) ways.insert(goal[i] % ANGLES); CHECK(ways.size() == 4);  // one L each way round
  CHECK(goal[0] % ANGLES == 0);                    // the first one need not turn
  // The square in the middle goes in before the second half of the frame around it, never after both.
  const std::vector<std::string> nest{"AAA      ......   ", "AAA  BB  ......   ", "AA   BB  ......   ", "AA       ......   ", "AAA      ......   ", "AAA      ......   ", "                  ", "CC  CC            ", "CCCCCC            ", "CCCCCC            "};
  CHECK(packed(nest)); CHECK(lies(1, goal[1]) == shifted(at(nest, 'B'), 6, 1));
  CHECK(leavesRoom(0) && leavesRoom(1) && leavesRoom(2)); pose[0] = goal[0]; CHECK(leavesRoom(1) && !leavesRoom(2)); pose[1] = goal[1]; CHECK(leavesRoom(2));
  // The same in a hall, with the ants on the far side. They cannot push the square themselves, so another piece has to, right to its place;
  // in the second hall it is a row off, which takes two pushes and so two plans.
  for (int low : {0, 1}) {
    std::vector<std::string> hall{std::string(30, '#')};
    for (int y = 0; y < 18; y++) {
      std::string row = y > 3 && y < 14 ? nest[y - 4] : std::string(18, ' ');
      for (int x : {5, 6}) row[x] = y - 4 - !low == 1 || y - 4 - !low == 2 ? 'B' : row[x] == 'B' ? ' ' : row[x];
      hall.push_back("#    " + row + "      #");
    }
    hall.push_back(std::string(30, '#'));
    draw(hall); grownPages = addedSize = 0; added = nullptr; me.size = 60;
    CHECK(findPieces(0) && findSlots()); for (int i = 0; i < 4; i++) from[i] = (41 + i) * S + 65;
    budget = 1 << 20; CHECK(!freed(1, from[0]) && exhausted && freed(0, from[0]));
    // Without memory, or if the patience ends anywhere on the way, there is no plan, and nothing has moved.
    int was[MOST_PIECES]; copy(was, pose);
    auto helped = [&](int patience) { budget = patience; const int n = pushOut(1, from[0], low); haste = 1; return n; };
    const int full = 1 << 20, moves = helped(full), used = full - budget; CHECK(moves > 0 && !memcmp(was, pose, sizeof was));
    for (int less : {0, 1, 2, 5, 9, used / 3, used / 2, used - 1}) { CHECK((helped(used - less) > 0) == !less && !memcmp(was, pose, sizeof was)); if (less > 1 && less < used / 3) CHECK(!exhausted); }
    grownPages = addedSize = 0; added = nullptr; grownMost = 0; CHECK(helped(full) < 0 && !exhausted && !memcmp(was, pose, sizeof was)); grownMost = 224; grownPages = addedSize = 0; added = nullptr;
    for (int plan = 0; plan <= low; plan++) {
      CHECK(pose[1] != goal[1] && planHaul());
      for (int l = 0; l < me.legs; l++) for (int k = 0; k < soko.len[l]; k++) { const int m = soko.stand[l] >> 2; if (m < TURN) CHECK(shove(who, m)); else pose[who] = turned(pose[who], m); }
      copy(from, to); setDown(who); CHECK(getReady(pose[who], LOOK)); copy(from, to);
    }
    CHECK(pose[1] == goal[1]);
  }
  printf("piano: several pieces are found, pushed, packed and planned for\n");
}
// What was wrong in the first planner for several pieces, one by one.
static void reviewed() {
  auto fresh = [](std::vector<std::string> rows) {  // a hall of 24 with these rows in it
    for (auto &r : rows) { r.resize(22, ' '); r = "#" + r + "#"; }
    rows.insert(rows.begin(), std::string(24, '#')); rows.push_back(std::string(24, '#'));
    draw(rows); grownPages = addedSize = 0; added = nullptr; fails = bans = who = 0; doubt = ~0; me.size = 60; soko = Soko{}; CHECK(findPieces(0));
  };
  auto tile = [](int x, int y) { return (41 + y) * S + 41 + x; };  // in the hall
  auto look = [](int x, int y) {                  // what an ant there sees if the pieces are where pose[] says
    me.x = 41 + x; me.y = 41 + y;
    for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) view[v][u] = floorAt(me.x + u - 2, me.y + v - 2) ? Object::Empty : Object::Wall;
    for (int i = 0; i < pieces; i++) tilesOf(i, pose[i], [](int t) { if (inView(t % S, t / S)) view[t / S - me.y + 2][t % S - me.x + 2] = Object::BlockA; });
  };
  int was[MOST_PIECES];

  // A push that fails moves nothing; and no piece is ever looked up off the map.
  fresh({"AA BB CC", "AA BB CC"});
  while (shove(0, 1)) {}
  copy(was, pose); CHECK(!shove(0, 1) && !shove(0, 0) && !memcmp(was, pose, sizeof was) && pose[1] == pose[0] + 2 * ANGLES);
  for (int corner : {S, 2 * S - 1, (S - 1) * S, S * S - 1}) for (int d = 0; d < 4; d++) { copy(pose, began); pose[1] = corner * ANGLES + 1; setDown(1); lay(pose[1], false); CHECK(!shove(1, d) && pose[1] == corner * ANGLES + 1 && pose[0] == began[0]); }

  // The hook goes along with the bar, and its end lies right behind the uppermost place to push from: nobody may stand there.
  fresh({"  BBBBB", "  B   B", "  B   B", "      B", "", "", "", "", "          AA", "          AA", "          AA", "          AA", "          AA"});
  pose[1] += (-6 * S - 6) * ANGLES; setDown(1); reach(41, 51, notSolid);
  auto uses = [&](int q) { return std::count(to, to + 4, q); };
  CHECK(!canMove(pose[1], 1, fixed) && takePlaces(pose[1], 1, false) < NONE_BEST && uses(tile(3, 2)));
  copy(was, pose); CHECK(takePlaces(pose[1], 1, false, true) < NONE_BEST && !uses(tile(3, 2)) && !memcmp(was, pose, sizeof was));
  CHECK(shove(1, 1)); for (int i = 0; i < 2; i++) tilesOf(i, pose[i], [&](int t) { CHECK(!uses(t)); });

  // If they cannot walk to the best places, there are others, for a push and for a turn; and a ban holds for one piece and one way to come there.
  for (int m : {1, (int)TURN}) {
    fresh({"", "", "    AA    BB", "    AA    BB", "    AA", "    AA", "    AA"}); setDown(0); for (int i = 0; i < 4; i++) from[i] = tile(i, 6);
    reach(from[0] % S, from[0] / S, notSolid); CHECK(takePlaces(pose[0], m, false) < NONE_BEST); copy(failed[0], to); fails = 1;
    CHECK(takePlaces(pose[0], m, false) < NONE_BEST && memcmp(failed[0], to, m < TURN ? sizeof to : sizeof to / 2)); fails = 0;
    CHECK(getReady(pose[0], m) && !fails);
  }
  { const int a = edgeOf(pose[0], 1, 1), b = edgeOf(pose[0], 1, LOOK), top = edgeOf(S * S * ANGLES - 1, 5, LOOK); setDown(1); CHECK(a != b && a >> 3 == b >> 3 && edgeOf(pose[0], 1, 1) != a && top > 0); }

  // A piece cannot slide out through walls: at the end of a dead end the inner one goes in first.
  { std::vector<std::string> end{std::string(22, '#'), "      AA  BB", "      AA  BB", std::string(22, '#')}; fresh(end); }
  for (int g : {0, 1, 2, 3}) for (int y : {1, 2}) grid[41 + y][41 + g] |= GOAL;
  goal[0] = began[0] - 6 * ANGLES; goal[1] = began[1] - 8 * ANGLES;
  CHECK(leavesRoom(-1) && leavesRoom(0) && !leavesRoom(1));

  // Eight pieces: the ideas of the last one take the top bits.
  const std::vector<std::string> eight{"AA BB CC DD EE FF GG", "AA BB CC DD EE FF GG", "", "", "      HH", "      HH", "      HH", "      HH", "      HH", "      HH", "      HH", "      HH"};
  std::set<int> middles; for (unsigned wrong : {0u, 1u, 3u, 7u}) { fresh(eight); CHECK(pieces == 8); me.wrong = (int)(wrong << 28); CHECK(findPieces(0)); middles.insert(pose[7]); CHECK(lies(7, pose[7]).size() == 16); }
  CHECK(middles.size() == 4 && ideaOf(0xffffffffu, 7) == 0 && ideaOf(0x70000000u, 7) == 3 && ideaOf(0x70000000u, 6) == 0);
  // A slide that stalls although all looks right: only ideas under which it would be a turn are left. If there are none, or nobody has pushed, all stay.
  auto fail = [&](int more, bool stalled, unsigned wrong) {
    fresh(eight); me.wrong = (int)wrong; findPieces(0); who = 7; look(5, 6); soko.stand[0] = 1 << 2; int i = 0;
    for (int off : {-1 - !more, -!more, more, more + 1}) to[i++] = pose[7] / ANGLES + off * S - 2;
    failHaul(stalled); return (unsigned)me.wrong;
  };
  CHECK(fail(2, true, 0) == 9u << 28 && fail(2, false, 0) == 0 && fail(0, true, 3) == 3);
  // The slide was a turn, for the middle is one tile off: that idea is right.
  fresh(eight); me.wrong = 1 << 28; findPieces(0); const int turnedTo = turned(pose[7], TURN);
  me.wrong = 0; findPieces(0); pose[7] = turnedTo; look(5, 3); pose[7] = began[7]; who = 7; soko.stand[0] = 1 << 2; CHECK(!fits()); failHaul(); CHECK((unsigned)me.wrong >> 28 == 13);
  // Two who notice in the same turn put together what they know; who noticed first has the word, and 0 is nobody.
  auto hears = [&](int mine, int noticed) { me = State{}; me.family = PIANO; me.T = 60; me.noticed = mine; me.wrong = 6; nears = 1; near[0] = Neighbour{}; near[0].s.noticed = noticed; near[0].s.wrong = (int)0x90000001; soko = Soko{}; wipe(seen); meet(); nears = 0; return (unsigned)me.wrong; };
  CHECK(hears(50, 50) == 0x90000007u && hears(50, 40) == 0x90000001u && hears(40, 50) == 6 && hears(50, 0) == 6 && hears(0, 50) == 0x90000001u);

  // Only four can carry: a fifth ant has no place in any table.
  fresh({"AA  ..", "AA  .."}); me.id = 4; CHECK(!beginHaul()); me.id = 0;
  // A crate in sight where nobody thinks that there is floor: something is wrong. In Sokoban it is not.
  setDown(0); wipe(crateNow); look(8, 0); CHECK(asExpected()); view[0][2] = Object::BlockA; CHECK(!asExpected()); me.family = SOLIDS; CHECK(asExpected());

  // Five pieces at home, too far apart for one look: each is looked at in the end, and only then it is over.
  fresh({"aa       bb        cc", "aa       bb        cc", "", "", "", "", "", "", "", "", "dd                 ee", "dd                 ee"});
  CHECK(findSlots()); for (int i = 0; i < 4; i++) from[i] = tile(9 + i, 6);
  CHECK(planHaul() && me.legs > 1); int told = 0;
  for (int l = 0; l < me.legs; l++) { CHECK(soko.stand[l] >> 2 == LOOK); me.leg = l; CHECK(setOff(100)); for (int i = 0; i < pieces; i++) if (!untold(i)) told |= 1 << i; copy(from, to); }
  CHECK(told == 31);
  // The same with one piece out of sight for good: it does not keep them.
  fresh({"aa", "aa", "", "", "", ""}); CHECK(findSlots()); for (int i = 0; i < 4; i++) from[i] = tile(9 + i, 3);
  CHECK(planHaul() && me.legs == 1);

  // Two tiles of a piece at a wall, and the wall there, were never in sight.
  for (int family : {PIANO, SOLIDS}) {
    fresh({"   AAAAAA    BB", "   AAAAAA    BB", "   AAAAAA"}); me.family = family; me.x = 42; me.y = 43;
    for (int x : {46, 47}) grid[40][x] = grid[41][x] = 0;
    fillGrid(); for (int x : {46, 47}) CHECK(startCrate(x, 41) == (family == PIANO) && grid[40][x] == WALL);
  }
  // Too large for a mask: it does not move at all.
  body.w = body.h = MOST_WIDE; memset(body.on, 1, sizeof body.on); clearMasks(); wipe(solid); wipe(crateNow);
  for (int m = 0; m < 6; m++) CHECK(!canMove((80 * S + 80) * ANGLES, m, fixed));
  printf("piano: the reviewed cases\n");
}
int main(int n, char **all) { return n > 1 ? games(all[1][0] == 'v') : rules(); }
