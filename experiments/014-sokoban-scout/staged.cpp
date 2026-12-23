// Like solve.cpp, but one goal at a time: a crate on its goal becomes a wall. Goals are tried in the order of a peeled solved board, with backtracking,
// and with 2,000, 20,000 and then 200,000 states a goal. A goal counts as filled only if every other crate can still reach one.
// The heuristic is the way of one crate to that goal, where every other crate in the way costs extra. Same input as solve.cpp.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <functional>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>
using namespace std;
constexpr int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
struct Kind { vector<int> u, v, su[4], sv[4], h; };
struct Node { uint16_t c[10], area; uint8_t last, touched; int g, back; };
int W, H, N; vector<Kind> K; int kind[12];
int main() {
  char name[64], line[512]; int weight, sw, limit;
  if (scanf("%63s %d %d %d %d %d %d", name, &W, &H, &N, &weight, &sw, &limit) != 7) return 1;
  auto t0 = chrono::steady_clock::now(); vector<char> wall(W * H), occ(W * H);
  for (int y = 0; y < H; y++) { scanf("%511s", line); for (int x = 0; x < W; x++) wall[y * W + x] = line[x] == '#'; }
  K.assign(N, {}); Node s{}; vector<pair<int, int>> goals;          // place, kind
  for (int i = 0; i < N; i++) { int k, n, x, y, gx, gy; scanf("%d %d %d %d %d %d", &k, &n, &x, &y, &gx, &gy); kind[i] = k; s.c[i] = y * W + x; bool f = K[k].u.empty(); for (int j = 0; j < n; j++) { int u, v; scanf("%d %d", &u, &v); if (f) { K[k].u.push_back(u); K[k].v.push_back(v); } } goals.push_back({gy * W + gx, k}); }
  int hx, hy; scanf("%d %d", &hx, &hy);
  for (Kind &q : K) { auto has = [&](int u, int v) { for (size_t j = 0; j < q.u.size(); j++) if (q.u[j] == u && q.v[j] == v) return true; return false; };
    for (int d = 0; d < 4; d++) for (size_t j = 0; j < q.u.size(); j++) { int u = q.u[j] - DX[d], v = q.v[j] - DY[d]; if (!has(u, v) && !has(u - DX[d], v - DY[d])) { q.su[d].push_back(u); q.sv[d].push_back(v); } } }
  vector<char> w = wall;                                              // walls and the crates that are done
  auto bad = [&](int x, int y) { return x < 0 || y < 0 || x >= W || y >= H || w[y * W + x]; };
  auto fits = [&](const Kind &q, int at) { for (size_t j = 0; j < q.u.size(); j++) if (bad(at % W + q.u[j], at / W + q.v[j])) return false; return true; };
  auto pulls = [&](const Kind &q, vector<int> from) { vector<int> h(W * H, 9999); for (int a : from) h[a] = 0;   // pushes to the nearest of these places
    for (size_t i = 0; i < from.size(); i++) for (int d = 0; d < 4; d++) { int x = from[i] % W - DX[d], y = from[i] / W - DY[d]; if (x < 0 || y < 0 || h[y * W + x] < 9999 || !fits(q, y * W + x)) continue;
      int c = 0; for (size_t j = 0; j < q.su[d].size(); j++) c += !bad(x + q.su[d][j], y + q.sv[d][j]); if (c >= 4) { h[y * W + x] = h[from[i]] + 1; from.push_back(y * W + x); } } return h; };
  auto put = [&](vector<char> &o, int k, int at, char v) { for (size_t j = 0; j < K[k].u.size(); j++) o[at + K[k].v[j] * W + K[k].u[j]] = v; };
  // Peel: the goal filled last is one whose crate has most room to leave when all others are filled.
  vector<int> seq, left(N); for (int i = 0; i < N; i++) left[i] = i;
  while (!left.empty()) { int best = -1, most = -1; for (int g : left) { w = wall; for (int o : left) if (o != g) put(w, goals[o].second, goals[o].first, 1); auto h = pulls(K[goals[g].second], {goals[g].first}); int n = count_if(h.begin(), h.end(), [](int v) { return v < 9999; }); if (n > most) { most = n; best = g; } } seq.push_back(best); left.erase(find(left.begin(), left.end(), best)); }
  reverse(seq.begin(), seq.end());
  int frozen = 0; long total = 0, peak = 0; int tries = 0; bool okay = false; int area0 = hy * W + hx; vector<int> dist(W * H), q(W * H);
  struct Move { int crate, at; }; vector<Move> plan;
  auto lay = [&](const Node &n) { occ = wall; for (int i = 0; i < N; i++) put(occ, kind[i], n.c[i], 2 + i); };
  auto flood = [&](int from) { fill(dist.begin(), dist.end(), -1); int low = from, head = 0, tail = 0; q[tail++] = from; dist[from] = 0; while (head < tail) { int a = q[head++]; low = min(low, a); for (int o : {-W, 1, W, -1}) if (!occ[a + o] && dist[a + o] < 0) { dist[a + o] = dist[a] + 1; q[tail++] = a + o; } } return low; };
  lay(s); s.area = flood(area0); s.last = 99;
  function<bool(Node, int)> fill_ = [&](Node s, int todo) -> bool {
   if (!todo) return true;
   for (int g : seq) if (todo >> g & 1) {
    if (total > 3000000 || chrono::duration<double>(chrono::steady_clock::now() - t0).count() > 45) return false;
    tries++; const int before = frozen; const size_t planned = plan.size();
    w = wall; for (int i = 0; i < N; i++) if (frozen >> i & 1) put(w, kind[i], s.c[i], 1);
    for (int k = 0; k < N; k++) { vector<int> from; for (size_t j = 0; j < goals.size(); j++) { bool open = goals[j].second == k; for (int i = 0; i < N; i++) if (frozen >> i & 1 && kind[i] == k && s.c[i] == goals[j].first) open = false; if (open) from.push_back(goals[j].first); } if (!K[k].u.empty()) K[k].h = pulls(K[k], from); }
    const int k = goals[g].second; vector<int> own = pulls(K[k], {goals[g].first}), cost(W * H);
    auto heur = [&](const Node &n) {                                   // Dijkstra backwards from the goal; another crate in the way costs 25
      vector<char> o(W * H); for (int i = 0; i < N; i++) if (!(frozen >> i & 1)) put(o, kind[i], n.c[i], 1 + i);
      fill(cost.begin(), cost.end(), 9999); priority_queue<pair<int, int>, vector<pair<int, int>>, greater<>> pq; pq.push({0, goals[g].first}); cost[goals[g].first] = 0;
      auto over = [&](int at) { int set = 0; for (size_t j = 0; j < K[k].u.size(); j++) { int v = o[at + K[k].v[j] * W + K[k].u[j]]; if (v && kind[v - 1] != k) set |= 1 << v; else if (v) set |= 1 << v; } return __builtin_popcount(set); };
      while (!pq.empty()) { auto [c, a] = pq.top(); pq.pop(); if (c > cost[a]) continue; for (int i = 0; i < N; i++) if (!(frozen >> i & 1) && kind[i] == k && n.c[i] == a) return c;
        int extra = 1 + 6 * max(0, over(a) - (c == 0 ? 0 : 0)); for (int d = 0; d < 4; d++) { int b = a - DY[d] * W - DX[d]; if (b < 0 || b >= W * H || own[b] >= 9999) continue; if (c + extra < cost[b]) { cost[b] = c + extra; pq.push({c + extra, b}); } } }
      return 9999; };
    vector<Node> all; unordered_map<string, int> seen; priority_queue<pair<int, int>, vector<pair<int, int>>, greater<>> open;
    auto key = [&](const Node &n) { uint16_t a[11]; copy(n.c, n.c + N, a); for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) if (kind[i] == kind[j] && a[j] < a[i]) swap(a[i], a[j]); a[N] = n.area; return string((char *)a, 2 * N + 2); };
    s.back = -1; s.g = 0; s.touched = 0; all.push_back(s); seen[key(s)] = 0; open.push({0, 0}); int done = -1, popped = 0, who = -1;
    while (!open.empty() && popped < limit) {
      auto [f, at] = open.top(); open.pop(); Node n = all[at]; if (seen[key(n)] != at) continue; popped++;
      for (int i = 0; i < N; i++) if (!(frozen >> i & 1) && kind[i] == k && n.c[i] == goals[g].first) { vector<char> keep = w; put(w, k, n.c[i], 1); vector<vector<int>> alive(N); bool good = true;
        for (int z = 0; z < N && good; z++) if (z != i && !(frozen >> z & 1)) { int kz = kind[z]; if (alive[kz].empty()) { vector<int> from; for (int e = 0; e < N; e++) if (e != g && todo >> e & 1 && goals[e].second == kz) from.push_back(goals[e].first); alive[kz] = pulls(K[kz], from); } good = alive[kz][n.c[z]] < 9999; }
        w = keep; if (good) { done = at; who = i; } } if (done >= 0) break;
      lay(n); flood(n.area); vector<int> mine = dist;
      for (int i = 0; i < N; i++) if (!(frozen >> i & 1)) for (int d = 0; d < 4; d++) { Kind &z = K[kind[i]]; int o = DY[d] * W + DX[d], c = 0;
        for (size_t j = 0; j < z.su[d].size(); j++) { int p = n.c[i] + z.sv[d][j] * W + z.su[d][j]; c += p >= 0 && p < W * H && mine[p] >= 0; } if (c < 4 || z.h[n.c[i] + o] >= 9999) continue;
        bool free = true; for (size_t j = 0; j < z.u.size() && free; j++) { int p = n.c[i] + o + z.v[j] * W + z.u[j]; free = !occ[p] || occ[p] == 2 + i; } if (!free) continue;
        Node m = n; m.c[i] += o; m.back = at; m.last = i; m.touched |= 1 << i; m.g = n.g + 1 + (n.last != i ? sw : 0) + (n.touched >> i & 1 ? 0 : 30); int from = -1; for (size_t j = 0; j < z.su[d].size() && from < 0; j++) { int p = n.c[i] + z.sv[d][j] * W + z.su[d][j]; if (mine[p] >= 0 && !occ[p + o]) from = p; else if (mine[p] >= 0 && occ[p + o] == 2 + i) from = p + o; }
        lay(m); if (from < 0 || occ[from]) { lay(n); continue; } m.area = flood(from); lay(n); auto [e, fresh] = seen.try_emplace(key(m), all.size()); if (!fresh) { if (all[e->second].g <= m.g) continue; e->second = all.size(); }
        int h = heur(m); if (h >= 9999) continue; all.push_back(m); open.push({m.g + weight * h, (int)all.size() - 1}); }
    }
    total += popped; peak = max(peak, (long)all.size()); if (done < 0) continue;
    vector<int> path; for (int a = done; a > 0; a = all[a].back) path.push_back(a); reverse(path.begin(), path.end()); for (int a : path) plan.push_back({all[a].last, all[a].c[all[a].last]});
    Node next = all[done]; frozen |= 1 << who; if (fill_(next, todo & ~(1 << g))) return true; frozen = before; plan.resize(planned);
   }
   return false;
  };
  for (int most : {2000, 20000, 200000}) if (!okay) { limit = most; frozen = 0; plan.clear(); okay = fill_(s, (1 << N) - 1); }
  string j, l; int prev = -1, pd = 0, legs = 0, journeys = 0; vector<int> now(s.c, s.c + N);
  for (size_t i = 0; i < plan.size(); i++) { int c = plan[i].crate, d = plan[i].at - now[c]; bool lastOf = i + 1 == plan.size() || plan[i + 1].crate != c, turn = lastOf || plan[i + 1].at - plan[i].at != d; now[c] = plan[i].at;
    string p = "[" + to_string(c) + ", " + to_string(now[c] % W) + ", " + to_string(now[c] / W) + "]"; if (lastOf) { j += (j.empty() ? "" : ", ") + p; journeys++; } if (turn) { l += (l.empty() ? "" : ", ") + p; legs++; } }
  printf("{\"task\": \"%s\", \"weight\": %d, \"solved\": %s, \"goals_tried\": %d, \"expanded\": %ld, \"most_states\": %ld, \"pushes\": %zu, \"journeys\": %d, \"legs\": %d, \"seconds\": %.2f, \"to\": [%s], \"each_leg\": [%s]}\n", name, weight, okay ? "true" : "false", tries, total, peak, plan.size(), journeys, legs, chrono::duration<double>(chrono::steady_clock::now() - t0).count(), j.c_str(), l.c_str());
}
