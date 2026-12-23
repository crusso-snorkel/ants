// Sokoban: what an ant remembers besides the state in state.hpp. Read and written only in phase SOKO.
#pragma once

enum SokoRole { MEET, PUSHING, HOMED, REST };      // together and waiting; a plan at work; solved; no plan: keeps still
constexpr int MOST_LEGS = 101, LEG_BITS = 10, SOKO_BITS = 300;  // SOKO_BITS: the most that anything but legs and map can need
struct Soko { int role, since; unsigned char stand[MOST_LEGS], len[MOST_LEGS]; };  // since: the turn from which all four agree
template <class IO> constexpr void sokoExtra(IO &io, State &s, Soko &x) {
  io(x.role, 3);
  if (x.role == MEET) io(x.since, 15);
  if (x.role != PUSHING) return;
  io(s.cx, 10);
  io(s.cy, 10);
  io(s.slot, 2);
  io(s.begun, 15);
  io(s.fill, 9);
  io(s.acks, 4);
  io(s.leg, 7);
  io(s.pushed, 6);
  io(s.legs, 7);
  for (int i = 0; i < s.legs && i < MOST_LEGS; i++) {
    int v = x.stand[i] | x.len[i] << 4;
    io(v, LEG_BITS);
    x.stand[i] = v & 15; x.len[i] = v >> 4;
  }
}
static Soko soko, nearSoko[24];
