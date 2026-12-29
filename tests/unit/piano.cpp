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

// Stage 5a helpers that were inlined into the solver. Kept here so the unit checks still call them.
inline void hideCaps() {
  auto piece = [](int t) { return on(grid, t) & (CRATE | HIDDEN); };
  auto beyond = [&](int t, int d) {
    do t += stepTo(d); while (inside(t % S, t / S) && !on(grid, t));
    return piece(t);
  };
  for (bool more = true; more;) {
    more = false;
    each([&](int x, int y) {
      const int t = y * S + x;
      if (grid[y][x] || !inside(x, y)) return;
      for (int k : upTo{2}) if ((piece(t + stepTo(1 - k)) || piece(t - stepTo(1 - k))) && beyond(t, k) && beyond(t, k + 2)) { grid[y][x] = FLOOR | HIDDEN; more = true; }
    });
  }
}
inline bool untold(int i) {
  int all = 0, told = 0;
  wipe(news);
  for (int k : upTo{6}) tells(i, k);
  each([&](int x, int y) { all |= news[y][x]; for (int q : to) if (by(x, y, q % S, q / S, 2)) told |= news[y][x]; });
  return all != told;
}

inline void setEnds(int c) {
  const unsigned want = trace(c, goal[c]);
  ends = 0;
  for (int i : upTo{36}) if (const int p = (goal[c] / ANGLES + i / 12 * S + i / 4 % 3 - S - 1) * ANGLES + (goal[c] + i % 4 * 6) % ANGLES; trace(c, p) == want) endPose[ends++] = p;
}
inline bool looksOn() {
  for (int i : upTo{pieces}) if (pose[i] != began[i] && (i < frees || !bar[i].w)) return false;
  if (pieces == frees) return false;
  reach(me.x, me.y, notSolid);
  return frontier();
}
inline void listGates() {
  int was[MOST_PIECES], want[MOST_PIECES];
  copy(was, pose);
  auto add = [&](List &l, int v) {
    if (!need(4, true)) return;
    const int n = heapUsed / 4 - 1;
    if (!l.n++) l.from = n;
    ((int *)heap)[n] = v;
  };
  __builtin_memset(lists, 0, sizeof lists);
  for (int k : upTo{gates}) for (int s : upTo{gate[k].n}) {
    const Gate &g = gate[k];
    const int to = (s + 1) % g.n;
    setGate(g, s);
    for (int i : upTo{pieces}) if (g.all >> i & 1) tilesOf(i, pose[i], [&](int t) { add(lists[k][s][0], t); });
    if (!to && !g.ring) continue;
    wipe(ran);
    shove(g.by, TURN, true, g.all);
    each([&](int x, int y) { if (ran[y][x]) add(lists[k][s][1], y * S + x); });
    for (int back : upTo{2}) {
      const int now = back ? to : s, then = back ? s : to;
      setGate(g, then);
      copy(want, pose);
      for (int i : upTo{pieces}) if (g.all >> i & 1) {
        setGate(g, now);
        const int m = turned(pose[i], TURN) == want[i] ? TURN : BACK;
        if (i != g.by && (!shove(i, m, false, g.all) || __builtin_memcmp(pose, want, sizeof want))) continue;
        setGate(g, now);
        for (int d : upTo{4}) tilesOf(i, pose[i], [&](int t) {
          const int q = t - stepTo(d), lever = leverOf(pose[i] / ANGLES, q, d);
          if (lever && (lever > 0) == (m == TURN) && !on(ran, q)) add(lists[k][now][2 + back], q | d << 15 | (i * 8 + m) << 17);
        });
      }
    }
  }
  copy(pose, was);
}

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
static void packingChecks(); static void general(); static void several(); static void reviewed(); static void pinned(); static void locked(); static void pushed();
static int arrivals = 0;                           // places that are out only because something swings in where the ant would step to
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
  // Where nobody may stand for this slide: the engine looks at all that is swept, and at where the pushers come to stand.
  if (goes && m < TURN) {
    copy(pose, was); setDown(c); CHECK(runsOver(m) && !memcmp(pose, was, sizeof was) && hand == c);
    Patch end; for (int i = 0; i < n; i++) for (auto &q : covered(shapes_[i], then[i])) end.insert(q);
    const Patch mine = covered(shapes_[c], now[c]);
    for (auto &q : mine) { const std::pair<int, int> stand{q.first - DX[m], q.second - DY[m]}; if (mine.count(stand)) continue;
      CHECK(on(ran, (stand.second + 60) * S + stand.first + 60) == (swept.count(stand) || end.count(q))); arrivals += !swept.count(stand) && end.count(q); }
  }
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
    layPiece(pose, true);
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
  locked();
  pushed();
  general();
  packingChecks();
  // The memory: what a mover writes is read back, and never needs more than planned for.
  for (int legs : {0, 1, 60}) for (int wrong : {0, (int)0x9000d00b}) {
    State s{}, r{}; Soko a{}, c{}; s.family = PIANO; s.phase = SOKO; s.act = WALK; s.box = {400, 401, 60, 50}; s.cx = 412; s.cy = 477; const int count = legs ? 5 : 1; s.wrong = wrong; s.roster = 15; s.fill = 3; s.begun = 19999; s.slot = 3; s.leg = legs / 2; s.legs = legs; s.pushed = 30;
    a.job = PUSHING; a.crates = count; a.how = 3; for (int i = 0; i < count; i++) a.at[i] = 599999 - i; for (int i = 0; i < 8; i++) a.place[i] = i * 8001; for (int i = 0; i < legs; i++) { a.stand[i] = i % 7; a.len[i] = 31 - i % 30; }
    Writer w; fields(w, s); sokoExtra(w, s, a); CHECK(w.at <= HAUL_BITS - 31 * !wrong + 20 * count + moveBits(count) * legs);
    memories[0].clear(); current = 0; for (int i = 0; i * 31 < w.at; i++) memories[0][std::string(1, KEYS[i])] = (int)outgoing[i];
    Reader<ants::Memory> q{memory}; fields(q, r); sokoExtra(q, r, c);
    CHECK(r.cx == s.cx && r.cy == s.cy && r.wrong == s.wrong && r.begun == s.begun && r.slot == 3 && r.roster == 15 && r.fill == 3 && r.leg == s.leg && r.legs == legs && r.pushed == 30 && c.how == 3 && c.crates == count);
    for (int i = 0; i < count; i++) CHECK(c.at[i] == a.at[i]);
    for (int i = 0; i < 8; i++) CHECK(c.place[i] == a.place[i]);
    for (int i = 0; i < legs; i++) CHECK(c.stand[i] == a.stand[i] && c.len[i] == a.len[i]);
  }
  // Whatever an ant does before a plan, there is room for the largest map that it may keep. A roster says who of the four is there, and if there are others.
  for (int phase : {(int)EXPLORE, (int)SOKO}) for (int team : {7, 15, 1 << 20 | 15}) {
    State s{}, r{}; Soko a{}, c{}; s.family = PIANO; s.phase = phase; s.act = WALK; s.box = {400, 401, 60, 50}; s.why = phase ? NONE : MAP_FULL; s.present = phase ? 0 : 1; s.wrong = -5; s.noticed = 1234; s.roster = team; a.pins = 12; a.crates = 15; a.since = 77; for (int &v : a.at) v = 9;
    if (phase) a.at[12] = a.at[13] = a.at[14] = 0;
    Writer w; fields(w, s); if (phase) sokoExtra(w, s, a); CHECK(w.at + 8 * PIANO_BYTES <= CAPACITY);
    memories[0].clear(); current = 0; for (int i = 0; i * 31 < w.at; i++) memories[0][std::string(1, KEYS[i])] = (int)outgoing[i];
    Reader<ants::Memory> q{memory}; fields(q, r); if (phase) sokoExtra(q, r, c);
    CHECK(r.wrong == -5 && r.noticed == 1234 && (r.roster & 15) == (team & 15) && (r.roster > 15) == (team > 15)); if (phase) CHECK(!memcmp(c.at, a.at, sizeof a.at) && c.since == 77 && c.pins == 12);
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
        current = i; grownPages = addedSize = forms = lodge = 0; added = nullptr; soko = Soko{}; for (auto &k : nearSoko) k = Soko{}; me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; wipe(grid);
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
  for (int corner : {S, 2 * S - 1, (S - 1) * S, S * S - 1}) for (int d = 0; d < 4; d++) { copy(pose, began); pose[1] = corner * ANGLES + 1; setDown(1); layPiece(pose[1], false); CHECK(!shove(1, d) && pose[1] == corner * ANGLES + 1 && pose[0] == began[0]); }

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
    fresh(eight); me.wrong = (int)wrong; findPieces(0); who = 7; look(5, 6); soko.stand[0] = 1; int i = 0;
    for (int off : {-1 - !more, -!more, more, more + 1}) to[i++] = pose[7] / ANGLES + off * S - 2;
    failHaul(stalled); return (unsigned)me.wrong;
  };
  CHECK(fail(2, true, 0) == 9u << 28 && fail(2, false, 0) == 0 && fail(0, true, 3) == 3);
  // The slide was a turn, for the middle is one tile off: that idea is right.
  fresh(eight); me.wrong = 1 << 28; findPieces(0); const int turnedTo = turned(pose[7], TURN);
  me.wrong = 0; findPieces(0); pose[7] = turnedTo; look(5, 3); pose[7] = began[7]; who = 7; soko.stand[0] = 1; CHECK(!fits()); failHaul(); CHECK((unsigned)me.wrong >> 28 == 13);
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
    draw(rows); grownPages = addedSize = 0; added = nullptr; fails = bans = who = 0; haste = 1; doubt = ~0; soko = Soko{}; budget = 3 << 20; CHECK(findPieces(0));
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
      for (int i = 0; i < 15; i++) a.at[i] = job == PUSHING && i < 3 ? 600000 + i : i + 7; for (int i = 0; i < 9; i++) { a.stand[i] = (14 - i) << 3 | i % 7; a.len[i] = 63 - i; }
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
  // What this is not for is refused as a whole: a patch that no goal shows how to cut, and a slanting bar without a wall to hang in.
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
      CHECK(plans++ < 6); budget = 3 << 20; const int n = both ? bothHome(crew) : nextMoves(crew); CHECK(n > 0 && haste == 1);
      for (int k = 0; k < n; k++) CHECK(shove(chain[k] >> 3, chain[k] & 7));
      crew = wayCrew; CHECK(!both || plans < 2);
    }
  }
  printf("piano: hinges, gates, gears and two that pass each other\n");
}
// The review of the pinned pieces, one by one.
static void locked() {
  auto fresh = [](const std::vector<std::string> &rows, bool found = true) {
    draw(rows); grownPages = addedSize = 0; added = nullptr; fails = bans = who = 0; haste = 1; doubt = ~0; soko = Soko{}; budget = 3 << 20; CHECK(findPieces(0) == found);
  };
  auto tile = [](int x, int y) { return (40 + y) * S + 40 + x; };
  auto look = [](int x, int y) {                  // what an ant there sees if the pieces are where pose[] says
    me.x = 40 + x; me.y = 40 + y;
    for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) view[v][u] = (grid[me.y + v - 2][me.x + u - 2] & 3) == WALL ? Object::Wall : Object::Empty;
    for (int i = 0; i < pieces; i++) tilesOf(i, pose[i], [](int t) { if (inView(t % S, t / S)) view[t / S - me.y + 2][t % S - me.x + 2] = Object::BlockA; });
  };
  int was[MOST_PIECES];
  CHECK(arrivals > 0);

  // Bars of two to five tiles: what is known about one end is never taken for the other. Two that do not agree: each has its turn.
  for (int n = 2; n < 6; n++) for (bool down : {false, true}) for (int end : {0, 1}) {
    std::vector<std::string> rows(16, std::string(16, ' ')); for (int i = 0; i < n; i++) rows[down ? 5 + i : 5][down ? 5 : 5 + i] = '0';
    const Rect r = down ? Rect{45, 45, 1, n} : Rect{45, 45, n, 1}; draw(rows); CHECK(knownEnd(r) < 0 && !proven(r));
    on(grid, endTile(r, end, 0)) |= NOW; CHECK(knownEnd(r) == end && !proven(r));
    prove(r, end); CHECK(knownEnd(r) == end && proven(r) == (n > 3));
    on(grid, endTile(r, !end, 0)) |= NOW; me.epoch = 0; const int first = knownEnd(r); me.epoch = 1; CHECK(n > 3 ? first == end && knownEnd(r) == end : first == 1 && !knownEnd(r));
    prove(r, !end); CHECK(knownEnd(r) == 0); me.epoch = 2; CHECK(knownEnd(r) == 1);
  }
  // A gate that has not turned at all proves nothing, but the other end has a try; one that has turned about its other end does prove that.
  const std::vector<std::string> across{"################", "#              #", "#              #", "#              #", "#              #", "#              #", "#######00000####", "#              #", "#              #", "#              #", "#              #", "#              #", "################"};
  for (bool turns : {false, true}) {
    fresh(across); const Rect r = bar[0]; me.T = 50; CHECK(keepMap() && shove(0, TURN) && shove(0, TURN)); const int now = pose[0], end = endOf(0);
    pose[0] = turns ? endTile(r, !end, 0) * ANGLES + (began[0] + 12 + ANGLES - 2) % ANGLES : began[0]; look(10, 5); pose[0] = now; who = 0; CHECK(!fits());
    soko.job = PUSHING; failHaul(); CHECK(soko.job == REST); readMap(); CHECK(proven(r) == turns && knownEnd(r) == !end);
  }
  // Only a bar is a gate: not the tooth of a gear, even with a mark on it.
  {
    std::vector<std::string> rows(24, std::string(30, ' ')); const std::vector<std::string> gear{"...0...", "...0...", ".00000.", "0000000", ".00000.", "...0...", "...0..."};
    for (int y = 0; y < 7; y++) for (int x = 0; x < 7; x++) if (gear[y][x] == '0') rows[3 + y][3 + x] = '0';
    for (int x = 15; x < 20; x++) rows[8][x] = '0';
    draw(rows); on(grid, tile(6, 3)) |= NOW; on(grid, tile(15, 8)) |= NOW; soko.pins = 2; soko.at[0] = 5; int n = 0;
    eachGate([&](const Rect &r, int hinge, int a) { n++; CHECK(r.x == 55 && r.w == 5 && hinge == tile(15, 8) && a == 5); }); CHECK(n == 1);
  }

  // Three gears in a row, and whichever drives: each state follows from the one before, and every push on the lists does what they say.
  std::vector<std::string> train(27, "#" + std::string(43, ' ') + "#"); train.front() = train.back() = std::string(45, '#');
  const std::vector<std::string> point{"...##...##...", "...#######...", "...#######...", "...#######...", ".###########.", "#############", ".###########.", "...#######...", "...#######...", "...#######...", "...##...##..."},
    notch{".....###.....", "......#......", "..#..###..#..", ".###########.", "...#######...", "...#######...", "...#######...", ".###########.", "..#..###..#..", "......#......", ".....###....."};
  for (int i = 0; i < 3; i++) for (int v = 0; v < 11; v++) for (int u = 0; u < 13; u++) if ((i & 1 ? notch : point)[v][u] == '#') train[8 + v][5 + 10 * i + u] = '0' + i;
  for (int driver = 0; driver < 3; driver++) {
    fresh(train); gates = crowd = 0; CHECK(addGate(driver)); const Gate &g = gate[0]; CHECK(g.by == driver && g.now >= 0 && g.now < g.n); copy(was, pose);
    setGate(g, g.now); CHECK(!memcmp(pose, was, sizeof was));
    heap = added; heapSize = addedSize; heapUsed = 0; listGates(); CHECK(heapUsed <= heapSize && !memcmp(pose, was, sizeof was)); int pushes = 0;
    for (int s = 0; s < g.n; s++) for (int back : {0, 1}) {
      const int then = (s + (back ? g.n - 1 : 1)) % g.n; if (!g.ring && s == (back ? 0 : g.n - 1)) { CHECK(!lists[0][s][2 + back].n); continue; }
      std::set<int> swept; inList(lists[0][back ? then : s][1], [&](int t) { swept.insert(t); }); int drivers = 0;
      inList(lists[0][s][2 + back], [&](int v) {
        const int q = v & 32767, d = v >> 15 & 3, i = v >> 20, m = v >> 17 & 7; pushes++; drivers |= 1 << i; CHECK(!swept.count(q)); setGate(g, s); CHECK(lies(i, pose[i]).count({(q + stepTo(d)) % S - 40, (q + stepTo(d)) / S - 40}));
        if (pushes % 17) return;
        wipe(ran); CHECK(shove(i, m, true)); for (int j = 0; j < 3; j++) CHECK(pose[j] % ANGLES == g.angle[then][j]);
        int all = 0; each([&](int x, int y) { all += ran[y][x]; CHECK(!ran[y][x] || swept.count(y * S + x)); }); CHECK(all == (int)swept.size());
      });
      CHECK(drivers == 7);
    }
    CHECK(pushes > 100); copy(pose, was);
  }
  // No room for the lists or the tables: no plan, and all is as before.
  const std::vector<std::string> lane{"##############################", "############        ##########", "############        ##########", "############        ##########", "############        ##########", "############        ##########",
    "#                     0      #", "#  AAAA               0  BBB #", "#  AAAA               0  BBB #", "#  AAAA               0  BBB #", "#  AAAA               0      #", "#                     0      #", "##############################"};
  int plans = 0;
  for (int most = 0; most <= 224; most += 32) {
    fresh(lane); goal[0] = pose[0] + 12 * ANGLES; goal[1] = pose[1] - 14 * ANGLES; grownMost = most; ends = 1; endPose[0] = goal[0]; copy(was, pose); budget = 60;
    CHECK(gatesFor(0, tile(9, 8), ~0)); setLoose(0, ~2, crowd); exhausted = true;
    const int n = seek(pose[0], tile(9, 8), [&](const Step &) { return false; }); grownMost = 224; plans += nodes > 60;
    CHECK(n < 0 && !exhausted && hand == 0 && !memcmp(&body, &part[0], sizeof body) && !memcmp(was, pose, sizeof was));
  }
  CHECK(plans > 0);
  // A gate may turn into what nobody has seen, there and back, but never off the grid.
  {
    fresh(across); for (int y = 1; y < 4; y++) for (int x = 1; x < 15; x++) grid[40 + y][40 + x] = 0;
    CHECK(findPieces(0)); began[0] = pose[0]; for (int k = 0; k < 4; k++) CHECK(shove(0, endOf(0) ? TURN : BACK));
    int hidden = 0; for (int k = 0; k < 4; k++) tilesOf(0, pose[0] - k, [&](int t) { if (!(on(grid, t) & 3)) { on(grid, t) = CRATE | NOW; hidden++; } }); CHECK(hidden);  // as if it had been there before
    const int on_ = (pose[0] % ANGLES + 22) % ANGLES; CHECK(turnGate(tile(3, 8), 1, [&](const Step &s) { return gate[0].angle[s.state][0] == on_; }) == 2);  // the tiles under it are no wall
  }
  for (int turned_ : {0, 1}) {                      // a bar one tile inside the edge of the grid, all around it unknown
    wipe(grid); me = State{}; me.family = PIANO; for (int k = 0; k < 6; k++) on(grid, turned_ ? (70 + k) * S + EDGE : EDGE * S + 70 + k) = FLOOR | CRATE | PIN;
    grownPages = addedSize = 0; added = nullptr; bans = 0; budget = 1000; CHECK(findPieces(0) && pieces == 1 && !frees); gates = crowd = 0;
    if (addGate(0)) { for (int s = 0; s < gate[0].n; s++) { setGate(gate[0], s); tilesOf(0, pose[0], [&](int t) { CHECK(inside(t % S, t / S)); }); } pose[0] = began[0]; heap = added; heapSize = addedSize; heapUsed = 0; listGates(); CHECK(heapUsed <= heapSize); }
  }
  // A mask that is too large has no places to push from.
  { fresh(across); part[0].w = part[0].h = MOST_WIDE; memset(part[0].bits, 255, sizeof body.bits); setLoose(0); reach(43, 48, notSolid); CHECK(takePlaces(pose[0], TURN, false) == NONE_BEST && takePlaces(pose[0], TURN, true, true) == NONE_BEST); }

  // Only a gate in sight, and it shuts them in: they open it, whatever is behind. With nothing to do no idea divides by the number of free pieces.
  {
    std::vector<std::string> rows{"##############################", "#         #                  #", "#         #                  #", "#         #                  #", "#         0                  #", "#         0                  #", "#         0                  #", "#         0                  #", "#         0                  #", "#         #                  #", "#         #                  #", "##############################"};
    fresh(rows); for (int y = 0; y < 12; y++) for (int x = 13; x < 30; x++) grid[40 + y][40 + x] = 0;
    CHECK(findPieces(0) && pieces == 1 && !frees && !findSlots()); for (int i = 0; i < 4; i++) from[i] = tile(3 + i, 6); me.size = 60;
    CHECK(planHaul() && me.legs > 0 && who == 0 && moveOf(0) >= TURN && moveOf(0) < LOOK);
    for (int l = 0; l < me.legs; l++) for (int k = 0; k < soko.len[l]; k++) CHECK(shove(0, moveOf(l)));
    setDown(0); reach(43, 46, notSolid); CHECK(frontier());
    fresh(rows); for (int i = 0; i < 4; i++) from[i] = tile(3 + i, 6); me.size = 60; me.x = 43; me.y = 46; CHECK(!planHaul() && !isPiece());  // all is known, and there is nothing to bring home
    nears = 0; CHECK(!beginHaul());
    CHECK(openUp(tile(3, 6)) == -1);
  }
  // Two gates, one behind the other, and no free piece: neither lets them see more alone, so the first one opens first, and that is number 0.
  {
    std::vector<std::string> rows(11, "#" + std::string(34, ' ') + "#"); rows.front() = rows.back() = std::string(36, '#');
    for (int y = 1; y < 10; y++) for (int x : {10, 21}) rows[y][x] = y > 2 && y < 8 ? x == 10 ? '0' : '1' : '#';
    fresh(rows); for (int y = 0; y < 11; y++) for (int x = 24; x < 36; x++) grid[40 + y][40 + x] = 0;
    CHECK(findPieces(0) && pieces == 2 && !frees); copy(was, pose); const int n = openUp(tile(3, 5)); CHECK(n > 0 && !memcmp(was, pose, sizeof was));
    for (int k = 0; k < n; k++) { CHECK(chain[k] >> 3 == 0); CHECK(shove(0, chain[k] & 7)); }
    setLoose(0, 2); layPiece(pose[0], true); walkFrom(tile(3, 5)); CHECK(on(seen, tile(15, 5)) && !on(seen, tile(23, 5)));
  }
  // A chain that runs into a wall is not one, and what does not work moves nothing.
  fresh(lane); chain[0] = 1; chain[1] = 3; copy(was, pose); CHECK(goThrough(2, ~0) && !memcmp(was, pose, sizeof was)); for (int i = 0; i < 9; i++) chain[i] = 3; CHECK(!goThrough(9, ~0)); copy(pose, was);

  // One who is lost joins the others when they ask for a reset, whether there has been a plan or not.
  for (int family : {(int)PIANO, (int)SOLIDS}) for (bool trail : {false, true}) for (int epoch : {0, 2}) {
    me = State{}; me.family = family; me.phase = LOST; me.why = CONFLICT; me.T = 2 * WINDOW - 1; me.trail = trail; me.epoch = epoch; me.roster = 7; CHECK(joinsWindow() == (family == PIANO));
    me.roster = 15; CHECK(joinsWindow()); me.T -= 9; CHECK(!joinsWindow());
  }
  me = State{}; opened = false;
  printf("piano: the reviewed cases of pinned pieces, %d places that something swings in behind\n", arrivals);
}
// Small pieces that only others can push, bars that begin askew, and a fifth ant.
static void pushed() {
  auto fresh = [](const std::vector<std::string> &rows) { draw(rows); grownPages = addedSize = trapsSet = lodge = bans = 0; added = nullptr; budget = 1 << 20; me.box = knownBox(); return findPieces(me.epoch); };
  auto tile = [](int x, int y) { return (40 + y) * S + 40 + x; };
  // A bar at 45 degrees hangs where a wall is on both sides of it, whichever way it slants. Half a turn further it covers the same tiles: me.wrong says which it is.
  for (int how : {0, 1}) {
    std::vector<std::string> rows(17, "#" + std::string(19, ' ') + "#"); rows.front() = rows.back() = std::string(21, '#'); for (auto &r : rows) r[10] = '#';
    for (int k = -3; k <= 3; k++) rows[8 + k][how ? 10 - k : 10 + k] = '0';
    std::set<int> angles;
    for (int wrong : {0, (int)LEFTIES}) {
      draw(rows); me.wrong = wrong; CHECK(findPieces(0) && pieces == 1 && !frees && pose[0] / ANGLES == tile(10, 8) && lies(0, pose[0]) == at(rows, '0'));
      angles.insert(pose[0] % ANGLES); CHECK(pose[0] % ANGLES == ((how ? 21 : 3) + (wrong ? 12 : 0)) % ANGLES); const Patch before = lies(0, pose[0]); CHECK((shove(0, TURN) || shove(0, BACK)) && lies(0, pose[0]) != before);
    }
    CHECK(angles.size() == 2);
    rows[7][10] = rows[9][10] = ' '; draw(rows); CHECK(!findPieces(0));  // it hangs nowhere
  }
  // Pieces that touch are cut as the goals show it, and those that are alike have one kind. If no goal shows how, nothing is.
  {
    std::vector<std::string> rows{"####################################", "#                                  #", "#                                  #", "#  AAAAA                           #", "#  AAAAA                        0  #", "#  AAAAA  BBB     ...           0  #", "#  AAAAA  BBB     ...           0  #", "#  AAAAA  BBB     ...           0  #", "#         CCC ...               0  #", "#         CCC ...       .....   0  #", "#         CCC ...       .....      #", "#                       .....      #", "#                       .....      #", "#                       .....      #", "#                                  #", "#                                  #", "#                                  #", "#                                  #", "#                                  #", "#                                  #", "#                                  #", "#                                  #", "####################################"};
    CHECK(fresh(rows) && pieces == 4 && frees == 3); for (int i : {0, 1, 2}) CHECK(lies(i, pose[i]) == at(rows, 'A' + i));
    CHECK(!passive(0) && passive(1) && passive(2) && !passive(3) && kindOf[1] == 1 && kindOf[2] == 1 && kindOf[0] == 0 && findSlots());
    CHECK(goal[1] < goal[2] && goal[1] % ANGLES == pose[1] % ANGLES);           // one way to give the goals to them, and not two
    const unsigned key = edgeOf(0, 0, 0); std::swap(pose[1], pose[2]); CHECK(edgeOf(0, 0, 0) == key); std::swap(pose[1], pose[2]); pose[1]++; CHECK(edgeOf(0, 0, 0) != key); pose[1]--;
    // The plan: only what the ants can push is pushed, each push works, nobody stands where something goes, and in the end all are home.
    int was[MOST_PIECES], crew = tile(2, 14), all = 0; copy(was, pose);
    for (int stage = 0; stage < 9; stage++) {
      budget = 1 << 20; const int n = nextMoves(crew); CHECK(n >= 0 && !memcmp(pose, was, sizeof was)); if (!n) break;
      for (int k = 0; k < n; k++, all++) {
        const int c = chain[k] >> 3, m = chain[k] & 7; CHECK(!passive(c));
        setDown(c); walkFrom(crew); CHECK(takePlaces(pose[c], m, false, true) != NONE_BEST);
        for (int i : upTo{m < TURN ? 4 : 2}) CHECK(on(seen, to[i]) && !on(solid, to[i]));
        crew = to[0] + stepTo(m); CHECK(shove(c, m));
      }
      crew = wayCrew; copy(was, pose);
    }
    CHECK(all > 5); for (int i : {0, 1, 2}) CHECK(covered(i));
    for (const Body &b : part) CHECK(!b.listed);
    for (auto &r : rows) for (int x = 14; x < 21; x++) if (r[x] == '.') r[x] = ' ';
    CHECK(!fresh(rows) || !findSlots());
  }
  // The lists of tiles say what the shapes say.
  { CHECK(fresh({"####################", "#                  #", "#  AAAAA      ...  #", "#  AAAAA   0  ...  #", "#  AAAAA   0  ...  #", "#  AAAAA   0       #", "#  AAAAA   0  BBB  #", "#          0  BBB  #", "#     .....0  BBB  #", "#     .....        #", "#     .....        #", "#     .....        #", "#     .....        #", "####################"}));
    std::vector<Patch> plain; for (int i : upTo{pieces}) for (int a : upTo{ANGLES}) plain.push_back(lies(i, pose[i] / ANGLES * ANGLES + a));
    CHECK(findSlots() && survey()); for (int i : upTo{pieces}) for (int a : upTo{ANGLES}) CHECK(part[i].listed && lies(i, pose[i] / ANGLES * ANGLES + a) == plain[i * ANGLES + a]);
    for (int j : upTo{frees}) if (passive(j)) CHECK(fieldAt(j, goal[j]) == 0 && fieldAt(j, pose[j]) > 0);
    unlist(); }

  // As many as there may be: every pose has its place in a key, the search ends well, and so it does without memory. A patch of goals that is no piece is no template.
  {
    std::vector<std::string> rows(48, "#" + std::string(56, ' ') + "#"); rows.front() = rows.back() = std::string(58, '#');
    auto fill = [&](int x, int y, int w, int h, char c) { for (int v = 0; v < h; v++) for (int u = 0; u < w; u++) rows[y + v][x + u] = c; };
    fill(3, 3, 5, 5, 'A'); fill(3, 40, 5, 5, '.');
    for (int i = 0; i < 7; i++) { fill(11 + 6 * i, 3, 3, 3, 'B' + i); fill(11 + 6 * i, 40, 3, 3, '.'); fill(8 + 6 * i, 20, 1, 6, '0' + i); }
    CHECK(fresh(rows) && frees == 8 && pieces == 15 && findSlots()); int was[MOST_PIECES]; copy(was, pose);
    auto start = [&] { dive = 6; budget = 8 * 60; CHECK(survey()); seekGroup(tile(3, 30), 1, 3); CHECK(nodes > 0); const Joint n = *(Joint *)(heap + surveyed + 4 * (QUEUES + TABLE + S * S)); unlist(); return n; };
    for (int i : upTo{pieces}) {                  // another pose of any of them is another key
      const Joint first = start(); if (i < frees) pose[i] += ANGLES; else pose[i]++;
      CHECK(memcmp(first.key, start().key, sizeof first.key)); copy(pose, was);
    }
    for (int most : {0, 4, 40, 224}) { fresh(rows); findSlots(); grownMost = most; budget = 400; const int n = pushHome(tile(3, 30)); CHECK(n < 0 || most == 224); for (const Body &b : part) CHECK(!b.listed); CHECK(!memcmp(pose, was, sizeof was)); } grownMost = 224;
    fill(14, 8, 32, 32, ' '); fill(12, 7, 32, 32, '.'); for (int i = 0; i < 7; i++) fill(8 + 6 * i, 20, 1, 6, '.'); fresh(rows); CHECK(!moulds || mouldSize[0] < MOST_AREA / 2);
  }

  // Five ants: a room of its own behind a wall one tile thick. The one in the smaller room stays, whatever its number is, and the others count from 0 to 3.
  {
    std::vector<std::string> rows{"####################################", "#                                  #", "#                                  #", "#  AAAAA                         0 #", "#  AAAAA                         0 #", "#  AAAAA                         0 #", "#  AAAAA                         0 #", "#  AAAAA                         0 #", "#                                  #", "#           BBB     ...   .....    #", "#           BBB     ...   .....    #", "#           BBB     ...   .....    #", "#                         .....    #", "#                         .....    #", "#                                  #", "#                                  #", "#                                  #", "#                                  #", "#                                  #", "#                                  #", "#######                            #", "#     #                            #", "#     #                            #", "####################################"};
    for (int inside_ = 0; inside_ < 5; inside_++) for (int mine = 0; mine < 5; mine++) if (mine != inside_) {
      draw(rows); grownPages = addedSize = trapsSet = lodge = bans = 0; added = nullptr; me.id = mine; me.roster = FIVE; me.phase = SOKO; me.box = knownBox(); me.size = 200; me.T = 500; soko = Soko{};
      CHECK(bridge() && lodge == tile(1, 21) && window == tile(1, 19));
      const int places_[5] = {tile(8, 16), tile(9, 16), tile(8, 17), tile(9, 17), tile(10, 17)};
      nears = 0; for (int i = 0; i < 5; i++) { const int p = i == inside_ ? tile(1, 21) : places_[i]; if (i == mine) { me.x = p % S; me.y = p / S; } }
      for (int i = 0; i < 5; i++) if (i != mine) { const int p = i == inside_ ? tile(1, 21) : places_[i]; Neighbour &n = near[nears]; n = Neighbour{}; n.s.id = i; n.u = p % S - me.x; n.v = p / S - me.y; n.s.family = PIANO; n.s.sync = i == inside_ ? 7 : 0; nearSoko[nears++] = Soko{}; }
      CHECK(beginHaul() && me.slot == mine - (mine > inside_) && on(grid, lodge) == WALL);
      CHECK(me.slot ? soko.job == MEET && soko.crates : soko.job == PUSHING);  // the first one plans, and the others copy that
      if (!me.slot) CHECK(moveOf(me.legs - 1) == LOOK && soko.len[me.legs - 1] == SHOWN || me.legs > 2);
      for (int i : upTo{nears}) CHECK(lodger(i) == (near[i].s.id == inside_));
    }
    // One too few, or a sixth: nothing begins.
    nears = 2; CHECK(!beginHaul()); me.roster = 63; lodge = 0; CHECK(me.roster > FIVE);
    // It is done in the turn in which it sees that they are, and otherwise asks for a reset in every window.
    me = State{}; me.family = PIANO; me.phase = SOKO; me.sync = 7; me.trail = 1; me.roster = FIVE; soko = Soko{}; soko.job = REST; opened = false; nears = 1; near[0] = Neighbour{}; nearSoko[0] = Soko{};
    nearSoko[0].job = SOLVED; CHECK(warehouse() == done()); nearSoko[0].job = PUSHING; CHECK(!(warehouse() == done()));
    me.T = 2 * WINDOW - 1; CHECK(joinsWindow()); nears = 0;

    // Far lodge (>32 steps): SHOWN walks past 32 steps to signal the fifth ant; near lodge (<=32) is unchanged.
    auto farHall = [&] {
      std::vector<std::string> h(24, "#" + std::string(58, ' ') + "#");
      h.front() = h.back() = std::string(60, '#');
      for (int y = 1; y <= 5; y++) h[y][5] = '#';
      for (int x = 1; x <= 5; x++) h[5][x] = '#';
      return h;
    };
    auto fillH = [](std::vector<std::string> &h, int x, int y, int w, int he, char c) {
      for (int v = 0; v < he; v++) for (int u = 0; u < w; u++) h[y + v][x + u] = c;
    };
    for (bool far : {true, false}) {
      auto h = farHall(); fillH(h, far ? 50 : 12, far ? 16 : 4, 5, 5, 'a');
      draw(h); grownPages = addedSize = trapsSet = lodge = bans = 0; added = nullptr;
      me.roster = FIVE; me.box = knownBox(); me.size = 60; soko = Soko{};
      CHECK(findPieces(0) && lodge == tile(4, 1));
      for (int i : upTo{4}) from[i] = far ? tile(49, 16 + i) : tile(11, 4 + i);
      CHECK(planHaul() && me.legs > 0);
      bool reached = false;
      for (int l = 0; l < me.legs; l++) {
        me.leg = l; CHECK(setOff(100));
        if (l + 1 == me.legs) {
          CHECK(moveOf(l) == LOOK && soko.len[l] == SHOWN && (dance.length > 32) == far);
          for (int q : to) reached |= by(q % S, q / S, lodge % S, lodge / S, 2);
        }
        copy(from, to);
      }
      CHECK(reached);
    }
    // Multi-piece with five ants: ordinary looks precede SHOWN (and keep weight 32), only SHOWN walks far to lodge.
    {
      auto h = farHall();
      fillH(h, 40, 3, 2, 2, 'a'); fillH(h, 52, 3, 2, 2, 'b'); fillH(h, 46, 11, 2, 2, 'c');
      fillH(h, 40, 19, 2, 2, 'd'); fillH(h, 52, 19, 2, 2, 'e');
      draw(h); grownPages = addedSize = trapsSet = lodge = bans = 0; added = nullptr;
      me.roster = FIVE; me.box = knownBox(); me.size = 60; soko = Soko{};
      CHECK(findPieces(0) && pieces == 5 && frees == 5 && findSlots() && lodge == tile(4, 1));
      for (int i : upTo{4}) from[i] = tile(49, 16 + i);
      CHECK(planHaul() && me.legs >= 3);
      int told = 0; bool reached = false;
      for (int l = 0; l < me.legs; l++) {
        CHECK(moveOf(l) == LOOK); me.leg = l; CHECK(setOff(100));
        if (l + 1 < me.legs) {
          CHECK(soko.len[l] < SHOWN && doubt);
          for (int i : upTo{frees}) if (!untold(i)) told |= 1 << i;
        } else {
          CHECK(soko.len[l] == SHOWN && !doubt && dance.length > 32);
          for (int q : to) reached |= by(q % S, q / S, lodge % S, lodge / S, 2);
        }
        copy(from, to);
      }
      CHECK(told == 31 && reached);
      // Direct weight-32 check for ordinary LOOK (doubt > 0) vs SHOWN (doubt == 0) across a long baffle (>200 steps).
      auto maze = farHall();
      for (int x : {16, 22, 28, 34, 40, 46}) for (int y = 1; y < 21; y++) maze[y][x] = '#';
      for (int x : {19, 25, 31, 37, 43}) for (int y = 3; y < 23; y++) maze[y][x] = '#';
      for (int y = 15; y <= 18; y++) maze[y][7] = '#';
      for (int x = 7; x <= 10; x++) maze[15][x] = maze[18][x] = '#';
      fillH(maze, 52, 16, 2, 2, 'a'); fillH(maze, 8, 16, 2, 2, 'b');
      draw(maze); grownPages = addedSize = trapsSet = lodge = bans = 0; added = nullptr;
      me.roster = FIVE; me.box = knownBox(); me.size = 60; soko = Soko{};
      CHECK(findPieces(0) && pieces == 2 && frees == 2 && lodge == tile(4, 1));
      for (int i : upTo{4}) from[i] = tile(50, 16 + i);
      setDown(0); walkFrom(from[0]); for (int q : from) on(dist, q) = 0;
      CHECK(on(dist, tile(6, 3)) > 200 && on(dist, tile(10, 16)) > 200 && pose[0] / ANGLES % S < 60);
      doubt = 1; CHECK(takePlaces(pose[0], LOOK, true, true) == 0);
      bool stayed = true; for (int q : to) stayed &= std::count(from, from + 4, q) > 0;
      CHECK(stayed);  // weight 32 * <=6 tiles cannot beat >200 distance
      doubt = 0; CHECK(takePlaces(pose[0], LOOK, true, true) == 0);
      bool signals = false; for (int q : to) signals |= by(q % S, q / S, lodge % S, lodge / S, 2);
      CHECK(signals);
    }
    // Packing crew whose 5-bit roster reads FIVE (31) must never schedule SHOWN.
    {
      auto h = farHall(); fillH(h, 50, 16, 4, 4, 'a');
      draw(h); grownPages = addedSize = trapsSet = lodge = bans = 0; added = nullptr;
      me.frame = 64; me.roster = FIVE; me.box = knownBox(); me.size = 60; soko = Soko{}; soko.moved = 0x8080;
      CHECK(bridge() && lodge == tile(4, 1) && loadPack(0));
      for (int i : upTo{4}) from[i] = tile(49, 16 + i);
      CHECK(planHaul() && me.legs == 1 && moveOf(0) == LOOK && soko.len[0] == 1);
    }
  }
  lodge = 0; me = State{}; soko = Soko{}; opened = false;
  printf("piano: pieces that others push, bars askew, and a fifth ant\n");
}
// A fresh call to step(), with the same memory boundary as games().
static void freshTurn(int id) {
  current = id; grownPages = addedSize = forms = lodge = 0; added = nullptr;
  me = State{}; soko = Soko{}; ex = Extra{}; opened = changed = moved = false;
  baseX = baseY = nears = 0; wipe(grid);
  for (auto &t : tiles) t = FakeTile{};
  tiles[12].object = 4; tiles[12].ant = id;
}
static void packingReset() {
  // The depot is away from everyone's start. Post a short inspection trip,
  // let all four finish it, then expire the host at the next vote.
  constexpr int depotAt = MID + 12, vote = 24 * WINDOW - 1;
  freshTurn(0);
  draw({"   ", "   ", "   "});
  me.x = me.y = 41; baseX = baseY = depotAt - 41;
  me.sx = me.sy = MID - baseX; me.phase = DEPOT; me.T = vote - 4;
  ex.role = HOST; ex.ready = ex.site = 1; ex.px = ex.py = depotAt;
  ex.step = 2; ex.order = POST; ex.crew = INSPECT;
  for (int k : upTo{4}) ex.outId[k] = k + 1;
  CHECK(keepMap()); finish(wait());
  auto seeHost = [](int dx, int dy) {
    FakeTile &t = tiles[12 - dx - 5 * dy]; t.object = 4; t.ant = 0;
  };
  for (int k : upTo{4}) {
    const int id = k + 1;
    freshTurn(id);
    me.id = id; me.phase = DEPOT; me.family = PIANO; me.T = vote - 4; me.roster = 63;
    me.x = depotAt + DX[k]; me.y = depotAt + DY[k];
    me.sx = MID + 2 * DX[k]; me.sy = MID + 2 * DY[k];
    ex.role = FREE; ex.site = 1; ex.px = ex.py = depotAt;
    finish(wait());
    freshTurn(id); seeHost(DX[k], DY[k]); step();
    CHECK(isPackCrew() && me.sx == depotAt && me.sy == depotAt && me.wrong == INSPECTION);
    freshTurn(id); step(); CHECK(soko.job == SOLVED);
    freshTurn(id); step(); CHECK(me.phase == DEPOT && me.trail && !me.why && ex.px == depotAt);
  }
  // Bring the host clock up to the return. All five must actually request
  // reset before the engine moves them to their unpainted starting squares.
  freshTurn(0);
  me.T = vote - 1; me.family = PIANO; me.phase = DEPOT; me.roster = 63;
  me.x = me.y = depotAt; me.sx = me.sy = MID; ex.role = HOST;
  finish(wait());
  for (int i : upTo{5}) { freshTurn(i); CHECK(step() == paint(VOTE)); }
  for (int i : upTo{5}) { freshTurn(i); tiles[12].paint = VOTE; CHECK(step() == reset()); }
  for (int i : upTo{5}) {
    freshTurn(i); CHECK(step() == reset());
    CHECK(me.epoch == 1 && me.frame == i && me.x == MID && me.y == MID);
  }
  // Seen from the host's frame, the four starts must be distinct again.
  for (int k : upTo{4}) {
    freshTurn(k + 1); seeHost(2 * DX[k], 2 * DY[k]); step();
    CHECK(!me.frame && me.x == MID + 2 * DX[k] && me.y == MID + 2 * DY[k]);
    CHECK(me.sx == me.x && me.sy == me.y);
  }
}
static void packingMeet() {
  // Same physical possibilities, expressed with two different first pivots.
  for (int mine : {0, 1}) for (int job : {MEET, REST}) {
    for (int i : {1 - mine, mine}) {
      freshTurn(i);
      draw({"              ", "  AA      ..  ", "  AA      ..  ", "              ", "              "});
      me.id = i; me.x = 48 + i; me.y = 43; me.T = me.last = 500;
      me.roster = 63; me.phase = SOKO; me.frame = 64; me.wrong = i ? 0x666666 : 0xcccccc;
      soko.first = i; soko.moved = 0x8080; soko.job = i == mine ? MEET : job;
      CHECK(keepMap()); finish(wait());
    }
    freshTurn(mine);
    auto &other = tiles[mine ? 11 : 13]; other.ant = 1 - mine; other.object = 4;
    step();
    CHECK(nears == 1 && soko.first == 0 && soko.job == job);
    CHECK(me.wrong == 0xcccccc && pivots() == 3);
  }
  // The saved rectangle fits exactly. Its union with the 5x5 view is one tile too wide.
  freshTurn(1);
  me.id = 1; me.phase = SOKO; me.family = PIANO; me.frame = 64; me.T = 24 * WINDOW - 4;
  me.x = EDGE + 1; me.y = S / 2; me.sx = S / 2; me.sy = me.y;
  baseX = baseY = 400;
  for (int x = EDGE; x < S - EDGE; x++) grid[me.y][x] = FLOOR;
  CHECK(keepMap() && me.box.w == SPAN && surroundings().w == SPAN + 1);
  finish(wait());
  freshTurn(1); step(); CHECK(soko.job == REST && me.why == NO_ROUTE);
  freshTurn(1); step(); CHECK(me.phase == DEPOT && !me.trail && !isPackCrew());
  freshTurn(1); CHECK(step() == paint(VOTE));
  freshTurn(1); tiles[12].paint = VOTE; CHECK(step() == reset());
}
static void packingInspect() {
  // Two nearby inspecting crew ants that accept POST one turn apart and finish
  // immediately keep the posted map hash. They must not ping-pong between MEET
  // and SOLVED or block the next reset window.
  constexpr int depotAt = MID + 12, vote = 24 * WINDOW - 1, t0 = vote - 7;
  const int pos[3][2] = {{depotAt, depotAt}, {depotAt + 1, depotAt}, {depotAt, depotAt + 1}};
  freshTurn(0);
  draw({"   ", "   ", "   "});
  me.x = me.y = 41; baseX = baseY = depotAt - 41;
  me.sx = me.sy = MID - baseX; me.phase = DEPOT; me.T = t0; me.roster = 63;
  ex.role = HOST; ex.ready = ex.site = 1; ex.px = ex.py = depotAt;
  ex.step = 2; ex.order = POST; ex.crew = INSPECT; ex.since = t0;
  for (int k : upTo{4}) ex.outId[k] = k + 1;
  CHECK(keepMap()); finish(wait());

  // Ant 1 takes POST on turn t0 + 1; ant 2 enters DEPOT ready to take POST on t0 + 2.
  freshTurn(1);
  me.id = 1; me.phase = DEPOT; me.family = PIANO; me.T = t0; me.roster = 63; me.noticed = 1;
  me.x = pos[1][0]; me.y = pos[1][1]; me.sx = MID + 2; me.sy = MID;
  ex.role = FREE; ex.site = 1; ex.px = ex.py = depotAt;
  finish(wait());
  freshTurn(1);
  tiles[12 - 1].object = 4; tiles[12 - 1].ant = 0;
  step();
  CHECK(isPackCrew() && soko.job == MEET && me.wrong == INSPECTION && me.last == t0 + 1);

  freshTurn(0); step(); CHECK(me.T == t0 + 1 && ex.order == POST && !ex.gone);

  freshTurn(2);
  me.id = 2; me.phase = DEPOT; me.family = PIANO; me.T = t0 + 1; me.roster = 63; me.noticed = 1;
  me.sync = 2;  // already past the 2-turn stranger pause when seeing a crewmate
  me.x = pos[2][0]; me.y = pos[2][1]; me.sx = MID; me.sy = MID + 2;
  ex.role = FREE; ex.site = 1; ex.px = ex.py = depotAt;
  finish(wait());

  struct Turn { Action act; State s; Soko k; };
  auto stepAll = [&](int paintAt = -1) {
    std::map<std::string, int> old[3], next[3];
    for (int i : upTo{3}) old[i] = memories[i];
    std::array<Turn, 3> out{};
    for (int i : upTo{3}) {
      for (int j : upTo{3}) memories[j] = old[j];
      freshTurn(i);
      tiles[12].paint = paintAt;
      for (int j : upTo{3}) if (j != i) {
        FakeTile &f = tiles[12 + 5 * (pos[j][1] - pos[i][1]) + (pos[j][0] - pos[i][0])];
        f.object = 4; f.ant = j;
      }
      out[i].act = step(); out[i].s = me; out[i].k = soko;
      next[i] = memories[i];
    }
    for (int j : upTo{3}) memories[j] = next[j];
    return out;
  };

  // t0 + 2: ant 1 finishes inspect() -> SOLVED; ant 2 takes POST -> MEET with the same hash.
  auto r = stepAll();
  CHECK(r[1].s.phase == SOKO && r[1].k.job == SOLVED && r[1].s.wrong == INSPECTION);
  CHECK(r[2].s.phase == SOKO && r[2].k.job == MEET && r[2].s.wrong == INSPECTION);
  CHECK(r[1].s.hash == r[2].s.hash);

  // t0 + 3: ant 1 sees ant 2 in MEET with the same hash; it must return to DEPOT, not MEET.
  r = stepAll();
  CHECK(r[1].s.phase == DEPOT && r[1].s.trail && !r[1].s.why);
  CHECK(r[2].s.phase == SOKO && r[2].k.job == SOLVED);

  // t0 + 4: ant 2 also returns to DEPOT; neither bounces back to MEET/SOLVED.
  r = stepAll();
  CHECK(r[1].s.phase == DEPOT && r[1].s.trail && !r[1].s.why);
  CHECK(r[2].s.phase == DEPOT && r[2].s.trail && !r[2].s.why);

  // t0 + 5, t0 + 6: both stay in DEPOT cleanly until the vote window.
  for (int t = 0; t < 2; t++) {
    r = stepAll();
    CHECK(r[1].s.phase == DEPOT && !r[1].s.why && r[2].s.phase == DEPOT && !r[2].s.why);
  }
  // t0 + 7 (vote) and t0 + 8 (vote + 1): all three participate in joint reset.
  r = stepAll();
  for (int i : upTo{3}) CHECK(r[i].act == paint(VOTE));
  r = stepAll(VOTE);
  for (int i : upTo{3}) CHECK(r[i].act == reset());

  // Two-turn stagger (me.T == me.last + 2) away from the depot: a SOLVED inspector
  // seeing a MEET teammate with the same hash keeps walking back toward DEPOT.
  for (int i : {2, 1}) {
    freshTurn(i);
    draw({"       ", "       ", "       "});
    me.id = i; me.x = i == 1 ? 44 : 46; me.y = 41; me.sx = 40; me.sy = 41;
    me.T = 51; me.last = i == 1 ? 50 : 51;
    me.roster = 63; me.phase = SOKO; me.frame = 64; me.wrong = INSPECTION;
    soko.first = i - 1; soko.moved = 0x8080; soko.job = i == 1 ? SOLVED : MEET;
    CHECK(keepMap()); finish(wait());
  }
  freshTurn(1);
  tiles[14].object = 4; tiles[14].ant = 2;
  const Action back = step();
  CHECK(back == move('W') && me.phase == SOKO && soko.job == SOLVED && !me.why);
}
static void collateral() {
  // An eastward push slides the delivered square too. The moving piece
  // immediately covers every tile vacated by its neighbour, out of view.
  const std::vector<std::vector<std::string>> shapes_(2, std::vector<std::string>(4, "####"));
  const std::vector<Pose> start{{46, 45, 0}, {50, 45, 0}};
  Patch swept;
  auto end = contact(shapes_, {false, false}, start, 0, {1, 0, 0}, [](int, int) { return false; }, swept);
  CHECK(end.size() == 2 && end[0].x == 47 && end[1].x == 51);
  freshTurn(1);
  draw(std::vector<std::string>(10, std::string(21, ' ')));
  me.x = 43; me.y = 44; me.sx = 42; me.sy = 44;
  me.id = 1; me.T = 100; me.phase = SOKO; me.frame = 64; me.wrong = 0xfffffe;
  soko.moved = 0x8080;
  const Patch mover = covered(shapes_[0], start[0]), home = covered(shapes_[1], start[1]);
  const Patch after = covered(shapes_[0], end[0]), displaced = covered(shapes_[1], end[1]);
  for (auto [x,y] : mover) {
    grid[y][x] |= CRATE; grid[y][x+11] |= GOAL;
    if (inView(x,y)) tiles[12 + (y-me.y)*5 + x-me.x].object = 6;
  }
  for (auto [x,y] : home) {
    CHECK(!inView(x,y) && (after.count({x,y}) || displaced.count({x,y})));
    grid[y][x] = WALL;
  }
  tiles[12].paint = 1;
  look(); opened = true;
  CHECK(keepMap() && loadPack(0));
  me.slot = 1; me.cx = start[0].x; me.cy = start[0].y; me.legs = 1; me.last = me.T - 1;
  soko.job = PUSHING; soko.stand[0] = 1; soko.len[0] = 1;
  for (int j : upTo{4}) soko.place[4+j] = HALF + (43+j-me.cy)*S + me.x-me.cx;
  noted(wait());
  CHECK(haul() == move('E') && me.act == PUSH && (soko.contact & 1));
  // Finish the push and carry its evidence back through memory. No missing wall is visible.
  soko.moved++; soko.job = SOLVED;
  finish(wait()); freshTurn(1); step();
  CHECK(me.x == 44 && me.phase == DEPOT && me.trail && (me.noticed & 2) && !me.why);
  State delivery = me;
  freshTurn(0);
  me.family = PIANO; me.phase = DEPOT; me.T = me.last = 24 * WINDOW - 1;
  ex.role = HOST; ex.ready = 1; ex.step = 2; ex.order = MAIL; ex.crew = DELIVER; ex.gone = 15;
  setBit64(ex.outX, 1); nears = 4;
  for (int k : upTo{4}) {
    near[k] = Neighbour{}; near[k].s = delivery; near[k].s.id = ex.outId[k] = k + 1;
    if (k) near[k].s.noticed = 1;  // only the first ant witnessed contact
    nx[k] = Extra{}; nx[k].role = FREE;
  }
  CHECK(healthy() && pianoHost() == wait() && me.why == NO_ROUTE && joinsWindow());
  CHECK(!atHome(0) && ex.step != 3 && pianoHost() == wait());

  // Even without the push report, inspection sees the protruding edge.
  freshTurn(1); draw(std::vector<std::string>(10, std::string(21, ' ')));
  me.phase = SOKO; me.frame = 64; me.wrong = INSPECTION;
  me.x = 53; me.y = 45; me.T = 101; me.last = 100;
  for (auto [x,y] : home) grid[y][x] = 0;
  for (auto [x,y] : displaced) if (inView(x,y)) tiles[12 + (y-me.y)*5 + x-me.x].object = 6;
  look(); me.box = knownBox();
  CHECK(inspect() == wait() && soko.job == REST && me.why == NO_ROUTE);
  freshTurn(0); wipe(view);
}
static void packingChecks() {
  packingReset();
  packingMeet();
  packingInspect();
  collateral();

  // Measure the actual WALK record after a zero mask becomes nonzero.
  for (int n : {1, 2}) for (int bytes = 1; bytes <= MINI_BITS / 8; bytes++) {
    me = State{}; me.family = PIANO; me.frame = 64; me.phase = SOKO; me.act = WALK; me.box.w = 1; me.size = bytes;
    soko = Soko{}; soko.job = PUSHING; soko.crates = pieces = frees = n;
    int fit = haulRoom();
    me.wrong = 0xeeeeee;
    CHECK(haulRoom() == fit && fit > 0);
    BitCount c; fields(c, me); sokoExtra(c, me, soko);
    CHECK(c.n + bytes * 8 + moveBits(n) * fit <= CAPACITY);
    CHECK(c.n + bytes * 8 + moveBits(n) * (fit + 1) > CAPACITY);
    if (n == 1 && bytes == 158) CHECK(fit == 37);
  }

  draw({"############", "# AA    .. #", "# AA    .. #", "#          #", "############"});
  me.phase = SOKO; me.frame = 64; me.x = 46; me.y = 43;
  baseX = baseY = 0; opened = true; CHECK(keepMap());
  soko = Soko{}; soko.moved = 0x8080; soko.strikes = FED_UP;
  for (int mask : {0xfffff0, 0xffffde, 0xeeeeee}) {
    me.wrong = mask; tell();
    CHECK((me.wrong >> 25) == (mask == 0xeeeeee));
  }
  me.wrong = 0; soko.moved += 1 << 16; tell(); CHECK(me.why == NO_ROUTE);
  me.why = NONE; soko.moved = 0x8080; CHECK(loadPack(0));
  wipe(view); wipe(ground); who = 0;
  for (int x : upTo{5}) view[3][x] = Object::Wall;
  ground[3][2] = Tile::Target;
  view[3][2] = Object::BlockA; checkObstacles(); CHECK(!me.why);
  view[3][2] = Object::Empty; checkObstacles(); CHECK(me.why == NO_ROUTE);
  wipe(ground); me.why = NONE; me.wrong = 0xfffffe;
  soko.job = SOLVED; me.T = 10; me.sx = 41; me.sy = 43; opened = false;
  warehouse(); CHECK(me.why == NO_ROUTE && me.phase == SOKO);  // walking back past a missing obstacle
  me.sx = me.x; me.sy = me.y; me.why = NONE;
  checkObstacles(); CHECK(!me.why);  // the host also marks its movable keeper seats as walls
  unlay();
  wipe(view); opened = false;

  // A failed trip has come back at the deadline. The host must leave the crew free to vote.
  me = State{}; me.family = PIANO; me.phase = DEPOT; me.T = 24 * WINDOW - 1; me.last = me.T - PULSE;
  ex = Extra{}; ex.role = HOST; ex.ready = 1; ex.step = 2; ex.order = MAIL; ex.gone = 15; nears = 4;
  for (int i : upTo{4}) {
    near[i] = Neighbour{}; near[i].s.phase = DEPOT; near[i].s.id = ex.outId[i] = i + 1;
    nx[i] = Extra{}; nx[i].role = FREE;
  }
  all_[0][0] = WALL;  // collect() would clear this to start a new order.
  CHECK(joinsWindow() && pianoHost() == wait() && ex.order == MAIL && all_[0][0] == WALL);
  all_[0][0] = 0;
  me.last++; CHECK(!joinsWindow());

  // Post a two-piece shove with different known pivots. The crew draws the
  // helper first, so only its pivot and rotation belong on the order.
  draw({"###############", "# AA BB  .... #", "# AA BB  .... #", "#             #", "###############"});
  me.x = 47; me.y = 43; me.T = me.last = 100; me.phase = DEPOT;
  ex.order = NO_ORDER; ex.cell = 1; ex.at = 5; ex.tx = 1; ex.who = 0;
  setIdea(ex.tx, 5); setIdea(ex.who, 7);
  CHECK(pianoHost() == wait() && ex.order == POST && ex.crew == SHOVE);
  CHECK(ex.look == 7 && ex.packs == 1);
  // Even a full set of home bits only authorizes an inspection. A missing
  // return or a stale delivery report must not turn it into completion.
  draw({"###############", "# AA BB  .... #", "# AA BB  .... #", "#             #", "###############"});
  me.x = 47; me.y = 43; me.T = me.last = 200; me.phase = DEPOT;
  ex.at = 0; ex.order = NO_ORDER; ex.since = 100;
  setBit64(ex.outX, 0); setBit64(ex.outX, 1);
  CHECK(pianoHost() == wait() && ex.step == 2 && ex.order == POST && ex.crew == INSPECT);
  ex.order = MAIL; ex.gone = 15; me.T += 10;
  for (int k : upTo{4}) { near[k].s.trail = 1; near[k].s.wrong = INSPECTION; }
  nears = 3; CHECK(pianoHost() == wait() && ex.step == 2 && !me.why);
  nears = 4; near[1].s.wrong = 1 << 22;
  CHECK(pianoHost() == wait() && ex.step == 2 && me.why == NO_ROUTE);
  me.why = NONE; near[1].s.wrong = INSPECTION;
  CHECK(pianoHost() == wait() && ex.step == 3 && pianoHost() == done());
  reserved = 0; opened = false;
  nears = 0; me = State{}; ex = Extra{}; soko = Soko{};
  // Only the high four bits are available on the north side. The fourth
  // iteration of the low-bit loop must be able to subtract one from 0x80000000.
  PackBoard board{}; atHand = &board;
  board.u = 4; board.k = board.tw = board.p[0].w = 8;
  board.np = board.th = board.p[0].h = 1;
  const int margin = board.k + 1;
  for (int i : upTo{board.k}) {
    board.p[0].x[i] = i;
    if (i + 1 < board.k) board.unit[margin - 2][margin + i] = 255;
  }
  CHECK(slideOut(0) == (margin + 1) * PADDED + margin);
  atHand = nullptr;
  printf("piano: packing memory, reset, pivot frames, map boundary, collateral contact and inspection\n");
}

// What the planner took for granted, one by one.
static void general() {
  auto fresh = [](const std::vector<std::string> &rows, int idea = 0) {
    draw(rows); grownPages = addedSize = trapsSet = lodge = bans = who = fails = dive = 0; added = nullptr; haste = 1; doubt = ~0; soko = Soko{}; budget = 3 << 20; me.box = knownBox(); me.size = 60; return findPieces(idea);
  };
  auto tile = [](int x, int y) { return (40 + y) * S + 40 + x; };
  auto play = [&](int n) { for (int k = 0; k < n; k++) CHECK(shove(chain[k] >> 3, chain[k] & 7)); };
  auto room = [](int w, int h) { std::vector<std::string> r(h, "#" + std::string(w - 2, ' ') + "#"); r.front() = r.back() = std::string(w, '#'); return r; };
  auto fill = [](std::vector<std::string> &rows, int x, int y, int w, int h, char c) { for (int v = 0; v < h; v++) for (int u = 0; u < w; u++) rows[y + v][x + u] = c; };

  // No pinned piece: they pass each other all the same, whichever way comes first; and what goes into memory says for each leg which piece moves.
  auto lane = room(40, 13); fill(lane, 1, 1, 38, 5, '#'); fill(lane, 12, 1, 8, 5, ' '); fill(lane, 3, 7, 4, 4, 'A'); fill(lane, 31, 7, 5, 4, 'B');
  for (int epoch : {0, 1}) {
    CHECK(fresh(lane) && pieces == 2 && frees == 2); me.epoch = epoch; goal[0] = pose[0] + 28 * ANGLES; goal[1] = pose[1] - 26 * ANGLES;
    for (int plans = 0, crew = tile(9, 8); pose[0] != goal[0] || pose[1] != goal[1]; crew = wayCrew) { CHECK(plans++ < 6); budget = 3 << 20; const int n = nextMoves(crew); CHECK(n > 0); play(n); }
  }
  CHECK(moveBits(1) == 9 && moveBits(2) == 13);

  // The H fills the doorway. The crew starts on the far side and must take the upper passage.
  // Halfway through, the lintel and sill seal both recesses of the H for one push.
  { const std::vector<std::string> rows = {
      "########################",
      "#                      #",
      "#         ###          #",
      "#         ###          #",
      "#     A   A    .   .   #",
      "#     A   A    .   .   #",
      "#     A   A    .   .   #",
      "#     AAAAA    .....   #",
      "#     A   A    .   .   #",
      "#     A   A    .   .   #",
      "#     A   A    .   .   #",
      "#         ###          #",
      "#         ###          #",
      "#         ###          #",
      "########################"};
    CHECK(fresh(rows) && pieces == 1 && frees == 1);
    me.phase = SOKO;
    for (int i : upTo{4}) from[i] = tile(14 + i, 2);
    CHECK(planHaul());
    bool around = false;
    for (me.leg = 0; me.leg < me.legs; me.leg++) {
      CHECK(setOff(1));
      for (int i : upTo{4}) for (int t : upTo{dance.length + 1}) around |= dance.at[i][t] == tile(11, 1);
      const int m = moveOf(me.leg);
      copy(from, to);
      for (int j = 0; j < soko.len[me.leg]; j++) {
        CHECK(m < LOOK && shove(0, m));
        setDown(0);
        for (int &q : from) q += stepTo(m);
        walkFrom(from[0]);
        for (int q : from) CHECK(!on(solid, q) && on(seen, q));
      }
    }
    CHECK(around && lies(0, pose[0]) == at(rows, '.'));
  }

  // The search for all at once leaves patience for whatever comes next, also if it runs out of memory.
  for (int most : {0, 224}) for (int all : {400, 4000}) {
    fresh(lane); goal[0] = pose[0] + 28 * ANGLES; goal[1] = pose[1] - 26 * ANGLES + 1; grownMost = most; budget = all; int was[MOST_PIECES]; copy(was, pose);
    CHECK((bothHome(tile(9, 8)) < 0 || (most && all > 400)) && budget >= all / 5 && !memcmp(was, pose, sizeof was)); for (const Body &b : part) CHECK(!b.listed); grownMost = 224;
  }

  // Both lie as they have to in the end, but one has to turn in between to get through the door: only the second search does that.
  { auto rows = room(22, 24); fill(rows, 1, 11, 20, 2, '#'); fill(rows, 8, 11, 6, 2, ' '); fill(rows, 7, 3, 8, 4, 'A'); fill(rows, 3, 17, 4, 4, 'B');
    fresh(rows); CHECK(frees == 2); goal[0] = pose[0] + 14 * S * ANGLES; goal[1] = pose[1] - ANGLES;
    CHECK(survey() && seekGroup(tile(10, 8), ALL, 3) < 0); unlist(); budget = 3 << 20;
    const int n = bothHome(tile(10, 8)); CHECK(n > 0); play(n); CHECK(pose[0] == goal[0] && pose[1] == goal[1]); }

  // Through a door into a room of less than a quarter: a late dive does not mind.
  { auto rows = room(50, 20); fill(rows, 38, 1, 1, 18, '#'); fill(rows, 38, 6, 1, 8, ' '); fill(rows, 20, 7, 5, 5, 'A'); fill(rows, 30, 8, 3, 3, 'B'); fill(rows, 44, 8, 3, 3, '.'); fill(rows, 38, 1, 11, 4, '#');
    fresh(rows); CHECK(small == 2); goal[1] = pose[1] + 14 * ANGLES; CHECK(survey()); dive = 6; const int n = seekGroup(tile(10, 9), 1, 3); unlist(); dive = 0; CHECK(n > 0); play(n); CHECK(covered(1)); }

  // A bar looks the same from two sides and a square from four, and whoever is at home the other way round is at home.
  { auto rows = room(40, 14); fill(rows, 3, 4, 6, 4, 'A'); fill(rows, 13, 4, 4, 4, 'B'); fill(rows, 20, 4, 6, 4, '.'); fill(rows, 30, 4, 4, 4, '.');
    CHECK(fresh(rows) && findSlots()); for (int i : {0, 1}) { setEnds(i); CHECK(ends == (i ? 4 : 2)); for (int k : upTo{ends}) CHECK(lies(i, endPose[k]) == lies(i, goal[i])); }
    setEnds(0); const int first = goal[0], turned_ = endPose[0] == first ? endPose[1] : endPose[0]; CHECK(turned_ != first); pose[0] = turned_; CHECK(findSlots() && goal[0] == turned_ && covered(0)); }

  // Three gates on the shortest way, and another way round that has none.
  { auto rows = room(44, 22); fill(rows, 12, 7, 20, 7, '#'); fill(rows, 12, 1, 20, 6, ' '); for (int i : {0, 1, 2}) fill(rows, 14 + 7 * i, 1, 1, 6, '0' + i); fill(rows, 4, 3, 4, 4, 'A');
    fresh(rows); CHECK(frees == 1 && pieces == 4); goal[0] = pose[0] + 31 * ANGLES; int was[MOST_PIECES]; copy(was, pose);
    CHECK(!gatesFor(0, tile(3, 10), ~0)); const int n = wayHome(0, tile(3, 10)); CHECK(n > 0 && gates == 0); play(n); CHECK(pose[0] / ANGLES == goal[0] / ANGLES); for (int i : {1, 2, 3}) CHECK(pose[i] == was[i]); }

  // Late attempts pack another way, and only those: two alike whose goals can be swapped.
  { auto rows = room(40, 14); fill(rows, 3, 4, 4, 4, 'A'); fill(rows, 11, 4, 4, 4, 'B'); fill(rows, 20, 4, 4, 4, '.'); fill(rows, 30, 4, 4, 4, '.');
    std::set<bool> swapped; for (int idea = 0; idea < 16; idea++) { CHECK(fresh(rows, idea) && findSlots()); const bool s = goal[0] % (S * ANGLES) > goal[1] % (S * ANGLES); if (idea < 5 || !(idea & 1)) CHECK(!s && !other); swapped.insert(s); }
    CHECK(swapped.size() == 2);
    // And they cut a patch another way, or not at all.
    rows = room(40, 14); fill(rows, 3, 4, 4, 4, 'A'); fill(rows, 20, 4, 2, 2, '.'); std::set<int> cuts; for (int idea = 0; idea < 16; idea++) { fresh(rows, idea); cuts.insert(frees); if (idea < 5) CHECK(frees == 4); } CHECK(cuts.count(1) && cuts.count(4)); }

  // Whoever has no plan in the first attempt asks for a reset, and so do all others: nobody waits for good. Too many plans in a row are no plan.
  for (int job : {(int)REST, (int)MEET, (int)SOLVED}) { me = State{}; me.family = PIANO; me.phase = SOKO; me.roster = 15; me.T = 8 * WINDOW - 1; me.last = 1; soko = Soko{}; soko.job = job; soko.since = job ? 0 : me.T; CHECK(joinsWindow()); }
  me.last = me.T; soko.job = MEET; CHECK(!joinsWindow());
  { auto rows = room(30, 14); fill(rows, 4, 4, 4, 4, 'A'); fill(rows, 18, 4, 4, 4, '.'); fill(rows, 24, 4, 1, 5, '0'); fresh(rows); for (int i = 0; i < 4; i++) from[i] = tile(3 + i, 10);
    CHECK(planHaul() && soko.plans == 1); soko.plans = 30; CHECK(planHaul() && soko.plans == 31 && !planHaul()); }
  // A bar askew has no rectangle, so its hinge is never written anywhere.
  { std::vector<std::string> rows = room(21, 17); for (auto &r : rows) r[10] = '#'; for (int k = -3; k <= 3; k++) rows[8 + k][10 + k] = '0'; fresh(rows); for (int y = 1; y < 16; y++) for (int x = 14; x < 21; x++) grid[40 + y][40 + x] = 0; CHECK(findPieces(0) && !bar[0].w && openUp(tile(3, 8)) == -1); pose[0]++; me.x = 43; me.y = 48; CHECK(!looksOn()); }

  // Unseen pockets beside free pieces: keep hidden tiles first, retry without them only when reconstruction or goal coverage fails.
  {
    auto addC = [&](std::vector<std::string> &rows, int x, int y, char c) {
      fill(rows, x, y, 3, 6, c); rows[y + 2][x] = rows[y + 3][x] = ' ';
    };
    auto hideNotch = [&] { for (int y : {7, 8}) for (int x : {0, 1}) grid[40 + y][40 + x] = 0; };
    // Notched C-piece touching a 4x4 square, both goals visible: retry excludes unseen notch and cuts cleanly.
    {
      auto rows = room(28, 16);
      addC(rows, 1, 5, 'A'); fill(rows, 4, 6, 4, 4, 'B');
      addC(rows, 14, 5, '.'); fill(rows, 20, 6, 4, 4, '.');
      fresh(rows); hideNotch();
      CHECK(findPieces(0) && pieces == 2 && frees == 2 && findSlots());
      for (int y : {7, 8}) CHECK(on(grid, tile(1, y)) == (FLOOR | HIDDEN));
      CHECK(lies(0, pose[0]) == at(rows, 'A') && lies(1, pose[1]) == at(rows, 'B'));
    }
    // Notched C-piece alone with unseen pocket: retry succeeds.
    {
      auto rows = room(24, 16);
      addC(rows, 1, 5, 'A'); addC(rows, 14, 5, '.');
      fresh(rows); hideNotch();
      CHECK(findPieces(0) && pieces == 1 && frees == 1);
      for (int y : {7, 8}) CHECK(on(grid, tile(1, y)) == (FLOOR | HIDDEN));
      CHECK(lies(0, pose[0]) == at(rows, 'A'));
    }
    // Solid 3x6 with the same two tiles hidden and solid goal: original reading succeeds with all 18 tiles.
    {
      auto rows = room(24, 16);
      fill(rows, 1, 5, 3, 6, 'A'); fill(rows, 14, 5, 3, 6, '.');
      fresh(rows); hideNotch();
      CHECK(findPieces(0) && pieces == 1 && frees == 1 && lies(0, pose[0]) == at(rows, 'A') && lies(0, pose[0]).size() == 18);
    }
    // Notched C-piece touching square, square's goal missing: fails as before.
    {
      auto rows = room(24, 16);
      addC(rows, 1, 5, 'A'); fill(rows, 4, 6, 4, 4, 'B'); addC(rows, 14, 5, '.');
      fresh(rows); hideNotch();
      CHECK(!findPieces(0));
    }
    // Rotated-piece counterexample: solid 5x5 with unseen center (24 visible / 25 goal) + 4x4 at 15 deg (17 visible / 16 goal) => 41 == 41.
    // Original reading succeeds on pass 1 and keeps all 25 tiles of the 5x5.
    {
      auto rows = room(32, 20);
      fill(rows, 3, 3, 5, 5, 'A'); fill(rows, 22, 3, 5, 5, '.');
      const Patch rot = covered(std::vector<std::string>(4, "####"), {13, 12, 15});
      CHECK(rot.size() == 17);
      for (auto [x, y] : rot) rows[y][x] = 'B';
      fill(rows, 22, 11, 4, 4, '.');
      fresh(rows); grid[40 + 5][40 + 5] = 0;
      CHECK(findPieces(0) && pieces == 2 && frees == 2 && findSlots());
      CHECK(on(grid, tile(5, 5)) == (FLOOR | HIDDEN));
      CHECK(lies(0, pose[0]) == at(rows, 'A') && lies(0, pose[0]).size() == 25);
      CHECK(lies(1, pose[1]) == rot && lies(1, goal[1]).size() == 16);
    }
    // Pinned 5x5 with unseen center always keeps all 25 tiles, both on pass 1 and during bare retry.
    {
      auto rows = room(28, 16);
      fill(rows, 10, 3, 5, 5, '0'); fill(rows, 3, 9, 4, 4, 'A'); fill(rows, 20, 9, 4, 4, '.');
      fresh(rows); grid[40 + 5][40 + 12] = 0;
      CHECK(findPieces(0) && pieces == 2 && frees == 1 && findSlots());
      CHECK(lies(1, pose[1]) == at(rows, '0') && lies(1, pose[1]).size() == 25);
    }
    {
      auto rows = room(28, 16);
      addC(rows, 1, 5, 'A'); fill(rows, 10, 3, 5, 5, '0'); addC(rows, 20, 5, '.');
      fresh(rows); hideNotch(); grid[40 + 5][40 + 12] = 0;
      CHECK(findPieces(0) && pieces == 2 && frees == 1 && findSlots());
      CHECK(lies(0, pose[0]) == at(rows, 'A') && lies(0, pose[0]).size() == 16);
      CHECK(lies(1, pose[1]) == at(rows, '0') && lies(1, pose[1]).size() == 25);
    }
  }
  lodge = 0; me = State{}; soko = Soko{}; opened = false;
  printf("piano: what the planner may not take for granted\n");
}
int main(int n, char **all) { return n > 1 ? games(all[1][0] == 'v') : rules(); }
