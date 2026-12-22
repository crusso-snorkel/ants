// Probe: N one-letter keys with ten-digit values. 68 fit in 1,024 bytes and 69 do not.
#ifndef N
#define N 68
#endif
Action step() {
  char key[2] = {0, 0};
  int c = 34;
  for (int i = 0; i < N; i++) {
    do c++; while (c == '\\');
    key[0] = (char)c;
    memory[key] = 2147483647 - i;
  }
  return wait();
}
