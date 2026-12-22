import {pianoFootprint, pianoTurnSweep, wrapAngle} from '../public/piano.js';

// Slides move one tile. Turns transmit a tangential force at the struck tiles.
// Resolve an entire contact chain before changing any ant or load position.
export function contactMotion(board, pieces, blocks, body, driver, first, rotatingContacts) {
  const {width, height, arena} = board, step = arena.piano.angleStep;
  const poses = new Map(), swept = new Set(), movements = new Map([[driver, first]]);
  let frontier = [driver];
  while (frontier.length) {
    const contacts = new Map();
    for (const i of frontier) {
      const [x,y,a] = blocks[i], {dx,dy,spin} = movements.get(i), shape = pieces[i].shape;
      const next = [x+dx, y+dy, wrapAngle(a+spin*step)];
      poses.set(i, next);
      const mask = spin ? pianoTurnSweep(shape, a, spin*step) : pianoFootprint(shape, a);
      for (const [u,v] of mask) {
        const tx=next[0]+u, ty=next[1]+v, cell=ty*width+tx;
        if (tx<0 || tx>=width || ty<0 || ty>=height || arena.terrain[ty][tx]==='#') return;
        swept.add(cell);
        const hit = body.get(cell);
        if (hit===undefined || movements.has(hit)) continue;
        if (spin && !rotatingContacts) return;
        const fx = spin ? -spin*v : dx, fy = spin ? spin*u : dy;
        const force = contacts.get(hit) ?? {x:0,y:0,torque:0};
        force.x += fx; force.y += fy;
        force.torque += (tx-blocks[hit][0])*fy - (ty-blocks[hit][1])*fx;
        contacts.set(hit, force);
      }
    }
    frontier = [];
    for (const [i,force] of contacts) {
      let dx=0, dy=0, spin=0;
      if (pieces[i].pinned) spin=Math.sign(force.torque);
      else if (Math.abs(force.x)>=Math.abs(force.y)) dx=Math.sign(force.x);
      else dy=Math.sign(force.y);
      if (!dx && !dy && !spin) return;
      movements.set(i,{dx,dy,spin}); frontier.push(i);
    }
  }
  if (movements.size>1 && [...movements.values()].some(m=>m.spin) &&
      !clearTogether(width, step, pieces, blocks, movements)) return;
  return {poses,swept};
}

// All turns advance together in one-degree samples. The one-tile slides can
// occur between samples, once the turning pieces clear their destinations and
// before they enter the sliders' old tiles. This permits meshing teeth while
// rejecting intermediate collisions even when the final masks are disjoint.
function clearTogether(width, step, pieces, blocks, movements) {
  const before=new Set(), after=new Set(), rotations=[];
  for (const [i,{dx,dy,spin}] of movements) {
    const [x,y,a]=blocks[i], shape=pieces[i].shape;
    if (spin) {rotations.push({x,y,a,shape,spin});continue;}
    for (const [u,v] of pianoFootprint(shape,a)) {
      const cell=(y+v)*width+x+u, dest=cell+dy*width+dx;
      if (after.has(dest)) return false;
      before.add(cell);after.add(dest);
    }
  }
  let earliest=1, latest=step;
  for(let degree=0;degree<=step;degree++) {
    const turning=new Set();
    for(const {x,y,a,shape,spin} of rotations) {
      for(const [u,v] of pianoFootprint(shape,a+spin*degree)) {
        const cell=(y+v)*width+x+u;
        if(turning.has(cell))return false;
        turning.add(cell);
        if(before.has(cell))latest=Math.min(latest,degree);
        if(after.has(cell))earliest=Math.max(earliest,degree+1);
      }
    }
    if(earliest>latest)return false;
  }
  return true;
}
