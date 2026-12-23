// Standing places that never get in the way. The same map gives every ant the same list.
#pragma once
#include "shapes.hpp"

static bool avoid[S][S], open_[S][S];
static int across;                                // so near to where it begins, pick() may cross what is to be avoided

// Would taking this tile keep its free neighbours joined within the 3x3 around it?
inline bool keepsFloor(int x, int y) {
  static const int RX[8] = {-1, 0, 1, 1, 1, 0, -1, -1}, RY[8] = {-1, -1, -1, 0, 1, 1, 1, 0};
  bool on[8];
  int sides = 0, runs = 0;
  for (int i = 0; i < 8; i++) on[i] = open_[y + RY[i]][x + RX[i]];
  // Count the runs of free tiles around the ring that contain a side neighbour (odd index).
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

// A place to wait: free, off the ways, and cutting nothing off.
inline bool standsWell(int x, int y) { return !avoid[y][x] && open_[y][x] && keepsFloor(x, y); }

// Fills out[] with up to n places near crate c, outside avoid[][]. chain: each in sight of another.
// Returns how many it filled. The list for a smaller n is a prefix of the list for a larger one.
// from: a tile from which to go there without crossing avoid[][], nearest first; or else null.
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
  if (from) reached = -1 - search(from[0], from[1], [&](int x, int y) { return open_[y][x] && (!avoid[y][x] || (across && x - from[0] <= across && from[0] - x <= across && y - from[1] <= across && from[1] - y <= across)); }, nowhere);
  auto free = [&](int x, int y) {
    for (int k = 0; k < 4; k++) if (open_[y + DY[k]][x + DX[k]]) return true;
    return false;
  };
  while (found < n) {
    int i = 0;
    for (; i < reached; i++) {
      int x = order[i] % S, y = order[i] / S;
      if (!standsWell(x, y)) continue;
      if (chain && found) {
        bool near = false;
        for (int j = 0; j < found; j++) near |= x - out[j][0] < 3 && out[j][0] - x < 3 && y - out[j][1] < 3 && out[j][1] - y < 3;
        if (!near) continue;
      }
      open_[y][x] = false;
      bool good = free(x, y);
      for (int j = 0; j < found; j++) good = good && free(out[j][0], out[j][1]);
      if (good) { out[found][0] = x; out[found++][1] = y; break; }
      open_[y][x] = true;  // it would wall in an earlier place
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
