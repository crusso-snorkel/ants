static unsigned char big[700000];
Action step() {
  if (!player_id) { big[5]++; return big[5] == 1 ? wait() : done(); }
  int at = __builtin_wasm_memory_grow(0, 128); if (at < 0) return done();
  unsigned char *p = (unsigned char *)(at * 65536ul); for (int i = 0; i < 128 * 65536; i++) p[i] = i;
  return p[77] == 77 ? paint(3) : done();
}
