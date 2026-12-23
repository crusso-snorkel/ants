// Coded size of whole boards with the coder of src/, with no limit. Pieces count as crate, pads as goal. stdin: "name W H", rows a + code.
#include "fake_engine.hpp"
#include "ants.hpp"
#include "main.cpp"
int main() { char name[64], line[512]; int w, h; while (scanf("%63s %d %d", name, &w, &h) == 3) { for (int y = 0; y < h; y++) { scanf("%511s", line); for (int x = 0; x < w; x++) cells[y][x] = line[x] - 'a'; } encode(w, h); printf("{\"task\": %s, \"map_bytes\": %d}\n", name, codeSize); } }
