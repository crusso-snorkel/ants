#include <initializer_list>
enum Phase { EXPLORE, CREW, SPARE, LATE, HALT, LOST };
enum Act { STAY, WALK, PUSH, RESET };
enum Family { UNKNOWN, SOLIDS, PIANO, ARC };
enum Why { NONE, NOT_MAZE, MAP_FULL, CRATE_SHAPE, NO_ROUTE, CONFLICT };
constexpr int IDS = 30, MAX_LEGS = 30, MAX_CRATES = 10;
static const char KEYS[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&(";
constexpr int VALUES = sizeof KEYS - 1, CAPACITY = VALUES * 31;
static_assert(2 + VALUES * 15 - 1 <= 1024, "memory limit");
struct Rect {
int x, y, w, h;
bool has(int a, int b) const { return a >= x && a < x + w && b >= y && b < y + h; }
void add(int a, int b) {
if (!w) { x = a; y = b; w = h = 1; return; }
if (a < x) { w += x - a; x = a; }
if (b < y) { h += y - b; y = b; }
if (a >= x + w) w = a - x + 1;
if (b >= y + h) h = b - y + 1;
}
void add(const Rect &r) {
if (r.w) { add(r.x, r.y); add(r.x + r.w - 1, r.y + r.h - 1); }
}
};
struct Plan {
int hash, go, home, crew[4];
int crates, crate[MAX_CRATES], goal[MAX_CRATES];
int parks, park[IDS];
};
struct State {
int T, x, y, frame, id;
int act, dir, rivals, sync;
int family, phase, why, epoch;
int sx, sy, foot, errors;
int home;
Rect box;
int hash, whole, size;
int tried;
int roster, present, acks;
int last, abort, trail;
Plan plan;
int turn, cx, cy, slot, begun, fill;
int leg, pushed, legs, stand[MAX_LEGS], len[MAX_LEGS];
};
template <class IO> constexpr void fields(IO &io, State &s) {
io(s.T, 15);
io(s.id, 6);
io(s.phase, 3);
io(s.why, 3);
io(s.family, 2);
io(s.x, 10);
io(s.y, 10);
io(s.frame, 6);
io(s.act, 2);
if (s.act) io(s.dir, 2);
if (s.act == WALK) io(s.rivals, 24);
if (s.act == PUSH) io(s.foot, 4);
io(s.sync, 3);
io(s.epoch, 4);
io(s.sx, 10);
io(s.sy, 10);
io(s.errors, 2);
io(s.home, 25);
io(s.roster, IDS);
io(s.last, 15);
io(s.trail, 1);
io(s.abort, 1);
io(s.box.w, 8);
if (s.box.w) {
io(s.box.x, 10);
io(s.box.y, 10);
io(s.box.h, 8);
io(s.hash, 20);
io(s.whole, 1);
io(s.size, 9);
}
if (s.why == MAP_FULL) io(s.tried, 20);
int some = s.present != 0;
io(some, 1);
if (some) io(s.present, IDS);
some = s.plan.hash != 0;
io(some, 1);
if (some) {
Plan &p = s.plan;
io(p.hash, 30);
io(p.go, 15);
io(s.acks, IDS);
io(p.home, 15);
for (int i = 0; i < 4; i++) io(p.crew[i], 5);
io(p.crates, 4);
for (int i = 0; i < p.crates && i < MAX_CRATES; i++) { io(p.crate[i], 4); io(p.goal[i], 15); }
io(p.parks, 5);
for (int i = 0; i < p.parks && i < IDS; i++) io(p.park[i], 15);
}
if (s.phase == SPARE) io(s.slot, 5);
if (s.phase == CREW) {
io(s.turn, 4);
io(s.cx, 10);
io(s.cy, 10);
io(s.slot, 2);
io(s.begun, 15);
io(s.fill, 9);
io(s.leg, 5);
io(s.pushed, 6);
io(s.legs, 5);
for (int i = 0; i < s.legs && i < MAX_LEGS; i++) { io(s.stand[i], 4); io(s.len[i], 6); }
}
}
template <class M> struct Reader {
const M &m;
int key = 0, left = 0;
unsigned value = 0;
void operator()(int &v, int n) {
v = 0;
for (int at = 0; at < n;) {
if (!left) {
char k[2] = {key < VALUES ? KEYS[key] : '~', 0};
key++; value = (unsigned)(int)m[k]; left = 31;
}
int take = n - at < left ? n - at : left;
v |= (int)((value & ((1u << take) - 1)) << at);
value >>= take; left -= take; at += take;
}
}
};
static unsigned outgoing[VALUES];
struct Writer {
int at = 0;
Writer() { for (unsigned &v : outgoing) v = 0; }
void operator()(int &v, int n) {
unsigned bits = (unsigned)v & (n < 32 ? (1u << n) - 1 : ~0u);
while (n) {
int used = at % 31, take = n < 31 - used ? n : 31 - used;
if (at < CAPACITY) outgoing[at / 31] |= (bits & ((1u << take) - 1)) << used;
bits >>= take; at += take; n -= take;
}
}
};
struct BitCount {
int n = 0;
constexpr void operator()(int &, int bits) { n += bits; }
};
inline int stateBits(State &s) { BitCount c; fields(c, s); return c.n; }
constexpr int exploringBits() {
State s{};
s.act = WALK; s.box.w = 1; s.present = 1; s.why = MAP_FULL;
BitCount c; fields(c, s); return c.n;
}
constexpr int MAP_BYTES = (CAPACITY - exploringBits()) / 8;
enum Mark { FLOOR = 1, WALL = 2, CRATE = 4, GOAL = 8 };
constexpr int S = 160;
static unsigned char cells[S][S];
static unsigned char code[MAP_BYTES + 16];
static int codeSize;
constexpr int NEAR = 256, WIDE = 1 << 14, MOST = 250;
struct Counts {
unsigned char tile[NEAR + 2 * WIDE][2][2];
unsigned short thing[2][256][2];
};
constexpr int PLAN_STATES = 62400;
struct Search {
unsigned short cost[PLAN_STATES], back[PLAN_STATES], heap[PLAN_STATES], where[PLAN_STATES];
};
static union { Counts counts; Search plan; unsigned char steps[49][1024]; } scratch;
struct Shares {
unsigned of[MOST + 2];
constexpr Shares() : of() { for (int n = 0; n < MOST + 2; n++) of[n] = 0x80000000u / (n * 10 + 1); }
};
static constexpr Shares SHARE;
struct Coder {
unsigned low = 0, range = ~0u, value = 0;
int at = 0;
bool encoding, full = false;
explicit Coder(bool e) : encoding(e) { if (!e) for (int i = 0; i < 4; i++) value = value << 8 | next(); }
unsigned next() { return at < codeSize ? code[at++] : 0; }
void put(unsigned b) { if (at < MAP_BYTES) code[at++] = b; else full = true; }
int bit(int b, unsigned one) {
unsigned mid = (range >> 16) * one;
if (!encoding) b = value - low < mid;
if (b) range = mid; else { low += mid; range -= mid; }
while (true) {
if ((low ^ (low + range)) >= (1u << 24)) { if (range >= (1u << 16)) break; range = -low & 0xFFFF; }
if (encoding) put(low >> 24); else value = value << 8 | next();
low <<= 8; range <<= 8;
}
return b;
}
void finish() { unsigned v = low + 0xFFFF; put(v >> 24); put(v >> 16); while (at && !code[at - 1]) at--; }
};
inline void runCoder(Coder &c, int w, int h) {
Counts &n = scratch.counts;
__builtin_memset(&n, 0, sizeof n);
unsigned weight[2][3] = {{1000, 1000, 1000}, {1000, 1000, 1000}};
unsigned char down[S] = {};
auto get = [&](int x, int y) { return x < 0 || y < 0 || x >= w ? 3 : cells[y][x] & 3; };
auto thing = [&](int x, int y) { return x < 0 || y < 0 || x >= w ? 0 : cells[y][x] >> 2; };
for (int y = 0; y < h && !c.full; y++) {
int left = 0;
for (int x = 0; x < w; x++) {
if (y > 1) down[x] = get(x, y - 1) == get(x, y - 2) ? down[x] + (down[x] < 7) : 0;
left = x > 1 && get(x - 1, y) == get(x - 2, y) ? left + (left < 7) : 0;
int close = get(x - 1, y) | get(x, y - 1) << 2 | get(x - 1, y - 1) << 4 | get(x + 1, y - 1) << 6;
unsigned char(*use[3])[2] = {n.tile[close], n.tile[NEAR + (close | get(x + 2, y - 1) << 8 | get(x, y - 2) << 10 | get(x - 2, y) << 12)],
n.tile[NEAR + WIDE + (close | left << 8 | down[x] << 11)]};
int v = c.encoding ? cells[y][x] : 0;
for (int q = 0; q < 2; q++) {
unsigned p[3], sum = 0;
unsigned long long mix = 0;
for (int i = 0; i < 3; i++) {
unsigned char *k = use[i][q];
p[i] = (unsigned)((unsigned long long)(k[1] * 20 + 1) * SHARE.of[k[0] + k[1]] >> 16);
mix += (unsigned long long)p[i] * weight[q][i]; sum += weight[q][i];
}
unsigned one = (unsigned)mix / sum;
one = one < 40 ? 40 : one > 65496 ? 65496 : one;
int b = c.bit(q ? (v & 3) == WALL : v > 0, one);
unsigned scale = (1u << 24) / (b ? one : 65536 - one);
for (int i = 0; i < 3; i++) {
unsigned char *k = use[i][q];
if (++k[b] + k[!b] > MOST) { k[0] >>= 1; k[1] >>= 1; }
unsigned long long g = (unsigned long long)weight[q][i] * (b ? p[i] : 65536 - p[i]) * scale >> 24;
weight[q][i] = g < 60 ? 60 : g > 21000 ? 21000 : (unsigned)g;
}
if (!q && !b) { v = 0; break; }
if (!c.encoding) v = q && b ? WALL : FLOOR;
}
if ((v & 3) == FLOOR) {
int around = thing(x - 1, y) | thing(x, y - 1) << 2 | thing(x - 1, y - 1) << 4 | thing(x + 1, y - 1) << 6;
for (int q = 0; q < 2; q++) {
unsigned short *k = n.thing[q][around];
unsigned yes = around ? 2 : 1, no = around ? 2 : 200;
unsigned one = ((k[1] * 4 + yes) << 16) / ((k[0] + k[1]) * 4 + yes + no);
one = one < 40 ? 40 : one > 65496 ? 65496 : one;
int b = c.bit(v >> (2 + q) & 1, one);
if (++k[b] > 2000) { k[0] >>= 1; k[1] >>= 1; }
if (!c.encoding) v |= b << (2 + q);
}
}
cells[y][x] = v;
}
}
}
inline void encode(int w, int h) { Coder c(true); runCoder(c, w, h); c.finish(); codeSize = c.full ? -1 : c.at; }
inline void decode(int w, int h) { Coder c(false); runCoder(c, w, h); }
constexpr int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
constexpr int MID = 512, EDGE = 3, SPAN = S - 2 * EDGE;
static unsigned char grid[S][S], spare_[S][S];
static bool crateNow[S][S];
inline bool inside(int x, int y) { return x >= EDGE && y >= EDGE && x < S - EDGE && y < S - EDGE; }
inline bool floorAt(int x, int y) { return x >= 0 && y >= 0 && x < S && y < S && (grid[y][x] & 3) == FLOOR; }
inline bool holds(const Rect &r) { return r.x >= EDGE && r.y >= EDGE && r.x + r.w <= S - EDGE && r.y + r.h <= S - EDGE; }
inline Rect knownBox() {
Rect r{};
for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (grid[y][x]) r.add(x, y);
return r;
}
inline void encodeGrid(const Rect &b) {
for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) cells[y][x] = grid[b.y + y][b.x + x];
encode(b.w, b.h);
}
inline int hashGrid(const Rect &b, int baseX, int baseY) {
unsigned h = 2166136261u;
for (int v : {b.x + baseX, b.y + baseY, b.w, b.h}) h = (h ^ (unsigned)v) * 16777619u;
for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) h = (h ^ grid[y][x]) * 16777619u;
h ^= h >> 15;
return (h & 0xFFFFF) | 1;
}
static bool seen[S][S];
static short dist[S][S];
static unsigned char way[S][S];
static unsigned short order[S * S];
template <class Open, class Goal> int search(int x, int y, Open open, Goal goal) {
__builtin_memset(seen, 0, sizeof seen);
int head = 0, tail = 0;
order[tail++] = y * S + x; seen[y][x] = true; dist[y][x] = 0; way[y][x] = 4;
while (head < tail) {
int at = order[head++], a = at % S, b = at / S;
if (goal(a, b)) return at;
for (int k = 0; k < 4; k++) {
int c = a + DX[k], d = b + DY[k];
if (!inside(c, d) || seen[d][c] || !open(c, d)) continue;
seen[d][c] = true; dist[d][c] = dist[b][a] + 1; way[d][c] = way[b][a] == 4 ? k : way[b][a];
order[tail++] = d * S + c;
}
}
return -1 - tail;
}
inline bool nowhere(int, int) { return false; }
constexpr int MOST_TILES = 100, REACH = 24;
constexpr int STANDS = 4;
struct Shape {
int n, w, h, x[MOST_TILES], y[MOST_TILES];
bool on[REACH][REACH];
int stands[4], slot[4][STANDS][4][2];
bool has(int u, int v) const { return u >= 0 && v >= 0 && u < w && v < h && on[v][u]; }
};
static Shape shapes[MAX_CRATES];
static int crates, homeX[MAX_CRATES], homeY[MAX_CRATES];
static unsigned char tileCrate[S][S];
inline int pushDir(int side) { return (side + 2) & 3; }
inline void findStands(Shape &s) {
for (int side = 0; side < 4; side++) {
int d = pushDir(side), n = 0, px[MOST_TILES], py[MOST_TILES];
for (int a = -1; a <= REACH; a++) for (int b = -1; b <= REACH; b++) {
int u = DX[d] ? b : a, v = DX[d] ? a : b;
if (s.has(u, v) || !s.has(u + DX[d], v + DY[d]) || s.has(u - DX[d], v - DY[d])) continue;
if (n < MOST_TILES) { px[n] = u; py[n++] = v; }
}
int groups = n < 4 ? 0 : n - 3 < STANDS ? n - 3 : STANDS;
s.stands[side] = groups;
for (int g = 0; g < groups; g++) {
int first = groups == n - 3 ? ((n - 4) / 2 + g) % groups : ((n - 4) * (2 * ((g + 1) % STANDS) + 1)) / (2 * STANDS);
for (int i = 0; i < 4; i++) { s.slot[side][g][i][0] = px[first + i]; s.slot[side][g][i][1] = py[first + i]; }
}
}
}
inline bool findCrates(const Rect &b) {
crates = 0;
__builtin_memset(tileCrate, 0, sizeof tileCrate);
for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) {
if (!(grid[y][x] & CRATE) || tileCrate[y][x]) continue;
if (crates == MAX_CRATES) return false;
Rect r{};
int tail = 0;
unsigned short *part = order;
part[tail++] = y * S + x; tileCrate[y][x] = crates + 1;
for (int head = 0; head < tail; head++) {
int a = part[head] % S, c = part[head] / S;
r.add(a, c);
for (int k = 0; k < 4; k++) {
int u = a + DX[k], v = c + DY[k];
if (!inside(u, v) || !(grid[v][u] & CRATE) || tileCrate[v][u]) continue;
tileCrate[v][u] = crates + 1; part[tail++] = v * S + u;
}
}
if (tail > MOST_TILES || r.w > REACH || r.h > REACH) return false;
Shape &s = shapes[crates];
__builtin_memset(s.on, 0, sizeof s.on);
s.n = tail; s.w = r.w; s.h = r.h;
for (int i = 0; i < tail; i++) {
s.x[i] = part[i] % S - r.x; s.y[i] = part[i] / S - r.y;
s.on[s.y[i]][s.x[i]] = true;
}
findStands(s);
homeX[crates] = r.x; homeY[crates++] = r.y;
}
return crates > 0;
}
inline bool sameShape(const Shape &a, const Shape &b) {
if (a.n != b.n || a.w != b.w || a.h != b.h) return false;
for (int i = 0; i < a.n; i++) if (!b.on[a.y[i]][a.x[i]]) return false;
return true;
}
static bool solid[S][S];
constexpr int FIELD = 32, PAD = 4, STEPS = 48;
static struct { int length, to[4], arrive[4]; unsigned short at[4][STEPS + 1]; } dance;
inline bool rehearse(const Shape &s, int cx, int cy, const int (*from)[2], const int (*to)[2]) {
int ox = cx - PAD, oy = cy - PAD;
auto cell = [&](int x, int y) { return (y - oy) * FIELD + x - ox; };
auto open = [&](int x, int y) {
return x >= ox && y >= oy && x < ox + FIELD && y < oy + FIELD && inside(x, y) && !solid[y][x] && !s.has(x - cx, y - cy);
};
bool planned[4] = {}, filled[4] = {};
int start[4], target[4];
for (int i = 0; i < 4; i++) {
start[i] = (cy + from[i][1]) * S + cx + from[i][0]; target[i] = (cy + to[i][1]) * S + cx + to[i][0];
if (!open(start[i] % S, start[i] / S) || !open(target[i] % S, target[i] / S)) return false;
}
dance.length = 0;
for (int round = 0; round < 4; round++) {
int far[4], best = -1, who = -1;
for (int j = 0; j < 4; j++) far[j] = 9999;
int nearest[4] = {-1, -1, -1, -1};
for (int i = 0; i < 4; i++) {
if (planned[i]) continue;
search(start[i] % S, start[i] / S, [&](int x, int y) {
for (int j = 0; j < 4; j++) if (!planned[j] && start[j] == y * S + x) return false;
return open(x, y);
}, nowhere);
for (int j = 0; j < 4; j++) {
if (filled[j] || !seen[target[j] / S][target[j] % S]) continue;
int d = dist[target[j] / S][target[j] % S];
if (d < far[j]) { far[j] = d; nearest[j] = i; }
}
}
for (int j = 0; j < 4; j++) if (!filled[j] && nearest[j] >= 0 && (best < 0 || far[j] > far[best])) best = j;
if (best < 0) return false;
who = nearest[best];
auto clash = [&](int tile, int t) {
for (int i = 0; i < 4; i++) {
if (i == who) continue;
if (!planned[i]) { if (start[i] == tile) return true; continue; }
for (int k = t - 1; k <= t + 1; k++) if (dance.at[i][k < 0 ? 0 : k > STEPS ? STEPS : k] == tile) return true;
}
return false;
};
auto stays = [&](int t) {
for (int k = t; k <= STEPS; k++) if (clash(target[best], k)) return false;
return true;
};
__builtin_memset(scratch.steps, 255, sizeof scratch.steps);
static unsigned short now[FIELD * FIELD], next[FIELD * FIELD];
int n = 1, end = -1;
now[0] = start[who]; scratch.steps[0][cell(start[who] % S, start[who] / S)] = 4;
for (int t = 0; t <= STEPS && end < 0; t++) {
int m = 0;
for (int i = 0; i < n && end < 0; i++) {
if (now[i] == target[best] && stays(t)) { end = t; break; }
if (t == STEPS) continue;
for (int k = 0; k < 5; k++) {
int x = now[i] % S + (k < 4 ? DX[k] : 0), y = now[i] / S + (k < 4 ? DY[k] : 0);
if (!open(x, y) || scratch.steps[t + 1][cell(x, y)] != 255 || clash(y * S + x, t + 1)) continue;
scratch.steps[t + 1][cell(x, y)] = k; next[m++] = y * S + x;
}
}
for (int i = 0; i < m; i++) now[i] = next[i];
n = m;
}
if (end < 0) return false;
int at = target[best];
for (int t = STEPS; t > end; t--) dance.at[who][t] = at;
for (int t = end; t >= 0; t--) {
dance.at[who][t] = at;
int k = scratch.steps[t][cell(at % S, at / S)];
if (k < 4) at -= DY[k] * S + DX[k];
}
dance.to[who] = best; dance.arrive[who] = end;
if (end > dance.length) dance.length = end;
planned[who] = filled[best] = true;
}
return true;
}
struct Route { int turns, approach, fill, legs, stand[MAX_LEGS], len[MAX_LEGS]; int endX, endY; };
inline int fillOrder(const Shape &s, int cx, int cy, const int (*slot)[2], int hx, int hy, int &fill) {
int at[4], most = 0, alone = 0;
bool open[4] = {};
for (int i = 0; i < 4; i++) at[i] = (cy + slot[i][1]) * S + cx + slot[i][0];
auto blocked = [&](int x, int y) {
for (int i = 0; i < 4; i++) if (!open[i] && at[i] == y * S + x) return true;
return solid[y][x] || s.has(x - cx, y - cy);
};
int tail = -1 - search(hx, hy, [&](int x, int y) { return !blocked(x, y); }, nowhere), head = tail;
fill = 0;
for (int left = 3; left >= 0; left--) {
int who = -1, far = 0;
for (int i = 0; i < 4; i++) {
if (open[i]) continue;
int x = at[i] % S, y = at[i] / S, d = x == hx && y == hy ? 0 : 9999;
for (int k = 0; k < 4; k++) if (seen[y + DY[k]][x + DX[k]] && dist[y + DY[k]][x + DX[k]] < d) d = dist[y + DY[k]][x + DX[k]] + 1;
if (d == 9999) continue;
if (left == 3) alone++;
if (who < 0 || d < far) { who = i; far = d; }
}
if (who < 0) return -1;
fill |= who << (2 * left);
if (far > most) most = far;
open[who] = true;
if (!seen[at[who] / S][at[who] % S]) { seen[at[who] / S][at[who] % S] = true; dist[at[who] / S][at[who] % S] = far; order[tail++] = at[who]; }
for (; head < tail; head++) for (int k = 0; k < 4; k++) {
int x = order[head] % S + DX[k], y = order[head] / S + DY[k];
if (!inside(x, y) || seen[y][x] || blocked(x, y)) continue;
seen[y][x] = true; dist[y][x] = dist[y - DY[k]][x - DX[k]] + 1; order[tail++] = y * S + x;
}
}
if (alone == 4) fill |= 256;
return most;
}
inline bool planRoute(const Shape &s, int cx, int cy, const int (*goals)[2], int count, int hx, int hy, const Rect &b, Route &out) {
int wide = b.w * b.h, groups = PLAN_STATES / (wide * 4);
if (!groups) return false;
if (groups > STANDS) groups = STANDS;
int per = groups * 4, n = wide * per;
Search &m = scratch.plan;
constexpr int NEVER = 65535, MOST_BANS = 24;
static unsigned char fits[S][S];
__builtin_memset(fits, 0, sizeof fits);
auto fit = [&](int x, int y) {
if (!inside(x, y) || !inside(x + s.w - 1, y + s.h - 1)) return false;
if (!fits[y][x]) {
fits[y][x] = 1;
for (int i = 0; i < s.n; i++) if (solid[y + s.y[i]][x + s.x[i]]) { fits[y][x] = 2; break; }
}
return fits[y][x] == 1;
};
auto pushes = [&](int x, int y, int stand) {
int side = stand / groups, g = stand % groups, d = pushDir(side);
if (g >= s.stands[side] || !fit(x + DX[d], y + DY[d])) return false;
for (int i = 0; i < 4; i++) {
int u = x + s.slot[side][g][i][0], v = y + s.slot[side][g][i][1];
if (!inside(u, v) || solid[v][u]) return false;
}
return true;
};
auto id = [&](int x, int y, int stand) { return ((y - b.y) * b.w + x - b.x) * per + stand; };
static int first[4 * STANDS];
for (int stand = 0; stand < per; stand++) {
int fill, far = pushes(cx, cy, stand) ? fillOrder(s, cx, cy, s.slot[stand / groups][stand % groups], hx, hy, fill) : -1;
first[stand] = far < 0 ? NEVER : far + 4;
}
static struct { int state, stand; } bans[MOST_BANS];
for (int banned = 0; banned < MOST_BANS;) {
int size = 0;
for (int i = 0; i < n; i++) { m.cost[i] = NEVER; m.back[i] = NEVER; m.where[i] = NEVER; }
auto put = [&](int i, int v) { m.heap[i] = v; m.where[v] = i; };
auto less = [&](int a, int c) { return m.cost[a] < m.cost[c] || (m.cost[a] == m.cost[c] && a < c); };
auto relax = [&](int v, int c, int from) {
if (c >= m.cost[v]) return;
m.cost[v] = c; m.back[v] = from;
int i = m.where[v] == NEVER ? size++ : m.where[v];
for (; i && less(v, m.heap[(i - 1) / 2]); i = (i - 1) / 2) put(i, m.heap[(i - 1) / 2]);
put(i, v);
};
for (int stand = 0; stand < per; stand++) if (first[stand] < NEVER) relax(id(cx, cy, stand), first[stand], NEVER);
int goal = -1;
while (size) {
int at = m.heap[0], last = m.heap[--size];
if (size) {
int i = 0;
while (true) {
int c = 2 * i + 1;
if (c >= size) break;
if (c + 1 < size && less(m.heap[c + 1], m.heap[c])) c++;
if (!less(m.heap[c], last)) break;
put(i, m.heap[c]); i = c;
}
put(i, last);
}
int stand = at % per, x = b.x + at / per % b.w, y = b.y + at / per / b.w;
for (int i = 0; i < count; i++) if (x == goals[i][0] && y == goals[i][1]) goal = at;
if (goal >= 0) break;
int side = stand / groups, d = pushDir(side), c = m.cost[at];
if (c > 60000) return false;
if (pushes(x, y, stand)) relax(id(x + DX[d], y + DY[d], stand), c + 2, at);
if (m.back[at] == NEVER || m.back[at] / per == at / per) continue;
int other[4 * STANDS], others = 0;
for (int t = 0; t < per; t++) {
if (t == stand || !pushes(x, y, t)) continue;
bool no = false;
for (int i = 0; i < banned; i++) no |= bans[i].state == at && bans[i].stand == t;
if (!no) other[others++] = t;
}
if (!others) continue;
static unsigned short queue[FIELD * FIELD];
static unsigned char far[FIELD * FIELD];
__builtin_memset(far, 255, sizeof far);
int ox = x - PAD, oy = y - PAD, head = 0, tail = 0, w = s.w + 2 * PAD, h = s.h + 2 * PAD;
const int *mine = s.slot[side][stand % groups][1];
queue[tail++] = (mine[1] + PAD) * FIELD + mine[0] + PAD; far[queue[0]] = 0;
while (head < tail) {
int q = queue[head++], u = q % FIELD, v = q / FIELD;
if (far[q] >= STEPS) break;
for (int k = 0; k < 4; k++) {
int a = u + DX[k], e = v + DY[k];
if (a < 0 || e < 0 || a >= w || e >= h || far[e * FIELD + a] != 255 || !inside(ox + a, oy + e)) continue;
if (solid[oy + e][ox + a] || s.has(a - PAD, e - PAD)) continue;
far[e * FIELD + a] = far[q] + 1; queue[tail++] = e * FIELD + a;
}
}
for (int i = 0; i < others; i++) {
int most = 0;
for (int j = 0; j < 4; j++) {
const int *q = s.slot[other[i] / groups][other[i] % groups][j];
int f = far[(q[1] + PAD) * FIELD + q[0] + PAD];
if (f > most) most = f;
}
if (most < 255) relax(at - stand + other[i], c + most + 5, at);
}
}
if (goal < 0) return false;
static unsigned short chain[4096];
int steps = 0;
out.turns = m.cost[goal];
for (int at = goal; at != NEVER; at = m.back[at]) { if (steps == 4096) return false; chain[steps++] = at; }
out.legs = 0; out.endX = b.x + goal / per % b.w; out.endY = b.y + goal / per / b.w;
bool good = true;
for (int i = steps - 1; i >= 0; i--) {
int stand = chain[i] % per, before = i + 1 < steps ? chain[i + 1] % per : -1;
bool turned = stand != before;
if (turned || out.len[out.legs - 1] == 63) {
if (out.legs == MAX_LEGS) return false;
out.stand[out.legs] = 4 * (stand / groups) + stand % groups; out.len[out.legs++] = 0;
}
if (before >= 0 && !turned) out.len[out.legs - 1]++;
if (before >= 0 && turned) {
int x = b.x + chain[i] / per % b.w, y = b.y + chain[i] / per / b.w;
if (!rehearse(s, x, y, s.slot[before / groups][before % groups], s.slot[stand / groups][stand % groups])) {
bans[banned].state = chain[i + 1]; bans[banned++].stand = stand;
good = false; break;
}
}
}
if (good) { out.approach = first[out.stand[0] / 4 * groups + out.stand[0] % 4]; fillOrder(s, cx, cy, s.slot[out.stand[0] / 4][out.stand[0] % 4], hx, hy, out.fill); return true; }
}
return false;
}
static bool avoid[S][S], open_[S][S];
inline bool keepsFloor(int x, int y) {
static const int RX[8] = {-1, 0, 1, 1, 1, 0, -1, -1}, RY[8] = {-1, -1, -1, 0, 1, 1, 1, 0};
bool on[8];
int sides = 0, runs = 0;
for (int i = 0; i < 8; i++) on[i] = open_[y + RY[i]][x + RX[i]];
for (int i = 0; i < 8; i++) sides += (i & 1) && on[i];
if (!sides) return false;
int start = 0;
while (start < 8 && on[start]) start++;
if (start == 8) return true;
bool run = false, side = false;
for (int j = 1; j <= 8; j++) {
int i = (start + j) & 7;
if (on[i]) { run = true; side |= i & 1; }
else { runs += run && side; run = side = false; }
}
return runs == 1;
}
inline int pick(int c, int n, bool chain, int (*out)[2], const int *from = nullptr) {
int found = 0, start = -1;
for (int i = 0; i < shapes[c].n && start < 0; i++)
for (int k = 0; k < 4 && start < 0; k++) {
int x = homeX[c] + shapes[c].x[i] + DX[k], y = homeY[c] + shapes[c].y[i] + DY[k];
if (floorAt(x, y) && !(grid[y][x] & CRATE)) start = y * S + x;
}
if (start < 0) return 0;
int reached = -1 - search(start % S, start / S, [&](int x, int y) { return floorAt(x, y) && !(grid[y][x] & CRATE); }, nowhere);
__builtin_memset(open_, 0, sizeof open_);
for (int i = 0; i < reached; i++) open_[order[i] / S][order[i] % S] = true;
if (from) reached = -1 - search(from[0], from[1], [&](int x, int y) { return open_[y][x] && !avoid[y][x]; }, nowhere);
auto free = [&](int x, int y) {
for (int k = 0; k < 4; k++) if (open_[y + DY[k]][x + DX[k]]) return true;
return false;
};
while (found < n) {
int i = 0;
for (; i < reached; i++) {
int x = order[i] % S, y = order[i] / S;
if (avoid[y][x] || !open_[y][x] || !keepsFloor(x, y)) continue;
if (chain && found) {
bool near = false;
for (int j = 0; j < found; j++) near |= x - out[j][0] < 3 && out[j][0] - x < 3 && y - out[j][1] < 3 && out[j][1] - y < 3;
if (!near) continue;
}
open_[y][x] = false;
bool good = free(x, y);
for (int j = 0; j < found; j++) good = good && free(out[j][0], out[j][1]);
if (good) { out[found][0] = x; out[found++][1] = y; break; }
open_[y][x] = true;
}
if (i == reached) break;
}
return found;
}
inline void avoidTile(int x, int y, int margin) {
for (int v = y - margin; v <= y + margin; v++) for (int u = x - margin; u <= x + margin; u++)
if (v >= 0 && u >= 0 && v < S && u < S) avoid[v][u] = true;
}
inline void avoidNothing() { __builtin_memset(avoid, 0, sizeof avoid); }
constexpr int MOST_GOALS = 48, MOST_SEARCHES = 1000;
static int nowX[MAX_CRATES], nowY[MAX_CRATES];
static int goals[MAX_CRATES][MOST_GOALS][2], goalCount[MAX_CRATES];
static Route route;
static bool goalTaken[S][S];
inline void layObstacles(int except) {
for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) solid[y][x] = !floorAt(x, y);
for (int c = 0; c < crates; c++) if (c != except)
for (int i = 0; i < shapes[c].n; i++) solid[nowY[c] + shapes[c].y[i]][nowX[c] + shapes[c].x[i]] = true;
}
inline void layParked(const Rect &b, const Plan &p) {
for (int i = 0; i < p.parks; i++) solid[b.y + p.park[i] / b.w][b.x + p.park[i] % b.w] = true;
}
inline bool findGoals(const Rect &b) {
int tiles = 0, needed = 0;
for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) tiles += (grid[y][x] & GOAL) != 0;
for (int c = 0; c < crates; c++) {
const Shape &s = shapes[c];
needed += s.n; goalCount[c] = 0;
for (int y = b.y; y + s.h <= b.y + b.h; y++) for (int x = b.x; x + s.w <= b.x + b.w; x++) {
bool all = true;
for (int i = 0; i < s.n && all; i++) all = grid[y + s.y[i]][x + s.x[i]] & GOAL;
if (!all) continue;
if (goalCount[c] == MOST_GOALS) return false;
goals[c][goalCount[c]][0] = x; goals[c][goalCount[c]++][1] = y;
}
if (!goalCount[c]) return false;
}
return needed == tiles;
}
inline void takeGoal(int c, int x, int y, bool on) {
for (int i = 0; i < shapes[c].n; i++) goalTaken[y + shapes[c].y[i]][x + shapes[c].x[i]] = on;
}
struct Order {
const Rect &b;
Plan &p;
int searches = 0, known = 0;
static constexpr int MOST_KNOWN = 1000;
static inline unsigned dead[MOST_KNOWN];
bool go(int hx, int hy, int left) {
if (!left) return true;
layObstacles(-1);
int reached = -1 - search(hx, hy, [&](int x, int y) { return !solid[y][x]; }, nowhere);
unsigned h = S * S;
for (int i = 0; i < reached; i++) if (order[i] < h) h = order[i];
for (int c = 0; c < crates; c++) {
int kind = 0;
while (!sameShape(shapes[kind], shapes[c])) kind++;
unsigned one = 2166136261u;
for (int v : {nowX[c], nowY[c], left >> c & 1, kind}) one = (one ^ (unsigned)v) * 16777619u;
h += one ^ one >> 15;
}
for (int i = 0; i < known; i++) if (dead[i] == h) return false;
int far[MAX_CRATES];
for (int c = 0; c < crates; c++) {
far[c] = 9999;
if (left >> c & 1) for (int i = 0; i < shapes[c].n; i++) for (int k = 0; k < 4; k++) {
int x = nowX[c] + shapes[c].x[i] + DX[k], y = nowY[c] + shapes[c].y[i] + DY[k];
if (seen[y][x] && dist[y][x] < far[c]) far[c] = dist[y][x];
}
}
int tried = 0;
while (true) {
int c = -1;
for (int i = 0; i < crates; i++) if (!(tried >> i & 1) && far[i] < 9999 && (c < 0 || far[i] < far[c])) c = i;
if (c < 0) break;
tried |= 1 << c;
int open[MOST_GOALS][2], count = 0;
for (int g = 0; g < goalCount[c]; g++) {
bool clear = true;
for (int i = 0; i < shapes[c].n; i++) clear = clear && !goalTaken[goals[c][g][1] + shapes[c].y[i]][goals[c][g][0] + shapes[c].x[i]];
if (clear) { open[count][0] = goals[c][g][0]; open[count++][1] = goals[c][g][1]; }
}
while (count) {
if (++searches > MOST_SEARCHES) return false;
layObstacles(c);
if (!planRoute(shapes[c], nowX[c], nowY[c], open, count, hx, hy, b, route)) break;
int ex = route.endX, ey = route.endY, ox = nowX[c], oy = nowY[c], last = route.stand[route.legs - 1];
const int *end = shapes[c].slot[last / 4][last % 4][1];
p.crate[p.crates] = c; p.goal[p.crates++] = (ey - b.y) * b.w + ex - b.x;
nowX[c] = ex; nowY[c] = ey; takeGoal(c, ex, ey, true);
if (go(ex + end[0], ey + end[1], left & ~(1 << c))) return true;
p.crates--; nowX[c] = ox; nowY[c] = oy; takeGoal(c, ex, ey, false);
for (int i = 0; i < count; i++) if (open[i][0] == ex && open[i][1] == ey) {
open[i][0] = open[count - 1][0]; open[i][1] = open[count - 1][1]; count--;
}
}
}
if (known < MOST_KNOWN && searches <= MOST_SEARCHES) dead[known++] = h;
return false;
}
};
inline bool planStep(const Rect &b, const Plan &p, int k, int hx, int hy) {
for (int c = 0; c < crates; c++) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
for (int i = 0; i < k; i++) { nowX[p.crate[i]] = b.x + p.goal[i] % b.w; nowY[p.crate[i]] = b.y + p.goal[i] / b.w; }
int c = p.crate[k], goal[1][2] = {{b.x + p.goal[k] % b.w, b.y + p.goal[k] / b.w}};
layObstacles(c);
layParked(b, p);
return planRoute(shapes[c], nowX[c], nowY[c], goal, 1, hx, hy, b, route);
}
inline void assignSlots(const Shape &s, int cx, int cy, int stand, const int (*from)[2], int *who) {
int walk[4][4], best = 1 << 30;
for (int i = 0; i < 4; i++) {
search(from[i][0], from[i][1], [&](int x, int y) { return !solid[y][x] && !s.has(x - cx, y - cy); }, nowhere);
for (int j = 0; j < 4; j++) {
const int *q = s.slot[stand / 4][stand % 4][j];
walk[i][j] = seen[cy + q[1]][cx + q[0]] ? dist[cy + q[1]][cx + q[0]] : 999;
}
}
for (int code = 0; code < 256; code++) {
int r[4] = {code & 3, code >> 2 & 3, code >> 4 & 3, code >> 6}, used = 0, sum = 0;
for (int i = 0; i < 4; i++) { used |= 1 << r[i]; sum += walk[i][r[i]] * walk[i][r[i]]; }
if (used == 15 && sum < best) { best = sum; for (int i = 0; i < 4; i++) who[r[i]] = i; }
}
}
inline bool planAll(const Rect &b, Plan &p, int hx, int hy, int n, int *legs) {
p.crates = p.parks = 0;
p.home = (hy - b.y) * b.w + hx - b.x;
__builtin_memset(goalTaken, 0, sizeof goalTaken);
int left = (1 << crates) - 1;
for (int c = 0; c < crates; c++) {
nowX[c] = homeX[c]; nowY[c] = homeY[c];
for (int g = 0; g < goalCount[c]; g++) if (goals[c][g][0] == homeX[c] && goals[c][g][1] == homeY[c]) {
left &= ~(1 << c); takeGoal(c, homeX[c], homeY[c], true); break;
}
}
if (!Order{b, p}.go(hx, hy, left)) return false;
static int place[IDS][2];
for (int margin = 1; margin <= 3; margin++) {
avoidNothing();
p.parks = 0; *legs = 0;
int x0 = hx, y0 = hy;
for (int k = 0; k < p.crates; k++) {
const Shape &s = shapes[p.crate[k]];
if (!planStep(b, p, k, x0, y0)) return false;
if (route.legs > *legs) *legs = route.legs;
int x = nowX[p.crate[k]], y = nowY[p.crate[k]];
auto sweep = [&] { for (int i = 0; i < s.n; i++) avoidTile(x + s.x[i], y + s.y[i], margin); };
auto places = [&](int stand) { return s.slot[stand / 4][stand % 4]; };
sweep();
for (int l = 0; l < route.legs; l++) {
int d = pushDir(route.stand[l] / 4);
if (l && route.stand[l] != route.stand[l - 1] && rehearse(s, x, y, places(route.stand[l - 1]), places(route.stand[l])))
for (int i = 0; i < 4; i++) for (int t = 0; t <= dance.length; t++) avoidTile(dance.at[i][t] % S, dance.at[i][t] / S, 0);
for (int j = 0; j < route.len[l]; j++) { x += DX[d]; y += DY[d]; sweep(); }
}
const int *end = places(route.stand[route.legs - 1])[1];
x0 = x + end[0]; y0 = y + end[1];
}
if (!p.crates || n <= 0) return true;
const int from[2] = {hx, hy};
if (pick(p.crate[0], n, false, place, from) < n && pick(p.crate[0], n, false, place) < n) return false;
for (int i = 0; i < n; i++) p.park[i] = (place[i][1] - b.y) * b.w + place[i][0] - b.x;
p.parks = n;
bool good = true;
x0 = hx; y0 = hy;
for (int k = 0; k < p.crates && good; k++) {
good = planStep(b, p, k, x0, y0);
if (!good) break;
if (route.legs > *legs) *legs = route.legs;
const int *end = shapes[p.crate[k]].slot[route.stand[route.legs - 1] / 4][route.stand[route.legs - 1] % 4][1];
x0 = route.endX + end[0]; y0 = route.endY + end[1];
}
if (good) return true;
}
return false;
}
static State me;
static unsigned char raw[MAP_BYTES + 1];
static int baseX, baseY;
static bool opened;
struct Neighbour { State s; int u, v, key, left; unsigned value; };
static Neighbour near[24];
static int nears;
static int foot;
static Object view[5][5];
static Tile::Role ground[5][5];
inline Object seenAt(int x, int y) { return view[y - me.y + 2][x - me.x + 2]; }
inline bool inView(int x, int y) { return x >= me.x - 2 && x <= me.x + 2 && y >= me.y - 2 && y <= me.y + 2; }
inline bool antAt(int x, int y) { return inView(x, y) && seenAt(x, y) == Object::Player; }
inline bool crateAt(int x, int y) { return inView(x, y) && seenAt(x, y) == Object::BlockA; }
inline int count(int set) { return __builtin_popcount((unsigned)set); }
inline int highest(int set) { return 32 - __builtin_clz((unsigned)set | 1); }
constexpr int PATIENCE = 1000;
inline bool isMaze() { return me.family == SOLIDS && (me.roster >> 4); }
inline int wallsInView() {
int bits = 0;
for (int i = 0; i < 25; i++) bits |= (view[i / 5][i % 5] == Object::Wall) << i;
return bits;
}
inline void look() {
nears = 0;
for (int v = 0; v < 5; v++)
for (int u = 0; u < 5; u++) {
Tile t = sense(u - 2, v - 2);
view[v][u] = t.object; ground[v][u] = t.role;
if (t.paint == 1 || t.paint == 2) me.trail = 1;
if (u == 2 && v == 2) { foot = t.paint; continue; }
char first[2] = {KEYS[0], 0};
if (t.object == Object::Player && t.memory.has(first)) {
Neighbour &n = near[nears++];
n.s = State{};
Reader<ants::Snapshot> r{t.memory};
fields(r, n.s);
n.u = u - 2; n.v = v - 2; n.key = r.key; n.left = r.left; n.value = r.value;
}
}
}
static bool wasReset;
inline void settle() {
int act = me.act, k = me.dir;
wasReset = false;
me.act = STAY;
if (act == WALK) {
for (int i = 0; i < nears; i++) {
const Neighbour &n = near[i];
if (n.u == DX[k] && n.v == DY[k] && n.s.act == WALK && n.s.id < me.id &&
((me.rivals >> (6 * ((n.s.dir + 2) & 3))) & 63) == n.s.id + 1) return;
}
me.x += DX[k]; me.y += DY[k];
if (me.phase == EXPLORE) me.last = me.T;
} else if (act == PUSH && foot + 1 != me.foot) {
me.x += DX[k]; me.y += DY[k]; me.cx += DX[k]; me.cy += DY[k];
me.pushed++; me.last = me.T;
} else if (act == RESET && wallsInView() == me.home) {
wasReset = true;
bool drop = me.errors || me.phase == LATE || me.phase == LOST || (me.phase == EXPLORE && !me.plan.hash);
if (me.errors) { me.sx = me.sy = MID; me.frame = me.id; me.errors = 0; }
if (drop) { me.box = Rect{}; me.hash = me.whole = me.size = 0; }
me.x = me.sx; me.y = me.sy; me.epoch = (me.epoch + 1) & 15;
me.phase = EXPLORE; me.why = NONE; me.last = me.T;
me.trail = me.present = me.acks = me.abort = 0;
me.plan = Plan{};
}
}
inline void identify() {
for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) {
if (ground[v][u] >= Tile::Input) me.family = ARC;
if (view[v][u] == Object::BlockB || view[v][u] == Object::BlockC) me.family = PIANO;
if (view[v][u] == Object::BlockA && me.family == UNKNOWN) me.family = SOLIDS;
}
if (me.id < IDS) me.roster |= 1 << me.id;
for (int i = 0; i < nears; i++) {
const State &o = near[i].s;
me.roster |= o.roster;
if (o.family > me.family) me.family = o.family;
if ((o.why == CRATE_SHAPE || o.why == NO_ROUTE) && me.phase == EXPLORE && o.phase == EXPLORE && o.epoch == me.epoch) me.why = o.why;
}
}
inline bool crewLeft() {
for (int i = 0; i < nears; i++) {
const State &o = near[i].s;
if (o.epoch != me.epoch || (o.phase != CREW && o.phase != SPARE && o.phase != LATE)) continue;
if (o.phase != LATE || o.trail) me.trail = 1;
return true;
}
return false;
}
inline void shift(State &s, int dx, int dy) {
for (int *x : {&s.x, &s.sx, &s.cx}) *x += dx;
for (int *y : {&s.y, &s.sy, &s.cy}) *y += dy;
if (s.box.w) { s.box.x += dx; s.box.y += dy; }
}
inline void layGrid(const Rect &r) {
int x = r.x + r.w / 2 - S / 2, y = r.y + r.h / 2 - S / 2;
shift(me, baseX - x, baseY - y);
baseX = x; baseY = y;
}
inline void readMap() {
__builtin_memset(grid, 0, sizeof grid);
if (!me.box.w) return;
__builtin_memcpy(code, raw, me.size); codeSize = me.size;
decode(me.box.w, me.box.h);
for (int y = 0; y < me.box.h; y++) for (int x = 0; x < me.box.w; x++)
if (inside(me.box.x + x, me.box.y + y)) grid[me.box.y + y][me.box.x + x] = cells[y][x];
}
inline Rect surroundings() {
Rect r = me.box;
r.add(Rect{me.x - 2, me.y - 2, 5, 5});
return r;
}
inline bool openMap() {
if (opened) return true;
Rect r = surroundings();
if (r.w > SPAN || r.h > SPAN) return false;
layGrid(r);
readMap();
return opened = true;
}
inline bool keepMap() {
Rect b = knownBox();
if (!holds(b)) return false;
encodeGrid(b);
if (codeSize < 0) return false;
__builtin_memcpy(raw, code, codeSize);
me.size = codeSize; me.box = b; me.hash = hashGrid(b, baseX, baseY);
return true;
}
static bool changed, moved;
inline void mark(int x, int y, int v) {
unsigned char &g = grid[y][x];
if (!v || g == v) return;
if (!g) { g = v; changed = true; return; }
if ((g ^ v) & CRATE && (g & 3) == FLOOR && (v & 3) == FLOOR && isMaze()) { moved = true; return; }
me.errors = 1;
}
inline void observe() {
for (int v = -2; v <= 2; v++) for (int u = -2; u <= 2; u++) {
int x = me.x + u, y = me.y + v;
Object o = view[v + 2][u + 2];
int now = o == Object::Wall ? WALL : FLOOR | (o == Object::BlockA ? CRATE : 0) | (ground[v + 2][u + 2] == Tile::Target ? GOAL : 0);
if (me.whole && (grid[y][x] & 3) != FLOOR) continue;
mark(x, y, now);
}
}
inline bool related(const Neighbour &n, int &ax, int &ay) {
ax = -baseX; ay = -baseY;
if (n.s.frame == me.frame) return true;
ax = me.x + n.u - n.s.x; ay = me.y + n.v - n.s.y;
return n.s.act == STAY;
}
inline bool useful(const Neighbour &n) {
const State &o = n.s;
return o.phase == EXPLORE && o.epoch == me.epoch && o.box.w >= 3 && o.box.h >= 3 && o.box.h < S && o.box.w < S && o.size <= MAP_BYTES &&
(o.frame != me.frame || o.hash != me.hash);
}
inline void takeMap(const Neighbour &n, int ax, int ay) {
Reader<ants::Snapshot> r{sense(n.u, n.v).memory};
r.key = n.key; r.left = n.left; r.value = n.value;
for (int i = 0; i < n.s.size; i++) { int b; r(b, 8); code[i] = b; }
codeSize = n.s.size;
decode(n.s.box.w, n.s.box.h);
if (n.s.whole) {
for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
int a = x - n.s.box.x - ax, b = y - n.s.box.y - ay, mine = grid[y][x];
int now = a >= 0 && b >= 0 && a < n.s.box.w && b < n.s.box.h ? cells[b][a] : 0;
if (mine && now && (now & 3) == FLOOR) mark(x, y, now);
grid[y][x] = now;
}
me.whole = changed = true;
return;
}
for (int y = 0; y < n.s.box.h; y++) for (int x = 0; x < n.s.box.w; x++) mark(n.s.box.x + ax + x, n.s.box.y + ay + y, cells[y][x]);
}
static int adopt, shiftX, shiftY;
static bool stranger;
inline bool updateMap() {
changed = moved = false;
opened = false;
Rect area = surroundings();
int offer = 0;
bool take[24] = {};
for (int i = 0; i < nears; i++) {
int ax, ay;
if (me.whole || !useful(near[i]) || !related(near[i], ax, ay)) continue;
Rect r = near[i].s.box, both = area;
r.x += ax; r.y += ay;
both.add(r);
if (both.w > SPAN || both.h > SPAN) continue;
area = both; take[i] = true; offer ^= near[i].s.hash * (2 * i + 1) & 0xFFFFF;
}
if (area.w > SPAN || area.h > SPAN) return false;
if (me.why == MAP_FULL) {
if (!offer || offer == me.tried) return false;
me.tried = offer;
}
layGrid(area);
readMap();
opened = true;
observe();
if (me.whole) return true;
bool mine = changed, any = false;
int whole = me.whole, errors = me.errors;
bool was = moved;
for (int i = 0; i < nears; i++) any |= take[i];
if (any) {
__builtin_memcpy(spare_, grid, sizeof grid);
changed = false;
for (int i = 0; i < nears; i++) {
int ax, ay;
if (!take[i] || me.whole) continue;
related(near[i], ax, ay);
takeMap(near[i], ax, ay);
}
if (!changed || keepMap()) {
if (changed) { if (me.why == MAP_FULL) me.why = NONE; return true; }
} else {
__builtin_memcpy(grid, spare_, sizeof grid);
me.whole = whole; me.errors = errors; moved = was;
}
}
if (!mine) return true;
if (keepMap()) { if (me.why == MAP_FULL) me.why = NONE; return true; }
readMap();
return false;
}
inline void compareFrames() {
stranger = false; adopt = me.frame; shiftX = shiftY = 0;
bool committed = me.plan.hash;
for (int i = 0; i < nears; i++) {
const State &o = near[i].s;
if (o.phase == HALT || o.phase == LOST || o.epoch != me.epoch) continue;
if (o.frame == me.frame) {
if (o.act == STAY && (me.x + near[i].u != o.x || me.y + near[i].v != o.y)) me.errors = 1;
continue;
}
stranger = true;
if (o.act != STAY || me.plan.hash) continue;
bool theirs = o.plan.hash != 0, better = theirs ? !committed || o.frame < adopt : !committed && o.frame < adopt;
if (better) { adopt = o.frame; shiftX = o.x - me.x - near[i].u; shiftY = o.y - me.y - near[i].v; committed |= theirs; }
}
}
inline Action walk(int k) {
int x = me.x + DX[k], y = me.y + DY[k];
if (seenAt(x, y) != Object::Empty) return wait();
me.rivals = 0;
for (int j = 0; j < 4; j++) {
int a = x + DX[j], b = y + DY[j];
if (a == me.x && b == me.y) continue;
if (me.phase != CREW && !(me.T & 1) && crateAt(a, b)) return wait();
for (int i = 0; i < nears; i++)
if (near[i].s.phase != HALT && me.x + near[i].u == a && me.y + near[i].v == b) me.rivals |= (near[i].s.id + 1) << (6 * j);
}
me.act = WALK; me.dir = k;
return move("NESW"[k]);
}
inline bool standsFirm() {
int team = highest(me.roster | 128);
return me.T / 6 % team == me.id % team;
}
template <class B, class R> Action walkTo(int gx, int gy, B blocked, R taken, bool queue = false) {
auto goal = [&](int x, int y) { return x == gx && y == gy; };
auto open = [&](int x, int y) { return floorAt(x, y) && !crateAt(x, y) && !blocked(x, y); };
auto fair = [&](int x, int y) { return open(x, y) && (!taken(x, y) || goal(x, y)); };
auto find = [&](auto pass) { return search(me.x, me.y, pass, goal) >= 0; };
bool found = !standsFirm() && (find([&](int x, int y) { return fair(x, y) && !antAt(x, y); }) ||
(queue && find(fair)) ||
find([&](int x, int y) { return open(x, y) && !antAt(x, y); }));
if (!found && !find(fair) && !find(open)) return wait();
return way[gy][gx] < 4 ? walk(way[gy][gx]) : wait();
}
constexpr int WINDOW = 256, PRELUDE = 10, FALLBACK1 = 8192, FALLBACK2 = 14336;
constexpr int LONG_PRELUDE = 100, OVERDUE = 4000;
inline int windowEnd() { return (me.T + WINDOW - 1) / WINDOW * WINDOW; }
inline bool windowTurn() {
int end = windowEnd();
bool longer = me.phase == SPARE ? me.T - me.last > OVERDUE : me.phase == EXPLORE && !me.plan.hash && (end == FALLBACK1 || end == FALLBACK2);
return end - me.T <= (longer ? LONG_PRELUDE : PRELUDE);
}
inline bool joinsWindow() {
if (!windowTurn()) return false;
int end = windowEnd();
bool stalled = me.phase == EXPLORE && me.plan.hash && !me.plan.go && me.T - me.last > 64;
bool joins = stalled || me.phase == SPARE || me.phase == LATE || me.phase == LOST || (me.phase == CREW && me.abort) ||
end == FALLBACK1 || end == FALLBACK2;
bool supported = (isMaze() || (me.phase == LOST && me.family <= SOLIDS)) && (me.why == NONE || me.why == CONFLICT);
return joins && supported && !(me.phase == CREW && !me.abort);
}
inline bool crowded(int x, int y) {
for (int k = 0; k < 4; k++) if (inView(x + DX[k], y + DY[k]) && antAt(x + DX[k], y + DY[k]) && (x + DX[k] != me.x || y + DY[k] != me.y)) return true;
return false;
}
inline Action stepClear(bool spread = false) {
if (wallsInView() != me.home && !(spread && crowded(me.x, me.y))) return wait();
auto open = [](int x, int y) { return floorAt(x, y) && !crateAt(x, y) && !antAt(x, y); };
if (me.phase != LOST && openMap()) {
int at = search(me.x, me.y, open, [&](int x, int y) {
if (spread && crowded(x, y)) return false;
int bits = 0;
for (int i = 0; i < 25; i++) {
int g = grid[y + i / 5 - 2][x + i % 5 - 2] & 3;
if (!g && !me.whole) return false;
bits |= (g != FLOOR) << i;
}
return bits != me.home;
});
if (at >= 0 && way[at / S][at % S] < 4) return walk(way[at / S][at % S]);
}
if (spread) return wait();
for (int i = 0; i < 4 && me.act == STAY; i++) walk((me.id + me.T / 16 + i) & 3);
return me.act == WALK ? move("NESW"[me.dir]) : wait();
}
inline Action takeWindow() {
if (me.T % WINDOW) return stepClear();
if (wallsInView() == me.home) return wait();
me.act = RESET;
return reset();
}
static int places[IDS][2];
inline bool startCrate(int x, int y) { return grid[y][x] & CRATE; }
inline bool explore(Action &out) {
auto frontier = [](int x, int y) { return !grid[y - 1][x] || !grid[y + 1][x] || !grid[y][x - 1] || !grid[y][x + 1]; };
auto open = [](int x, int y) { return floorAt(x, y) && !startCrate(x, y) && !crateAt(x, y); };
int at = -1;
if (!standsFirm()) at = search(me.x, me.y, [&](int x, int y) { return open(x, y) && !antAt(x, y); }, frontier);
if (at < 0) at = search(me.x, me.y, open, frontier);
if (at < 0) return false;
int k = way[at / S][at % S];
out = k < 4 ? walk(k) : wait();
return true;
}
inline bool finishMap() {
unsigned short *part = order;
Rect b = knownBox();
auto crateBeyond = [&](int at, int k) {
for (int d : {k, k + 2}) {
int x = at % S, y = at / S;
while (b.has(x, y) && !grid[y][x]) { x += DX[d]; y += DY[d]; }
if (!b.has(x, y) || !(grid[y][x] & CRATE)) return false;
}
return true;
};
__builtin_memset(seen, 0, sizeof seen);
for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) {
if (grid[y][x] || seen[y][x]) continue;
int tail = 0;
bool closed = true;
part[tail++] = y * S + x; seen[y][x] = true;
for (int head = 0; head < tail; head++) for (int k = 0; k < 4; k++) {
int u = part[head] % S + DX[k], v = part[head] / S + DY[k];
if (!b.has(u, v)) { closed = false; continue; }
if (grid[v][u] & CRATE) continue;
if (grid[v][u]) {
closed = closed && grid[v][u] == WALL && (crateBeyond(part[head], 0) || crateBeyond(part[head], 1));
continue;
}
if (!seen[v][u]) { seen[v][u] = true; part[tail++] = v * S + u; }
}
if (closed) for (int i = 0; i < tail; i++) grid[part[i] / S][part[i] % S] = FLOOR | CRATE;
}
search(me.x, me.y, [](int x, int y) { return floorAt(x, y) && !startCrate(x, y); }, nowhere);
Rect r{};
for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
if (!seen[y][x] && !startCrate(x, y)) grid[y][x] = WALL;
else r.add(x, y);
}
r = {r.x - 1, r.y - 1, r.w + 2, r.h + 2};
for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (!r.has(x, y)) grid[y][x] = 0;
if (!keepMap()) return false;
me.whole = 1;
if (!findCrates(me.box) || !findGoals(me.box)) me.why = CRATE_SHAPE;
return true;
}
inline int planHash() {
unsigned h = 2166136261u;
auto add = [&](int v) { h = (h ^ (unsigned)v) * 16777619u; };
const Plan &p = me.plan;
add(me.hash); add(me.frame); add(me.epoch); add(me.present); add(p.home); add(p.crates); add(p.parks);
for (int c : p.crew) add(c);
for (int i = 0; i < p.crates; i++) { add(p.crate[i]); add(p.goal[i]); }
for (int i = 0; i < p.parks; i++) add(p.park[i]);
h ^= h >> 15;
return (h & 0x3fffffff) | 1;
}
inline int teamSize() {
int hint = 4 + 2 * crates, known = highest(me.roster);
return known > hint ? known : hint < IDS ? hint : IDS;
}
inline int findPlaces(int n) {
int found = 0, most = 0, best[IDS][2];
for (int skip = me.epoch % 4; skip >= 0; skip--) for (int margin = 2, left = skip; margin > 0; margin--) {
avoidNothing();
for (int c = 0; c < crates; c++) for (int i = 0; i < shapes[c].n; i++) avoidTile(homeX[c] + shapes[c].x[i], homeY[c] + shapes[c].y[i], margin);
for (int tries = 0; tries < 12; tries++) {
found = pick(0, n, true, places);
if (!found) break;
if (found == n && left-- <= 0) return n;
if (found > most) { most = found; __builtin_memcpy(best, places, sizeof best); }
for (int i = 0; i < found; i++) avoidTile(places[i][0], places[i][1], found == n ? 2 : 0);
}
}
if (most) __builtin_memcpy(places, best, sizeof best);
return most;
}
inline bool makePlan() {
if (!openMap() || !findCrates(me.box) || !findGoals(me.box)) return false;
int n = 0, ids[4], from[4][2], legs = 0, found = findPlaces(teamSize());
for (int i = 0; i < IDS && n < 4; i++) if (me.present >> i & 1) ids[n++] = i;
for (int i = 0; i < 4; i++) {
from[i][0] = me.x; from[i][1] = me.y;
if (ids[i] < found) { from[i][0] = places[ids[i]][0]; from[i][1] = places[ids[i]][1]; }
for (int j = 0; j < nears; j++) if (near[j].s.id == ids[i]) { from[i][0] = me.x + near[j].u; from[i][1] = me.y + near[j].v; }
}
Plan &p = me.plan;
if (!planAll(me.box, p, me.x, me.y, count(me.present) - 4, &legs)) return false;
for (int i = 0; i < 4; i++) p.crew[i] = ids[i];
if (p.crates) {
int who[4] = {0, 1, 2, 3};
if (!planStep(me.box, p, 0, me.x, me.y)) return false;
int c = p.crate[0];
assignSlots(shapes[c], homeX[c], homeY[c], route.stand[0], from, who);
for (int i = 0; i < 4; i++) p.crew[i] = ids[who[i]];
}
static State s;
s = me; s.phase = CREW; s.act = WALK; s.legs = legs; s.plan.hash = 1;
if (stateBits(s) + 8 * me.size > CAPACITY) return false;
p.hash = planHash();
me.acks = 1 << me.id; me.last = me.T;
return true;
}
inline int parkX(int i) { return me.box.x + me.plan.park[i] % me.box.w; }
inline int parkY(int i) { return me.box.y + me.plan.park[i] / me.box.w; }
inline int myPark() {
int index = 0;
for (int i = 0; i < me.id; i++) index += me.present >> i & 1;
for (int c : me.plan.crew) index -= c < me.id;
return index;
}
inline Action agree() {
int before = me.present;
Plan &p = me.plan;
if (!p.hash) me.present |= 1 << me.id;
for (int i = 0; i < nears; i++) {
const State &o = near[i].s;
if (o.phase != EXPLORE || o.frame != me.frame || o.epoch != me.epoch) continue;
if (!p.hash && !o.plan.hash) me.present |= o.present;
if (!p.hash && o.plan.hash && (o.present >> me.id & 1)) {
int mine = me.present;
me.present = o.present; p = o.plan; p.go = 0;
if (planHash() == o.plan.hash) { me.acks = 1 << me.id; me.last = me.T; }
else { p = Plan{}; me.present = mine; }
}
if (p.hash && o.plan.hash == p.hash) { me.acks |= o.acks; if (o.plan.go) p.go = o.plan.go; }
}
if (me.present != before) me.last = me.T;
bool host = !(me.present & ((1 << me.id) - 1));
if (!p.hash && host && isMaze() && !me.why) {
int n = count(me.present);
bool all = me.present == me.roster && n >= 6;
if (all && openMap() && findCrates(me.box)) all = n >= teamSize();
if ((all || (n >= 4 && me.T - me.last > PATIENCE)) && !makePlan()) { me.why = NO_ROUTE; p = Plan{}; }
}
if (p.hash && host && !p.go && (me.acks & me.present) == me.present) p.go = me.T + count(me.present) + 2;
if (p.go && me.T >= p.go) {
me.phase = SPARE; me.slot = myPark();
for (int i = 0; i < 4; i++) if (p.crew[i] == me.id) { me.phase = CREW; me.slot = i; }
me.turn = 0; me.legs = me.leg = me.pushed = me.begun = 0; me.last = me.T;
}
return wait();
}
inline Action gather() {
Action out = wait();
if (!me.whole) {
if (explore(out)) return out;
if (!finishMap()) { me.why = MAP_FULL; return wait(); }
}
if (me.why || !findCrates(me.box)) return wait();
int n = teamSize();
if (me.id >= n || findPlaces(n) <= me.id) return wait();
int gx = places[me.id][0], gy = places[me.id][1];
bool seated = me.x == gx && me.y == gy;
for (int i = 0; i < nears && me.T - me.last > 40; i++)
seated = seated || (near[i].s.present && near[i].s.frame == me.frame && near[i].s.epoch == me.epoch);
if (seated) return agree();
return walkTo(gx, gy, startCrate, [&](int x, int y) {
for (int i = 0; i < n; i++) if (places[i][0] == x && places[i][1] == y) return true;
return false;
});
}
constexpr int LEAD = 16;
constexpr int STUCK = 64;
inline Action pushCycle(int side) {
int k = pushDir(side), ahead = sense(DX[k], DY[k]).paint;
if (me.T & 1) return foot == ahead ? paint(ahead == 1 ? 2 : 1) : wait();
if (foot == ahead) return wait();
me.act = PUSH; me.dir = k; me.foot = foot + 1;
return move("NESW"[k]);
}
inline void layCrates() {
const Plan &p = me.plan;
for (int c = 0; c < crates; c++) { nowX[c] = homeX[c]; nowY[c] = homeY[c]; }
for (int i = 0; i < me.turn; i++) { nowX[p.crate[i]] = me.box.x + p.goal[i] % me.box.w; nowY[p.crate[i]] = me.box.y + p.goal[i] / me.box.w; }
int c = me.turn < p.crates ? p.crate[me.turn] : -1;
if (c >= 0 && me.legs) { nowX[c] = me.cx; nowY[c] = me.cy; }
__builtin_memset(crateNow, 0, sizeof crateNow);
for (int i = 0; i < crates; i++) for (int j = 0; j < shapes[i].n; j++) crateNow[nowY[i] + shapes[i].y[j]][nowX[i] + shapes[i].x[j]] = true;
layObstacles(c);
layParked(me.box, p);
}
inline bool beginCrate() {
const Plan &p = me.plan;
int hx = me.box.x + p.home % me.box.w, hy = me.box.y + p.home / me.box.w, from[4][2];
if (me.turn) {
int c = p.crate[me.turn - 1], stand = me.stand[me.legs - 1], x = me.box.x + p.goal[me.turn - 1] % me.box.w, y = me.box.y + p.goal[me.turn - 1] / me.box.w;
for (int i = 0; i < 4; i++) { from[i][0] = x + shapes[c].slot[stand / 4][stand % 4][i][0]; from[i][1] = y + shapes[c].slot[stand / 4][stand % 4][i][1]; }
hx = from[1][0]; hy = from[1][1];
}
if (!planStep(me.box, p, me.turn, hx, hy) || !route.legs) return false;
int c = p.crate[me.turn];
if (me.turn) {
int who[4] = {0, 1, 2, 3}, was = me.slot;
assignSlots(shapes[c], nowX[c], nowY[c], route.stand[0], from, who);
for (int i = 0; i < 4; i++) if (who[i] == was) me.slot = i;
}
me.cx = nowX[c]; me.cy = nowY[c]; me.leg = me.pushed = me.begun = 0; me.legs = route.legs; me.fill = route.fill;
for (int i = 0; i < route.legs; i++) { me.stand[i] = route.stand[i]; me.len[i] = route.len[i]; }
me.last = me.T + 2 * route.approach;
return true;
}
inline Action giveUp() { me.abort = 1; return wait(); }
inline Action crew() {
const Plan &p = me.plan;
if (me.abort) return wait();
if (!findCrates(me.box)) return giveUp();
if (me.turn < p.crates && !me.legs && !beginCrate()) return giveUp();
while (me.turn < p.crates && me.pushed >= me.len[me.leg]) {
me.pushed = 0;
if (++me.leg < me.legs) { if (me.stand[me.leg] != me.stand[me.leg - 1]) me.begun = me.T; continue; }
if (++me.turn < p.crates && !beginCrate()) return giveUp();
if (me.turn == p.crates) me.last = me.T;
}
layCrates();
for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) {
int x = me.x + u - 2, y = me.y + v - 2;
if ((view[v][u] == Object::BlockA) != crateNow[y][x] || (view[v][u] == Object::Wall && floorAt(x, y))) return giveUp();
}
for (int i = 0; i < nears; i++) if (near[i].s.phase == CREW && near[i].s.epoch == me.epoch && near[i].s.abort) return giveUp();
if (me.turn == p.crates) {
if (me.T > me.last + 600) return giveUp();
for (int v = 0; v < 5; v++) for (int u = 0; u < 5; u++) if (view[v][u] == Object::BlockA && ground[v][u] != Tile::Target) return giveUp();
return done();
}
if (me.errors || me.T > me.last + STUCK) return giveUp();
const Shape &s = shapes[p.crate[me.turn]];
auto group = [&](int stand) { return s.slot[stand / 4][stand % 4]; };
if (me.begun) {
if (!rehearse(s, me.cx, me.cy, group(me.stand[me.leg - 1]), group(me.stand[me.leg]))) return giveUp();
const unsigned short *path = dance.at[me.slot];
int step = me.T - me.begun, here = me.y * S + me.x;
if (step > STEPS) step = STEPS;
while (step >= 0 && path[step] != here) step--;
if (step < 0) return giveUp();
if (step < dance.arrive[me.slot]) {
int next = path[step + 1];
for (int k = 0; k < 4; k++) if (here + DY[k] * S + DX[k] == next) return walk(k);
return wait();
}
me.slot = dance.to[me.slot]; me.begun = 0;
}
const int(*slot)[2] = group(me.stand[me.leg]);
auto on = [&](int i) { return me.x == me.cx + slot[i][0] && me.y == me.cy + slot[i][1]; };
auto takenBy = [&](int i) { return antAt(me.cx + slot[i][0], me.cy + slot[i][1]) && !on(i); };
if (me.leg || me.pushed) return on(me.slot) ? pushCycle(me.stand[me.leg] / 4) : giveUp();
auto parkedAt = [&](int x, int y) { for (int i = 0; i < p.parks; i++) if (x == parkX(i) && y == parkY(i)) return true; return false; };
auto open = [&](int x, int y) { return floorAt(x, y) && !crateNow[y][x] && !antAt(x, y); };
int here = -1;
for (int i = 0; i < 4; i++) if (on(i)) here = i;
if (here >= 0) me.slot = here;
bool slow = me.T > me.last;
if (slow && here < 0 && me.T == me.last + 1) me.slot = me.fill >> 6 & 3;
for (int r = 0; r < 4 && (slow || !(me.fill >> 8)); r++) {
int i = me.fill >> (2 * r) & 3, x = me.cx + slot[i][0], y = me.cy + slot[i][1];
if (i == here) break;
if (here < 0 || !inView(x, y) || takenBy(i)) continue;
if (search(me.x, me.y, open, [&](int a, int b) { return a == x && b == y; }) >= 0 && dist[y][x] < 5) {
me.slot = i;
return walk(way[y][x]);
}
}
if (here >= 0) return pushCycle(me.stand[me.leg] / 4);
if (takenBy(me.slot)) for (int r = 3; r >= 0; r--) {
int i = me.fill >> (2 * r) & 3;
if (!takenBy(i)) { me.slot = i; break; }
}
int gx = me.cx + slot[me.slot][0], gy = me.cy + slot[me.slot][1];
return walkTo(gx, gy, [](int x, int y) { return crateNow[y][x]; }, [&](int x, int y) {
for (int i = 0; i < 4; i++) if (x == me.cx + slot[i][0] && y == me.cy + slot[i][1]) return true;
return parkedAt(x, y);
}, true);
}
inline bool parkFree(int i) { return inView(parkX(i), parkY(i)) && seenAt(parkX(i), parkY(i)) == Object::Empty; }
inline bool parked() {
const Plan &p = me.plan;
if (me.slot >= p.parks) return true;
if (me.x != parkX(me.slot) || me.y != parkY(me.slot)) return false;
bool searching = false;
for (int i = 0; i < nears; i++) {
const State &o = near[i].s;
if (o.phase != SPARE || o.epoch != me.epoch) continue;
bool there = false;
for (int j = 0; j < p.parks; j++) there |= me.x + near[i].u == parkX(j) && me.y + near[i].v == parkY(j);
searching |= !there;
}
for (int i = p.parks - 1; searching && i > me.slot; i--) if (parkFree(i)) { me.slot = i; return false; }
return true;
}
inline Action spare() {
if (me.T < me.last + LEAD) return done();
const Plan &p = me.plan;
for (int i = 0; i < p.parks && antAt(parkX(me.slot), parkY(me.slot)) && (me.x != parkX(me.slot) || me.y != parkY(me.slot)); i++)
me.slot = me.slot ? me.slot - 1 : p.parks - 1;
Action a = walkTo(parkX(me.slot), parkY(me.slot), startCrate, [&](int x, int y) {
for (int i = 0; i < p.parks; i++) if (x == parkX(i) && y == parkY(i)) return true;
return false;
});
return a == wait() ? done() : a;
}
Action finish(Action action) {
shift(me, baseX, baseY);
baseX = baseY = 0;
Writer w;
fields(w, me);
for (int i = 0; i < me.size; i++) { int b = raw[i]; w(b, 8); }
if (w.at > CAPACITY) {
me = State{}; me.T = 1; me.phase = HALT; me.why = MAP_FULL;
w = Writer{}; fields(w, me);
action = wait();
}
memory.clear();
for (int i = 0; i * 31 < w.at; i++) { char k[2] = {KEYS[i], 0}; memory[k] = (int)outgoing[i]; }
return action;
}
Action halt(int why) {
me.phase = HALT; me.why = why; me.act = STAY;
me.box = Rect{}; me.size = me.whole = me.hash = 0; me.present = 0; me.plan = Plan{};
return finish(wait());
}
Action step() {
Reader<ants::Memory> r{memory};
fields(r, me);
if (me.phase == HALT) return wait();
for (int i = 0; i < me.size; i++) { int b; r(b, 8); raw[i] = b; }
bool first = !me.T;
if (first) {
me.x = me.y = me.sx = me.sy = MID;
me.frame = me.id = player_id;
}
me.T++;
look();
if (first) me.home = wallsInView();
settle();
if (wasReset) return finish(reset());
identify();
if (me.family == PIANO || me.family == ARC || me.id >= IDS) return halt(NOT_MAZE);
if (me.x < 8 || me.y < 8 || me.x > 1015 || me.y > 1015) return halt(MAP_FULL);
auto lost = [] {
me.phase = LOST; me.why = CONFLICT;
if (joinsWindow()) return finish(takeWindow());
return finish(crewLeft() ? done() : stepClear());
};
if (me.phase == LOST || (me.phase == EXPLORE && me.errors)) return lost();
bool window = joinsWindow(), late = false;
if (me.phase == LATE && !me.trail) crewLeft();
if (me.phase == EXPLORE && isMaze() && !me.plan.go) late = crewLeft() || (me.trail && (!me.why || me.why == MAP_FULL));
if (late) { me.phase = LATE; me.why = NONE; me.plan = Plan{}; me.present = 0; }
if (window) return finish(me.T == 1 ? wait() : takeWindow());
if (me.phase == LATE) return finish(me.trail ? done() : wait());
if (me.phase == SPARE) for (int i = 0; i < nears; i++) me.abort |= near[i].s.epoch == me.epoch && near[i].s.abort;
if (me.phase == SPARE && me.abort) return finish(openMap() ? stepClear(true) : wait());
if (me.phase == SPARE) return finish(parked() ? done() : openMap() ? spare() : done());
if (me.phase == CREW) return finish(!openMap() ? wait() : me.abort ? stepClear(true) : crew());
compareFrames();
if (windowTurn()) adopt = me.frame;
bool calm = adopt == me.frame && me.whole && (me.present || me.why);
if (!calm) {
bool fits = updateMap();
if (me.errors) return lost();
if (!fits) me.why = me.why ? me.why : MAP_FULL;
if (moved) {
me.phase = LATE; me.why = NONE; me.plan = Plan{}; me.present = 0;
return finish(wait());
}
if (adopt != me.frame && openMap()) {
baseX += shiftX; baseY += shiftY; me.frame = adopt;
if (me.present) me.present = 1 << me.id;
if (me.box.w) me.hash = hashGrid(me.box, baseX, baseY);
return finish(wait());
}
if (!fits) return finish(wait());
}
if (me.T == 1) return finish(wait());
me.sync = stranger ? (me.sync + 1) % 7 : 0;
if (me.sync == 1 || me.sync == 2) return finish(wait());
if (me.present) return finish(agree());
return finish(me.why ? wait() : gather());
}
