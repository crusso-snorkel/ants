// stdin: "ant count v..." a memory; prints: ant T family phase frame roster whole
#include "fake_engine.hpp"
#include "ants.hpp"
#include "main.cpp"
#include <vector>
struct Values { const std::vector<int> &v; mutable size_t at = 0; int operator[](const char *) const { return at < v.size() ? v[at++] : 0; } };
int main() { int turn, ant, c; while (scanf("%d %d %d", &turn, &ant, &c) == 3) { std::vector<int> v(c); for (int &i : v) scanf("%d", &i); Values m{v}; State s{}; Reader<Values> r{m}; fields(r, s); printf("%d %d %d %d %d\n", turn, ant, s.roster, s.whole, s.frame); } }
