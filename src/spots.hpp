// Standing places that never get in the way. The same map gives every ant the same list.
#pragma once
#include "shapes.hpp"

static int across;                                // so near to where it begins, pick() may cross what is to be avoided

// A side neighbour joins the next side through the corner between
// them. Count starts of connected runs, allowing a completely open ring.
inline bool standsWell(int x, int y) {
  if (avoid[y][x] || !open_[y][x]) return false;
  int runs = 0, sides = 0;
  for (int d : upTo{4}) if (open_[y + DY[d]][x + DX[d]]) {
    int u = x + DX[d + 1 & 3], v = y + DY[d + 1 & 3];
    sides++;
    runs += !open_[v][u] || !open_[v + DY[d]][u + DX[d]];
  }
  return sides && runs < 2;
}

// Fills out[] with up to n places near crate c, outside avoid[][]. chain: each in sight of another.
// Returns how many it filled. The list for a smaller n is a prefix of the list for a larger one.
// from: a tile from which to go there without crossing avoid[][], nearest first; or else null.
inline int pick(int c, int n, bool chain, int (*out)[2], const int *from = 0) {
  int found = 0, start = -1;
  for (int i = 0; i < shapes[c].n && start < 0; i++)
    for (int k = 0; k < 4 && start < 0; k++) {
      int x = homeX[c] + shapes[c].x[i] + DX[k], y = homeY[c] + shapes[c].y[i] + DY[k];
      if (freeFloor(x, y)) start = y * S + x;
    }
  if (start < 0) return 0;
  int reached = reach(start % S, start / S, freeFloor);
  copy(open_, seen);
  if (from) reached = reach(from[0], from[1], [&](int x, int y) { return open_[y][x] && (!avoid[y][x] || (across && by(x, y, from[0], from[1], across))); });
  auto free = [&](int x, int y) {
    for (int k : upTo{4}) if (open_[y + DY[k]][x + DX[k]]) return true;
    return false;
  };
  while (found < n) {
    int i = 0;
    for (; i < reached; i++) {
      int x = order[i] % S, y = order[i] / S;
      if (!standsWell(x, y)) continue;
      if (chain && found) {
        bool near = false;
        for (int j : upTo{found}) near |= by(x, y, out[j][0], out[j][1], 2);
        if (!near) continue;
      }
      open_[y][x] = false;
      bool good = true;
      for (int j : upTo{found}) good = good && free(out[j][0], out[j][1]);
      if (good) { out[found][0] = x; out[found++][1] = y; break; }
      open_[y][x] = true;  // it would wall in an earlier place
    }
    if (i == reached) break;
  }
  return found;
}
using Tiles = bool[S][S];
inline void room(Tiles &to, int x, int y, int margin) {
  for (int v = y - margin; v <= y + margin; v++) for (int u = x - margin; u <= x + margin; u++)
    if ((unsigned)v < S && (unsigned)u < S) to[v][u] = true;
}
inline void avoidTile(int x, int y, int r) { room(avoid, x, y, r); }
inline void avoidNothing() { wipe(avoid); }
