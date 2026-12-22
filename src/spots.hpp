// Standing places that never get in the way. The same map gives every ant the same list.
#pragma once
#include "grid.hpp"

static bool avoid[S][S], open_[S][S];
static int ranked[S * S];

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

// Fills out[] with up to n places near the crate, outside avoid[][]. chain: each in sight of another.
// The first `taken` entries of out[] are already in use: the new places must not cut those off either.
// Returns how many it filled. The list for a smaller n is a prefix of the list for a larger one.
inline int pick(const Rect &crate, int n, bool chain, int (*out)[2], int taken = 0) {
  int found = taken, fx = -1, fy = -1;
  for (int y = crate.y - 1; y <= crate.y + crate.h && fx < 0; y++)
    for (int x = crate.x - 1; x <= crate.x + crate.w && fx < 0; x++) {
      bool beside = (x >= crate.x && x < crate.x + crate.w) != (y >= crate.y && y < crate.y + crate.h);
      if (beside && floorAt(x, y)) { fx = x; fy = y; }
    }
  if (fx < 0) return 0;
  int reached = -1 - search(fx, fy, [&](int x, int y) { return floorAt(x, y) && !crate.has(x, y); },
                            [](int, int) { return false; });
  for (auto &row : open_) for (bool &b : row) b = false;
  for (int i = 0; i < reached; i++) { ranked[i] = order[i]; open_[order[i] / S][order[i] % S] = true; }
  for (int i = 0; i < taken; i++) open_[out[i][1]][out[i][0]] = false;
  auto free = [&](int x, int y) {
    for (int k = 0; k < 4; k++) if (open_[y + DY[k]][x + DX[k]]) return true;
    return false;
  };
  while (found < n) {
    int i = 0;
    for (; i < reached; i++) {
      int x = ranked[i] % S, y = ranked[i] / S;
      if (avoid[y][x] || !open_[y][x] || !keepsFloor(x, y)) continue;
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
inline void avoidAround(const Rect &r, int margin) {
  for (int y = r.y - margin; y < r.y + r.h + margin; y++)
    for (int x = r.x - margin; x < r.x + r.w + margin; x++)
      if (y >= 0 && x >= 0 && y < S && x < S) avoid[y][x] = true;
}
inline void avoidNothing() { for (auto &row : avoid) for (bool &b : row) b = false; }
