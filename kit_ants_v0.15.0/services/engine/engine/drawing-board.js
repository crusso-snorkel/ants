// The player receives only the visible tile layers and the shapes in the recorded
// frames. The internal renderer also uses this conversion for older artifacts.
import {blockSize,loadFootprint,targetTiles} from '../public/arena.js';
import {pianoFootprint,pianoPieces} from '../public/piano.js';

function background({width,height,arena,panels,paintScale}){
  const rows=arena?arena.terrain.slice():Array(height).fill(' '.repeat(width));
  for(const panel of panels){
    panel.rows.forEach((row,i)=>{
      const line=rows[panel.y+i];
      rows[panel.y+i]=line.slice(0,panel.x)+row+line.slice(panel.x+row.length);
    });
  }
  const scale=arena?(arena.terrainScale??blockSize):paintScale;
  if(scale===1)return rows;
  return rows.flatMap(row=>Array(scale).fill(Array.from(row,c=>c.repeat(scale)).join('')));
}

// Index distinct visible masks from their upper left, independent of a piece's
// pivot and angle. Repeated poses cost only a position and optional mask index.
function blockDrawing(arena,i){
  const piece=arena.piano && pianoPieces(arena.piano)[i];
  const object=piece?(piece.pinned?'BlockC':'BlockB'):'BlockA';
  const masks=[], offsets=new Map();
  function position([x,y,angle]){
    if(!offsets.has(angle)){
      const cells=piece?pianoFootprint(piece.shape,angle):loadFootprint(arena.mazeLoads?.[i]?.shape);
      const left=Math.min(...cells.map(p=>p[0])),top=Math.min(...cells.map(p=>p[1]));
      const mask=cells.map(([u,v])=>[u-left,v-top]);
      let index=masks.findIndex(other=>String(other)===String(mask));
      if(index===-1)index=masks.push(mask)-1;
      offsets.set(angle,{left,top,index});
    }
    const {left,top,index}=offsets.get(angle);
    return index?[x+left,y+top,index]:[x+left,y+top];
  }
  return {block:{object,masks},position};
}

export function drawingReplay(source,recorded){
  const rows=background(source);
  const board={width:rows[0].length,height:rows.length,rows};
  const {arena}=source;
  const drawings=arena?.blocks.map((_,i)=>blockDrawing(arena,i));
  if(arena){
    board.blocks=drawings.map(d=>d.block);
    // Neither target order nor grouping should associate a piece with a destination.
    board.targets=targetTiles(arena).sort(([x,y],[u,v])=>y-v || x-u);
  }
  const frames=recorded.map(({ants,paint,blocks,memory,turn,clearPaint})=>({
    players:ants,paint,...(drawings && {blocks:blocks.map((pose,i)=>drawings[i].position(pose))}),
    ...(memory && {memory}),...(turn!==undefined && {turn}),...(clearPaint && {clearPaint})
  }));
  return {board,frames};
}
