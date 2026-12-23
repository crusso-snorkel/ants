// Offline feasibility search for whole Sokoban maps with true crate shapes; the crew counts as one connected group. No game is played.
// One state: where every crate is, and which area the crew can walk in. One move: one push by four ants, on any four reachable places of a side.
// stdin per board: "name W H crates WEIGHT SWITCH LIMIT", wall rows, per crate: kind n x y gx gy and n pairs u v; crew x y.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>
using namespace std;
constexpr int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
int W, H, N; bool wall[128 * 128];
struct Kind { vector<int> u, v; vector<int> su[4], sv[4]; vector<int> h; vector<vector<int>> per; vector<pair<int, int>> goals; };
vector<Kind> K; int kind[12];
struct Node { uint16_t c[10]; uint16_t area, last; int g, back; };
int main() {
  char name[64], line[512]; double weight; int sw, limit;
  while (scanf("%63s %d %d %d %lf %d %d", name, &W, &H, &N, &weight, &sw, &limit) == 7) {
    for (int y = 0; y < H; y++) { scanf("%511s", line); for (int x = 0; x < W; x++) wall[y * W + x] = line[x] == '#'; }
    K.assign(N, {}); Node s{}; int kinds = 0;
    for (int i = 0; i < N; i++) {
      int k, n, x, y, gx, gy; scanf("%d %d %d %d %d %d", &k, &n, &x, &y, &gx, &gy); kind[i] = k; kinds = max(kinds, k + 1); s.c[i] = y * W + x; bool fresh = K[k].u.empty();
      for (int j = 0; j < n; j++) { int u, v; scanf("%d %d", &u, &v); if (fresh) { K[k].u.push_back(u); K[k].v.push_back(v); } }
      K[k].goals.push_back({gx, gy});
    }
    int hx, hy; scanf("%d %d", &hx, &hy); auto t0 = chrono::steady_clock::now();
    auto isWall = [&](int x, int y) { return x < 0 || y < 0 || x >= W || y >= H || wall[y * W + x]; };
    for (int k = 0; k < kinds; k++) {
      Kind &q = K[k]; auto has = [&](int u, int v) { for (size_t j = 0; j < q.u.size(); j++) if (q.u[j] == u && q.v[j] == v) return true; return false; };
      for (int d = 0; d < 4; d++) for (size_t j = 0; j < q.u.size(); j++) { int u = q.u[j] - DX[d], v = q.v[j] - DY[d]; if (!has(u, v) && !has(u - DX[d], v - DY[d])) { q.su[d].push_back(u); q.sv[d].push_back(v); } }
      auto fits = [&](int x, int y) { for (size_t j = 0; j < q.u.size(); j++) if (isWall(x + q.u[j], y + q.v[j])) return false; return true; };
      q.h.assign(W * H, 9999); q.per.clear();
      for (auto [gx, gy] : q.goals) {                     // pulls from every goal on its own; 9999 is a place from which it cannot be reached
        vector<int> h(W * H, 9999), todo; h[gy * W + gx] = 0; todo.push_back(gy * W + gx);
        for (size_t i = 0; i < todo.size(); i++) for (int d = 0; d < 4; d++) {
          int x = todo[i] % W - DX[d], y = todo[i] / W - DY[d]; if (x < 0 || y < 0 || x >= W || y >= H || h[y * W + x] < 9999 || !fits(x, y)) continue;
          int c = 0; for (size_t j = 0; j < q.su[d].size(); j++) c += !isWall(x + q.su[d][j], y + q.sv[d][j]);
          if (c >= 4) { h[y * W + x] = h[todo[i]] + 1; todo.push_back(y * W + x); }
        }
        for (int i = 0; i < W * H; i++) q.h[i] = min(q.h[i], h[i]);
        q.per.push_back(h);
      }
    }
    vector<char> occ(W * H); vector<int> dist(W * H), q(W * H); int tail = 0;
    auto lay = [&](const Node &n) { for (int i = 0; i < W * H; i++) occ[i] = wall[i]; for (int i = 0; i < N; i++) for (size_t j = 0; j < K[kind[i]].u.size(); j++) occ[n.c[i] + K[kind[i]].v[j] * W + K[kind[i]].u[j]] = 2 + i; };
    auto flood = [&](int from) { fill(dist.begin(), dist.end(), -1); int low = from, head = 0; tail = 0; q[tail++] = from; dist[from] = 0; while (head < tail) { int a = q[head++]; low = min(low, a); for (int o : {-W, 1, W, -1}) if (!occ[a + o] && dist[a + o] < 0) { dist[a + o] = dist[a] + 1; q[tail++] = a + o; } } return low; };
    auto heur = [&](const Node &n) {                     // the cheapest assignment of crates to goals of their kind
      int sum = 0;
      for (int k = 0; k < kinds; k++) {
        int m = K[k].goals.size(), at = 0; vector<int> best(1 << m, 9999); best[0] = 0;
        for (int i = 0; i < N; i++) if (kind[i] == k) { for (int set = (1 << m) - 1; set >= 0; set--) if (__builtin_popcount(set) == at + 1) { int b = 9999; for (int g = 0; g < m; g++) if (set >> g & 1) b = min(b, best[set ^ 1 << g] + K[k].per[g][n.c[i]]); best[set] = b; } at++; }
        if (best[(1 << m) - 1] >= 9999) return 9999; sum += best[(1 << m) - 1];
      }
      return sum; };
    vector<Node> all; unordered_map<string, int> seen; priority_queue<pair<double, int>, vector<pair<double, int>>, greater<>> open;
    auto key = [&](const Node &n) { uint16_t a[11]; copy(n.c, n.c + N, a); for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) if (kind[i] == kind[j] && a[j] < a[i]) swap(a[i], a[j]); a[N] = n.area; return string((char *)a, 2 * N + 2); };
    lay(s); s.area = flood(hy * W + hx); s.back = -1; s.last = 99; s.g = 0; all.push_back(s); seen[key(s)] = 0; open.push({weight * heur(s), 0}); int done = -1, popped = 0;
    if (heur(s) >= 9999) printf("{\"task\": \"%s\", \"note\": \"a crate starts on a dead place\"}\n", name);
    while (!open.empty() && popped < limit) {
      auto [f, at] = open.top(); open.pop(); Node n = all[at]; if (seen[key(n)] != at) continue; popped++;
      bool ok = heur(n) == 0;
      if (ok) { done = at; break; }
      lay(n); flood(n.area); vector<int> mine = dist;
      for (int i = 0; i < N; i++) for (int d = 0; d < 4; d++) {
        Kind &k = K[kind[i]]; int o = DY[d] * W + DX[d], c = 0;
        for (size_t j = 0; j < k.su[d].size(); j++) { int p = n.c[i] + k.sv[d][j] * W + k.su[d][j]; c += p >= 0 && p < W * H && mine[p] >= 0; }
        if (c < 4 || k.h[n.c[i] + o] >= 9999) continue;
        bool free = true; for (size_t j = 0; j < k.u.size() && free; j++) { int p = n.c[i] + o + k.v[j] * W + k.u[j]; free = !occ[p] || occ[p] == 2 + i; }
        if (!free) continue;
        Node m = n; m.c[i] += o; m.back = at; m.last = i; m.g = n.g + 1 + (n.last != i ? sw : 0); lay(m);
        int from = -1; for (size_t j = 0; j < k.su[d].size() && from < 0; j++) { int p = n.c[i] + k.sv[d][j] * W + k.su[d][j]; if (mine[p] >= 0 && !occ[p + o]) from = p + o; }
        if (from < 0) { lay(n); continue; }
        m.area = flood(from); lay(n); int h = heur(m); auto [e, fresh] = seen.try_emplace(key(m), all.size());
        if (!fresh) { if (all[e->second].g <= m.g) continue; e->second = all.size(); }
        all.push_back(m); open.push({m.g + weight * h, (int)all.size() - 1});
      }
    }
    string l; int nl = 0; { vector<int> path; for (int a = done; a > 0; a = all[a].back) path.push_back(a); reverse(path.begin(), path.end());
      for (size_t i = 0; i < path.size(); i++) { const Node &n = all[path[i]]; int c = n.last, d = n.c[c] - all[n.back].c[c]; bool e = i + 1 == path.size(); if (!e) { const Node &m = all[path[i + 1]]; e = m.last != c || m.c[m.last] - n.c[m.last] != d; }
        if (e) l += (l.empty() ? "[" : ", [") + to_string(c) + ", " + to_string(n.c[c] % W) + ", " + to_string(n.c[c] / W) + "]"; } }
    int pushes = 0, runs = 0, turns = 0, last = -1, dir = 0; vector<int> order, ends; for (int a = done; a >= 0 && all[a].back >= 0; a = all[a].back) { pushes++; int i = all[a].last, d = all[a].c[i] - all[all[a].back].c[i]; if (i != last) { runs++; order.push_back(i); ends.push_back(all[a].c[i]); } if (i != last || d != dir) turns++; last = i; dir = d; }
    reverse(order.begin(), order.end()); reverse(ends.begin(), ends.end()); string to; for (size_t i = 0; i < order.size(); i++) to += (i ? ", [" : "[") + to_string(order[i]) + ", " + to_string(ends[i] % W) + ", " + to_string(ends[i] / W) + "]"; string who; for (int i : order) who += char('A' + i);
    printf("{\"task\": \"%s\", \"weight\": %.0f, \"solved\": %s, \"expanded\": %d, \"states\": %zu, \"pushes\": %d, \"journeys\": %d, \"legs\": %d, \"order\": \"%s\", \"seconds\": %.2f, \"switch\": %d, \"to\": [%s], \"each_leg\": [%s]}\n", name, weight, done >= 0 ? "true" : "false", popped, all.size(), pushes, runs, turns, who.c_str(), chrono::duration<double>(chrono::steady_clock::now() - t0).count(), sw, to.c_str(), l.c_str()); fflush(stdout);
  }
}
