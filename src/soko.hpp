// Sokoban: what an ant remembers besides the state in state.hpp. Read and written only in phase SOKO.
#pragma once

enum SokoJob { MEET, PUSHING, REST, SOLVED };       // together and waiting; a plan at work; no plan: asks for a reset; solved
constexpr int MOST_LEGS = 170, SOKO_BITS = 299;   // More legs than there is room for.
constexpr int MOST_PIECES = 15, MOST_FREE = 8;    // Piano: free ones have four bits each in me.wrong
// SOKO_BITS: the most that anything but legs and map can need
constexpr int FIFTH = 1000;                       // turns together without a sign of a fifth ant. Longest error on a maze: 698
// how: which way to tell the crates apart has worked, see tellApart().
// since: the turn from which all four agree. stand: group + 4 * side + 16 * crate. The crates are numbered as tellApart() finds them.
static struct Talk { int job, since, plans; } nearSoko[24];  // all that an ant needs to know of another
// Piano: stand is move + 8 * piece; without pinned pieces all legs of a plan are for one, and only how knows which. crates: how many pieces;
// pins: how many of them are pinned, the last ones; how: with one piece the idea of it, or else which one moves;
// at: their poses, from the corner of the map, or the angle of a pinned one. While they are
// together without a plan, the angles are those of the gates with a known hinge, in reading order of the hinges; place: where the ants come from, and the places to push from, as tiles from the pivot.
// own: if the group is OWN, four numbers of places beside the crate, see beside().
constexpr int OWN = 3;
static struct Soko : Talk { int crates, pins, how, at[MOST_PIECES], place[8], own[MOST_LEGS + 1]; unsigned short stand[MOST_LEGS + 1]; unsigned char len[MOST_LEGS + 1]; } soko;
// 6 for the pushes, 4 for the places, and enough for the number of the crate.
inline constexpr int legBits(int crates) { return 42 - __builtin_clz(((crates - 1) & 15) | 1); }
inline constexpr int moveBits(int pins) { return pins ? 13 : 9; }
constexpr int PIANO_BYTES = MAP_BYTES - 7;        // for the map: what a Piano ant has to know besides is more
template <class IO> constexpr void sokoExtra(IO &io, State &s, Soko &x) {
  io(x.job, 2);
  io(x.crates, 4);                                // 0: there was no plan yet, so no crate has moved
  if (s.family != PIANO) io(x.plans, 5);          // made since the last reset
  else if (x.job != PUSHING) io(s.noticed, 15);
  if (x.job == MEET) {
    io(x.since, 15);
    if (s.family == PIANO) { io(x.pins, 4); for (int i = 0; i < x.pins && i < MOST_PIECES; i++) io(x.at[i], 5); }
  }
  if (x.job != PUSHING) return;
  if (s.family == PIANO) {                        // see haul.hpp
    io(x.pins, 4);
    for (int i = 0; i < x.crates && i < MOST_PIECES; i++) io(x.at[i], i < x.crates - x.pins ? 20 : 5);
    io(s.cx, 10); io(s.cy, 10);
    for (int &p : x.place) io(p, 16);
  }
  const bool piano = s.family == PIANO;
  io(x.how, piano ? 4 : 8);
  io(s.slot, 2);
  io(s.begun, 15);
  io(s.fill, piano ? 2 : 9);
  if (!piano) io(s.acks, 4);
  io(s.leg, 8);
  io(s.pushed, 6);
  io(s.legs, 8);
  for (int i = 0; i < s.legs && i < MOST_LEGS; i++) {
    int v = x.len[i] | x.stand[i] << 6;
    io(v, piano ? moveBits(x.pins) : legBits(x.crates));
    x.len[i] = v & 63; x.stand[i] = v >> 6;
    if (!piano && (v >> 6 & 3) == OWN) io(x.own[i], 28);
  }
}

