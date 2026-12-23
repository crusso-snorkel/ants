// Plays depot.cpp natively with the engine's movement rules and checks every turn what the ants cannot know:
// no kept tile is ever lost, every kept tile is right, every ant in frame 0 is where it thinks it is.
#include <fake_engine.hpp>
#define player_id kit_player_id
#include <ants.hpp>
#undef player_id
#define player_id current
#include "depot.cpp"
#include <algorithm>
#include <chrono>
#include <vector>
int main(int argc, char **argv) {
  bool trace = argc > 1;
  int t, w, h, n, turns; char line[256];
  while (scanf("%d %d %d %d %d", &t, &w, &h, &n, &turns) == 5) {
    std::vector<std::string> rows(h);
    for (auto &r : rows) { if (scanf("%255s", line) != 1) return 1; r = line; }
    std::vector<std::pair<int, int>> starts(n), at; for (auto &p : starts) if (scanf("%d %d", &p.first, &p.second) != 2) return 1;
    at = starts;
    auto tile = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? (int)WALL : rows[y][x] - 'a'; };
    for (auto &m : memories) m.clear();
    std::vector<unsigned char> kept(w * h);
    int peak = 0, lost = 0, wrong = 0, misplaced = 0, overflow = 0, framed = 0, hosted = 0, complete = 0, ready = 0, keepers = 0, errors = 0, trips = 0, drops = 0, peakKeeper = 0, peakHost = 0, conflicts = 0;
    int roleTurns[8] = {}; std::vector<int> was(n); std::vector<std::string> note(n); double slowest = 0, total = 0; int T;
    bool dropping = false; int sheds = 0; int plan = -1, seatedOk = -1, pushTurns = 0, planned = 0, news = 0, most = 0;
    for (T = 1; T <= turns && !ready; T++) {
      std::vector<int> cell(w * h);
      for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) cell[y * w + x] = (tile(x, y) & 3) == WALL ? 1 : tile(x, y) & CRATE ? 2 : 0;
      for (int i = 0; i < n; i++) cell[at[i].second * w + at[i].first] = 100 + i;
      std::vector<std::map<std::string, int>> old(memories, memories + n), now(n);
      std::vector<Action> act(n);
      std::vector<unsigned char> keptNow(w * h);
      int inFrame = 0, seats = 0;
      for (int i = 0; i < n; i++) {
        for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
          int x = at[i].first + u, y = at[i].second + v; FakeTile &f = tiles[12 + 5 * v + u]; f = FakeTile{};
          if (x < 0 || y < 0 || x >= w || y >= h) { f.object = 1; continue; }
          f.role = tile(x, y) & GOAL ? (int)Tile::Target : 0;
          int c = cell[y * w + x]; f.object = c >= 100 ? 4 : c;
          if (c >= 100) f.ant = c - 100;
        }
        memories[i] = old[i];
        current = i; me = State{}; ex = Extra{}; opened = changed = moved = false; baseX = baseY = nears = 0; memset(grid, 0, sizeof grid); planCrates = 0;
        auto t0 = std::chrono::steady_clock::now();
        shed = 0; act[i] = step(); sheds += shed;
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        slowest = std::max(slowest, ms); total += ms;
        now[i] = memories[i]; memories[i] = old[i];
        if (act[i] < 0) { overflow++; if (trace) fprintf(stderr, "role OVERFLOW T%d ant %d role %d was %d state %d map %d legs %d outs %d order %d present %d why %d site %d\n", T, i, ex.role, was[i], stateBits(me), me.size * 8, ex.legs, ex.outs, ex.order, count(me.present), me.why, ex.site); act[i] = 0; }
        int size = 1; for (auto &[k, v] : now[i]) size += 4 + (int)k.size() + (int)std::to_string(v).size();
        peak = std::max(peak, size);
        roleTurns[ex.role]++;
        if (ex.role == WANDER && was[i] > WANDER) errors++;
        if (ex.role == OUT && was[i] == FREE) trips++;
        if (trace && was[i] != ex.role) fprintf(stderr, "role T%d ant %d: %d>%d at (%d,%d) bits %d target (%d,%d) corner (%d,%d) legs %d/%d since %d act %d\n", T, i, was[i], ex.role, me.x - MID, me.y - MID, me.size * 8, ex.tx - MID, ex.ty - MID, ex.wx - MID, ex.wy - MID, ex.at, ex.legs, me.T - ex.since, act[i]);
        if (getenv("WATCH") && atoi(getenv("WATCH")) == i && T >= atoi(getenv("FROM")) && T < atoi(getenv("FROM")) + 6)
          fprintf(stderr, "watch T%d role %d at (%d,%d) act %d site (%d,%d) corner (%d,%d) legs %d/%d docked %d look %d full %d sync %d since %d host %d\n", T, ex.role, me.x - MID, me.y - MID, act[i], ex.px - MID, ex.py - MID, ex.wx - MID, ex.wy - MID, ex.at, ex.legs, ex.docked, ex.look, ex.full, me.sync, T - ex.since, hostInSight());
        was[i] = ex.role;
        if (trace) note[i] = std::string("f") + std::to_string(me.frame) + "b" + std::to_string(me.size * 8) + (ex.role == HOST ? "o" + std::to_string(ex.order) + ">" + std::to_string(ex.who) + "full" + std::to_string(ex.full) + "cell" + std::to_string(ex.cell) + "outs" + std::to_string(ex.outs) + "missing" + std::to_string(hostMissing) + "crates" + std::to_string(hostCrates) : ex.role >= HOME && ex.role < KEEP ? (ex.docked ? "d" : "s") + std::to_string(me.T - ex.since) + "l" + std::to_string(ex.at) + "/" + std::to_string(ex.legs) : ex.full ? "F" : "") + (ex.cell ? "[" + std::to_string(ex.x0) + "-" + std::to_string(ex.x1) + "," + std::to_string(ex.y0) + "-" + std::to_string(ex.y1) + "]" : "");
        if (ex.role == HOST) { peakHost = std::max(peakHost, size); drops += ex.order == DROP && !dropping; if (trace && ex.order == DROP && !dropping) { fprintf(stderr, "drop T%d of ant %d cell %d :", T, ex.who, ex.cell); for (int j = 0; j < nears; j++) if (nx[j].role == KEEP || near[j].s.id == ex.who) fprintf(stderr, " %d:%d%s b%d [%d-%d,%d-%d]", near[j].s.id, nx[j].role, nx[j].full ? "F" : "", near[j].s.size * 8, nx[j].x0, nx[j].x1, nx[j].y0, nx[j].y1); fprintf(stderr, "\n"); }
          if (trace && ex.order == DROP && !dropping) for (int j = 0; j < nears; j++) if (near[j].s.id == ex.who && openNeighbour(j)) for (int y = 0; y < near[j].s.box.h; y++) for (int x = 0; x < near[j].s.box.w; x++) if (cells[y][x]) {
            int fx = near[j].s.box.x + x, fy = near[j].s.box.y + y, a = fx + starts[0].first - MID, b = fy + starts[0].second - MID, v = cells[y][x];
            if (tile(a, b) != v) fprintf(stderr, "  bad tile (%d,%d) is %d, load says %d\n", a, b, tile(a, b), v);
            else if (!kept[b * w + a]) fprintf(stderr, "  not kept (%d,%d) = %d, frame (%d,%d)\n", a, b, v, fx, fy);
          }
          dropping = ex.order == DROP; }
        if (ex.role == KEEP) peakKeeper = std::max(peakKeeper, size);
        if (ex.role == HOST) { if (!hosted) hosted = T; if (ex.complete && !complete) complete = T; if (!ex.complete) complete = 0; if (ex.ready && !ready) { ready = T; plan = planOk; seatedOk = planSeated; pushTurns = planTurns; planned = planCrates; } }
        // me counts in the frame again. Frame 0 has ant 0's start at (MID, MID).
        int dx = starts[0].first - MID, dy = starts[0].second - MID;
        inFrame += me.frame == 0;
        int movedTo = me.act == WALK ? 0 : 1;
        if (me.frame == 0 && movedTo && (me.x + dx != at[i].first || me.y + dy != at[i].second)) misplaced++;
        if (me.frame == 0 && ex.role >= KEEP && ex.cell) {
          seats++;
          memcpy(code, raw, me.size); codeSize = me.size; decode(me.box.w, me.box.h);
          for (int y = 0; y < me.box.h; y++) for (int x = 0; x < me.box.w; x++) if (cells[y][x] && inCell(ex, me.box.x + x, me.box.y + y)) {
            int a = me.box.x + x + dx, b = me.box.y + y + dy, real = tile(a, b);
            if (real != cells[y][x]) wrong++;
            if (a >= 0 && b >= 0 && a < w && b < h) keptNow[b * w + a] = 1;
          }
        }
      }
      for (int j = 0; j < n; j++) memories[j] = now[j];
      if (inFrame == n && !framed) framed = T;
      keepers = std::max(keepers, seats);
      for (int j = 0; j < w * h; j++) lost += kept[j] && !keptNow[j];
      kept = keptNow;
      int mass = (int)std::count(kept.begin(), kept.end(), 1) + 1000 * inFrame + 1000 * trips;   // stuck for good?
      if (mass > most) { most = mass; news = T; }
      if (T - news > 2500) { T++; break; }
      int resets = 0; for (Action a : act) resets += a == reset();
      if (resets == n) { at = starts; std::fill(kept.begin(), kept.end(), 0); framed = hosted = complete = 0; continue; }
      std::vector<char> taken(w * h);
      for (auto &p : at) taken[p.second * w + p.first] = 1;
      for (int i = 0; i < n; i++) for (int k = 0; k < 4; k++) if (act[i] == move("NESW"[k])) {
        int x = at[i].first + DX[k], y = at[i].second + DY[k];
        if (x < 0 || y < 0 || x >= w || y >= h || cell[y * w + x] || taken[y * w + x]) { if (cell[y * w + x] < 100) conflicts++; continue; }
        at[i] = {x, y}; taken[y * w + x] = 1;
      }
      if (getenv("DUMP") && T % atoi(getenv("DUMP")) == 0) for (int i = 0; i < n; i++) {   // to compare with a replay of the real engine
        fprintf(stderr, "dump %d %d %d %d", T, i, at[i].first, at[i].second);
        for (const auto &[k, v] : memories[i]) fprintf(stderr, " %s=%d", std::string(k).c_str(), (int)v);
        fprintf(stderr, "\n");
      }
      if (trace && T % 200 == 0) {
        fprintf(stderr, "%d T%d kept %d frame0 %d :", t, T, (int)std::count(kept.begin(), kept.end(), 1), inFrame);
        for (int i = 0; i < n; i++) fprintf(stderr, " %d%s(%d,%d)", was[i], note[i].c_str(), at[i].first - starts[0].first, at[i].second - starts[0].second);
        fprintf(stderr, "\n");
      }
    }
    if (trace && !complete) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (tile(x, y) == FLOOR || tile(x, y) == (FLOOR | GOAL)) {
      if (kept[y * w + x]) for (int k = 0; k < 4; k++) { int a = x + DX[k], b = y + DY[k]; if (a >= 0 && b >= 0 && a < w && b < h && !kept[b * w + a]) fprintf(stderr, "open (%d,%d)->(%d,%d) is %d\n", x, y, a, b, tile(a, b)); }
    }
    int tilesKept = 0, sum = 0; for (unsigned char k : kept) tilesKept += k;
    for (int r : roleTurns) sum += r;
    printf("{\"task\": %d, \"ants\": %d, \"hosted\": %d, \"all_in_frame0\": %d, \"map_complete\": %d, \"ready\": %d, \"holders\": %d, \"trips\": %d, \"drops\": %d, \"relocated\": %d, "
           "\"kept_tiles\": %d, \"lost\": %d, \"wrong\": %d, \"misplaced\": %d, \"overflow\": %d, \"shed\": %d, \"peak_bytes\": %d, \"peak_keeper\": %d, \"peak_host\": %d, \"plan_ok\": %d, \"plan_seated\": %d, \"push_turns\": %d, \"plan_crates\": %d, \"ended\": %d, \"slowest_ms\": %.1f, \"mean_ms\": %.3f}\n",
           t, n, hosted, framed, complete, ready, keepers, trips, drops, errors, tilesKept, lost, wrong, misplaced, overflow, sheds, peak, peakKeeper, peakHost, plan, seatedOk, pushTurns, planned, T - 1, slowest, total / sum);
    fflush(stdout);
  }
}
