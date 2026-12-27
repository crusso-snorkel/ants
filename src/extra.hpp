// Stage B: what an ant remembers besides the state in state.hpp. Read and written only in phase DEPOT.
#pragma once

enum Trip { STAGE, DELIVER, SHOVE, INSPECT };  // out of the way, home, out of a pocket, final check
enum Role { CARRY, WANDER, HOME, FREE, OUT, WORK, KEEP, HOST };
// The host's word to one ant: take my cell; go on a trip; forget your load; (your load is on show); it is kept; copy what I show.
enum Ask { NO_ORDER, TAKE, GO, DROP, MAIL, STORED, POST };
constexpr int WINDOW_R = 20, MOST_ROUTE = 62, MOST_OUTS = 16, FAR_SIDE = 1023, LOST_AFTER = 300;
constexpr int KEEPER_BITS = 1680, HOST_BITS = 960, CLIP_BITS = 1000, WANDER_BITS = 1300;
struct Extra {
  int role, site, px, py;                          // site: which version of the depot's place is known, 0 for none
  int cell, x0, y0, x1, y1, full;                  // the part of the plane whose tiles this ant keeps
  int docked, since, seat, look;                   // unloading; turn of the last progress; place in the 5x5
  int tx, ty, wx, wy, legs, at;                    // trip: its centre, next corner, the way there, legs done
  int order, who, outs, complete, ready;
  int step, packs, team, crew, gone;               // hand-out: posters done, number of packs, sets of IDs: all, the pushers, the bearers
  unsigned char leg[MOST_ROUTE], outId[MOST_OUTS], outX[MOST_OUTS], outY[2 * MOST_OUTS];  // leg: direction + 4 * length
};
template <class IO> constexpr void extra(IO &io, State &s, Extra &x) {
  auto byte = [&](unsigned char &v, int n) { int w = v; io(w, n); v = w; };
  auto place = [&](int &a, int &b) { io(a, 10); io(b, 10); };
  io(x.role, 3);
  io(x.site, 3);
  if (x.site) place(x.px, x.py);
  io(x.since, 15);
  if (x.role == HOME) {
    io(x.docked, 1); io(x.look, 1);
  }
  if (x.role >= KEEP) {
    io(x.cell, 1);
    if (x.cell) { place(x.x0, x.y0); place(x.x1, x.y1); }
    io(x.seat, 5);
  }
  if (x.role >= KEEP || x.role == FREE) io(x.full, 1);
  if (x.role == HOST) {
    const int idBits = 5 + (s.family == PIANO);
    io(x.order, 3); io(x.who, idBits); io(x.complete, 1); io(x.ready, 1);
    if (x.ready) {
      io(x.step, 4);
      if (s.family == PIANO) { for (int i : upTo{4}) byte(x.outId[i], 6); io(x.team, 16); io(x.packs, 6); io(x.crew, 2); io(x.gone, 4); io(x.tx, 6); io(x.look, 3); io(x.at, 7); io(x.outs, 5); for (int i : upTo{16}) byte(x.outX[i], 8); for (int i : upTo{32}) byte(x.outY[i], 8); for (int i = 0; i < 3 * x.outs && i < MOST_ROUTE; i++) byte(x.leg[i], 8); }
      else { io(x.packs, 4); io(x.team, IDS); io(x.crew, IDS); io(x.gone, IDS); }
    } else {
      io(x.outs, 5);
      for (int i = 0; i < x.outs && i < MOST_OUTS; i++) { byte(x.outId[i], idBits); byte(x.outX[i], 7); byte(x.outY[i], 7); }
    }
  }
  bool trip = x.role == OUT || x.role == WORK || x.role == CARRY || (x.role == HOME && !x.docked);
  if (trip || (x.role == HOST && (x.order == GO || (x.order == POST && s.family != PIANO)))) {
    place(x.tx, x.ty);
    io(x.legs, 6);
    for (int i = 0; i < x.legs && i < MOST_ROUTE; i++) byte(x.leg[i], 7);
    if (trip && x.legs) { io(x.at, 6); place(x.wx, x.wy); }
  }
}
static Extra ex, nx[24];
