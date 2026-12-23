// Sokoban: what an ant remembers besides the state in state.hpp. Read and written only in phase SOKO.
#pragma once

enum SokoJob { MEET, PUSHING, REST };              // together and waiting; a plan at work; no plan: keeps still
constexpr int MOST_LEGS = 170, SOKO_BITS = 286;   // More legs than there is room for.
// SOKO_BITS: the most that anything but legs and map can need
// since: the turn from which all four agree. stand: group + 4 * side + 16 * crate. The crates are numbered as tellApart() finds them.
struct Soko { int job, since, crates; unsigned char stand[MOST_LEGS], len[MOST_LEGS]; };
// 6 for the pushes, 4 for the places, and enough for the number of the crate.
inline constexpr int legBits(int crates) { return 42 - __builtin_clz(crates | 1); }
template <class IO> constexpr void sokoExtra(IO &io, State &s, Soko &x) {
  io(x.job, 2);
  if (x.job == MEET) io(x.since, 15);
  if (x.job != PUSHING) return;
  io(x.crates, 4);
  io(s.slot, 2);
  io(s.begun, 15);
  io(s.fill, 9);
  io(s.acks, 4);
  io(s.leg, 8);
  io(s.pushed, 6);
  io(s.legs, 8);
  for (int i = 0; i < s.legs && i < MOST_LEGS; i++) {
    int v = x.len[i] | x.stand[i] << 6;
    io(v, legBits(x.crates));
    x.len[i] = v & 63; x.stand[i] = v >> 6;
  }
}
static Soko soko, nearSoko[24];
