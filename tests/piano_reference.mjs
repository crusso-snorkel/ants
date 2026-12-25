// What the kit's own rules say about pieces, for tests/unit/piano.cpp. Prints, for each made-up shape:
//   shape W H, its rows; 360 footprints, then the sweeps of 24 turns clockwise and 24 back: "n x y x y ..."
// and pushes: "push W H rows angle x y n, n ants x y, direction, walls in the way (n x y ...), and then x y angle after it".
// and contacts: "contact P", for each of P pieces, free ones first, "W H", its rows, "pinned x y angle", then the walls in the way, which piece begins and
// what it does (0 to 3 a slide, 4 and 5 a turn), and "0", or "1" and the poses of all after it.
// Run: node tests/piano_reference.mjs [SEED]
const kit = new URL('../kit_ants_v0.15.0/services/engine/', import.meta.url);
const {pianoFootprint, pianoTurnSweep} = await import(new URL('public/piano.js', kit));
const {arenaBoard} = await import(new URL('public/arena.js', kit));
const {pianoLayer} = await import(new URL('engine/piano.js', kit));
const {contactMotion} = await import(new URL('engine/piano-contact.js', kit));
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
// Pieces close to each other, free and pinned: one begins to move, and strikes others.
const bar = n => ['.'.repeat(n - 1) + '#'.repeat(n)];
const gear = (r, hub, tooth) => Array.from({length: 2 * r + 1}, (_, y) => Array.from({length: 2 * r + 1}, (_, x) => {
  const u = Math.abs(x - r), v = Math.abs(y - r); return Math.max(u, v) <= hub || Math.min(u, v) <= tooth ? '#' : '.'; }).join(''));
const loose = shapes.filter(s => s.length > 1 && s[0].length < 10), fixed = [bar(5), bar(6), bar(7), gear(4, 2, 0), gear(5, 2, 1), gear(6, 3, 0)];
for (let i = 0; i < 4000; i++) {
  const n = 2 + rnd(3), frees = rnd(n + 1), pieces = [], blocks = [], body = new Map(), walls = new Set(), tile = (x, y) => y * size + x;
  for (let tries = 0; pieces.length < n && tries < 300; tries++) {
    const pinned = pieces.length >= frees, from = pinned ? fixed : loose, shape = from[rnd(from.length)], pose = [14 + rnd(12), 14 + rnd(12), 15 * rnd(24)];
    const cells = pianoFootprint(shape, pose[2]).map(([u, v]) => tile(pose[0] + u, pose[1] + v));
    if (cells.some(c => body.has(c))) continue;
    cells.forEach(c => body.set(c, pieces.length)); pieces.push({shape, pinned}); blocks.push(pose);
  }
  if (pieces.length < n) continue;
  for (let k = rnd(6); k > 0; k--) { const x = 5 + rnd(30), y = 5 + rnd(30); if (!body.has(tile(x, y))) walls.add(tile(x, y)); }
  const terrain = Array.from({length: size}, (_, y) => Array.from({length: size}, (_, x) => walls.has(tile(x, y)) ? '#' : ' ').join(''));
  const c = rnd(n), m = pieces[c].pinned ? 4 + rnd(2) : rnd(6), first = m < 4 ? {dx: D[m][0], dy: D[m][1], spin: 0} : {dx: 0, dy: 0, spin: 9 - 2 * m};
  const plan = contactMotion({width: size, height: size, arena: {terrain, piano: {angleStep: 15}}}, pieces, blocks, body, c, first, true);
  out.push(`contact ${n}`, ...pieces.map((p, k) => `${p.shape[0].length} ${p.shape.length}\n${p.shape.join('\n')}\n${+p.pinned} ${blocks[k].join(' ')}`),
           `${list([...walls].map(w => [w % size, Math.floor(w / size)]))} ${c} ${m} ${plan ? 1 : 0} ${plan ? blocks.map((b, k) => (plan.poses.get(k) ?? b).join(' ')).join(' ') : ''}`);
}
console.log(out.join('\n') + '\nend');
