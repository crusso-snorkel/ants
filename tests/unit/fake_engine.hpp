// The five engine imports, faked so that the solver's own code runs natively under sanitizers.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
struct FakeTile { int role = 0, object = 0, paint = -1, ant = -1; };
// Memory that the program adds while it runs: thrown away after each call, as the engine does. Tests set grownMost to refuse some.
static int grownPages = 0, grownMost = 192;
static long growMemory(int pages) {
  static char *all = (char *)aligned_alloc(65536, 192 << 16);
  if (grownPages + pages > grownMost) return -1;
  long at = ((long)all >> 16) + grownPages;
  grownPages += pages;
  return at;
}
#define __builtin_wasm_memory_grow(memory, pages) growMemory(pages)
static FakeTile tiles[25];
static std::map<std::string, int> memories[64];
static int current = 0;
extern "C" {
int ants_get_id() { return current; }
int ants_tile(int x, int y) {
  if (x < -2 || x > 2 || y < -2 || y > 2) abort();
  FakeTile &t = tiles[12 + 5 * y + x];
  return t.role | t.object << 3 | (t.paint + 1) << 6;
}
int read_key(int cell, const char *key, int exists) {
  int ant = cell < 0 ? current : tiles[cell].ant;
  if (ant < 0) return 0;
  auto at = memories[ant].find(key);
  return at == memories[ant].end() ? 0 : exists ? 1 : at->second;
}
void write_key(const char *key, int value) { memories[current][key] = value; }
void clear_keys() { memories[current].clear(); }
}
