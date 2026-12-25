// Piano Movers, natively under sanitizers. Without arguments: reads what tests/piano_reference.mjs prints, and compares the solver's
// geometry and rules with it. With one: plays games, with an engine of its own for free and pinned pieces, which push each other. stdin, per game:
// "name W H N TURNS", H rows of map, N starts "x y", "P PACKING", and for each of P pieces "w h", the h rows of the shape, its start "x y angle" and its goal. A pinned one has the goal "0 0 -1".
// PACKING 1: the pieces only have to fill the goal tiles, square to the grid.
// A name can end in @quit400: in the first turn of a plan from then on, ant 1 gives up alone. They have to begin again.
// Prints per game: name, could it be solved at all?, solved?, turns, most bytes of memory, painted turns, done() calls, resets, moves of the piece, slowest call in ms.
#include "fake_engine.hpp"
#define player_id kit_player_id
#include "ants.hpp"
#undef player_id
#define player_id current
#include "../../src/main.cpp"
#include <array>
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
  for (int y = 0; y < body.h; y++) for (int x = 0; x < body.w; x++) if (s[y][x] == '#') body.add(y * MOST_WIDE + x);
  for (int a = 0; a < ANGLES; a++) { if (!a) clearMasks(); footprint(a * 15, [&](int t) { put(masks[a], t); }); }
}
static Patch tilesOf(const Mask &m) { Patch t; for (int i = 0; i < m.n; i++) { int at = m.at[i] + 80 * S + 80; t.insert({at % S - 80, at / S - 80}); } CHECK((int)t.size() == m.n); return t; }
// The engine's formula, with doubles.
static Patch covered(const std::vector<std::string> &s, Pose p, int more = 0) {
  Patch t; const int a = ((p.a + more) % 360 + 360) % 360, r = 24; const double c = std::floor(std::cos(a * M_PI / 180) * 1e6 + .5), n = std::floor(std::sin(a * M_PI / 180) * 1e6 + .5);
  for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) {
    const double u = std::floor((x * c + y * n) / 1e6 + (s[0].size() - 1) / 2. + .5), v = std::floor((y * c - x * n) / 1e6 + (s.size() - 1) / 2. + .5);
    if (u >= 0 && v >= 0 && u < s[0].size() && v < s.size() && s[(int)v][(int)u] == '#') t.insert({p.x + x, p.y + y});
  }
  return t;
}
// What happens if piece c does this: the kit's rules once more, with sets and doubles. Empty: nothing. Otherwise where all are then, and swept has all that they ran over.
struct Go { int dx, dy, spin; };
template <class W> static std::vector<Pose> contact(const std::vector<std::vector<std::string>> &shape, const std::vector<bool> &pinned, std::vector<Pose> now, int c, Go first, W wall, Patch &swept) {
  std::map<std::pair<int, int>, int> body; for (int i = 0; i < (int)now.size(); i++) for (auto &q : covered(shape[i], now[i])) body[q] = i;
  std::map<int, Go> goes{{c, first}}; std::vector<int> wave{c}; std::vector<Pose> next = now;
  while (!wave.empty()) {
    std::map<int, std::array<long, 3>> force;
    for (int i : wave) {
      const Go g = goes[i]; next[i] = {now[i].x + g.dx, now[i].y + g.dy, (now[i].a + 360 + 15 * g.spin) % 360};
      Patch over; if (g.spin) for (int k = 0; k <= 15; k++) for (auto &q : covered(shape[i], now[i], k * g.spin)) over.insert(q); else over = covered(shape[i], next[i]);
      for (auto &q : over) {
        if (wall(q.first, q.second)) return {};
        swept.insert(q); auto hit = body.find(q); if (hit == body.end() || goes.count(hit->second)) continue;
        const int o = hit->second, fx = g.spin ? -g.spin * (q.second - now[i].y) : g.dx, fy = g.spin ? g.spin * (q.first - now[i].x) : g.dy; auto &f = force[o];
        f[0] += fx; f[1] += fy; f[2] += (q.first - now[o].x) * fy - (q.second - now[o].y) * fx;
      }
    }
    wave.clear(); auto sign = [](long v) { return (v > 0) - (v < 0); };
    for (auto &[o, f] : force) {
      Go g{0, 0, 0}; if (pinned[o]) g.spin = sign(f[2]); else if (std::labs(f[0]) >= std::labs(f[1])) g.dx = sign(f[0]); else g.dy = sign(f[1]);
      if (!g.dx && !g.dy && !g.spin) return {};
      goes[o] = g; wave.push_back(o);
    }
  }
  bool any = false; for (auto &[i, g] : goes) any = any || g.spin;
  if (goes.size() > 1 && any) {
    Patch before, after; int first_ = 1, last = 15;
    for (auto &[i, g] : goes) if (!g.spin) { for (auto &q : covered(shape[i], now[i])) before.insert(q); for (auto &q : covered(shape[i], next[i])) if (!after.insert(q).second) return {}; }
    for (int k = 0; k <= 15; k++) {
      Patch turning; for (auto &[i, g] : goes) if (g.spin) for (auto &q : covered(shape[i], now[i], k * g.spin)) { if (!turning.insert(q).second) return {}; if (before.count(q)) last = std::min(last, k); if (after.count(q)) first_ = std::max(first_, k + 1); }
      if (first_ > last) return {};
    }
  }
  return next;
}
static void several(); static void reviewed(); static void pinned();
// One case of tests/piano_reference.mjs: what a piece strikes and sets off. shove() must do as the kit does, and so must contact() below.
static int touch(int n) {
  std::vector<std::vector<std::string>> shapes_; std::vector<bool> pin; std::vector<Pose> now; int c, m, goes;
  wipe(solid); each([](int x, int y) { grid[y][x] = x >= 60 && y >= 60 && x < 100 && y < 100 ? FLOOR : WALL; });
  pieces = n; frees = 0;
  for (int i = 0; i < n; i++) {
    shapes_.push_back(readShape()); int p; Pose at; std::cin >> p >> at.x >> at.y >> at.a; pin.push_back(p); now.push_back(at); frees += !p;
    useBody(shapes_[i]); part[i] = body; pose[i] = ((at.y + 60) * S + at.x + 60) * ANGLES + at.a / 15;
  }
  const Patch walls = readTiles(); for (auto &w : walls) grid[w.second + 60][w.first + 60] = WALL;
  std::cin >> c >> m >> goes; int was[MOST_PIECES], others = 0; copy(was, pose);
  CHECK(shove(c, m) == !!goes);
  std::vector<Pose> then; for (int i = 0; goes && i < n; i++) { Pose p; std::cin >> p.x >> p.y >> p.a; then.push_back(p); }
  for (int i = 0; i < n; i++) { others += i != c && pose[i] != was[i]; CHECK(pose[i] == (goes ? ((then[i].y + 60) * S + then[i].x + 60) * ANGLES + then[i].a / 15 : was[i])); }
  Patch swept; CHECK(contact(shapes_, pin, now, c, m < TURN ? Go{DX[m], DY[m], 0} : Go{0, 0, spinFor(m)}, [&](int x, int y) { return x < 0 || y < 0 || x >= 40 || y >= 40 || walls.count({x, y}); }, swept) == then);
  return others;
}
static int rules() {
  std::string word; int contacts = 0, struck_ = 0, shapes_ = 0, pushes = 0, slid = 0, spun = 0;
  while (std::cin >> word && word != "end") {
    if (word == "contact") { int n; std::cin >> n; contacts++; struck_ += touch(n) > 0; continue; }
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
  CHECK(shapes_ > 10 && slid > 100 && spun > 500 && contacts > 1500 && struck_ > 200);
  for (int a = 0; a < 720; a++) CHECK(sine(a) == (int)std::floor(std::sin(a * M_PI / 180) * 1e6 + .5));
  CHECK(!spinOf(4, 4) && spinOf(5, 4) == 1 && spinOf(-5, 4) == -1 && !spinOf(2, 2) && spinOf(3, 2) == 1 && spinOf(1, 2, 0) == 1 && !spinOf(0, 2, 0));
  printf("piano: %d shapes at 360 angles and 48 turns, %d pushes (%d slides, %d turns), as in the kit\n", shapes_, pushes, slid, spun);
  printf("piano: %d contacts of free and pinned pieces, as in the kit; in %d of them others move along\n", contacts, struck_);
  several();
  reviewed();
  pinned();
  // The memory: what a mover writes is read back, and never needs more than planned for.
  for (int legs : {0, 1, 60}) {
    State s{}, r{}; Soko a{}, c{}; s.family = PIANO; s.phase = SOKO; s.act = WALK; s.box = {400, 401, 60, 50}; s.cx = 412; s.cy = 477; const int count = legs ? 5 : 1; s.wrong = (int)0x9000d00b; s.begun = 19999; s.slot = 3; s.leg = legs / 2; s.legs = legs; s.pushed = 30;
    a.job = PUSHING; a.crates = count; a.how = 3; for (int i = 0; i < count; i++) a.at[i] = 599999 - i; for (int i = 0; i < 8; i++) a.place[i] = i * 8001; for (int i = 0; i < legs; i++) { a.stand[i] = i % 7 * 4; a.len[i] = 31 - i % 30; }
    Writer w; fields(w, s); sokoExtra(w, s, a); CHECK(w.at <= HAUL_BITS + 20 * count + moveBits(a.pins) * legs);
    memories[0].clear(); current = 0; for (int i = 0; i * 31 < w.at; i++) memories[0][std::string(1, KEYS[i])] = (int)outgoing[i];
    Reader<ants::Memory> q{memory}; fields(q, r); sokoExtra(q, r, c);
    CHECK(r.cx == s.cx && r.cy == s.cy && r.wrong == s.wrong && r.begun == s.begun && r.slot == 3 && r.leg == s.leg && r.legs == legs && r.pushed == 30 && c.how == 3 && c.crates == count);
    for (int i = 0; i < count; i++) CHECK(c.at[i] == a.at[i]);
    for (int i = 0; i < 8; i++) CHECK(c.place[i] == a.place[i]);
    for (int i = 0; i < legs; i++) CHECK(c.stand[i] == a.stand[i] && c.len[i] == a.len[i]);
  }
  return 0;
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
    std::vector<std::vector<std::string>> shapes_; std::vector<Pose> begins, nows; std::vector<Patch> pads_; std::vector<bool> pinned;
    for (int i = 0; i < count; i++) {
      shapes_.push_back(readShape()); Pose b, g; std::cin >> b.x >> b.y >> b.a >> g.x >> g.y >> g.a;
      begins.push_back(b); pinned.push_back(g.a < 0); if (g.a < 0) continue;
      pads_.push_back(covered(shapes_[i], g)); pad.insert(pads_.back().begin(), pads_.back().end());
    }
    auto bodies = [&](int but = -1) { Patch t; for (int i = 0; i < count; i++) if (i != but) for (auto &p : covered(shapes_[i], nows[i])) t.insert(p); return t; };
    auto pins = [&] { Patch t; for (int i = 0; i < count; i++) if (pinned[i]) for (auto &p : covered(shapes_[i], nows[i])) t.insert(p); return t; };
    auto wall = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h || rows[y][x] == '#'; };
    nows = begins; for (auto &p : bodies()) CHECK(!wall(p.first, p.second));
    for (auto &p : pad) CHECK(!wall(p.first, p.second));
    std::vector<std::vector<int>> colour(h, std::vector<int>(w, -1));
    at = starts; for (auto &m : memories) m.clear();
    int peak = 0, paints = 0, dones = 0, epochs = 0, moves = 0, t; bool solved = false, before = false, joint = false; double slowest = 0;
    for (t = 1; t <= turns && !joint; t++) {
      const Patch piece = bodies(), stuck = pins(); const Patch taken(at.begin(), at.end());
      std::vector<std::map<std::string, int>> old(memories, memories + n), next(n); std::vector<Action> act(n); std::vector<int> dir(n, -1);
      for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) memories[j] = old[j];
        for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
          const int x = at[i].first + u, y = at[i].second + v; FakeTile &f = tiles[12 + 5 * v + u]; f = FakeTile{};
          if (wall(x, y)) { f.object = 1; continue; }
          f.role = pad.count({x, y}); f.paint = colour[y][x]; f.object = stuck.count({x, y}) ? 3 : piece.count({x, y}) ? 6 : 0;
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
        for (int i = 0; i < count; i++) { bool on = pinned[i] || (packing && nows[i].a % 90 == 0); for (auto &p : pads_) on = on || covered(shapes_[i], nows[i]) == p; solved = solved && on; }
        break;
      }
      // The pieces first: one team of two or more at each. A slide takes along what it strikes.
      std::vector<int> pushers;
      for (int c = 0; c < count; c++) {
      const std::vector<std::string> &shape = shapes_[c]; Pose &now = nows[c]; const Patch piece = covered(shape, now);
      int teams = 0, side = 0; std::vector<int> team;
      for (int k = 0; k < 4; k++) { std::vector<int> who; for (int i = 0; i < n; i++) if (dir[i] == k && piece.count({at[i].first + DX[k], at[i].second + DY[k]})) who.push_back(i); if (who.size() > 1) { teams++; team = who; side = k; } }
      if (teams == 1) {
        int lever = 0; for (int i : team) lever += (at[i].first - now.x) * DY[side] - (at[i].second - now.y) * DX[side];
        const int spin = std::abs(lever) > (pinned[c] ? 0 : (int)team.size()) ? (lever > 0 ? 1 : -1) : 0; Patch over; std::vector<Pose> next;
        if (spin || (!pinned[c] && team.size() >= 4)) next = contact(shapes_, pinned, nows, c, spin ? Go{0, 0, spin} : Go{DX[side], DY[side], 0}, wall, over);
        for (auto &q : over) if (taken.count(q)) next.clear();
        if (!next.empty() && !spin) { Patch all; for (int j = 0; j < count; j++) if (!(next[j] == nows[j])) for (auto &q : covered(shapes_[j], next[j])) all.insert(q); for (int i : team) if (all.count({at[i].first + DX[side], at[i].second + DY[side]})) { next.clear(); break; } }
        if (!next.empty()) { nows = next; moves++; if (!spin) for (int i : team) { at[i].first += DX[side]; at[i].second += DY[side]; } }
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
// A little board for the solver's own functions, 40 tiles from the edge of its grid. '#' wall, '.' goal, A to H the pieces, a to h a piece on a goal, 0 to 9 pinned ones.
static void draw(const std::vector<std::string> &rows) {
  wipe(grid); me = State{}; me.family = PIANO;
  for (int y = 0; y < (int)rows.size(); y++) for (int x = 0; x < (int)rows[y].size(); x++) {
    const char c = rows[y][x];
    grid[40 + y][40 + x] = c == '#' ? WALL : FLOOR | (isalnum(c) ? CRATE : 0) | (isdigit(c) ? PIN : 0) | (c == '.' || islower(c) ? GOAL : 0);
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
      for (int l = 0; l < me.legs; l++) for (int k = 0; k < soko.len[l]; k++) { CHECK(shove(who, moveOf(l))); }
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
  { const unsigned a = edgeOf(0, 1, 1), b = edgeOf(0, 1, LOOK); CHECK(a != b && a >> 3 == b >> 3 && edgeOf(1, 1, 1) != a); pose[1] += ANGLES; CHECK(edgeOf(0, 1, 1) != a); }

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
  for (int l = 0; l < me.legs; l++) { CHECK(moveOf(l) == LOOK); me.leg = l; CHECK(setOff(100)); for (int i = 0; i < pieces; i++) if (!untold(i)) told |= 1 << i; copy(from, to); }
  CHECK(told == 31);
  // The same with one piece out of sight for good: it does not keep them.
  fresh({"aa", "aa", "", "", "", ""}); CHECK(findSlots()); for (int i = 0; i < 4; i++) from[i] = tile(9 + i, 3);
  CHECK(planHaul() && me.legs == 1);

  // Two tiles of a piece at a wall, and the wall there, were never in sight.
  for (int family : {PIANO, SOLIDS}) {
    fresh({"   AAAAAA    BB", "   AAAAAA    BB", "   AAAAAA"}); me.family = family; me.x = 42; me.y = 43;
    for (int x : {46, 47}) grid[40][x] = grid[41][x] = 0;
    if (family == PIANO) hideCaps(); else fillGrid();
    for (int x : {46, 47}) CHECK(!!(grid[41][x] & (CRATE | HIDDEN)) == (family == PIANO) && (family == PIANO || grid[40][x] == WALL));
  }
  // Too large for a mask: it does not move at all.
  body.w = body.h = MOST_WIDE; memset(body.bits, 255, sizeof body.bits); clearMasks(); wipe(solid); wipe(crateNow);
  for (int m = 0; m < 6; m++) CHECK(!canMove((80 * S + 80) * ANGLES, m, fixed));
  printf("piano: the reviewed cases\n");
}
// Pinned pieces: hinges, gates that turn, gears, and free pieces that have to make room for each other.
static void pinned() {
  auto fresh = [](const std::vector<std::string> &rows) {
    draw(rows); grownPages = addedSize = 0; added = nullptr; fails = bans = who = 0; mate = -1; haste = 1; doubt = ~0; soko = Soko{}; budget = 3 << 20; CHECK(findPieces(0));
  };
  auto tile = [](int x, int y) { return (40 + y) * S + 40 + x; };
  auto change = [](std::vector<std::string> rows, int x, int y, char c) { rows[y][x] = c; return rows; };
  // Which end is the hinge? The one with more room; if both have the same, then the left or the lower one, or what the map says for sure. A mark
  // on the tile next to an end counts more: someone has seen that it is not the other one.
  const std::vector<std::string> across{"##############", "#            #", "#            #", "#            #", "#            #", "#####0000#####", "#            #", "#            #", "#            #", "#            #", "##############"};
  std::vector<std::string> down(14, std::string(11, ' ')); for (int y = 0; y < 14; y++) for (int x = 0; x < 11; x++) down[y][x] = across[x][y];
  auto hinge = [&](const std::vector<std::string> &rows, std::vector<int> known = {}) {
    draw(rows); for (int t : known) on(grid, t) |= NOW;
    CHECK(findPieces(0) && pieces == 1 && !frees && lies(0, pose[0]) == at(rows, '0')); return pose[0] / ANGLES;
  };
  const int left = tile(5, 5), right = tile(8, 5);
  CHECK(hinge(across) == left && hinge(across, {right}) == right && hinge(across, {left}) == left && hinge(across, {left, right}) == right);
  CHECK(hinge(change(change(across, 5, 3, '#'), 5, 7, '#')) == right && hinge(change(change(across, 8, 3, '#'), 8, 7, '#')) == left);
  CHECK(hinge(down) == tile(5, 8) && hinge(down, {tile(5, 5)}) == tile(5, 5) && hinge(down, {tile(5, 5), tile(5, 6), tile(5, 8)}) == tile(5, 5));
  CHECK(hinge(across, {left, left + 1, right}) == left && hinge(across, {left, right - 1, right}) == right);

  // A gate that is open is in the memory as it was at first, with its hinge and its angle. While the ants explore it lies where it is now.
  for (int turns : {1, 3, 6}) {
    std::vector<std::string> rows = across; rows[8] = "#        AA  #"; rows[9] = "#        AA  #";
    fresh(rows); me.x = 45; me.y = 42; CHECK(keepMap() && frees == 1 && pieces == 2);
    for (int i = 0; i < turns; i++) CHECK(shove(1, TURN));
    const int now = pose[1]; const Patch lying = lies(1, now); CHECK(keepHinge(1, endOf(1), false) && soko.pins == 1 && soko.at[0] == now % ANGLES);
    readMap(); unsigned char kept[S][S]; copy(kept, grid); CHECK((on(grid, now / ANGLES) & (PIN | NOW)) == (PIN | NOW));
    turnPins(true); for (int y = 1; y < 8; y++) for (int x = 1; x < 13; x++) if (rows[y][x] != '#') CHECK(!!(grid[40 + y][40 + x] & CRATE) == !!lying.count({x, y}));
    CHECK(findPieces(0) && pose[1] == now); readMap(); turnPins(true); turnPins(false); CHECK(!memcmp(kept, grid, sizeof grid));
    soko.pins = 0; CHECK(findPieces(0) && pose[1] == began[1] && pose[1] / ANGLES == now / ANGLES && pose[1] % ANGLES == 0);  // after a reset the hinge is still known
    // The memory of both, in between and during a plan.
    for (int job : {(int)MEET, (int)PUSHING}) {
      State s{}, r{}; Soko a{}, c{}; s.family = PIANO; s.phase = SOKO; s.legs = 9; a.job = job; a.crates = 15; a.pins = 12;
      for (int i = 0; i < 15; i++) a.at[i] = job == PUSHING && i < 3 ? 600000 + i : i + 7; for (int i = 0; i < 9; i++) { a.stand[i] = (14 - i) << 5 | i % 7 << 2; a.len[i] = 63 - i; }
      Writer w; fields(w, s); sokoExtra(w, s, a); if (job == PUSHING) CHECK(w.at <= HAUL_BITS + 20 * 3 + 5 * 12 + moveBits(12) * 9);
      memories[0].clear(); current = 0; for (int i = 0; i * 31 < w.at; i++) memories[0][std::string(1, KEYS[i])] = (int)outgoing[i];
      Reader<ants::Memory> q{memory}; fields(q, r); sokoExtra(q, r, c); CHECK(c.pins == 12);
      for (int i = 0; i < (job == PUSHING ? 15 : 12); i++) CHECK(c.at[i] == a.at[i]);
      for (int i = 0; job == PUSHING && i < 9; i++) CHECK(c.stand[i] == a.stand[i] && c.len[i] == a.len[i]);
    }
  }

  // Gears that touch look like one patch. Each gets its own tiles, and they turn against each other, whichever is pushed.
  std::vector<std::string> gears_(27, "#" + std::string(43, ' ') + "#"); gears_.front() = gears_.back() = std::string(45, '#');
  const std::vector<std::string> point{"...##...##...", "...#######...", "...#######...", "...#######...", ".###########.", "#############", ".###########.", "...#######...", "...#######...", "...#######...", "...##...##..."},
    notch{".....###.....", "......#......", "..#..###..#..", ".###########.", "...#######...", "...#######...", "...#######...", ".###########.", "..#..###..#..", "......#......", ".....###....."};
  for (int i = 0; i < 3; i++) for (int v = 0; v < 11; v++) for (int u = 0; u < 13; u++) if ((i & 1 ? notch : point)[v][u] == '#') gears_[8 + v][5 + 10 * i + u] = '0' + i;
  fresh(gears_); CHECK(pieces == 3 && !frees);
  for (int i = 0; i < 3; i++) CHECK(lies(i, pose[i]) == at(gears_, '0' + i) && pose[i] == tile(11 + 10 * i, 13) * ANGLES);
  for (int i = 0; i < 3; i++) {
    gates = crowd = 0; CHECK(addGate(i) && gate[0].n > 1 && gate[0].all == 7 && gates == 1);
    for (int s = 0; s < gate[0].n; s++) CHECK(gate[0].angle[s][0] == gate[0].angle[s][2] && (gate[0].angle[s][0] + gate[0].angle[s][1]) % ANGLES == 0);
  }
  // What this is not for yet is refused as a whole: squares that touch, and bars that begin askew.
  draw({"##########", "#        #", "# 000111 #", "# 000111 #", "# 000111 #", "#        #", "##########"}); CHECK(!findPieces(0));
  draw({"##########", "# 0      #", "# 00     #", "#  00    #", "#   00   #", "#    0   #", "##########"}); CHECK(!findPieces(0));

  // Two that have to pass each other, with a gate across the way: one makes room, or the search for both at once finds how.
  const std::vector<std::string> lane{"########################################",
    "############        ####################",
    "############        ####################",
    "############        ####################",
    "############        ####################",
    "############        ####################",
    "#                     0                #",
    "#  AAAA               0        BBBBB   #",
    "#  AAAA               0        BBBBB   #",
    "#  AAAA               0        BBBBB   #",
    "#  AAAA               0        BBBBB   #",
    "#                     0                #",
    "########################################"};
  for (bool both : {false, true}) {
    fresh(lane); CHECK(pieces == 3 && frees == 2); goal[0] = pose[0] + 28 * ANGLES; goal[1] = pose[1] - 26 * ANGLES;
    int plans = 0, crew = tile(9, 8);
    while (pose[0] != goal[0] || pose[1] != goal[1]) {
      CHECK(plans++ < 6); budget = 3 << 20; const int n = both ? bothHome(crew) : nextMoves(crew); CHECK(n > 0 && mate == -1 && haste == 1);
      for (int k = 0; k < n; k++) CHECK(shove(chain[k] >> 3, chain[k] & 7));
      crew = wayCrew; CHECK(!both || plans < 2);
    }
  }
  printf("piano: hinges, gates, gears and two that pass each other\n");
}
int main(int n, char **all) { return n > 1 ? games(all[1][0] == 'v') : rules(); }
