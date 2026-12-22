Action step() { if (memory["n"]++ == 40) for (volatile int i = 0;; i = i + 1) {} return wait(); }
