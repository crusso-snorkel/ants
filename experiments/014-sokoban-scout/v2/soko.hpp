// The proposed Sokoban pipeline, offline: what four ants have seen, telling crates and goals apart, groups, a packed search, legs, and the walk between legs.
// Uses Shape and findStands() of src/ as they are. No std library and grown memory, so that the same file runs natively and in the kit's WebAssembly.
#pragma once
namespace soko {
struct Crate { int kind, x, y, hx, hy; };                             // corner now, and at the start
static Crate crate[MAX_CRATES]; static Shape form[MAX_CRATES]; static int n;       // form[i]: shape of crate i, with the stands of findStands()
static int gx[MAX_CRATES], gy[MAX_CRATES], gkind[MAX_CRATES], goalsFound;
static unsigned char know[S][S];                                      // FLOOR, WALL, GOAL; 0 = never seen; CRATE = crate tile that belongs to no known crate yet
static int ant[4][2];
struct Leg { unsigned char c, d, g, count; };
static Leg legs[1024]; static int legCount;
struct Stats { int expanded, states, bytes, grown, searches, most, groups, inScratch, denied; } st;
static int limitExpand = 400000, weight = 8, change = 20; static long limitBytes = 12L << 20; static bool freezeRule = true, mayGrow = true;

// ---- Memory: first the planner's scratch, then memory grown 32 pages at a time ----
static unsigned char *base; static long used, room; static bool grownNow; static unsigned char *arena; static long arenaSize;
static unsigned char *growBy(long bytes);                               // the end of memory, or null. Native and WebAssembly differ
inline bool need(long bytes) {
  while (used + bytes > room) {
    if (!grownNow || room + (2 << 20) > limitBytes) return false;
    if (room + (2 << 20) > arenaSize) { unsigned char *p = growBy(2 << 20); if (!p) { st.denied++; return false; } if (!arena) arena = base = p; arenaSize += 2 << 20; }
    room += 2 << 20;
  }
  return true;
}
inline unsigned get32(const unsigned char *p) { unsigned v; __builtin_memcpy(&v, p, 4); return v; }
inline void put32(unsigned char *p, unsigned v) { __builtin_memcpy(p, &v, 4); }

// ---- Boards while searching ----
static unsigned char ground_[S][S];                                       // 0 free, 1 wall or fixed or unknown, 2 + slot: a crate that may move; 128: never seen (a crate may enter, an ant may not)
static unsigned short mark_[S][S], stamp; static unsigned short line[S * S]; static Rect box;
inline int flood(int x, int y, int *cells = nullptr) {                // marks the area; returns its first cell in reading order
  if (!++stamp) { wipe(mark_); stamp = 1; }
  int head = 0, tail = 0, low = y * S + x; line[tail++] = low; mark_[y][x] = stamp;
  while (head < tail) { int a = line[head++]; if (a < low) low = a; for (int k : upTo{4}) { int u = a % S + DX[k], v = a / S + DY[k]; if (ground_[v][u] || mark_[v][u] == stamp) continue; mark_[v][u] = stamp; line[tail++] = v * S + u; } }
  if (cells) *cells = tail;
  return low;
}
inline bool in(int x, int y) { return mark_[y][x] == stamp; }
inline void put(const Shape &s, int x, int y, int v) { for (int i : upTo{s.n}) ground_[y + s.y[i]][x + s.x[i]] = v; }
inline bool fits(const Shape &s, int x, int y, int self, bool blind) { for (int i : upTo{s.n}) { int v = ground_[y + s.y[i]][x + s.x[i]]; if (v && v != self && !(blind && v == 128)) return false; } return true; }
inline void walls(int movable) {                                      // all crates outside the set stand still
  for (int y : upTo{S}) for (int x : upTo{S}) ground_[y][x] = !know[y][x] ? 128 : (know[y][x] & 3) == WALL || know[y][x] & CRATE;
  for (int i : upTo{n}) if (!(movable >> i & 1)) put(form[i], crate[i].x, crate[i].y, 1);
}

// ---- The search. One state: places of the crates that may move, and the crew's area, in as few bytes as they need. ----
// Node: key | parent << 8, crate 4, side 2, group 2 | next in the queue | next in the hash row | cost. Nothing is ever reopened.
static struct { unsigned char c, d, g; } path[4096]; static int pathLength;
inline int search_(const int *m, int k, const int *g, bool reveal) {     // m: crates, g: goals. 1 solved, 0 no way, -1 out of room or patience
  const int cells = box.w * box.h, bitsPer = 32 - __builtin_clz(cells), key = ((k + 1) * bitsPer + 7) / 8, node = key + 14, rows = grownNow ? 65536 : 4096, queues = 4096;
  used = 0; if (!grownNow) { base = (unsigned char *)&scratch; room = sizeof scratch; } else { base = arena; room = arenaSize < limitBytes ? arenaSize : limitBytes; }
  int set = 0; for (int i : upTo{k}) set |= 1 << m[i];
  walls(set);
  const long table = reveal ? 0 : 2L * cells * k; if (!need(table + 4L * (rows + queues))) return -1;
  __builtin_memset(base, 255, table + 4L * (rows + queues));
  auto dist_ = [&](int j, int c) -> unsigned short & { return ((unsigned short *)base)[j * cells + c]; };
  auto row = [&](int i) { return base + table + 4L * i; }; auto queue = [&](int i) { return base + table + 4L * (rows + i); };
  const long first = table + 4L * (rows + queues); used = first; auto at = [&](unsigned i) { return base + first + (long)i * node; };
  auto stands = [&](const Shape &s, int x, int y, int d, int q, auto ok) { int side = (d + 2) & 3; if (q >= s.stands[side]) return false; for (int i : upTo{4}) if (!ok(x + s.slot[side][q][i][0], y + s.slot[side][q][i][1])) return false; return true; };
  auto open = [&](int x, int y) { return !ground_[y][x]; };
  if (!reveal) for (int j : upTo{k}) {                                   // pushes from everywhere to goal j, for a crate alone
    const Shape *s = nullptr; for (int i : upTo{k}) if (crate[m[i]].kind == gkind[g[j]]) s = &form[m[i]];
    int head = 0, tail = 0; line[tail++] = gy[g[j]] * S + gx[g[j]]; dist_(j, box.number(gx[g[j]], gy[g[j]])) = 0;
    if (!s || !fits(*s, gx[g[j]], gy[g[j]], 0, false)) return 0;
    while (head < tail) { int a = line[head++], x = a % S, y = a / S; for (int d : upTo{4}) { int u = x - DX[d], v = y - DY[d]; if (!box.has(u, v) || dist_(j, box.number(u, v)) != 65535 || !fits(*s, u, v, 0, false)) continue;
      bool any = false; for (int q : upTo{STANDS}) any |= stands(*s, u, v, d, q, open); if (!any) continue; dist_(j, box.number(u, v)) = dist_(j, box.number(x, y)) + 1; line[tail++] = v * S + u; } }
  }
  int px[MAX_CRATES], py[MAX_CRATES]; 
  auto h = [&]() {                                                     // the cheapest way to share the goals out
    static int best[1 << MAX_CRATES]; int sum = 0, doneKinds = 0;
    for (int i0 : upTo{k}) { int kind = crate[m[i0]].kind; if (doneKinds >> kind & 1) continue; doneKinds |= 1 << kind; int goals_[MAX_CRATES], q = 0, t = 0; for (int j : upTo{k}) if (gkind[g[j]] == kind) goals_[q++] = j;
      for (int z : upTo{1 << q}) best[z] = 1 << 20; best[0] = 0;
      for (int i : upTo{k}) if (crate[m[i]].kind == kind) { t++; for (int z = (1 << q) - 1; z > 0; z--) if (count(z) == t) { int b = 1 << 20; for (int j : upTo{q}) if (z >> j & 1) { int e = dist_(goals_[j], box.number(px[i], py[i])); if (e < 65535 && best[z ^ 1 << j] + e < b) b = best[z ^ 1 << j] + e; } best[z] = b; } }
      if (best[(1 << q) - 1] >= 1 << 20) return -1; sum += best[(1 << q) - 1]; }
    return sum; };
  auto stuck = [&]() {                                                 // crates that hold each other for good, away from their goals
    int loose = 0; bool more = true;
    while (more) { more = false; for (int i : upTo{k}) { if (loose >> i & 1) continue; const Shape &s = form[m[i]];
      auto held = [&](int x, int y) { int v = ground_[y][x]; return v == 1 || v == 128 || (v > 1 && v - 2 != i && !(loose >> (v - 2) & 1)); };
      for (int d : upTo{4}) { bool good = true; for (int j = 0; j < s.n && good; j++) good = !held(px[i] + DX[d] + s.x[j], py[i] + DY[d] + s.y[j]); if (!good) continue; bool any = false; for (int q : upTo{STANDS}) any |= stands(s, px[i], py[i], d, q, [&](int x, int y) { return !held(x, y); }); if (any) { loose |= 1 << i; more = true; break; } } } }
    for (int i : upTo{k}) if (!(loose >> i & 1)) { bool home = false; for (int j : upTo{k}) home |= gkind[g[j]] == crate[m[i]].kind && dist_(j, box.number(px[i], py[i])) == 0; if (!home) return true; }
    return false; };
  auto pack = [&](unsigned char *to, int area) { unsigned long long bits = 0; int have = 0; unsigned char *p = to; for (int i : upTo{k + 1}) { bits |= (unsigned long long)(i < k ? box.number(px[i], py[i]) : area) << have; have += bitsPer; while (have >= 8) { *p++ = bits; bits >>= 8; have -= 8; } } if (have) *p++ = bits; };
  auto unpack = [&](const unsigned char *p) { unsigned long long bits = 0; int have = 0, v = 0; for (int i : upTo{k + 1}) { while (have < bitsPer) { bits |= (unsigned long long)*p++ << have; have += 8; } v = bits & ((1u << bitsPer) - 1); bits >>= bitsPer; have -= bitsPer; if (i < k) { px[i] = box.atX(v); py[i] = box.atY(v); } } return v; };
  auto sorted = [&](int *ids) { for (int i = 0; i < k; i++) for (int j = i + 1; j < k; j++) if (crate[m[i]].kind == crate[m[j]].kind && box.number(px[j], py[j]) < box.number(px[i], py[i])) { int t = px[i]; px[i] = px[j]; px[j] = t; t = py[i]; py[i] = py[j]; py[j] = t; if (ids) { t = ids[i]; ids[i] = ids[j]; ids[j] = t; } } };
  int states = 0, lowest = queues, expanded = 0; 
  auto add = [&](int area, unsigned parent, int cost, int f) -> int {     // 1 new, 0 known, -1 no room
    unsigned char k_[24]; pack(k_, area); unsigned hash = 2166136261u; for (int i : upTo{key}) hash = mix(hash, k_[i]); hash ^= hash >> 15; hash &= rows - 1;
    for (unsigned i = get32(row(hash)); i != ~0u; i = get32(at(i) + key + 8)) if (!__builtin_memcmp(at(i), k_, key)) return 0;
    if (!need(node)) return -1; unsigned char *p = base + used; used += node; __builtin_memcpy(p, k_, key); int q = f >> 2; if (q >= queues) q = queues - 1;
    put32(p + key, parent); put32(p + key + 4, get32(queue(q))); put32(p + key + 8, get32(row(hash))); p[key + 12] = cost; p[key + 13] = cost >> 8; put32(row(hash), states); put32(queue(q), states); states++; if (q < lowest) lowest = q; return 1; };
  auto lookNew = [&]() { int cells_; (void)cells_; return false; };(void)lookNew;
  auto sees = [&]() { for (int y = box.y; y < box.y + box.h; y++) for (int x = box.x; x < box.x + box.w; x++) if (in(x, y)) for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) if (ground_[y + v][x + u] == 128) return true; return false; };
  for (int i : upTo{k}) { px[i] = crate[m[i]].x; py[i] = crate[m[i]].y; }
  sorted(nullptr); for (int i : upTo{k}) put(form[m[i]], px[i], py[i], 2 + i); int start = flood(ant[0][0], ant[0][1]);
  for (int i : upTo{4}) if (!in(ant[i][0], ant[i][1])) return 0;
  int now = reveal ? 0 : h(), found = -1; bool full = false; if (now < 0) return 0;
  add(box.number(start % S, start / S), ~0u, 0, weight * now); if (!reveal && now == 0) found = 0;
  while (found < 0 && !full) {
    while (lowest < queues && get32(queue(lowest)) == ~0u) lowest++;
    if (lowest == queues) break; if (expanded >= limitExpand) { full = true; break; }
    unsigned me_ = get32(queue(lowest)); unsigned char *p = at(me_); put32(queue(lowest), get32(p + key + 4)); expanded++;
    unsigned was = get32(p + key); int cost = p[key + 12] | p[key + 13] << 8;
    walls(set); int area = unpack(p); for (int i : upTo{k}) put(form[m[i]], px[i], py[i], 2 + i);
    int ox[MAX_CRATES], oy[MAX_CRATES]; copy(ox, px); copy(oy, py); flood(box.atX(area), box.atY(area));
    static unsigned char can[MAX_CRATES][4][STANDS]; for (int i : upTo{k}) for (int d : upTo{4}) for (int q : upTo{STANDS}) can[i][d][q] = stands(form[m[i]], px[i], py[i], d, q, in);
    int lc = was == ~0u ? -1 : was >> 4 & 15, ld = was >> 2 & 3, lg = was & 3;
    for (int i = 0; i < k && found < 0 && !full; i++) for (int d = 0; d < 4 && found < 0 && !full; d++) for (int e = 0; e < STANDS && found < 0 && !full; e++) {
      int q = d == ld && lc >= 0 ? (lg + e) % STANDS : e; if (!can[i][d][q]) continue; const Shape &s = form[m[i]]; int x = ox[i] + DX[d], y = oy[i] + DY[d], side = (d + 2) & 3;
      if (!fits(s, x, y, 2 + i, reveal)) break;
      copy(px, ox); copy(py, oy); px[i] = x; py[i] = y; 
      // ground_ the board after the push
      put(s, ox[i], oy[i], 0); static unsigned char keep[MOST_TILES]; for (int j : upTo{s.n}) { keep[j] = ground_[y + s.y[j]][x + s.x[j]]; ground_[y + s.y[j]][x + s.x[j]] = 2 + i; }
      int f = reveal ? 0 : h(); bool good = f >= 0 && !(freezeRule && !reveal && stuck());
      if (good) { int a = flood(x + s.slot[side][q][0][0], y + s.slot[side][q][0][1]); for (int j = 1; j < 4; j++) good = good && in(x + s.slot[side][q][j][0], y + s.slot[side][q][j][1]);
        if (good) { bool news = reveal && sees(); int c2 = cost + 1 + (lc >= 0 && lc != i ? change : 0); 
          // the move names the crate by its place in the sorted parent; the child is sorted again
          int sx[MAX_CRATES], sy[MAX_CRATES]; copy(sx, px); copy(sy, py); sorted(nullptr);
          int r = add(box.number(a % S, a / S), me_ << 8 | i << 4 | d << 2 | q, c2, c2 + weight * f); if (r < 0) full = true; if (r > 0 && (reveal ? news : f == 0)) found = states - 1; } }
      for (int j : upTo{s.n}) ground_[y + s.y[j]][x + s.x[j]] = keep[j]; put(s, ox[i], oy[i], 2 + i);
    }
  }
  st.expanded += expanded; st.searches++; if (states > st.states) st.states = states; if (used > st.bytes) st.bytes = used; if (expanded > st.most) st.most = expanded;
  if (found < 0) return full ? -1 : 0;
  pathLength = 0; for (unsigned i = found; get32(at(i) + key) != ~0u; i = get32(at(i) + key) >> 8) { if (pathLength == 4096) return -1; unsigned w = get32(at(i) + key); path[pathLength++] = {(unsigned char)(w >> 4 & 15), (unsigned char)(w >> 2 & 3), (unsigned char)(w & 3)}; }
  for (int i = 0, j = pathLength - 1; i < j; i++, j--) { auto t = path[i]; path[i] = path[j]; path[j] = t; }
  int ids[MAX_CRATES]; for (int i : upTo{k}) { ids[i] = m[i]; px[i] = crate[m[i]].x; py[i] = crate[m[i]].y; } sorted(ids);       // from places in a sorted list back to crates
  for (int i : upTo{pathLength}) { int c = path[i].c; path[i].c = ids[c]; px[c] += DX[path[i].d]; py[c] += DY[path[i].d]; sorted(ids); }
  return 1;
}
inline int find(const int *m, int k, const int *g, bool reveal) {       // small searches never grow memory
  grownNow = false; int r = search_(m, k, g, reveal); if (r >= 0) { if (r) st.inScratch++; return r; }
  if (!mayGrow) return r; grownNow = true; r = search_(m, k, g, reveal); if (arenaSize > st.grown) st.grown = arenaSize; return r;
}
inline void toLegs() {                                                // straight runs with one group of places
  for (int i : upTo{pathLength}) { Leg *l = legCount ? &legs[legCount - 1] : nullptr; if (i && l->c == path[i].c && l->d == path[i].d && l->g == path[i].g && l->count < 63) l->count++; else legs[legCount++] = {path[i].c, path[i].d, path[i].g, 1};
    crate[path[i].c].x += DX[path[i].d]; crate[path[i].c].y += DY[path[i].d]; }
  const Leg &l = legs[legCount - 1]; const Shape &s = form[l.c]; for (int i : upTo{4}) { ant[i][0] = crate[l.c].x + s.slot[(l.d + 2) & 3][l.g][i][0]; ant[i][1] = crate[l.c].y + s.slot[(l.d + 2) & 3][l.g][i][1]; }   // only the area counts
}

// ---- Crates and goals from what was seen ----
inline int kindOf(const Shape &s, int upto) { for (int i : upTo{upto}) if (sameShape(form[i], s)) return crate[i].kind; return upto; }
inline void addCrate(const int (*t)[2], int q) {
  Shape &s = form[n]; wipe(s); Rect r{}; for (int i : upTo{q}) r.add(t[i][0], t[i][1]); s.n = q; s.w = r.w; s.h = r.h;
  for (int i : upTo{q}) { s.x[i] = t[i][0] - r.x; s.y[i] = t[i][1] - r.y; s.on[s.y[i]][s.x[i]] = true; know[t[i][1]][t[i][0]] = (know[t[i][1]][t[i][0]] & GOAL) | FLOOR; }
  findStands(s); crate[n] = {kindOf(s, n), r.x, r.y, r.x, r.y}; n++;
}
static int unclear;                                                    // patches that could not be told apart yet
inline void findPatches() {                                           // only tiles that belong to no known crate are marked CRATE
  static bool done_[S][S]; wipe(done_); unclear = 0;
  for (int y = 1; y < S - 1; y++) for (int x = 1; x < S - 1; x++) if (know[y][x] & CRATE && !done_[y][x]) {
    static int t[600][2]; int q = 0; bool seenAll = true; t[q][0] = x; t[q++][1] = y; done_[y][x] = true; Rect r{};
    for (int i = 0; i < q; i++) { r.add(t[i][0], t[i][1]); for (int d : upTo{4}) { int u = t[i][0] + DX[d], v = t[i][1] + DY[d]; if (!know[v][u]) seenAll = false; if (know[v][u] & CRATE && !done_[v][u] && q < 600) { done_[v][u] = true; t[q][0] = u; t[q++][1] = v; } } }
    // Squares, hidden tiles allowed: the first tile in reading order fixes the row; the column can only differ if tiles to the left are hidden.
    int sq[MAX_CRATES][2], best[MAX_CRATES][2], bestN = 99, ways = 0;
    static unsigned char took[S][S]; wipe(took);
    auto cover = [&](auto &self, int k) -> void {
      int fx = -1, fy = -1; for (int i : upTo{q}) if (!took[t[i][1]][t[i][0]] && (fy < 0 || t[i][1] < fy || (t[i][1] == fy && t[i][0] < fx))) { fx = t[i][0]; fy = t[i][1]; }
      if (fy < 0) { if (k < bestN) { bestN = k; ways = 0; } if (k == bestN) { if (!ways) copy(best, sq); ways++; } return; }
      if (k + 1 > bestN || k + n >= MAX_CRATES) return;
      for (int b = 0; b < 4; b++) for (int a = 0; a < 4; a++) { bool ok = true; for (int v = 0; v < 4 && ok; v++) for (int u = 0; u < 4 && ok; u++) { int m = know[fy - b + v][fx - a + u]; ok = (!m || m & CRATE) && !took[fy - b + v][fx - a + u]; } if (!ok) continue;
        for (int i : upTo{16}) took[fy - b + i / 4][fx - a + i % 4] = 1; sq[k][0] = fx - a; sq[k][1] = fy - b; self(self, k + 1); for (int i : upTo{16}) took[fy - b + i / 4][fx - a + i % 4] = 0; } };
    cover(cover, 0);
    if (bestN < 99 && ways == 1) { for (int i : upTo{bestN}) { int c[16][2]; for (int j : upTo{16}) { c[j][0] = best[i][0] + j % 4; c[j][1] = best[i][1] + j / 4; } addCrate(c, 16); } }
    else if (seenAll && bestN == 99 && q <= MOST_TILES && r.w <= REACH && r.h <= REACH && n < MAX_CRATES) addCrate(t, q);
    else unclear++;
  }
}
inline int findPads() {                                               // cuts all goal tiles into the shapes of the crates. Returns in how many ways, at most 2
  int tiles = 0, crateTiles = 0, ways = 0; for (int i : upTo{n}) crateTiles += form[i].n; for (int y : upTo{S}) for (int x : upTo{S}) tiles += (know[y][x] & GOAL) != 0;
  goalsFound = 0; if (tiles != crateTiles || !n) return 0;
  static unsigned char took[S][S]; wipe(took); int at[MAX_CRATES][3], left[MAX_CRATES] = {}; for (int i : upTo{n}) left[crate[i].kind]++;
  auto cover = [&](auto &self, int k, int from) -> void {
    if (ways > 1) return; int a = from; while (a < S * S && (!(know[a / S][a % S] & GOAL) || took[a / S][a % S])) a++;
    if (a == S * S) { if (!ways++) { goalsFound = k; for (int i : upTo{k}) { gx[i] = at[i][0]; gy[i] = at[i][1]; gkind[i] = at[i][2]; } } return; }
    for (int z : upTo{n}) { if (!left[z]) continue; const Shape &s = form[z]; int f = -1; for (int i : upTo{s.n}) if (s.y[i] == 0 && (f < 0 || s.x[i] < f)) f = s.x[i];
      int x = a % S - f, y = a / S; bool ok = true; for (int i = 0; i < s.n && ok; i++) ok = know[y + s.y[i]][x + s.x[i]] & GOAL && !took[y + s.y[i]][x + s.x[i]]; if (!ok) continue;
      for (int i : upTo{s.n}) took[y + s.y[i]][x + s.x[i]] = 1; left[z]--; at[k][0] = x; at[k][1] = y; at[k][2] = z; self(self, k + 1, a); left[z]++; for (int i : upTo{s.n}) took[y + s.y[i]][x + s.x[i]] = 0; } };
  cover(cover, 0, 0); return ways;
}

// ---- Groups: crates that cannot be moved home without regard to each other ----
static int group_[MAX_CRATES], goalOf[MAX_CRATES], groupCount;
inline bool makeGroups() {
  static unsigned short d_[MAX_CRATES][S][S]; static unsigned char tint[S][S];
  walls((1 << n) - 1); for (int y : upTo{S}) for (int x : upTo{S}) if (ground_[y][x] == 128) ground_[y][x] = 1;
  auto stand = [&](const Shape &s, int x, int y, int d) { int side = (d + 2) & 3; for (int q : upTo{s.stands[side]}) { bool ok = true; for (int i : upTo{4}) ok = ok && !ground_[y + s.slot[side][q][i][1]][x + s.slot[side][q][i][0]]; if (ok) return true; } return false; };
  __builtin_memset(d_, 255, sizeof d_);
  for (int j : upTo{n}) { const Shape &s = form[gkind[j]]; int head = 0, tail = 0; line[tail++] = gy[j] * S + gx[j]; d_[j][gy[j]][gx[j]] = 0; while (head < tail) { int a = line[head++]; for (int d : upTo{4}) { int u = a % S - DX[d], v = a / S - DY[d]; if (d_[j][v][u] != 65535 || !fits(s, u, v, 0, false) || !stand(s, u, v, d)) continue; d_[j][v][u] = d_[j][a / S][a % S] + 1; line[tail++] = v * S + u; } } }
  // goals to crates: least total way, by trying (at most 10 crates, few of one kind)
  int pick_[MAX_CRATES], best = 1 << 28; auto share = [&](auto &self, int i, int used_, int sum) -> void { if (sum >= best) return; if (i == n) { best = sum; copy(goalOf, pick_); return; } for (int j : upTo{n}) if (!(used_ >> j & 1) && gkind[j] == crate[i].kind && d_[j][crate[i].y][crate[i].x] < 65535) { pick_[i] = j; self(self, i + 1, used_ | 1 << j, sum + d_[j][crate[i].y][crate[i].x]); } }; share(share, 0, 0, 0);
  if (best == 1 << 28) return false;
  int up[MAX_CRATES]; for (int i : upTo{n}) up[i] = i; auto root = [&](int i) { while (up[i] != i) i = up[i]; return i; };
  for (int i : upTo{n}) {                                              // what crate i runs over on its shortest way home
    wipe(tint); const Shape &s = form[i]; int j = goalOf[i], x = crate[i].x, y = crate[i].y;
    while (true) { for (int e : upTo{s.n}) tint[y + s.y[e]][x + s.x[e]] = 1; if (!d_[j][y][x]) break; for (int d : upTo{4}) if (d_[j][y + DY[d]][x + DX[d]] == d_[j][y][x] - 1 && stand(s, x, y, d)) { x += DX[d]; y += DY[d]; break; } }
    for (int c : upTo{n}) if (c != i) { const Shape &t = form[c]; bool hit = false; for (int e : upTo{t.n}) hit |= tint[crate[c].y + t.y[e]][crate[c].x + t.x[e]] || tint[gy[goalOf[c]] + t.y[e]][gx[goalOf[c]] + t.x[e]]; if (hit) up[root(c)] = root(i); }
  }
  for (int i : upTo{n}) for (int c : upTo{i}) for (int e : upTo{form[i].n}) for (int d : upTo{4}) if (form[c].has(crate[i].x + form[i].x[e] + DX[d] - crate[c].x, crate[i].y + form[i].y[e] + DY[d] - crate[c].y)) up[root(c)] = root(i);   // touching
  groupCount = 0; for (int i : upTo{n}) if (up[i] == i) group_[groupCount++] = 0; int q = 0; for (int i : upTo{n}) if (up[i] == i) { for (int c : upTo{n}) if (root(c) == i) group_[q] |= 1 << c; q++; }
  return true;
}
static int solvedBy;                                                  // number of groups in the plan that worked
inline bool inGroups(int left) {                                       // one group after another, the others stand still; every order
  if (!left) return true;
  for (int i : upTo{groupCount}) if (left >> i & 1) {
    int m[MAX_CRATES], g[MAX_CRATES], k = 0; for (int c : upTo{n}) if (group_[i] >> c & 1) { m[k] = c; g[k++] = goalOf[c]; }
    Crate old[MAX_CRATES]; int olda[4][2], l = legCount; copy(old, crate); copy(olda, ant);
    if (find(m, k, g, false) == 1) { toLegs(); if (inGroups(left & ~(1 << i))) return true; }
    copy(crate, old); copy(ant, olda); legCount = l;
  }
  return false;
}
inline bool plan() {                                                  // groups first, then everything at once
  if (findPads() != 1) return false;
  int all[MAX_CRATES], g[MAX_CRATES]; for (int i : upTo{n}) all[i] = g[i] = i;
  st.groups = 0; if (!makeGroups()) return false; st.groups = groupCount; solvedBy = groupCount;
  if (groupCount > 1 && inGroups((1 << groupCount) - 1)) return true;
  solvedBy = 1; if (find(all, n, g, false) != 1) return false;
  toLegs(); return true;
}

// ---- The walk to the next places: every ant can work out the whole of it, because all know where the four stand ----
static int walkTurns;
static int crewAt[4][2]; static bool settledTrace;
inline bool stroll(const Shape &s, int cx, int cy, int side, int g, int most) {   // ground_[][]: 0 where an ant can walk. Moves crewAt under the engine's rules
  int to[4][2]; for (int i : upTo{4}) { to[i][0] = cx + s.slot[side][g][i][0]; to[i][1] = cy + s.slot[side][g][i][1]; if (ground_[to[i][1]][to[i][0]]) return false; }
  static unsigned short far[4][S][S]; int gone = 0;                  // distance to place j, with the places already taken as walls
  auto fill = [&](int j, int taken) { __builtin_memset(far[j], 255, sizeof far[j]); int head = 0, tail = 0; line[tail++] = to[j][1] * S + to[j][0]; far[j][to[j][1]][to[j][0]] = 0; while (head < tail) { int a = line[head++]; for (int d : upTo{4}) { int u = a % S + DX[d], v = a / S + DY[d]; if (ground_[v][u] || far[j][v][u] != 65535) continue; bool no = false; for (int e : upTo{4}) no |= e != j && taken >> e & 1 && to[e][0] == u && to[e][1] == v; if (no) continue; far[j][v][u] = far[j][a / S][a % S] + 1; line[tail++] = v * S + u; } } };
  for (int j : upTo{4}) fill(j, 0);
  int walk_[4][4]; for (int i : upTo{4}) for (int j : upTo{4}) { walk_[i][j] = far[j][crewAt[i][1]][crewAt[i][0]]; if (walk_[i][j] == 65535) return false; }
  bool tried[256] = {}; int home[4][2]; copy(home, crewAt);
  for (int round : upTo{24}) {
    int code = -1, low = 1 << 30; for (int c : upTo{256}) { int used_ = 0, big = 0, sum = 0; if (tried[c]) continue; for (int i : upTo{4}) { int j = c >> 2 * i & 3; used_ |= 1 << j; sum += walk_[i][j]; if (walk_[i][j] > big) big = walk_[i][j]; } if (used_ == 15 && big * 1000 + sum < low) { low = big * 1000 + sum; code = c; } }
    if (code < 0) return false; tried[code] = true; copy(crewAt, home); for (int j : upTo{4}) fill(j, 0); int taken = 0, idle = 0, t = 0; (void)round; (void)gone;
    auto mine = [&](int i) { return code >> 2 * i & 3; };
    for (; taken != 15 && t < most && idle < 12; t++) {
      int was[4][2]; copy(was, crewAt); bool any = false; int before = taken;
      for (int r : upTo{4}) { int i = (r + t / 7) & 3, j = mine(i); if (taken >> j & 1) continue; int x = was[i][0], y = was[i][1], bx = x, by_ = y, b = far[j][y][x];
        if (b == 0) { bool ok = true; for (int e : upTo{4}) if (e != i && !(taken >> mine(e) & 1)) { fill(mine(e), taken | 1 << j); ok = ok && far[mine(e)][was[e][1]][was[e][0]] != 65535; } if (ok) { taken |= 1 << j; for (int e : upTo{4}) fill(e, taken); any = true; continue; } for (int e : upTo{4}) fill(e, taken); }
        for (int pass = 0; pass < 2 && bx == x && by_ == y; pass++) for (int d : upTo{4}) { int u = x + DX[d], v = y + DY[d]; if (ground_[v][u]) continue; bool no = false; for (int e : upTo{4}) no |= (was[e][0] == u && was[e][1] == v) || (e != i && crewAt[e][0] == u && crewAt[e][1] == v); if (no || far[j][v][u] == 65535) continue; if (far[j][v][u] < b || (pass && idle > 2 && ((t + i) & 3) == 0)) { b = far[j][v][u]; bx = u; by_ = v; } }
        if (bx != x || by_ != y) { crewAt[i][0] = bx; crewAt[i][1] = by_; any = true; } }
      idle = any && (taken != before || idle < 3) ? 0 : idle + 1; }
    if (taken == 15) { walkTurns += t; return true; }
  }
  copy(crewAt, home); return false;
}
}
