Action step() { if (memory["n"]++ == 40) __builtin_trap(); return wait(); }
