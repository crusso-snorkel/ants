// Boards with walls and loads: mazes, Sokoban warehouses and Piano Movers. A task's map rows
// mark walls (#), crates ($), target pads (.) and crates already on a pad (*).
import {pianoFootprint,pianoPieces} from './piano.js';

export const blockSize=4; // a plain crate's side in tiles
const square=Array.from({length:blockSize*blockSize},(_,i)=>[i%blockSize,Math.floor(i/blockSize)]);
// The tiles a crate covers, from its top-left corner: the # marks of its shape, or a 4 x 4 square.
export const loadFootprint=shape=>shape?shape.flatMap((row,y)=>Array.from(row.matchAll(/#/g),tile=>[tile.index,y])):square;

export function arenaBoard(task){
  const {map:rows,mapScale=blockSize,mazeLoads,pushersRequired,fixedStarts:starts}=task;
  const piano=task.piano && {...task.piano,slideAnts:4};
  if(piano){
    piano.angleStep??=15;
    piano.centerBand??=1;
  }
  const columns=rows[0].length, blocks=[],targets=[];
  rows.forEach((row,y)=>[...row].forEach((tile,x)=>{
    const left=x*mapScale,top=y*mapScale;
    if('$*'.includes(tile))blocks.push([left,top]);
    if('.*'.includes(tile))targets.push([left,top]);
  }));
  // Crates with a shape of their own come with their places, in tiles.
  for(const load of mazeLoads??[]){blocks.push(load.start.slice());targets.push(load.target.slice());}
  const terrain=rows.map(row=>row.replace(/[^#]/g,' '));
  // A part that only turns on its pin has no target.
  if(piano)for(const piece of pianoPieces(piano)){blocks.push(piece.start.slice());targets.push(piece.goal?.slice()??null);}
  return {width:columns,height:rows.length,paintScale:mapScale,panels:[],
    arena:{terrain,targets,blocks,starts,...(pushersRequired!==undefined?{pushersRequired}:{}),...(mapScale===1?{terrainScale:1}:{}),
      ...(piano?{piano}:{}),...(mazeLoads?{mazeLoads}:{})}};
}

// Targets are part of the floor, visible beneath ant paint and loads.
export function targetTiles(arena){
  if(arena.piano){
    return pianoPieces(arena.piano).flatMap(({shape},i)=>{
      if(!arena.targets[i])return [];
      const [x,y,angle]=arena.targets[i];
      return pianoFootprint(shape,angle).map(([u,v])=>[x+u,y+v]);
    });
  }
  return arena.targets.flatMap(([left,top],i)=>loadFootprint(arena.mazeLoads?.[i]?.shape).map(([x,y])=>[left+x,top+y]));
}
