// Plays whole games of the prototype natively, by the engine's rules: movement, crates, paint, single and double reset, done().
// An all-seeing checker compares every turn with the real board. stdin: as boards.text() with the turn limit.
#include <fake_engine.hpp>
#define player_id kit_player_id
#include <ants.hpp>
#undef player_id
#define player_id current
#define TRACE
#include PROGRAM
#ifdef SHORT                                      // the short form beside it, on the same turns: it must do and remember the same
namespace shortform {
#include SHORT
#include SHORT_FRESH
}
#endif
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
// What happened between two resets. Kept for every attempt, so that a reset does not wipe the cause of the next one.
struct Attempt { int from = 1, host = 0, ready = 0, handed = 0, pushing = 0, last_pack = 0, packs = 0, failed = 0, abort = 0, abort_line = 0, abort_ant = -1, abort_pack = 0, no_route = 0, best_vote = 0, windows = 0, astray = 0, misplaced = 0, misplaced_ant = -1, trips = 0, gap = 0, blocked = 0, blocker = -1, blocker_phase = 0, blocker_role = 0, block_x = 0, block_y = 0, to = 0; };  // blocked: turns in which an ant stood before a crate that four pushed
struct Crate { std::vector<std::pair<int, int>> tiles; };
int main(int argc, char **argv) {
  bool trace = argc > 1; int t, w, h, n, turns; char line[400];
  if (scanf("%d %d %d %d %d", &t, &w, &h, &n, &turns) != 5) return 1;
  std::vector<std::string> rows(h); for (auto &r : rows) { if (scanf("%399s", line) != 1) return 1; r = line; }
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
  if (getenv("PAINTED")) for (auto &p : starts) colour[p.second][p.first] = atoi(getenv("PAINTED"));   // the starts have this colour already
  int peak = 0, epochs = 0, T, solved = 0, early = 0, asked = 0, sheds = 0, lost = 0, wrong = 0, misplaced = 0, holders = 0, trips = 0, relocated = 0, switched = 0, ready = 0, handed = 0, pushing = 0, aborts = 0, fullWait = 0, packs = 0, paints = 0, failed = 0, bad = 0, dissolved = 0, firstReset = 0, pushedBack = 0;
  int short_differs = 0;
  double slowest = 0, total = 0; long calls = 0; bool before = false, moved_ = false; std::vector<int> was(n, -1), wasRole(n, -1), aborted(n, 0);
  std::vector<unsigned char> kept(w * h); std::vector<Attempt> tries(1);
  const int breakAt = getenv("RESET_AT") ? atoi(getenv("RESET_AT")) : 0;      // forces every ant to call reset() twice, as a joint reset does
  const int abortAt = getenv("ABORT_AT") ? atoi(getenv("ABORT_AT")) : 0;      // the crew gives up after so many pushing turns
  const char *hash = getenv("HASH"); unsigned long long sum = 1469598103934665603ull, played = sum; int desync = 0, trouble = 0, votes = 0, bestVote = 0, released = 0;
  // Early stop, to save time: QUIET turns without a new tile seen, news for the host, a crate moved or a reset. 0 plays every turn.
  const int quiet = getenv("QUIET") ? atoi(getenv("QUIET")) : 0; int lively = 0, stopped = 0, hostLast = 0; std::vector<unsigned char> met(w * h);
  for (T = 1; T <= turns && !solved && !early; T++) {
    for (auto &p : at) for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) { int x = p.first + u, y = p.second + v; if (x >= 0 && y >= 0 && x < w && y < h && !met[y * w + x]) { met[y * w + x] = 1; lively = T; } }
    if (quiet && T - lively > quiet) { stopped = T; break; }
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
      DEP(ex = Extra{}; failedPacks = 0;)
      auto t0 = std::chrono::steady_clock::now(); act[i] = step();
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); slowest = std::max(slowest, ms); total += ms; calls++;
      now[i] = memories[i]; memories[i] = old[i];
#ifdef SHORT
      shortform::fresh(); { Action a = shortform::step(); short_differs += a != act[i] || memories[i] != now[i]; memories[i] = old[i]; }
#endif
      int size = 1; for (auto &[k, v] : now[i]) size += 4 + (int)k.size() + (int)std::to_string(v).size();
      peak = std::max(peak, size); bad += act[i] < 0;
      Attempt &now_ = tries.back();
      if (hash) { sum = (sum ^ (unsigned)act[i]) * 1099511628211ull; played = (played ^ (unsigned)act[i]) * 1099511628211ull; for (auto &[k, v] : now[i]) sum = (sum ^ (unsigned)v) * 1099511628211ull; }
      DEP(if (unsure || wasReset) { was[i] = me.phase; wasRole[i] = -1; continue; })  // the turn after a reset: still the state of the attempt before
      if (me.why == NO_ROUTE && !now_.no_route) now_.no_route = T;
      if (me.phase == CREW) { if (!now_.pushing) now_.pushing = T; DEP(now_.last_pack = std::max(now_.last_pack, me.plan.pack);) if (me.abort && !now_.abort) { now_.abort = T; now_.abort_line = DEP(abortLine) + 0; now_.abort_ant = i; DEP(now_.abort_pack = me.plan.pack;) } }
      if (me.phase == HALT || (me.phase == EXPLORE && me.why == MAP_FULL)) fullWait++;
      if (me.abort && me.phase == CREW && was[i] == CREW) { State s{}; int key = 0; (void)s; (void)key; aborts++; }
#ifdef WITH_DEPOT
      if (failedPacks) now_.failed = failedPacks;
      if (me.phase == DEPOT && ex.role == HOST && me.last != hostLast) { hostLast = me.last; lively = T; }
      if (me.phase == DEPOT && ex.role == HOST) { static int last; if (now_.host && me.last > last) now_.gap = std::max(now_.gap, me.last - last); last = me.last; if (!now_.host) now_.host = T; if (ex.ready && !now_.ready) now_.ready = T; now_.packs = std::max(now_.packs, ex.packs); if (ex.packs && ex.step == ex.packs && !now_.handed) now_.handed = T; }
      if (me.phase == DEPOT && ex.role == OUT && wasRole[i] != OUT) now_.trips++;
      if (failedPacks) { failed = failedPacks; if (trace) fprintf(stderr, "T%d hand-out failed %d packs %d\n", T, failedPacks, ex.packs); }
      if (me.phase == DEPOT && !switched) switched = T;
      if (me.phase == DEPOT && ex.role == OUT && wasRole[i] != OUT) trips++;
      if (me.phase == DEPOT && ex.role == WANDER && was[i] == DEPOT && wasRole[i] > WANDER) relocated++;
      if (me.phase == DEPOT && ex.role == HOST) { if (ex.ready) { if (ex.step == ex.packs && ex.packs && ex.order == POST) released = 1; if (!ready) ready = T; packs = std::max(packs, ex.packs); if (released && !handed) handed = T; } }
      if (me.phase == CREW && !pushing) pushing = T;
      if (me.phase == SPARE && !dissolved) dissolved = T;
      if (me.frame == 0 && me.phase == DEPOT && me.act != WALK && !unsure && (me.x != at[i].first - starts[0].first + MID || me.y != at[i].second - starts[0].second + MID)) { misplaced++; if (!now_.misplaced++) { now_.astray = T; now_.misplaced_ant = i; } if (trace) fprintf(stderr, "T%d MISPLACED %d role %d\n", T, i, ex.role); }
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
      if (trace && me.phase == DEPOT && ex.role == HOST && T % atoi(argv[1]) < 40 && ex.order == GO && ex.since) fprintf(stderr, "T%d host present %x crates %d complete %d outs %d frontier %d floor %d to %d,%d\n", T, me.present, 0, ex.complete, ex.outs, 0, 0, ex.tx + starts[0].first - MID, ex.ty + starts[0].second - MID);
      if (trace && me.phase == DEPOT && T % atoi(argv[1]) == 0) fprintf(stderr, "T%d depot ant %d role %d order %d who %d cell %d %d..%d,%d..%d full %d docked %d legs %d at %d map %d last %d since %d present %x ready %d complete %d outs %d seat %d plan %d acks %x to %d,%d corner %d,%d why %d\n", T, i, ex.role, ex.order, ex.who, ex.cell, ex.x0, ex.x1, ex.y0, ex.y1, ex.full, ex.docked, ex.legs, ex.at, me.size * 8, me.last, ex.since, me.present, ex.ready, ex.complete, ex.outs, ex.seat, me.plan.pack, me.acks, ex.tx + starts[0].first - MID, ex.ty + starts[0].second - MID, ex.wx + starts[0].first - MID, ex.wy + starts[0].second - MID, me.why);
      if (trace && me.phase == SPARE && T % atoi(argv[1]) == 0) fprintf(stderr, "T%d spare %d at %d,%d slot %d/%d park %d,%d last %d abort %d mapped %d foot %d act %d\n", T, i, at[i].first, at[i].second, me.slot, me.plan.parks, parkX(me.slot) + starts[0].first - MID, parkY(me.slot) + starts[0].second - MID, me.last, me.abort, me.box.has(me.x, me.y), foot, act[i]);
      if (trace && me.abort && was[i] == CREW && !aborted[i]) { layCrates(); fprintf(stderr, "T%d crate at %d,%d cut slot at", T, me.cx + baseX + starts[0].first - MID, me.cy + baseY + starts[0].second - MID); for (int q = 0; q < 4; q++) { auto &z = shapes[me.plan.crate[me.turn]].slot[me.stand[me.leg] / 4][me.stand[me.leg] % 4][q]; fprintf(stderr, " %d,%d", me.cx + z[0] + starts[0].first - MID, me.cy + z[1] + starts[0].second - MID); } fprintf(stderr, " begun %d\n", me.begun); }
      if (getenv("CREW") && me.phase == CREW && T >= atoi(getenv("CREW")) && (T < atoi(getenv("CREW")) + 12 || T % 40 < 2)) fprintf(stderr, "T%d crew %d at %d,%d on %d turn %d pack %d last %d abort %d act %d slot %d leg %d/%d pushed %d len %d begun %d foot %d stand %d crate %d,%d home %d\n", T, i, at[i].first, at[i].second, opened ? floorAt(me.x, me.y) : -1, me.turn, me.plan.pack, me.last, me.abort, act[i], me.slot, me.leg, me.legs, me.pushed, me.len[me.leg], me.begun, foot, me.stand[me.leg], me.cx + baseX + starts[0].first - MID, me.cy + baseY + starts[0].second - MID, 0);
      if (trace && me.phase == SPARE && !me.plan.crates && was[i] != SPARE) { fprintf(stderr, "T%d places of %d:", T, i); for (int q = 0; q < me.plan.parks; q++) fprintf(stderr, " %d,%d", parkX(q) + starts[0].first - MID, parkY(q) + starts[0].second - MID); fprintf(stderr, "\n"); }
      if (getenv("SITE") && me.phase == DEPOT && T % 100 == 0) fprintf(stderr, "T%d site ant %d role %d at %d,%d knows %d: %d,%d docked %d\n", T, i, ex.role, at[i].first, at[i].second, ex.site, ex.px + starts[0].first - MID, ex.py + starts[0].second - MID, ex.docked);
      wasRole[i] = ex.role;
#endif
      if (trace && me.abort && was[i] == CREW && !aborted[i]++) fprintf(stderr, "T%d ABORT line %d ant %d at %d,%d turn %d leg %d pushed %d slot %d last %d pack %d/%d\n", T, DEP(abortLine) + 0, i, at[i].first, at[i].second, me.turn, me.leg, me.pushed, me.slot, me.last, DEP(me.plan.pack) + 0, DEP(me.plan.packs) + 0);
      if (!epochs && !trouble && (me.abort || DEP((me.phase == DEPOT && ex.role == HOST && me.why) ||) 0)) trouble = T;
      was[i] = me.phase;
      if (T % 256 > 4 && T > 1 && me.phase != HALT) desync += me.epoch != (epochs & 15);  // believes in a reset that never was, or missed one
    }
    for (int j = 0; j < n; j++) memories[j] = now[j];
    holders = std::max(holders, seats);
    if (!released && !dissolved) { for (int j = 0; j < w * h; j++) lost += kept[j] && !keptNow[j]; kept = keptNow; }
    if (getenv("DUMP")) for (int i = 0; i < n; i++) { fprintf(stderr, "dump %d %d %d %d", T, i, at[i].first, at[i].second); fprintf(stderr, "\n"); }
    if (breakAt && T == breakAt) { for (int i = 0; i < n; i++) { current = i; me = State{}; DEP(ex = Extra{};) Reader<ants::Memory> r{memory}; fields(r, me); DEP(if (me.phase == DEPOT) extra(r, ex);) std::vector<int> bytes; for (int k = 0; k < me.size; k++) { int b; r(b, 8); bytes.push_back(b); }
        me.act = RESET; 
        Writer q; fields(q, me); DEP(if (me.phase == DEPOT) extra(q, ex);) for (int b : bytes) q(b, 8); memory.clear(); for (int k = 0; k * 31 < q.at; k++) { char c[2] = {KEYS[k], 0}; memory[c] = (int)outgoing[k]; } }
      for (auto &a : act) a = reset(); }
    int resets = 0, all = 0; std::vector<int> dir(n, -1);
    for (int i = 0; i < n; i++) {
      for (int k = 0; k < 4; k++) if (act[i] == move("NESW"[k])) dir[i] = k;
      for (int c = 0; c < 10; c++) if (act[i] == paint(c)) { colour[at[i].second][at[i].first] = c; paints++; }
      resets += act[i] == reset(); all += act[i] == done();
    }
    if (trace && T % 256 == 0 && resets && resets < n) { fprintf(stderr, "T%d vote %d of %d, not:", T, resets, n); for (int i = 0; i < n; i++) if (act[i] != reset()) fprintf(stderr, " %d:%d.%d(%d,%d)", i, was[i], wasRole[i], at[i].first, at[i].second); fprintf(stderr, "\n"); }
    if (trace && T % 50 == 7) { bool good = true; for (auto &c : crate) for (auto &p : c.tiles) good = good && tile(p.first, p.second) & GOAL; if (good) { fprintf(stderr, "T%d all home, not done():", T); for (int i = 0; i < n; i++) if (act[i] != done()) fprintf(stderr, " %d:%d.%d(%d,%d)", i, was[i], wasRole[i], at[i].first, at[i].second); fprintf(stderr, "\n"); } }
    if (getenv("CREW") && T == atoi(getenv("CREW"))) for (size_t c = 0; c < crate.size(); c++) { fprintf(stderr, "T%d board crate %d:", T, (int)c); for (auto &p : crate[c].tiles) fprintf(stderr, " %d,%d", p.first, p.second); fprintf(stderr, "\n"); }
    if (T % 256 == 0 && resets) { tries.back().windows++; tries.back().best_vote = std::max(tries.back().best_vote, resets); }
    if (T % 256 == 0 && trouble && !epochs) { votes++; bestVote = std::max(bestVote, resets); }
    asked += resets; bool again = resets == n && before; before = resets == n;
    if (again) for (auto &r : colour) for (int &c : r) c = -1;
    if (all == n) { bool good = true; for (auto &c : crate) for (auto &p : c.tiles) good = good && tile(p.first, p.second) & GOAL; if (good) solved = T; else early = T; break; }
    if (resets == n) { at = starts; crate = begin; if (!again) { epochs++; tries.back().to = T; tries.push_back({}); tries.back().from = T; if (!firstReset) firstReset = T; if (trace) fprintf(stderr, "T%d RESET\n", T); } std::fill(kept.begin(), kept.end(), 0); ready = handed = pushing = dissolved = released = 0; std::fill(met.begin(), met.end(), 0); lively = T; continue; }
    if (trace && T % atoi(argv[1]) == 0) { fprintf(stderr, "@%d", T); for (int i = 0; i < n; i++) fprintf(stderr, " %d:%d.%d(%d,%d)", i, was[i], wasRole[i], at[i].first, at[i].second); fprintf(stderr, "\n"); }
    for (size_t c = 0; c < crate.size(); c++) for (int k = 0; k < 4; k++) {
      std::vector<int> team; for (int i = 0; i < n; i++) if (dir[i] == k) { int x = at[i].first + DX[k], y = at[i].second + DY[k]; if (x >= 0 && y >= 0 && x < w && y < h && cell[y][x] == 2 + (int)c) team.push_back(i); }
      if (team.size() < 4) continue;
      bool free = true; for (auto &p : crate[c].tiles) { int q = cell[p.second + DY[k]][p.first + DX[k]]; free = free && (!q || q == 2 + (int)c);
        if (q >= 100) { Attempt &a = tries.back(); a.blocked++; a.blocker = q - 100; a.blocker_phase = was[q - 100]; a.blocker_role = wasRole[q - 100]; a.block_x = p.first + DX[k]; a.block_y = p.second + DY[k]; } }
      if (!free) continue;
      for (auto &p : crate[c].tiles) { p.first += DX[k]; p.second += DY[k]; }
      for (int i : team) { at[i].first += DX[k]; at[i].second += DY[k]; dir[i] = -1; } moved_ = true; lively = T; break;
    }
    std::set<std::pair<int, int>> taken(at.begin(), at.end()); for (auto &c : crate) for (auto &p : c.tiles) taken.insert(p);
    for (int i = 0; i < n; i++) if (dir[i] >= 0) { int x = at[i].first + DX[dir[i]], y = at[i].second + DY[dir[i]]; if (x < 0 || y < 0 || x >= w || y >= h || cell[y][x] || taken.count({x, y})) continue; at[i] = {x, y}; taken.insert(at[i]); }
  }
  int homeCrates = 0; for (auto &c : crate) { bool g = true; for (auto &p : c.tiles) g = g && tile(p.first, p.second) & GOAL; homeCrates += g; }
  tries.back().to = T; std::string story;
  for (Attempt &a : tries) {
    story += story.empty() ? "{" : ", {"; const char *comma = "";
    auto put = [&](const char *k, int v) { if (v) { story += std::string(comma) + "\"" + k + "\": " + std::to_string(v); comma = ", "; } };
#define PUT(f) put(#f, a.f)
    PUT(from); PUT(host); PUT(ready); PUT(handed); PUT(pushing); PUT(last_pack); PUT(packs); PUT(failed); PUT(abort); PUT(abort_line); if (a.abort) PUT(abort_ant); PUT(abort_pack); PUT(no_route); PUT(best_vote); PUT(windows); PUT(misplaced); PUT(astray); if (a.misplaced) PUT(misplaced_ant); PUT(trips); PUT(gap); PUT(blocked); if (a.blocked) { PUT(blocker); PUT(blocker_phase); PUT(blocker_role); PUT(block_x); PUT(block_y); } PUT(to); story += "}";
  }
  if (T > turns) T = turns;                       // the loop has counted one too many: the engine stops at the limit
  printf("{\"task\": %d, \"ants\": %d, \"solved\": %d, \"early_done\": %d, \"stopped\": %d, \"paints\": %d, \"turns\": %d, \"switched\": %d, \"ready\": %d, \"handed_out\": %d, \"pushing\": %d, \"packs\": %d, \"holders\": %d, \"trips\": %d, \"resets\": %d, \"first_reset\": %d, \"desync\": %d, \"trouble\": %d, \"votes\": %d, \"best_vote\": %d, \"aborts\": %d, \"lost\": %d, \"wrong\": %d, \"misplaced\": %d, \"shed\": %d, \"relocated\": %d, \"invalid\": %d, \"failed\": %d, \"full_wait\": %d, \"crates_home\": %d, \"crates\": %d, \"peak_bytes\": %d, \"short_differs\": %d, \"slowest_ms\": %.0f, \"mean_ms\": %.3f, \"hash\": \"%llx\", \"actions\": \"%llx\", \"attempts\": [%s]}\n",
         t, n, solved, early, stopped, paints, T, switched, ready, handed, pushing, packs, holders, trips, epochs, firstReset, desync, trouble, votes, bestVote, aborts, lost, wrong, misplaced, sheds, relocated, bad, failed, fullWait, homeCrates, (int)crate.size(), peak, short_differs, slowest, total / calls, sum, played, story.c_str());
}
