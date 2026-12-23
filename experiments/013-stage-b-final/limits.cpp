// Ants of another family, beyond a maze's limits: many IDs, far places. Built with -DTEST_ROAM, so they walk as far as they can.
// Every turn an all-seeing checker compares what each ant remembers with the real board: ID, family, position, and for ants in
// sight also what their memory says of ID and position. stdin: w h ants turns, rows ('#' wall, 'B' block, 'I' input tile, '.' floor), starts.
#include <fake_engine.hpp>
#define player_id kit_player_id
#include <ants.hpp>
#undef player_id
#define player_id current
#include PROGRAM
#include <algorithm>
#include <cstring>
#include <iostream>
#include <set>
#include <vector>
int main() {
  int w, h, n, turns; std::cin >> w >> h >> n >> turns;
  std::vector<std::string> m(h); for (auto &r : m) std::cin >> r;
  std::vector<std::pair<int, int>> at(n), start; for (auto &p : at) std::cin >> p.first >> p.second; start = at;
  std::vector<int> known(n, 0), far(n, 0); long wrong = 0, halted = 0, pairs = 0, badPairs = 0; int peak = 0, all = 0, highest_ = 0, turnAll = 0;
  for (int T = 1; T <= turns; T++) {
    std::set<std::pair<int, int>> busy(at.begin(), at.end()); std::vector<std::map<std::string, int>> old(memories, memories + n), now(n); std::vector<Action> act(n);
    std::map<std::pair<int, int>, int> who; for (int i = 0; i < n; i++) who[at[i]] = i;
    for (int i = 0; i < n; i++) {
      for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
        int x = at[i].first + u, y = at[i].second + v; FakeTile &f = tiles[12 + 5 * v + u]; f = FakeTile{};
        if (x < 0 || y < 0 || x >= w || y >= h) { f.object = 1; continue; }
        char c = m[y][x]; f.paint = -1; f.role = c == 'I' ? (int)Tile::Input : 0; f.object = c == '#' ? 1 : c == 'B' ? (int)Object::BlockB : 0;
        if (auto q = who.find({x, y}); q != who.end()) { f.object = 4; f.ant = q->second; }
      }
      current = i; me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; memset(grid, 0, sizeof grid); ex = Extra{};
      act[i] = step(); now[i] = memories[i]; memories[i] = old[i];
      int size = 1; for (auto &[k, v] : now[i]) size += 4 + (int)k.size() + (int)std::to_string(v).size(); peak = std::max(peak, size);
      const int mid = LIMITS[me.family].mid; known[i] = me.family; halted += me.phase == HALT;
      wrong += me.id != i || (me.family < PIANO && me.frame > 29 ? false : me.x + baseX - mid != at[i].first - start[me.family < PIANO ? me.frame : i].first || me.y + baseY - mid != at[i].second - start[me.family < PIANO ? me.frame : i].second);
      for (int j = 0; j < nears; j++) { const State &o = near[j].s; int q = who[{at[i].first + near[j].u, at[i].second + near[j].v}]; pairs++;
        badPairs += o.id != q || (o.act == STAY && (o.family >= PIANO || o.frame < 30) && (o.x - LIMITS[o.family].mid != at[q].first - start[o.family < PIANO ? o.frame : q].first || o.y - LIMITS[o.family].mid != at[q].second - start[o.family < PIANO ? o.frame : q].second)); }
      int heard = __builtin_popcount(me.roster) + __builtin_popcount(me.high); all = std::max(all, heard); if (heard == n && !turnAll) turnAll = T;
      if (me.high) highest_ = std::max(highest_, 59 - __builtin_clz(me.high) + 2);
      far[i] = std::max({far[i], std::abs(at[i].first - start[i].first), std::abs(at[i].second - start[i].second)});
    }
    for (int i = 0; i < n; i++) memories[i] = now[i];
    for (int i = 0; i < n; i++) for (int k = 0; k < 4; k++) if (act[i] == move("NESW"[k])) {
      std::pair<int, int> to{at[i].first + DX[k], at[i].second + DY[k]};
      if (to.first < 0 || to.second < 0 || to.first >= w || to.second >= h || m[to.second][to.first] == '#' || m[to.second][to.first] == 'B' || busy.count(to)) break;
      at[i] = to; busy.insert(to); break;
    }
  }
  int fam[4] = {}; for (int f : known) fam[f]++;
  printf("{\"ants\": %d, \"families\": [%d, %d, %d, %d], \"halted\": %ld, \"wrong_own\": %ld, \"neighbour_reads\": %ld, \"wrong_neighbour\": %ld, \"most_ids_heard\": %d, \"all_heard_at\": %d, \"farthest\": %d, \"highest_id\": %d, \"peak_bytes\": %d}\n",
         n, fam[0], fam[1], fam[2], fam[3], halted, wrong, pairs, badPairs, all, turnAll, *std::max_element(far.begin(), far.end()), highest_, peak);
}
