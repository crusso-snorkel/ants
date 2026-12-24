// Plays whole games natively, so that all of the solver's code runs under sanitizers.
// stdin: number of games; per game "name W H N TURNS", H rows of tiles, N starts. Tiles: a + code of src/codec.hpp,
// but for crate number i A + 2i, one more if it is on a goal, because crates may touch.
// Then, if it is known, for each crate by its number: *DX DY, from its start to its goal. The game is won if every goal has a crate of its
// own shape right on it, as in the engine. Without them it is enough that all crate tiles lie on goal tiles.
// A name can end in a fault: @lost900 makes ant 1 lose its way in turn 900, @quit900 makes it give up the plan alone, because its patience is at an end, @rest900 leaves
// all four without a plan. They may only happen on Sokoban boards, while a plan is at work: the first such turn from then on.
// Prints per game: name, solved?, turns, most bytes of memory, painted turns, done() calls, resets, reset() calls, phases seen, milliseconds per call.
#include "fake_engine.hpp"
#define player_id kit_player_id                    // the kit reads it once per program; here all ants share one
#include "ants.hpp"
#undef player_id
#define player_id current
#include "../../src/main.cpp"
#include <chrono>
#include <cstring>
#include <set>
#include <vector>
struct Crate { std::vector<std::pair<int, int>> tiles; };
int main() {
  int games;
  if (scanf("%d", &games) != 1) return 1;
  while (games--) {
    static char name[256], line[4096];
    int w, h, n, turns;
    if (scanf("%255s %d %d %d %d", name, &w, &h, &n, &turns) != 5) return 1;
    const char *fault = strchr(name, '@'); int from = fault ? atoi(fault + 5) : 0;
    std::vector<std::string> rows(h);
    for (auto &r : rows) { if (scanf("%4095s", line) != 1) return 1; r = line; }
    std::vector<std::pair<int, int>> starts(n), at;
    for (auto &p : starts) if (scanf("%d %d", &p.first, &p.second) != 2) return 1;
    auto tile = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? (int)WALL : rows[y][x] < 'a' ? FLOOR | CRATE | ((rows[y][x] - 'A') & 1 ? GOAL : 0) : rows[y][x] - 'a'; };
    std::vector<std::vector<int>> owner(h, std::vector<int>(w, -1)), colour(h, std::vector<int>(w, -1));
    std::vector<Crate> begin, crate; std::vector<int> number;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (tile(x, y) & CRATE && owner[y][x] < 0) {
      Crate c; c.tiles.push_back({x, y}); owner[y][x] = (int)begin.size();
      for (size_t i = 0; i < c.tiles.size(); i++) for (int k = 0; k < 4; k++) {
        int a = c.tiles[i].first + DX[k], b = c.tiles[i].second + DY[k];
        if (tile(a, b) & CRATE && (rows[b][a] - 'A') / 2 == (rows[y][x] - 'A') / 2 && owner[b][a] < 0) { owner[b][a] = (int)begin.size(); c.tiles.push_back({a, b}); }
      }
      begin.push_back(c); number.push_back((rows[y][x] - 'A') / 2);
    }
    std::vector<std::pair<int, int>> way; char star;
    while (scanf(" %c", &star) == 1) {
      if (star != '*') { ungetc(star, stdin); break; }
      int a, b; if (scanf("%d %d", &a, &b) != 2) return 1;
      way.push_back({a, b});
    }
    std::set<std::set<std::pair<int, int>>> pads;                       // the tiles of each goal
    if (way.size()) for (size_t c = 0; c < begin.size(); c++) {
      std::set<std::pair<int, int>> all;
      for (auto &p : begin[c].tiles) all.insert({p.first + way.at(number[c]).first, p.second + way.at(number[c]).second});
      for (auto &p : all) if (!(tile(p.first, p.second) & GOAL)) { printf("%s: a goal of crate %d is not on the board\n", name, number[c]); return 1; }
      pads.insert(all);
    }
    at = starts; crate = begin;
    for (auto &m : memories) m.clear();
    int peak = 0, paints = 0, dones = 0, epochs = 0, t = 0, joint = 0;
    std::set<int> phases; bool solved = false, before = false; double slowest = 0; int asked = 0;
    for (t = 1; t <= turns && !solved; t++) {
      std::vector<std::vector<int>> cell(h, std::vector<int>(w, 0));       // 0 free, 1 wall, 2 + crate, 100 + ant
      for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) cell[y][x] = (tile(x, y) & 3) == WALL;
      for (size_t c = 0; c < crate.size(); c++) for (auto &p : crate[c].tiles) cell[p.second][p.first] = 2 + (int)c;
      for (int i = 0; i < n; i++) cell[at[i].second][at[i].first] = 100 + i;
      std::vector<std::map<std::string, int>> old(memories, memories + n), now(n);
      std::vector<Action> act(n);
      for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) memories[j] = old[j];
        for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
          int x = at[i].first + u, y = at[i].second + v; FakeTile &f = tiles[12 + 5 * v + u];
          f = FakeTile{};
          if (x < 0 || y < 0 || x >= w || y >= h) { f.object = 1; continue; }
          f.role = tile(x, y) & GOAL ? (int)Tile::Target : 0; f.paint = colour[y][x];
          int c = cell[y][x];
          f.object = c >= 100 ? 4 : c >= 2 ? 2 : c;
          if (c >= 100) f.ant = c - 100;
        }
        current = i; grownPages = addedSize = forms = 0; soko = Soko{}; for (auto &k : nearSoko) k = Soko{}; me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0;
        for (auto &r : grid) for (auto &g : r) g = 0;
        auto t0 = std::chrono::steady_clock::now();
        act[i] = step();
        if (fault && t >= from && me.phase == SOKO && soko.job == PUSHING && (i == 1 || fault[1] == 'r')) {
          if (fault[1] == 'l') { me.phase = LOST; me.why = CONFLICT; me.errors = 1; } else if (fault[1] == 'q') me.last = 1; else soko.job = REST;
          me.act = STAY; act[i] = finish(wait());
          if (i == (fault[1] == 'r' ? n - 1 : 1)) fault = nullptr;
        }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > slowest) slowest = ms;
        phases.insert(me.phase); now[i] = memories[i];
        int size = 1; for (auto &[k, v] : now[i]) size += 4 + (int)k.size() + (int)std::to_string(v).size();
        if (size > peak) peak = size;
      }
      for (int j = 0; j < n; j++) memories[j] = now[j];
      int resets = 0, all = 0;
      std::vector<int> dir(n, -1);
      for (int i = 0; i < n; i++) {
        for (int k = 0; k < 4; k++) if (act[i] == move("NESW"[k])) dir[i] = k;
        for (int c = 0; c < 10; c++) if (act[i] == paint(c)) { colour[at[i].second][at[i].first] = c; paints++; }
        resets += act[i] == reset(); all += act[i] == done(); dones += act[i] == done();
      }
      asked += resets;
      bool again = resets == n && before;
      before = resets == n;
      if (again) for (auto &r : colour) for (int &c : r) c = -1;     // only a second reset in a row clears paint
      if (all == n) {
        joint++; solved = true;
        for (auto &c : crate) for (auto &p : c.tiles) solved = solved && tile(p.first, p.second) & GOAL;
        for (auto &c : crate) if (way.size()) solved = solved && pads.count({c.tiles.begin(), c.tiles.end()});
        break;
      }
      if (resets == n) { at = starts; crate = begin; epochs += !again; continue; }
      for (size_t c = 0; c < crate.size(); c++) for (int k = 0; k < 4; k++) {   // crates first
        std::vector<int> team;
        for (int i = 0; i < n; i++) if (dir[i] == k) {
          int x = at[i].first + DX[k], y = at[i].second + DY[k];
          if (x >= 0 && y >= 0 && x < w && y < h && cell[y][x] == 2 + (int)c) team.push_back(i);
        }
        if (team.size() < 4) continue;
        bool free = true;
        for (auto &p : crate[c].tiles) { int q = cell[p.second + DY[k]][p.first + DX[k]]; free = free && (!q || q == 2 + (int)c); }
        if (!free) continue;
        for (auto &p : crate[c].tiles) { p.first += DX[k]; p.second += DY[k]; }
        for (int i : team) { at[i].first += DX[k]; at[i].second += DY[k]; dir[i] = -1; }
        break;
      }
      std::set<std::pair<int, int>> taken(at.begin(), at.end());
      for (auto &c : crate) for (auto &p : c.tiles) taken.insert(p);
      for (int i = 0; i < n; i++) if (dir[i] >= 0) {
        int x = at[i].first + DX[dir[i]], y = at[i].second + DY[dir[i]];
        if (x < 0 || y < 0 || x >= w || y >= h || cell[y][x] || taken.count({x, y})) continue;
        at[i] = {x, y}; taken.insert(at[i]);
      }
    }
    printf("%s %d %d %d %d %d %d %d ", name, solved, t < turns ? t : turns, peak, paints, dones, epochs, asked);
    for (int p : phases) printf("%d", p);
    printf(" %.0f\n", slowest); fflush(stdout);
    if (peak > 1024 || (joint && !solved)) return 1;
  }
}
