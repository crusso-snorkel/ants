// The upper layer of a board: walls, crates and where ants may step. An ant that steps into a
// crate pushes it. A crate moves one tile when four ants push it the same way in one turn,
// unless its board names another number.
import {blockSize,loadFootprint} from '../public/arena.js';
import {pianoLayer} from './piano.js';

export function solidLayer(board){
  if(board.arena?.piano)return pianoLayer(board);
  const arena=board.arena, scale=arena?board.paintScale:blockSize;
  const width=board.width*scale,height=board.height*scale;
  const terrainScale=arena?.terrainScale??blockSize, pushers=arena?.pushersRequired??4;
  const blocks=arena?.blocks.map(p=>p.slice())??[];
  // A crate is a 4 x 4 square unless its board gives it a shape, and a pad takes a crate of
  // its own shape.
  const shapes=blocks.map((_,i)=>arena.mazeLoads?.[i]?.shape);
  const footprints=shapes.map(loadFootprint), signatures=shapes.map(shape=>shape?.join('/'));
  const occupancy=new Int16Array(width*height), pads=new Uint8Array(width*height);
  for(const [i,[x,y]] of (arena?.targets??[]).entries()){
    for(const [u,v] of loadFootprint(shapes[i]))pads[(y+v)*width+x+u]=1;
  }
  function mark(block,value){
    const [left,top]=blocks[block];
    for(const [x,y] of footprints[block])occupancy[(top+y)*width+left+x]=value;
  }
  blocks.forEach((_,i)=>mark(i,i+1));
  function reset(){
    blocks.forEach((_,i)=>mark(i,0));
    blocks.forEach((_,i)=>{
      blocks[i]=arena.blocks[i].slice();mark(i,i+1);
    });
  }
  function wall(x,y){
    return x<0 || y<0 || x>=width || y>=height || arena?.terrain[Math.floor(y/terrainScale)][Math.floor(x/terrainScale)]==='#';
  }
  function objectAt(i,occupant){
    const x=i%width,y=Math.floor(i/width);
    if(wall(x,y))return 'wall';
    if(occupancy[i])return 'blockA';
    return occupant?'ant':'empty';
  }
  // moves[id] is the [dx, dy] an ant steps, or undefined. Everything is read as it stood when
  // the turn began.
  function resolve(ants,moves){
    const groups=new Map(),walkers=[];
    for(const a of ants){
      const move=moves[a.id];
      if(!move)continue;
      const [dx,dy]=move,x=a.x+dx,y=a.y+dy;
      if(wall(x,y))continue;
      const block=occupancy[y*width+x]-1;
      if(block<0){walkers.push(a);continue;}
      let faces=groups.get(block);
      if(!faces){faces=new Map();groups.set(block,faces);}
      const key=dx+','+dy;
      if(!faces.has(key))faces.set(key,{block,dx,dy,team:[]});
      faces.get(key).team.push(a);
    }
    const proposals=[];
    for(const faces of groups.values()){
      const strong=[...faces.values()].filter(p=>p.team.length>=pushers);
      if(strong.length!==1)continue;
      const p=strong[0],[x,y]=blocks[p.block],left=x+p.dx,top=y+p.dy,tiles=new Set();
      // Every tile the crate would cover must be free of walls, other crates and ants.
      for(const [u,v] of footprints[p.block]){
        const xx=left+u,yy=top+v,at=yy*width+xx,hit=occupancy[at];
        if(wall(xx,yy) || (hit && hit!==p.block+1) || ants.some(a=>a.x===xx && a.y===yy))break;
        tiles.add(at);
      }
      if(tiles.size===footprints[p.block].length)proposals.push({...p,next:[left,top],tiles});
    }
    // Two crates bound for the same tile both stay.
    const accepted=proposals.filter(p=>!proposals.some(q=>q!==p && [...p.tiles].some(tile=>q.tiles.has(tile))));
    for(const p of accepted)mark(p.block,0);
    for(const p of accepted){blocks[p.block]=p.next;mark(p.block,p.block+1);}
    // A walker cannot enter a tile that held an ant when the turn began, or that a crate now covers.
    const occupied=new Set(ants.map(a=>a.y*width+a.x));
    for(const a of walkers){
      const x=a.x+moves[a.id][0],y=a.y+moves[a.id][1],i=y*width+x;
      if(occupied.has(i) || occupancy[i])continue;
      occupied.add(i);a.x=x;a.y=y;
    }
    for(const p of accepted)for(const a of p.team){a.x+=p.dx;a.y+=p.dy;}
  }
  return {blocks,objectAt,resolve,reset,
    target:(x,y)=>pads[y*width+x]===1,
    solved:()=>arena.targets.every(([x,y],i)=>blocks.some(([u,v],j)=>u===x && v===y && signatures[i]===signatures[j]))};
}
