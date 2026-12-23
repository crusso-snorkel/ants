// Probe 3. After the map is known: can four ants that never hold more than one pack of missions push every crate?
// The plan comes from the whole map, as the host makes it. Each pack is a map in which only the ways of its crates are
// floor. The committed step() of stage A plays the four pushers, with two small changes that push.py makes to crew().
// Not played here: how the packs reach the four (they are handed over when a pack is done) and how the others walk to
// their parking places (they stand there from the start, off all ways).
// stdin: a board as in boards.text() plus the turn, then the place of every ant at that turn.
#include <fake_engine.hpp>
#define player_id kit_player_id
#include <ants.hpp>
#undef player_id
#define player_id current
static bool lastPack = false;
#include PATCHED_MAIN
#include <algorithm>
#include <cstring>
#include <vector>
struct Pack { std::vector<int> crates; State s; std::vector<unsigned char> map; int bits, carrier; };
static unsigned char truth[S][S], full[S][S];
static bool keep[MAX_CRATES][S][S], ways[S][S];
struct Body { std::vector<std::pair<int, int>> tiles; int gx, gy, x, y; };
int main() {
  int t, w, h, n, T; char line[256];
  if (scanf("%d %d %d %d %d", &t, &w, &h, &n, &T) != 5) return 1;
  int ox = (S - w) / 2, oy = (S - h) / 2;
  for (int y = 0; y < h; y++) { if (scanf("%255s", line) != 1) return 1; for (int x = 0; x < w; x++) truth[oy + y][ox + x] = line[x] - 'a'; }
  std::vector<std::pair<int, int>> at(n); for (auto &p : at) { if (scanf("%d %d", &p.first, &p.second) != 2) return 1; p.first += ox; p.second += oy; }
  memcpy(grid, truth, sizeof grid);
  me = State{}; me.x = at[0].first; me.y = at[0].second; opened = true;
  finishMap();                                     // too big for one memory, but the grid is what counts here
  memcpy(full, grid, sizeof full);
  const Rect b = knownBox(); static Plan p; int most = 0, x0 = at[0].first, y0 = at[0].second;
  if (!findCrates(b) || !findGoals(b) || !planAll(b, p, x0, y0, 0, &most)) { printf("{\"task\": %d, \"planned\": 0}\n", t); return 0; }
  const int startX = x0, startY = y0;
  // The ways: approach three wide, the crate's sweep with a ring round it, and the rehearsed side changes.
  std::vector<Body> body(crates); std::vector<std::pair<int, int>> begin(p.crates + 1); int estimate = 0;
  for (int c = 0; c < crates; c++) { body[c].x = body[c].y = 0; for (int i = 0; i < shapes[c].n; i++) body[c].tiles.push_back({homeX[c] + shapes[c].x[i], homeY[c] + shapes[c].y[i]}); }
  begin[0] = {x0, y0};
  for (int k = 0; k < p.crates; k++) {
    auto &q = keep[k]; int c = p.crate[k];
    findCrates(b);
    if (!planStep(b, p, k, x0, y0)) return 3;
    estimate += route.turns;
    const Shape &s = shapes[c]; int x = nowX[c], y = nowY[c];
    auto group = [&](int stand) { return s.slot[stand / 4][stand % 4]; };
    auto room = [&](int a, int e, int r) { for (int v = -r; v <= r; v++) for (int u = -r; u <= r; u++) q[e + v][a + u] = true; };
    auto sweep = [&] { for (int i = 0; i < s.n; i++) room(x + s.x[i], y + s.y[i], 1); };
    if (!k) room(x0, y0, 3);
    else { int d = p.crate[k - 1]; for (int i = 0; i < shapes[d].n; i++) room(b.x + p.goal[k - 1] % b.w + shapes[d].x[i], b.y + p.goal[k - 1] / b.w + shapes[d].y[i], 1); }
    for (int i = 0; i < 8; i++) {                  // to each of the four places, also around the other three
      const int(*z)[2] = group(route.stand[0]); int me_ = i & 3;
      auto other = [&](int a, int e) { for (int j = 0; j < 4; j++) if (i > 3 && j != me_ && a == x + z[j][0] && e == y + z[j][1]) return true; return false; };
      search(x + z[me_][0], y + z[me_][1], [&](int a, int e) { return !solid[e][a] && !s.has(a - x, e - y) && !other(a, e); }, nowhere);
      if (!seen[y0][x0]) continue;
      for (int a = x0, e = y0; dist[e][a] > 0;) {
        room(a, e, 1); int g = 0;
        while (g < 4 && !(seen[e + DY[g]][a + DX[g]] && dist[e + DY[g]][a + DX[g]] == dist[e][a] - 1)) g++;
        if (g == 4) return 4;
        a += DX[g]; e += DY[g];
      }
    }
    sweep();
    for (int l = 0; l < route.legs; l++) {
      if (l && route.stand[l] != route.stand[l - 1] && rehearse(s, x, y, group(route.stand[l - 1]), group(route.stand[l])))
        for (int i = 0; i < 4; i++) for (int j = 0; j <= dance.length; j++) q[dance.at[i][j] / S][dance.at[i][j] % S] = true;
      for (int j = 0; j < route.len[l]; j++) { x += DX[pushDir(route.stand[l] / 4)]; y += DY[pushDir(route.stand[l] / 4)]; sweep(); }
    }
    const int *e = group(route.stand[route.legs - 1])[1]; x0 = x + e[0]; y0 = y + e[1]; begin[k + 1] = {x0, y0};
    for (int v = 0; v < S; v++) for (int u = 0; u < S; u++) ways[v][u] |= q[v][u];
  }
  std::vector<int> cx(crates), cy(crates); findCrates(b);
  static Shape form[MAX_CRATES]; memcpy(form, shapes, sizeof form);
  for (int c = 0; c < crates; c++) { cx[c] = homeX[c]; cy[c] = homeY[c]; }
  // Packs: as many missions as still fit with everything a pusher has to remember.
  auto goalOf = [&](int k) { return std::make_pair(b.x + p.goal[k] % b.w, b.y + p.goal[k] / b.w); };
  auto make = [&](int from, int to, Pack &out) {
    static int own[S][S]; memset(own, 0, sizeof own); Rect r{};
    for (int k = 0; k < p.crates; k++) {
      int c = p.crate[k]; auto g = goalOf(k);
      for (int i = 0; i < form[c].n; i++) {
        int hx = cx[c] + form[c].x[i], hy = cy[c] + form[c].y[i], gx = g.first + form[c].x[i], gy = g.second + form[c].y[i];
        if (k >= from && k < to) { own[hy][hx] |= CRATE; own[gy][gx] |= GOAL; }
        if (k < from) own[gy][gx] |= 16;           // stands at its goal already
        if (k >= to) own[hy][hx] |= 16;            // still stands where it started
      }
    }
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
      bool on = false; for (int k = from; k < to; k++) on |= keep[k][y][x];
      bool floor = on && (full[y][x] & 3) == FLOOR && !(own[y][x] & 16);
      grid[y][x] = floor ? FLOOR | (own[y][x] & (CRATE | GOAL)) : 0; if (floor) r.add(x, y);
    }
    if (!r.w) { fprintf(stderr, "empty pack %d..%d of %d\n", from, to, p.crates); return false; }
    r = {r.x - 1, r.y - 1, r.w + 2, r.h + 2};
    for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) if (!grid[y][x]) grid[y][x] = WALL;
    encodeGrid(r);
    if (codeSize < 0 || codeSize > MAP_BYTES || !findCrates(r) || crates != to - from) return false;
    State &s = out.s; s = State{};
    s.phase = CREW; s.family = SOLIDS; s.act = WALK; s.box = r; s.whole = 1; s.size = codeSize; s.hash = hashGrid(r, 0, 0); s.roster = s.present = (1 << n) - 1; s.trail = 1;
    s.plan.hash = s.plan.go = 1; s.plan.crates = to - from; s.legs = most;
    if (!r.has(begin[from].first, begin[from].second)) return false;
    s.plan.home = (begin[from].second - r.y) * r.w + begin[from].first - r.x;
    for (int k = from; k < to; k++) {
      int c = p.crate[k], j = 0; while (j < crates && !(homeX[j] == cx[c] && homeY[j] == cy[c])) j++;
      if (j == crates) return false;
      auto g = goalOf(k); s.plan.crate[k - from] = j; s.plan.goal[k - from] = (g.second - r.y) * r.w + g.first - r.x;
    }
    out.bits = stateBits(s) + 8 * s.size; out.map.assign(code, code + codeSize); s.legs = 0; s.act = STAY;
    out.crates.assign(p.crate + from, p.crate + to);
    return out.bits <= CAPACITY;
  };
  std::vector<Pack> packs; bool fits = true;
  for (int from = 0; from < p.crates && fits;) {
    Pack best; int to = from;
    for (int e = from + 1; e <= p.crates; e++) { Pack q; if (make(from, e, q)) { best = q; to = e; } else break; }
    if (to == from) { fits = false; break; }
    // Whoever brings this pack waits off all ways. How far is that from where the pack before it ends?
    best.carrier = 0;
    if (from) {
      findCrates(b); memcpy(grid, full, sizeof grid);
      bool any = search(begin[from].first, begin[from].second, [&](int x, int y) { return (full[y][x] & 3) == FLOOR; }, [&](int x, int y) { return full[y][x] == FLOOR && !ways[y][x]; }) >= 0;
      best.carrier = 999; for (int y = 0; any && y < S; y++) for (int x = 0; x < S; x++) if (seen[y][x] && full[y][x] == FLOOR && !ways[y][x] && dist[y][x] < best.carrier) best.carrier = dist[y][x];
    }
    packs.push_back(best); from = to;
  }
  // The pushers: the four nearest to ant 0's place. The others stand off all ways.
  findCrates(b); memcpy(grid, full, sizeof grid);
  search(startX, startY, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y); }, nowhere);
  std::vector<int> team(n); for (int i = 0; i < n; i++) team[i] = i;
  std::sort(team.begin(), team.end(), [&](int i, int j) { return dist[at[i].second][at[i].first] < dist[at[j].second][at[j].first]; });
  std::vector<std::pair<int, int>> parks; int farPark = 0;
  { int reached = 0; for (auto &r : seen) for (bool q : r) reached += q;
    for (int i = 0; i < reached && (int)parks.size() < n - 4; i++) { int x = order[i] % S, y = order[i] / S; if (!ways[y][x] && full[y][x] == FLOOR) { parks.push_back({x, y}); farPark = dist[y][x]; } } }
  bool parksOk = (int)parks.size() == n - 4;
  std::vector<std::pair<int, int>> crew; for (int i = 0; i < 4; i++) crew.push_back(at[team[i]]);
  // Play.
  for (auto &m : memories) m.clear();
  auto give = [&](int j) {
    lastPack = j + 1 == (int)packs.size();
    // Places by walking distance, as makePlan() and beginCrate() of stage A give them out.
    int who[4] = {0, 1, 2, 3}, order_[4] = {0, 1, 2, 3}, from[4][2]; const Rect r = packs[j].s.box; Plan q = packs[j].s.plan;
    for (int i = 0; i < 4; i++) { from[i][0] = crew[i].first; from[i][1] = crew[i].second; }
    memcpy(raw, packs[j].map.data(), packs[j].map.size()); me = packs[j].s; me.size = (int)packs[j].map.size(); baseX = baseY = 0; memset(grid, 0, sizeof grid); opened = false; openMap();
    if (findCrates(r) && planStep(r, q, 0, r.x + q.home % r.w, r.y + q.home / r.w)) { int c = q.crate[0]; assignSlots(shapes[c], homeX[c], homeY[c], route.stand[0], from, who); for (int i = 0; i < 4; i++) order_[who[i]] = i; }
    for (int i = 0; i < 4; i++) {
      memories[i].clear(); current = i; me = packs[j].s; me.T = T; me.id = i; me.x = crew[i].first; me.y = crew[i].second; me.sx = me.sy = MID; me.last = T;
      for (int k = 0; k < 4; k++) me.plan.crew[k] = k;
      me.slot = order_[i]; me.size = (int)packs[j].map.size(); memcpy(raw, packs[j].map.data(), me.size); baseX = baseY = 0; opened = false;
      finish(wait());
    }
  };
  std::vector<std::vector<int>> colour(S, std::vector<int>(S, -1));
  int now = 0, peak = 0, began = T, solved = 0, aborted = 0, handed = 0; if (packs.size() && fits && parksOk) give(0);
  for (int limit = T + 12000; fits && parksOk && T < limit && !solved && !aborted; ) {
    std::vector<std::vector<int>> cell(S, std::vector<int>(S, 0));
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) cell[y][x] = (truth[y][x] & 3) != FLOOR;
    for (int c = 0; c < (int)body.size(); c++) for (auto &q : body[c].tiles) cell[q.second][q.first] = 2 + c;
    for (auto &q : parks) cell[q.second][q.first] = 1;
    for (int i = 0; i < 4; i++) cell[crew[i].second][crew[i].first] = 100 + i;
    std::vector<std::map<std::string, int>> old(memories, memories + 4), next(4); Action act[4]; int finished = 0;
    for (int i = 0; i < 4; i++) {
      for (int j = 0; j < 4; j++) memories[j] = old[j];
      for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
        int x = crew[i].first + u, y = crew[i].second + v; FakeTile &f = tiles[12 + 5 * v + u]; f = FakeTile{};
        if (x < 0 || y < 0 || x >= S || y >= S) { f.object = 1; continue; }
        f.role = truth[y][x] & GOAL ? (int)Tile::Target : 0; f.paint = colour[y][x];
        int c = cell[y][x]; bool parkedHere = false; for (auto &q : parks) parkedHere |= q.first == x && q.second == y;
        f.object = parkedHere ? 0 : c >= 100 ? 4 : c >= 2 ? 2 : c; if (c >= 100) f.ant = c - 100;   // a parked ant looks like free floor: worse than the truth
      }
      current = i; me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; memset(grid, 0, sizeof grid);
      act[i] = step(); next[i] = memories[i]; aborted |= me.abort || me.phase != CREW;
      if (aborted && getenv("SHOW")) fprintf(stderr, "T%d ant %d phase %d abort %d errors %d at %d,%d turn %d leg %d pushed %d last %d\n", T, i, me.phase, me.abort, me.errors, crew[i].first - ox, crew[i].second - oy, me.turn, me.leg, me.pushed, me.last);
      finished += me.turn == me.plan.crates;
      int size = 1; for (auto &[k, v] : next[i]) size += 4 + (int)k.size() + (int)std::to_string(v).size();
      peak = std::max(peak, size);
    }
    for (int i = 0; i < 4; i++) memories[i] = next[i];
    T++;
    int dir[4] = {-1, -1, -1, -1}, all = 0;
    for (int i = 0; i < 4; i++) { for (int k = 0; k < 4; k++) if (act[i] == move("NESW"[k])) dir[i] = k; for (int c = 0; c < 4; c++) if (act[i] == paint(c)) colour[crew[i].second][crew[i].first] = c; all += act[i] == done(); }
    if (all == 4) { solved = 1; for (auto &c : body) for (auto &q : c.tiles) solved = solved && truth[q.second][q.first] & GOAL; if (!solved) aborted = 2; }
    bool crateMoved = false;
    for (int c = 0; c < (int)body.size() && !crateMoved; c++) for (int k = 0; k < 4; k++) {
      int pushing = 0; for (int i = 0; i < 4; i++) pushing += dir[i] == k && cell[crew[i].second + DY[k]][crew[i].first + DX[k]] == 2 + c;
      if (pushing < 4) continue;
      bool free = true; for (auto &q : body[c].tiles) { int o = cell[q.second + DY[k]][q.first + DX[k]]; free = free && (!o || o == 2 + c); }
      if (!free) continue;
      for (auto &q : body[c].tiles) { q.first += DX[k]; q.second += DY[k]; }
      for (int i = 0; i < 4; i++) { crew[i].first += DX[k]; crew[i].second += DY[k]; }
      crateMoved = true; break;
    }
    if (!crateMoved) for (int i = 0; i < 4; i++) if (dir[i] >= 0) {
      int x = crew[i].first + DX[dir[i]], y = crew[i].second + DY[dir[i]]; bool taken = cell[y][x]; for (auto &q : crew) taken |= q.first == x && q.second == y;
      if (!taken) crew[i] = {x, y};
    }
    if (finished == 4 && now + 1 < (int)packs.size()) { give(++now); handed++; }
  }
  printf("{\"task\": %d, \"ants\": %d, \"planned\": 1, \"fits\": %d, \"parks_found\": %d, \"farthest_park\": %d, \"packs\": [", t, n, fits, (int)parks.size(), farPark);
  for (size_t i = 0; i < packs.size(); i++) printf("%s{\"crates\": %d, \"map_bits\": %d, \"with_state\": %d, \"carrier_steps\": %d}", i ? ", " : "", (int)packs[i].crates.size(), packs[i].s.size * 8, packs[i].bits, packs[i].carrier);
  printf("], \"solved\": %d, \"aborted\": %d, \"push_turns\": %d, \"estimate\": %d, \"peak_bytes\": %d, \"packs_done\": %d}\n", solved, aborted, T - began, estimate, peak, handed + solved);
}
