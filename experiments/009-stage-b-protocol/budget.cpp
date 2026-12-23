// The most state bits per role of the depot protocol, what is left for a map, and the JSON size of a completely full memory.
#include <fake_engine.hpp>
#include <ants.hpp>
#include "depot.cpp"
static int most(int role, int walking, int legs, int order, int outs, int docked) {
  State s{}; s.act = walking ? WALK : STAY; s.box.w = 1; s.present = 1; BitCount c; fields(c, s);
  Extra x{}; x.role = role; x.site = 1; x.cell = role >= KEEP; x.legs = legs; x.order = order; x.outs = outs; x.docked = docked; extra(c, x); return c.n;
}
int main() {
  struct { const char *name; int bits; } r[] = {{"wander", most(WANDER, 1, 0, 0, 0, 0)}, {"keeper", most(KEEP, 1, 0, 0, 0, 0)}, {"free", most(FREE, 1, 0, 0, 0, 0)}, {"trip_48_legs", most(OUT, 1, 48, 0, 0, 0)}, {"trip_12_legs", most(OUT, 1, 12, 0, 0, 0)},
    {"load_waiting", most(HOME, 1, 0, 0, 0, 1)}, {"host_16_out", most(HOST, 0, 0, 0, 16, 0)}, {"host_order_go", most(HOST, 0, 48, GO, 16, 0)}};
  printf("{\"capacity\": %d", CAPACITY); for (auto &q : r) printf(", \"%s\": [%d, %d]", q.name, q.bits, CAPACITY - q.bits);
  printf(", \"json_full\": %d}\n", 2 + VALUES * 15 - 1);
}
