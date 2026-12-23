// Stage B, part 1: what a depot ant remembers besides Stage A's state. Read and written only in phase DEPOT.
enum Role { CARRY, WANDER, HOME, FREE, OUT, WORK, KEEP, HOST };
enum Ask { NO_ORDER, TAKE, GO, DROP, MAIL, STORED, POST };  // to one ant: take my cell; go on a trip; forget your load; (your load is on show); it is kept; copy what I show
constexpr int WINDOW_R = 20, MOST_ROUTE = 48, MOST_OUTS = 16, FAR_SIDE = 1023;
constexpr int KEEPER_BITS = 1680, HOST_BITS = 960, CLIP_BITS = 1000, WANDER_BITS = 1300, LOST_AFTER = 300;
struct Extra {
  int role, site, px, py;                          // site: which version of the depot's place is known, 0 for none
  int cell, x0, y0, x1, y1, full;                  // the part of the plane whose tiles this ant keeps
  int docked, since, seat, look;                         // unloading; turn of the last progress; place in the 5x5
  int tx, ty, wx, wy, legs, at; unsigned char leg[MOST_ROUTE];   // trip: its centre, next corner, the way there (dir + 4 * length), legs done
  int order, who, outs, complete, ready;
  int step, packs, team, crew, gone;               // hand-out: posters done, number of packs, sets of IDs: all, the pushers, the bearers
  unsigned char outId[MOST_OUTS], outX[MOST_OUTS], outY[MOST_OUTS];
};
template <class IO> constexpr void small(IO &io, unsigned char &v, int n) { int w = v; io(w, n); v = (unsigned char)w; }  // 25 of these records exist
template <class IO> constexpr void extra(IO &io, Extra &x) {
  io(x.role, 3);
  io(x.site, 3);
  if (x.site) { io(x.px, 10); io(x.py, 10); }
  io(x.since, 15);
  if (x.role == HOME) { io(x.docked, 1); io(x.look, 1); }
  if (x.role >= KEEP) {
    io(x.cell, 1); io(x.full, 1);
    if (x.cell) { io(x.x0, 10); io(x.y0, 10); io(x.x1, 10); io(x.y1, 10); }
  }
  if (x.role == KEEP) io(x.seat, 5);
  if (x.role == FREE) io(x.full, 1);
  if (x.role == HOST) {
    io(x.order, 3); io(x.who, 5); io(x.seat, 5); io(x.complete, 1); io(x.ready, 1);
    if (x.ready) { io(x.step, 4); io(x.packs, 4); io(x.team, IDS); io(x.crew, IDS); io(x.gone, IDS); }
    else {
      io(x.outs, 5);
      for (int i = 0; i < x.outs && i < MOST_OUTS; i++) { small(io, x.outId[i], 5); small(io, x.outX[i], 7); small(io, x.outY[i], 7); }
    }
  }
  bool trip = x.role == OUT || x.role == WORK || x.role == CARRY || (x.role == HOME && !x.docked);
  if (trip || (x.role == HOST && (x.order == GO || x.order == POST))) {
    io(x.tx, 10); io(x.ty, 10);
    io(x.legs, 6);
    for (int i = 0; i < x.legs && i < MOST_ROUTE; i++) small(io, x.leg[i], 7);
    if (trip && x.legs) { io(x.at, 6); io(x.wx, 10); io(x.wy, 10); }
  }
}
static Extra ex, nx[24];
