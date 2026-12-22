#pragma once
// This header is included automatically. Only these five imports reach the game.
namespace ants {
#define ANTS_IMPORT(name) __attribute__((import_module("ants"), import_name(name)))
extern "C" {
  int ants_get_id() ANTS_IMPORT("id");
  int ants_tile(int x, int y) ANTS_IMPORT("tile");
  int read_key(int cell, const char *key, int exists) ANTS_IMPORT("read");
  void write_key(const char *key, int value) ANTS_IMPORT("write");
  void clear_keys() ANTS_IMPORT("clear");
}
#undef ANTS_IMPORT
struct Key {
  const char *key;
  operator int() const { return read_key(-1, key, 0); }
  Key &operator=(int value) { write_key(key, value); return *this; }
  Key &operator=(const Key &other) { return *this = int(other); }
  Key &operator+=(int n) { return *this = int(*this) + n; }
  Key &operator-=(int n) { return *this += -n; }
  int operator++(int) { int n = *this; *this = n + 1; return n; }
  int operator++() { return *this += 1; }
};
struct Snapshot {
  int cell;
  int operator[](const char *key) const { return read_key(cell, key, 0); }
  bool has(const char *key) const { return read_key(cell, key, 1); }
};
struct Memory {
  Key operator[](const char *key) const { return {key}; }
  bool has(const char *key) const { return read_key(-1, key, 1); }
  void clear() const { clear_keys(); }
};
}

const int player_id = ants::ants_get_id();
inline constexpr ants::Memory memory{};
enum class Object { Empty=0, Player=4, Wall=1, BlockA=2, BlockB=6, BlockC=3 };
struct Tile {
  enum Role : int { Floor=0, Target=1, Input=3, Output=4, Test=5, Answer=6 };
  Role role;
  Object object;
  int paint;
  ants::Snapshot memory;
};

inline Tile sense(int dx, int dy) {
  int value = ants::ants_tile(dx, dy);
  return {Tile::Role(value & 7), Object((value >> 3) & 7), (value >> 6) - 1, {12 + dy*5 + dx}};
}
using Action = int;
constexpr Action wait() { return 0; }
constexpr Action done() { return 1; }
constexpr Action reset() { return 2; }
constexpr Action move(char d) { return d=='N'?3:d=='E'?4:d=='S'?5:d=='W'?6:-1; }
constexpr Action move(const char *d) { return d && *d && !d[1] ? move(*d) : -1; }
constexpr Action paint(int color) { return color>=0 && color<=9 ? 7+color : -1; }
