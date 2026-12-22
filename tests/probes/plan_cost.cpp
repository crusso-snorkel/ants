// Probe: wall time of a flood fill over PLANS copies of a W x H x 4 state space on every step.
#ifndef W
#define W 29
#define H 29
#endif
static unsigned short dist[W * H * 4];
static int queue[W * H * 4];
Action step() {
  int head = 0, tail = 0;
  for (int &q : queue) q = 0;
  for (auto &v : dist) v = 65535;
  int s = (int)memory["n"]++ % (W * H * 4);
  dist[s] = 0; queue[tail++] = s;
  while (head < tail) {
    int at = queue[head++], f = at & 3, p = at >> 2, x = p % W, y = p / W;
    auto go = [&](int v) { if (dist[v] == 65535) { dist[v] = dist[at] + 1; queue[tail++] = v; } };
    if (x) go((p - 1) * 4 + f);
    if (x < W - 1) go((p + 1) * 4 + f);
    if (y) go((p - W) * 4 + f);
    if (y < H - 1) go((p + W) * 4 + f);
    go(p * 4 + ((f + 1) & 3));
  }
  memory["t"] = dist[W * H * 2];
  return wait();
}
