// Sokoban: what an ant remembers besides the state in state.hpp. Read and written only in phase SOKO.
#pragma once

enum SokoJob { MEET, PUSHING, REST, SOLVED };       // together and waiting; a plan at work; no plan: asks for a reset; solved
constexpr int MOST_LEGS = 170, SOKO_BITS = 302;   // More legs than there is room for.
constexpr int MOST_PIECES = 15, MOST_FREE = 8;    // Piano: free ones have four bits each in me.wrong
// SOKO_BITS: the most that anything but legs and map can need
constexpr int FIFTH = 1000;                       // turns together without a sign of a fifth ant. Longest error on a maze: 698
// how: which way to tell the crates apart has worked, see tellApart().
// since: the turn from which all four agree. stand: group + 4 * side + 16 * crate. The crates are numbered as tellApart() finds them.
// Large packings: moved, how far their piece has come, as tiles east + 128, south + 128 and turns of 15 degrees; strikes, how often it was not where it should have been; first, the idea of its middle that is number 0.
static struct Talk { int job, since, plans, moved, strikes, first; } nearSoko[24];  // all that an ant needs to know of another
// Piano: stand is move + 8 * piece. crates: how many pieces; plans: made since they last met;
// pins: how many of them are pinned, the last ones; how: the idea of it all, see findPieces();
// at: their poses, from the corner of the map, or the angle of a pinned one. While they are
// together without a plan, the angles are those of the gates with a known hinge, in reading order of the hinges; place: where the ants come from, and the places to push from, as tiles from the pivot.
// contact: suspected collisions and excluded pivots, see contacts().
constexpr int INSPECTION = 1 << 24;              // beyond the 24 packing hypotheses
// turn: how the board lies on my map since the last plan, see spin().
// own: if the group is OWN, four numbers of places beside the crate, see beside().
constexpr int OWN = 3;
static struct Soko : Talk { int crates, turn, pins, how, contact, at[MOST_PIECES], place[8], own[MOST_LEGS + 1]; unsigned short stand[MOST_LEGS + 1]; unsigned char len[MOST_LEGS + 1]; } soko;
// 6 for the pushes, 4 for the places, and enough for the number of the crate.
inline constexpr int legBits(int crates) { return 42 - __builtin_clz(((crates - 1) & 15) | 1); }
inline constexpr int moveBits(int pieces) { return pieces > 1 ? 13 : 9; }
constexpr int PIANO_BYTES = MAP_BYTES - 7;        // for the map: what a Piano ant has to know besides is more
template <class IO> constexpr void sokoExtra(IO &io, State &s, Soko &x) {
  io(x.job, 2);
  io(x.crates, 4);                                // 0: there was no plan yet, so no crate has moved
  if (s.family == PIANO && s.frame & 64) { io(x.moved, 21); io(x.strikes, 4); io(x.first, 2); io(x.contact, 8); if (x.job == PUSHING) io(s.noticed, 15); }
  if (s.family == PIANO && x.job != PUSHING) io(s.noticed, 15);
  else io(x.plans, 5);                            // made since the last reset
  if (s.family != PIANO) io(x.turn, 3);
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
  if (!piano || !(s.frame & 64)) io(x.how, piano ? 4 : 9);
  io(s.slot, 2);
  io(s.begun, 15);
  io(s.fill, piano ? 2 : 9);
  if (!piano) io(s.acks, 4);
  io(s.leg, 8);
  io(s.pushed, 6);
  io(s.legs, 8);
  for (int i = 0; i < s.legs && i < MOST_LEGS; i++) {
    int v = x.len[i] | x.stand[i] << 6;
    io(v, piano ? moveBits(x.crates) : legBits(x.crates));
    x.len[i] = v & 63; x.stand[i] = v >> 6;
    if (!piano && (v >> 6 & 3) == OWN) io(x.own[i], 28);
  }
}

