// Plays the rounds of the design on a real board: explore, plan, walk, push, look again. The planner sees only what the ants have seen.
// Every step of every ant and every push is checked against the real board with the engine's rules.
// stdin: "name W H N", wall rows, per crate "n x y gx gy" and n pairs u v (from the upper left corner), four starts.
#ifndef __wasm__
#include "fake_engine.hpp"
#include "ants.hpp"
#include "main.cpp"
#include <chrono>
#include <cstdlib>
#endif
#include "soko.hpp"
#ifndef __wasm__
static unsigned char *soko::growBy(long bytes) { static unsigned char *all = (unsigned char *)malloc(64 << 20); static long at; if (getenv("GROW_MOST") && at + bytes > atol(getenv("GROW_MOST"))) return nullptr; unsigned char *p = all + at; at += bytes; return p; }
#endif
using namespace soko;
struct Real { bool wall[S][S], pad[S][S]; Shape form[MAX_CRATES]; int n, x[MAX_CRATES], y[MAX_CRATES], hx[MAX_CRATES], hy[MAX_CRATES], gx[MAX_CRATES], gy[MAX_CRATES], ant[4][2], start[4][2]; } real;
struct Result { int solved, rounds, resets, legs, accepted, refused, pushes, turnsWalk, turnsPush, turnsExplore, unseenAtEnd, groups, solvedBy, firstLegs, reveals, wrongGuess, blocked, fillRefused, routeRefused, routeSplit, mapMost, legsRoom, cutAt; } out;
static bool under[S][S];
static void layReal() { wipe(under); for (int i : upTo{real.n}) for (int j : upTo{real.form[i].n}) under[real.y[i] + real.form[i].y[j]][real.x[i] + real.form[i].x[j]] = true; }
static void look4() {                                                 // what the four see from where they stand. A crate tile of a crate that is known already tells nothing new
  layReal(); static bool mine[S][S]; wipe(mine); for (int i : upTo{n}) for (int j : upTo{soko::form[i].n}) mine[crate[i].y + soko::form[i].y[j]][crate[i].x + soko::form[i].x[j]] = true;
  for (int i : upTo{4}) for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) { int x = real.ant[i][0] + u, y = real.ant[i][1] + v; know[y][x] = real.wall[y][x] ? WALL : FLOOR | (real.pad[y][x] ? GOAL : 0) | (under[y][x] && !mine[y][x] ? CRATE : 0); }
}
static bool walkable(int x, int y) { return !real.wall[y][x] && !under[y][x]; }
static bool frontier(int x, int y) { for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) if (!know[y + v][x + u]) return true; return false; }
static void sizeNow() {
  Rect q{}; for (int y : upTo{S}) for (int x : upTo{S}) if (know[y][x]) q.add(x, y); for (int y : upTo{q.h}) for (int x : upTo{q.w}) cells[y][x] = know[q.y + y][q.x + x] & ~CRATE; encode(q.w, q.h); int z = codeSize < 0 ? 999 : codeSize; if (z > out.mapMost) out.mapMost = z;
}
static void explore4() {                                              // each to the nearest place from which something unknown can be seen, with one shared map; then back together
  int home[2] = {real.ant[0][0], real.ant[0][1]};
  for (int t = 0; t < 6000; t++) {
    look4(); if (t % 8 == 0) sizeNow(); bool any = false; int was[4][2]; copy(was, real.ant); int aim[4]; 
    for (int i : upTo{4}) { aim[i] = search(real.ant[i][0], real.ant[i][1], [&](int x, int y) { if (!walkable(x, y) || !know[y][x]) return false; for (int e : upTo{4}) if (e != i && was[e][0] == x && was[e][1] == y) return false; return true; }, [&](int x, int y) { if (!frontier(x, y)) return false; for (int e : upTo{i}) if (aim[e] >= 0 && by(x, y, aim[e] % S, aim[e] / S, 3)) return false; return true; });
      if (aim[i] < 0) { if (search(real.ant[i][0], real.ant[i][1], [](int x, int y) { return walkable(x, y) && know[y][x]; }, [&](int x, int y) { return frontier(x, y); }) >= 0) any = true; continue; } any = true; int d = way[aim[i] / S][aim[i] % S]; if (d > 3) continue; int x = was[i][0] + DX[d], y = was[i][1] + DY[d]; bool no = false; for (int e : upTo{4}) no |= (was[e][0] == x && was[e][1] == y) || (e < i && real.ant[e][0] == x && real.ant[e][1] == y);
      if (no) { d = (t + i) & 3; x = was[i][0] + DX[d]; y = was[i][1] + DY[d]; no = !walkable(x, y); for (int e : upTo{4}) no |= (was[e][0] == x && was[e][1] == y) || (e < i && real.ant[e][0] == x && real.ant[e][1] == y); } if (!no) { real.ant[i][0] = x; real.ant[i][1] = y; } }
    if (!any) break; out.turnsExplore++;
  }
  reach(home[0], home[1], [](int x, int y) { return walkable(x, y); }); int far = 0; for (int i : upTo{4}) if (dist[real.ant[i][1]][real.ant[i][0]] > far) far = dist[real.ant[i][1]][real.ant[i][0]]; out.turnsExplore += far;   // the way back, not walked step by step
}
static void setBox(int m = 1) { Rect r{}; for (int y : upTo{S}) for (int x : upTo{S}) if (know[y][x]) r.add(x, y); box = {r.x - m, r.y - m, r.w + 2 * m, r.h + 2 * m}; }
static bool act(const Leg &l, int (*pos)[2]) {                          // one leg on the real board
  const Shape &s = soko::form[l.c]; int side = (l.d + 2) & 3, x = pos[l.c][0], y = pos[l.c][1], t = -1;
  for (int i : upTo{real.n}) if (real.x[i] == x && real.y[i] == y && sameShape(real.form[i], s)) t = i; if (t < 0) { out.wrongGuess++; return false; }
  layReal(); for (int b : upTo{S}) for (int a : upTo{S}) ground_[b][a] = !walkable(a, b);
  int fromAt[4][2]; copy(fromAt, real.ant); copy(crewAt, real.ant); if (!stroll(s, x, y, side, l.g, 3000)) { out.refused++; return false; } copy(real.ant, crewAt);
  { int cur[MAX_CRATES], goal[1][2] = {{x + l.count * DX[l.d], y + l.count * DY[l.d]}}; (void)cur; layReal(); for (int b : upTo{S}) for (int a : upTo{S}) solid[b][a] = real.wall[b][a] || (under[b][a] && !s.has(a - x, b - y));
    bool ok = true; for (int e : upTo{4}) { int fill; ok = ok && fillOrder(s, x, y, s.slot[side][l.g], fromAt[e][0], fromAt[e][1], fill) >= 0; } out.fillRefused += !ok;
#ifndef __wasm__
    static Route rt; if (!planRoute(s, x, y, goal, 1, fromAt[1][0], fromAt[1][1], rt)) out.routeRefused++; else out.routeSplit += rt.legs != 1;
#endif
  }
  for (int k : upTo{l.count}) { (void)k; for (int i : upTo{s.n}) { int u = real.x[t] + DX[l.d] + s.x[i], v = real.y[t] + DY[l.d] + s.y[i]; bool own = s.has(u - real.x[t], v - real.y[t]); bool who = false; for (int e : upTo{4}) who |= real.ant[e][0] == u && real.ant[e][1] == v; if (real.wall[v][u] || (under[v][u] && !own) || who) { out.blocked++; return false; } }
    int pushers = 0; for (int e : upTo{4}) pushers += s.has(real.ant[e][0] + DX[l.d] - real.x[t], real.ant[e][1] + DY[l.d] - real.y[t]); if (pushers != 4) { out.refused++; return false; }
    real.x[t] += DX[l.d]; real.y[t] += DY[l.d]; for (int e : upTo{4}) { real.ant[e][0] += DX[l.d]; real.ant[e][1] += DY[l.d]; } layReal(); out.pushes++; out.turnsPush += 2; }
  pos[l.c][0] = real.x[t]; pos[l.c][1] = real.y[t]; out.accepted++; return true;
}
static bool home() { for (int g : upTo{real.n}) { bool any = false; for (int i : upTo{real.n}) any |= real.x[i] == real.gx[g] && real.y[i] == real.gy[g] && sameShape(real.form[i], real.form[g]); if (!any) return false; } return true; }
static int number_(const char *&p) { while (*p && (*p < '0' || *p > '9')) p++; int v = 0; while (*p >= '0' && *p <= '9') v = v * 10 + *p++ - '0'; return v; }
static int game(const char *&p) {                                      // returns the task, 0 at the end
  while (*p == ' ' || *p == '\n') p++; if (!*p) return 0;
  int task = number_(p), w = number_(p), h = number_(p); wipe(real); wipe(know); wipe(st); wipe(out); n = 0; legCount = 0; walkTurns = 0; real.n = number_(p); const int ox = (S - w) / 2, oy = (S - h) / 2;
  for (int y : upTo{S}) for (int x : upTo{S}) real.wall[y][x] = true;
  for (int y : upTo{h}) { while (*p != '#' && *p != '.') p++; for (int x : upTo{w}) real.wall[oy + y][ox + x] = *p++ == '#'; }
  for (int i : upTo{real.n}) { Shape &s = real.form[i]; s.n = number_(p); real.x[i] = real.hx[i] = ox + number_(p); real.y[i] = real.hy[i] = oy + number_(p); real.gx[i] = ox + number_(p); real.gy[i] = oy + number_(p); for (int j : upTo{s.n}) { s.x[j] = number_(p); s.y[j] = number_(p); s.on[s.y[j]][s.x[j]] = true; if (s.x[j] >= s.w) s.w = s.x[j] + 1; if (s.y[j] >= s.h) s.h = s.y[j] + 1; } findStands(s); for (int j : upTo{s.n}) real.pad[real.gy[i] + s.y[j]][real.gx[i] + s.x[j]] = true; }
  for (int i : upTo{4}) { real.ant[i][0] = real.start[i][0] = ox + number_(p); real.ant[i][1] = real.start[i][1] = oy + number_(p); }
  for (out.rounds = 1; out.rounds <= 12; out.rounds++) {
    explore4(); findPatches(); setBox(); copy(soko::ant, real.ant); legCount = 0; int pos[MAX_CRATES][2]; for (int i : upTo{n}) { pos[i][0] = crate[i].x; pos[i][1] = crate[i].y; }
    Crate before[MAX_CRATES]; copy(before, crate);
    bool full = !unclear && plan();
    if (!full) {                                                       // nothing to work towards: the fewest pushes that let the crew see something new
      copy(crate, before); copy(soko::ant, real.ant); legCount = 0; out.reveals++; setBox(5);   // a crate may be pushed out of what is known
      int all[MAX_CRATES]; for (int i : upTo{n}) all[i] = i;
      if (!n || find(all, n, all, true) != 1) break; toLegs();
    }
    { bool square = true; for (int i : upTo{n}) square = square && soko::form[i].n == 16 && soko::form[i].w == 4; int bits = 8 + (square ? 0 : 2) + (n > 1 ? 32 - __builtin_clz(n - 1) : 0); sizeNow(); int room = (CAPACITY - 314 - 30 * n - 8 * codeSize) / bits; if (!out.legsRoom || room < out.legsRoom) out.legsRoom = room; if (legCount > room) out.cutAt = legCount; }
    if (full) { out.groups = st.groups; out.solvedBy = solvedBy; out.firstLegs = legCount; }
#ifndef __wasm__
    if (getenv("SHOW")) { fprintf(stderr, "round %d full %d crates %d unclear %d pads %d\n", out.rounds, full, n, unclear, findPads()); for (int i : upTo{legCount}) fprintf(stderr, " leg crate %d dir %d count %d group %d\n", legs[i].c, legs[i].d, legs[i].count, legs[i].g); layReal();
      for (int y = box.y; y < box.y + box.h; y++) { for (int x = box.x; x < box.x + box.w; x++) { int k = know[y][x]; char c = !k ? '?' : (k & 3) == WALL ? '#' : k & CRATE ? 'c' : k & GOAL ? '.' : ' '; for (int i : upTo{n}) if (before[i].x <= x && before[i].y <= y && soko::form[i].has(x - before[i].x, y - before[i].y)) c = 'A' + i; for (int e : upTo{4}) if (real.ant[e][0] == x && real.ant[e][1] == y) c = '0' + e; fputc(c, stderr); } fputc('\n', stderr); } }
#endif
    bool good = true; for (int i = 0; i < legCount && good; i++) {
#ifndef __wasm__
      if (getenv("RESET_LEG") && full && !out.resets && i == legCount * atoi(getenv("RESET_LEG")) / 100) { good = false; break; }   // a reset out of the blue, in per cent of the plan
#endif
      good = act(legs[i], pos); out.legs++; }
    if (home()) { out.solved = 1; break; }
    if (full || !good) { if (++out.resets > 3) break; copy(real.x, real.hx); copy(real.y, real.hy); copy(real.ant, real.start); for (int i : upTo{n}) { crate[i].x = crate[i].hx; crate[i].y = crate[i].hy; } }   // the map stays, the crates go back
  }
  layReal(); for (int y : upTo{S}) for (int x : upTo{S}) out.unseenAtEnd += !real.wall[y][x] && !know[y][x]; out.turnsWalk = walkTurns;
  return task;
}
#define ALL(X) X(solved, out.solved) X(rounds, out.rounds) X(reveals, out.reveals) X(resets, out.resets) X(groups, out.groups) X(solved_by_groups, out.solvedBy) X(legs, out.legs) X(accepted, out.accepted) X(refused, out.refused) X(fill_refused, out.fillRefused) X(route_refused, out.routeRefused) X(route_split, out.routeSplit) X(map_bytes_most, out.mapMost) X(legs_that_fit, out.legsRoom) X(plan_too_long, out.cutAt) X(blocked, out.blocked) X(wrong_guess, out.wrongGuess) X(pushes, out.pushes) \
  X(turns_explore, out.turnsExplore) X(turns_walk, out.turnsWalk) X(turns_push, out.turnsPush) X(unseen_at_end, out.unseenAtEnd) X(searches, st.searches) X(expanded_most, st.most) X(expanded_all, st.expanded) X(states_most, st.states) X(bytes_most, st.bytes) X(bytes_grown, st.grown) X(searches_in_scratch, st.inScratch) X(growth_denied, st.denied)
#ifndef __wasm__
int main() {
  std::string in; char part[65536]; size_t q; while ((q = fread(part, 1, sizeof part, stdin)) > 0) in.append(part, q);
  auto env = [](const char *k, int v) { return getenv(k) ? atoi(getenv(k)) : v; }; weight = env("WEIGHT", weight); change = env("CHANGE", change); limitExpand = env("EXPAND", limitExpand); limitBytes = env("BYTES", limitBytes); freezeRule = env("FREEZE", 1); mayGrow = env("GROW", 1);
  const char *p = in.c_str(); auto t0 = std::chrono::steady_clock::now();
  while (int task = game(p)) { printf("{\"task\": %d", task);
#define X(k, v) printf(", \"" #k "\": %d", (int)(v));
    ALL(X)
    printf(", \"seconds\": %.2f}\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); t0 = std::chrono::steady_clock::now(); fflush(stdout); }
}
#endif
#ifdef __wasm__
static unsigned char *soko::growBy(long bytes) { int at = __builtin_wasm_memory_grow(0, bytes >> 16); return at < 0 ? nullptr : (unsigned char *)((unsigned long)at << 16); }
Action step() {                                                       // the ant's number picks the board
  const char *p = BOARDS; for (int i : upTo{player_id}) { (void)i; while (*p && *p != ';') p++; p++; }
  if (!*p) return done(); int task = game(p); memory.clear(); memory["task"] = task;
#define X(k, v) memory[#k] = (int)(v);
  ALL(X)
  return wait();
}
#endif
