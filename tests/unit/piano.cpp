// Piano Movers, natively under sanitizers. Without arguments: reads what tests/piano_reference.mjs prints, and compares the solver's
// geometry and rules with it. With one: plays games, with an engine of its own for one free piece. stdin, per game:
// "name W H N TURNS", H rows of map, N starts "x y", "w h", the h rows of the shape, its start "x y angle" and its goal.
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
  // The memory: what a mover writes is read back, and never needs more than planned for.
  for (int legs : {0, 1, 60}) {
    State s{}, r{}; Soko a{}, c{}; s.family = PIANO; s.phase = SOKO; s.act = WALK; s.box = {400, 401, 60, 50}; s.cx = 412; s.cy = 477; s.wrong = 9; s.begun = 19999; s.slot = 3; s.leg = legs / 2; s.legs = legs; s.pushed = 30;
    a.job = PUSHING; a.crates = 1; a.how = 3; a.angle = 23; for (int i = 0; i < 8; i++) a.place[i] = i * 8001; for (int i = 0; i < legs; i++) { a.stand[i] = i % 7 * 4; a.len[i] = 31 - i % 30; }
    Writer w; fields(w, s); sokoExtra(w, s, a); CHECK(w.at <= HAUL_BITS + LEG_BITS * legs);
    memories[0].clear(); current = 0; for (int i = 0; i * 31 < w.at; i++) memories[0][std::string(1, KEYS[i])] = (int)outgoing[i];
    Reader<ants::Memory> q{memory}; fields(q, r); sokoExtra(q, r, c);
    CHECK(r.cx == s.cx && r.cy == s.cy && r.wrong == 9 && r.begun == s.begun && r.slot == 3 && r.leg == s.leg && r.legs == legs && r.pushed == 30 && c.how == 3 && c.angle == 23);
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
    const auto shape = readShape(); Pose begin, goal, now; std::cin >> begin.x >> begin.y >> begin.a >> goal.x >> goal.y >> goal.a;
    const Patch pad = covered(shape, goal);
    auto wall = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h || rows[y][x] == '#'; };
    for (auto &p : covered(shape, begin)) CHECK(!wall(p.first, p.second));
    for (auto &p : pad) CHECK(!wall(p.first, p.second));
    std::vector<std::vector<int>> colour(h, std::vector<int>(w, -1));
    at = starts; now = begin; for (auto &m : memories) m.clear();
    int peak = 0, paints = 0, dones = 0, epochs = 0, moves = 0, t; bool solved = false, before = false, joint = false; double slowest = 0;
    for (t = 1; t <= turns && !joint; t++) {
      const Patch piece = covered(shape, now); const Patch taken(at.begin(), at.end());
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
        if (loud) { static std::map<int, std::string> last; char line[200]; snprintf(line, sizeof line, "phase %d why %d job %d idea %d wrong %d leg %d of %d epoch %d", me.phase, me.why, soko.job, soko.how, me.wrong, me.leg, me.legs, me.epoch); if (last[i] != line) printf("  %d: ant %d at %d %d: %s; piece %d %d %d\n", t, i, at[i].first, at[i].second, line, now.x, now.y, now.a); last[i] = line; }
      }
      for (int j = 0; j < n; j++) memories[j] = next[j];
      int resets = 0, all = 0;
      for (int i = 0; i < n; i++) {
        for (int k = 0; k < 4; k++) if (act[i] == move("NESW"[k])) dir[i] = k;
        for (int c = 0; c < 10; c++) if (act[i] == paint(c)) { colour[at[i].second][at[i].first] = c; paints++; }
        resets += act[i] == reset(); all += act[i] == done();
      }
      dones += all;
      if (resets == n) { if (before) for (auto &r : colour) for (int &c : r) c = -1; epochs += !before; before = true; at = starts; now = begin; continue; }
      before = false;
      if (all == n) { joint = true; solved = covered(shape, now).size() == pad.size(); for (auto &p : covered(shape, now)) solved = solved && pad.count(p); break; }
      // The piece first: one team of two or more.
      int teams = 0, side = 0; std::vector<int> team;
      for (int k = 0; k < 4; k++) { std::vector<int> who; for (int i = 0; i < n; i++) if (dir[i] == k && piece.count({at[i].first + DX[k], at[i].second + DY[k]})) who.push_back(i); if (who.size() > 1) { teams++; team = who; side = k; } }
      if (teams == 1) {
        int lever = 0; for (int i : team) lever += (at[i].first - now.x) * DY[side] - (at[i].second - now.y) * DX[side];
        const int spin = std::abs(lever) > (int)team.size() ? (lever > 0 ? 1 : -1) : 0; Pose p = now; Patch over; bool free = spin || team.size() >= 4;
        if (spin) { for (int i = 0; i <= 15; i++) for (auto &q : covered(shape, now, spin * i)) over.insert(q); p.a = (p.a + 360 + 15 * spin) % 360; }
        else { p.x += DX[side]; p.y += DY[side]; over = covered(shape, p); }
        for (auto &q : over) free = free && !wall(q.first, q.second) && !taken.count(q);
        if (free) { now = p; moves++; if (!spin) for (int i : team) { at[i].first += DX[side]; at[i].second += DY[side]; } }
      }
      const Patch after = covered(shape, now); Patch full(at.begin(), at.end()); full.insert(taken.begin(), taken.end());
      for (int i = 0; i < n; i++) if (dir[i] >= 0) {
        const std::pair<int, int> q{at[i].first + DX[dir[i]], at[i].second + DY[dir[i]]};
        if (std::count(team.begin(), team.end(), i) || piece.count({at[i].first + DX[dir[i]], at[i].second + DY[dir[i]]}) || wall(q.first, q.second) || after.count(q) || full.count(q)) continue;
        at[i] = q; full.insert(q);
      }
    }
    printf("%s %d %d %d %d %d %d %d %d %.0f\n", name.c_str(), possible(shape, begin, pad, wall), solved, std::min(t, turns), peak, paints, dones, epochs, moves, slowest); fflush(stdout);
    bad = bad || peak > 1024 || (joint && !solved);
  }
  return bad;
}
int main(int n, char **all) { return n > 1 ? games(all[1][0] == 'v') : rules(); }
