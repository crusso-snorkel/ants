Action step() {
  char key[3] = {'a', 'a', 0};
  for (int i = 0; i < 100; i++) { key[0] = 'a' + i % 26; key[1] = 'a' + i / 26; memory[key] = 1000000000 + i; }
  return wait();
}
