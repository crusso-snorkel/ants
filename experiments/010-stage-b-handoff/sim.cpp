// Plays whole games of the prototype natively, by the engine's rules: movement, crates, paint, single and double reset, done().
// An all-seeing checker compares every turn with the real board. stdin: as boards.text() with the turn limit.
#include <fake_engine.hpp>
#define player_id kit_player_id
#include <ants.hpp>
#undef player_id
#define player_id current
#define TRACE
#include PROGRAM
#include <algorithm>
#include <chrono>
#include <cstring>
#include <set>
#include <vector>
#ifdef WITH_DEPOT
#define DEP(x) x
#else
#define DEP(x)
#endif
struct Crate { std::vector<std::pair<int, int>> tiles; };
int main(int argc, char **argv) {
  bool trace = argc > 1; int t, w, h, n, turns; char line[256];
  if (scanf("%d %d %d %d %d", &t, &w, &h, &n, &turns) != 5) return 1;
  std::vector<std::string> rows(h); for (auto &r : rows) { if (scanf("%255s", line) != 1) return 1; r = line; }
  std::vector<std::pair<int, int>> starts(n), at; for (auto &p : starts) if (scanf("%d %d", &p.first, &p.second) != 2) return 1;
  auto tile = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? (int)WALL : rows[y][x] - 'a'; };
  std::vector<std::vector<int>> owner(h, std::vector<int>(w, -1)), colour(h, std::vector<int>(w, -1));
  std::vector<Crate> begin, crate;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (tile(x, y) & CRATE && owner[y][x] < 0) {
    Crate c; c.tiles.push_back({x, y}); owner[y][x] = (int)begin.size();
    for (size_t i = 0; i < c.tiles.size(); i++) for (int k = 0; k < 4; k++) { int a = c.tiles[i].first + DX[k], b = c.tiles[i].second + DY[k]; if (tile(a, b) & CRATE && owner[b][a] < 0) { owner[b][a] = (int)begin.size(); c.tiles.push_back({a, b}); } }
    begin.push_back(c);
  }
  at = starts; crate = begin; for (auto &m : memories) m.clear();
  int peak = 0, epochs = 0, T, solved = 0, early = 0, asked = 0, sheds = 0, lost = 0, wrong = 0, misplaced = 0, holders = 0, trips = 0, relocated = 0, switched = 0, ready = 0, handed = 0, pushing = 0, aborts = 0, fullWait = 0, packs = 0, paints = 0, failed = 0, bad = 0, dissolved = 0, firstReset = 0, pushedBack = 0;
  double slowest = 0, total = 0; long calls = 0; bool before = false, moved_ = false; std::vector<int> was(n, -1), wasRole(n, -1), aborted(n, 0);
  std::vector<unsigned char> kept(w * h);
  const int breakAt = getenv("RESET_AT") ? atoi(getenv("RESET_AT")) : 0;      // forces every ant to call reset() twice, as a joint reset does
  const int abortAt = getenv("ABORT_AT") ? atoi(getenv("ABORT_AT")) : 0;      // the crew gives up after so many pushing turns
  const char *hash = getenv("HASH"); unsigned long long sum = 1469598103934665603ull;
  for (T = 1; T <= turns && !solved && !early; T++) {
    std::vector<std::vector<int>> cell(h, std::vector<int>(w, 0));
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) cell[y][x] = (tile(x, y) & 3) == WALL;
    for (size_t c = 0; c < crate.size(); c++) for (auto &p : crate[c].tiles) cell[p.second][p.first] = 2 + (int)c;
    for (int i = 0; i < n; i++) cell[at[i].second][at[i].first] = 100 + i;
    std::vector<std::map<std::string, int>> old(memories, memories + n), now(n); std::vector<Action> act(n);
    std::vector<unsigned char> keptNow(w * h); int seats = 0; bool handing = false;
    for (int i = 0; i < n; i++) {
      for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
        int x = at[i].first + u, y = at[i].second + v; FakeTile &f = tiles[12 + 5 * v + u]; f = FakeTile{};
        if (x < 0 || y < 0 || x >= w || y >= h) { f.object = 1; continue; }
        f.role = tile(x, y) & GOAL ? (int)Tile::Target : 0; f.paint = colour[y][x];
        int c = cell[y][x]; f.object = c >= 100 ? 4 : c >= 2 ? 2 : c; if (c >= 100) f.ant = c - 100;
      }
      current = i; me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; memset(grid, 0, sizeof grid);
      DEP(ex = Extra{}; shed = 0; failedPacks = 0;)
      auto t0 = std::chrono::steady_clock::now(); act[i] = step();
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); slowest = std::max(slowest, ms); total += ms; calls++;
      now[i] = memories[i]; memories[i] = old[i];
      int size = 1; for (auto &[k, v] : now[i]) size += 4 + (int)k.size() + (int)std::to_string(v).size();
      peak = std::max(peak, size); bad += act[i] < 0;
      if (hash) { sum = (sum ^ (unsigned)act[i]) * 1099511628211ull; for (auto &[k, v] : now[i]) sum = (sum ^ (unsigned)v) * 1099511628211ull; }
      if (me.phase == HALT || (me.phase == EXPLORE && me.why == MAP_FULL)) fullWait++;
      if (me.abort && me.phase == CREW && was[i] == CREW) { State s{}; int key = 0; (void)s; (void)key; aborts++; }
#ifdef WITH_DEPOT
      sheds += shed; if (failedPacks) { failed = failedPacks; if (trace) fprintf(stderr, "T%d hand-out failed %d packs %d\n", T, failedPacks, ex.packs); }
      if (me.phase == DEPOT && !switched) switched = T;
      if (me.phase == DEPOT && ex.role == OUT && wasRole[i] != OUT) trips++;
      if (me.phase == DEPOT && ex.role == WANDER && was[i] == DEPOT && wasRole[i] > WANDER) relocated++;
      if (me.phase == DEPOT && ex.role == HOST) { if (ex.ready) { handing = true; if (!ready) ready = T; packs = std::max(packs, ex.packs); if (ex.step > ex.packs && !handed) handed = T; } }
      if (me.phase == CREW && !pushing) pushing = T;
      if (me.phase == SPARE && !dissolved) dissolved = T;
      if (me.frame == 0 && me.phase == DEPOT && me.act != WALK && (me.x != at[i].first - starts[0].first + MID || me.y != at[i].second - starts[0].second + MID)) misplaced++;
      if (me.phase == DEPOT && me.frame == 0 && ex.role >= KEEP && ex.cell) {
        seats++; memcpy(code, raw, me.size); codeSize = me.size; decode(me.box.w, me.box.h);
        for (int y = 0; y < me.box.h; y++) for (int x = 0; x < me.box.w; x++) if (cells[y][x] && inCell(ex, me.box.x + x, me.box.y + y)) {
          int a = me.box.x + x + starts[0].first - MID, b = me.box.y + y + starts[0].second - MID;
          wrong += tile(a, b) != cells[y][x]; if (a >= 0 && b >= 0 && a < w && b < h) keptNow[b * w + a] = 1;
        }
      }
      if (trace && (me.phase != was[i] || (me.phase == DEPOT && ex.role != wasRole[i]) || (me.phase == DEPOT && ex.role == HOST && ex.order == POST && ex.since == me.T)))
        fprintf(stderr, "T%d ant %d phase %d role %d at %d,%d (map %d) step %d packs %d who %d crew %x here %x plan %d/%d crates %d bits %d + %d\n", T, i, me.phase, ex.role, at[i].first, at[i].second, me.size * 8, ex.step, ex.packs, ex.who, ex.crew, me.present, me.plan.pack, me.plan.packs, me.plan.crates, stateBits(me), me.size * 8);
      if (trace && me.phase == DEPOT && ex.role == CARRY && T % 400 == 0) fprintf(stderr, "T%d bearer %d at %d,%d to %d,%d corner %d,%d leg %d/%d since %d frame %d act %d\n", T, i, at[i].first, at[i].second, ex.tx + starts[0].first - MID, ex.ty + starts[0].second - MID, ex.wx + starts[0].first - MID, ex.wy + starts[0].second - MID, ex.at, ex.legs, ex.since, me.frame, act[i]);
      if (trace && me.phase == DEPOT && ex.role == HOST && T % atoi(argv[1]) < 40 && ex.order == GO && ex.since) fprintf(stderr, "T%d host present %x missing %d crates %d complete %d outs %d frontier %d floor %d to %d,%d\n", T, me.present, hostMissing, hostCrates, ex.complete, ex.outs, frontierLeft, floorLeft, ex.tx + starts[0].first - MID, ex.ty + starts[0].second - MID);
      if (getenv("SITE") && me.phase == DEPOT && T % 100 == 0) fprintf(stderr, "T%d site ant %d role %d at %d,%d knows %d: %d,%d docked %d\n", T, i, ex.role, at[i].first, at[i].second, ex.site, ex.px + starts[0].first - MID, ex.py + starts[0].second - MID, ex.docked);
      wasRole[i] = ex.role;
#endif
      if (trace && me.abort && was[i] == CREW && !aborted[i]++) fprintf(stderr, "T%d ABORT line %d ant %d at %d,%d turn %d leg %d pushed %d slot %d last %d pack %d/%d\n", T, DEP(abortLine) + 0, i, at[i].first, at[i].second, me.turn, me.leg, me.pushed, me.slot, me.last, DEP(me.plan.pack) + 0, DEP(me.plan.packs) + 0);
      was[i] = me.phase;
    }
    for (int j = 0; j < n; j++) memories[j] = now[j];
    holders = std::max(holders, seats);
    if (!handing && !ready) { for (int j = 0; j < w * h; j++) lost += kept[j] && !keptNow[j]; kept = keptNow; }
    if (getenv("DUMP")) for (int i = 0; i < n; i++) { fprintf(stderr, "dump %d %d %d %d", T, i, at[i].first, at[i].second); fprintf(stderr, "\n"); }
    if (breakAt && (T == breakAt || T == breakAt + 1)) { if (T == breakAt) for (int i = 0; i < n; i++) { current = i; me = State{}; DEP(ex = Extra{};) Reader<ants::Memory> r{memory}; fields(r, me); DEP(if (me.phase == DEPOT) extra(r, ex);) std::vector<int> bytes; for (int k = 0; k < me.size; k++) { int b; r(b, 8); bytes.push_back(b); }
        me.act = RESET; me.home = 0; { int bits = 0; for (int k = 0; k < 25; k++) bits |= ((tile(starts[i].first + k % 5 - 2, starts[i].second + k / 5 - 2) & 3) == WALL) << k; me.home = bits; }
        Writer q; fields(q, me); DEP(if (me.phase == DEPOT) extra(q, ex);) for (int b : bytes) q(b, 8); memory.clear(); for (int k = 0; k * 31 < q.at; k++) { char c[2] = {KEYS[k], 0}; memory[c] = (int)outgoing[k]; } }
      for (auto &a : act) a = reset(); }
    int resets = 0, all = 0; std::vector<int> dir(n, -1);
    for (int i = 0; i < n; i++) {
      for (int k = 0; k < 4; k++) if (act[i] == move("NESW"[k])) dir[i] = k;
      for (int c = 0; c < 4; c++) if (act[i] == paint(c)) { colour[at[i].second][at[i].first] = c; paints++; }
      resets += act[i] == reset(); all += act[i] == done();
    }
    if (trace && T % 256 == 0 && resets && resets < n) { fprintf(stderr, "T%d vote %d of %d, not:", T, resets, n); for (int i = 0; i < n; i++) if (act[i] != reset()) fprintf(stderr, " %d:%d.%d(%d,%d)", i, was[i], wasRole[i], at[i].first, at[i].second); fprintf(stderr, "\n"); }
    if (trace && T % 50 == 7) { bool good = true; for (auto &c : crate) for (auto &p : c.tiles) good = good && tile(p.first, p.second) & GOAL; if (good) { fprintf(stderr, "T%d all home, not done():", T); for (int i = 0; i < n; i++) if (act[i] != done()) fprintf(stderr, " %d:%d.%d(%d,%d)", i, was[i], wasRole[i], at[i].first, at[i].second); fprintf(stderr, "\n"); } }
    asked += resets; bool again = resets == n && before; before = resets == n;
    if (again) for (auto &r : colour) for (int &c : r) c = -1;
    if (all == n) { bool good = true; for (auto &c : crate) for (auto &p : c.tiles) good = good && tile(p.first, p.second) & GOAL; if (good) solved = T; else early = T; break; }
    if (resets == n) { at = starts; crate = begin; if (!again) { epochs++; if (!firstReset) firstReset = T; if (trace) fprintf(stderr, "T%d RESET\n", T); } std::fill(kept.begin(), kept.end(), 0); ready = handed = pushing = dissolved = 0; continue; }
    if (trace && T % atoi(argv[1]) == 0) { fprintf(stderr, "@%d", T); for (int i = 0; i < n; i++) fprintf(stderr, " %d:%d.%d(%d,%d)", i, was[i], wasRole[i], at[i].first, at[i].second); fprintf(stderr, "\n"); }
    for (size_t c = 0; c < crate.size(); c++) for (int k = 0; k < 4; k++) {
      std::vector<int> team; for (int i = 0; i < n; i++) if (dir[i] == k) { int x = at[i].first + DX[k], y = at[i].second + DY[k]; if (x >= 0 && y >= 0 && x < w && y < h && cell[y][x] == 2 + (int)c) team.push_back(i); }
      if (team.size() < 4) continue;
      bool free = true; for (auto &p : crate[c].tiles) { int q = cell[p.second + DY[k]][p.first + DX[k]]; free = free && (!q || q == 2 + (int)c); }
      if (!free) continue;
      for (auto &p : crate[c].tiles) { p.first += DX[k]; p.second += DY[k]; }
      for (int i : team) { at[i].first += DX[k]; at[i].second += DY[k]; dir[i] = -1; } moved_ = true; break;
    }
    std::set<std::pair<int, int>> taken(at.begin(), at.end()); for (auto &c : crate) for (auto &p : c.tiles) taken.insert(p);
    for (int i = 0; i < n; i++) if (dir[i] >= 0) { int x = at[i].first + DX[dir[i]], y = at[i].second + DY[dir[i]]; if (x < 0 || y < 0 || x >= w || y >= h || cell[y][x] || taken.count({x, y})) continue; at[i] = {x, y}; taken.insert(at[i]); }
  }
  int homeCrates = 0; for (auto &c : crate) { bool g = true; for (auto &p : c.tiles) g = g && tile(p.first, p.second) & GOAL; homeCrates += g; }
  printf("{\"task\": %d, \"ants\": %d, \"solved\": %d, \"early_done\": %d, \"turns\": %d, \"switched\": %d, \"ready\": %d, \"handed_out\": %d, \"pushing\": %d, \"packs\": %d, \"holders\": %d, \"trips\": %d, \"resets\": %d, \"first_reset\": %d, \"aborts\": %d, \"lost\": %d, \"wrong\": %d, \"misplaced\": %d, \"shed\": %d, \"relocated\": %d, \"invalid\": %d, \"failed\": %d, \"full_wait\": %d, \"crates_home\": %d, \"crates\": %d, \"peak_bytes\": %d, \"slowest_ms\": %.0f, \"mean_ms\": %.3f, \"hash\": \"%llx\"}\n",
         t, n, solved, early, T, switched, ready, handed, pushing, packs, holders, trips, epochs, firstReset, aborts, lost, wrong, misplaced, sheds, relocated, bad, failed, fullWait, homeCrates, (int)crate.size(), peak, slowest, total / calls, sum);
}
