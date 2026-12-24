// What the kit's own rules say about pieces, for tests/unit/piano.cpp. Prints, for each made-up shape:
//   shape W H, its rows; 360 footprints, then the sweeps of 24 turns clockwise and 24 back: "n x y x y ..."
// and pushes: "push W H rows angle x y n, n ants x y, direction, walls in the way (n x y ...), and then x y angle after it".
// Run: node tests/piano_reference.mjs [SEED]
const kit = new URL('../kit_ants_v0.15.0/services/engine/', import.meta.url);
const {pianoFootprint, pianoTurnSweep} = await import(new URL('public/piano.js', kit));
const {arenaBoard} = await import(new URL('public/arena.js', kit));
const {pianoLayer} = await import(new URL('engine/piano.js', kit));
let seed = Number(process.argv[2] ?? 1);
const rnd = n => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n; };
const list = tiles => [tiles.length, ...tiles.flat()].join(' ');
const shapes = [['#########', '#########', '#########'], ['########', '########', '##......', '##......'], ['####', '####', '####', '####'], ['.....######'], ['#'],
  ['##.', '###', '.##'], ['###', '#.#', '#.#', '#.#', '###', '###']];
while (shapes.length < 16) {                      // overlapping rectangles
  const w = 2 + rnd(11), h = 1 + rnd(9), g = Array.from({length: h}, () => Array(w).fill('.'));
  for (let i = 0; i < 2 + rnd(2); i++) {
    const a = rnd(w), b = rnd(h), c = a + rnd(w - a), d = b + rnd(h - b);
    for (let y = b; y <= d; y++) for (let x = a; x <= c; x++) g[y][x] = '#';
  }
  shapes.push(g.map(r => r.join('')));
}
const D = [[0, -1], [1, 0], [0, 1], [-1, 0]], out = [], size = 40;
for (const s of shapes) {
  const head = `${s[0].length} ${s.length}\n${s.join('\n')}`;
  out.push(`shape ${head}`);
  for (let a = 0; a < 360; a++) out.push(list(pianoFootprint(s, a)));
  for (const turn of [15, -15]) for (let a = 0; a < 360; a += 15) out.push(list(pianoTurnSweep(s, a, turn)));
  for (let i = 0; i < 400; i++) {
    const angle = 15 * rnd(24), x = 20, y = 20, d = rnd(4), body = new Set(pianoFootprint(s, angle).map(([u, v]) => `${x + u},${y + v}`));
    const free = []; for (const t of body) { const [u, v] = t.split(',').map(Number), q = [u - D[d][0], v - D[d][1]]; if (!body.has(q.join())) free.push(q); }
    const n = Math.min(free.length, 1 + rnd(5)), ants = [], walls = [];
    // Half of the teams stand side by side, or few would be near the middle.
    free.sort((a, b) => (a[0] - b[0]) * D[d][1] ** 2 + (a[1] - b[1]) * D[d][0] ** 2);
    const from = rnd(free.length - n + 1);
    if (rnd(2)) ants.push(...free.slice(from, from + n)); else while (ants.length < n) ants.push(free.splice(rnd(free.length), 1)[0]);
    for (let k = rnd(3); k > 0; k--) { const q = [x - 8 + rnd(17), y - 8 + rnd(17)]; if (!body.has(q.join()) && !ants.some(a => a.join() === q.join())) walls.push(q); }
    const map = Array.from({length: size}, (_, v) => Array.from({length: size}, (_, u) => walls.some(q => q[0] === u && q[1] === v) ? '#' : ' ').join(''));
    const layer = pianoLayer(arenaBoard({map, mapScale: 1, fixedStarts: ants, piano: {shape: s, start: [x, y, angle], goal: [x, y, angle]}}));
    layer.resolve(ants.map(([x, y], id) => ({id, x, y})), ants.map(() => D[d]));
    out.push(`push ${head}\n${angle} ${x} ${y} ${list(ants)} ${d} ${list(walls)} ${layer.blocks[0].join(' ')}`);
  }
}
console.log(out.join('\n') + '\nend');
