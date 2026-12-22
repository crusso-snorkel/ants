// Piano Movers: loads of any shape that slide one tile or turn 15 degrees. An ant that steps into
// a load pushes it. A free load slides when every ant pushes it near the line through its pivot,
// and turns when two or more push off that line. A pinned part only turns, about its pin. What a
// moving load strikes moves too (piano-contact.js), and the whole chain moves or none of it does.
import {pianoFootprint,pianoPieces} from '../public/piano.js';
import {contactMotion} from './piano-contact.js';

export function pianoLayer(board){
  const {arena,width,height}=board,{centerBand,slideAnts}=arena.piano;
  const pieces=pianoPieces(arena.piano),blocks=arena.blocks.map(p=>p.slice());
  const index=(x,y)=>y*width+x;
  const wall=(x,y)=>x<0 || y<0 || x>=width || y>=height || arena.terrain[y][x]==='#';
  function cells(i,[x,y,angle]){
    return pianoFootprint(pieces[i].shape,angle).map(([u,v])=>index(x+u,y+v));
  }
  const pads=arena.targets.map((p,i)=>new Set(p?cells(i,p):[]));
  const loosePads=pads.filter((_,i)=>!pieces[i].pinned);
  const packing=new Set(loosePads.flatMap(pad=>[...pad]));
  const target=new Set(pads.flatMap(pad=>[...pad]));
  const unit=arena.piano.packingUnit;
  const packingX=Math.min(...[...packing].map(i=>i%width));
  const packingY=Math.min(...[...packing].map(i=>Math.floor(i/width)));
  function occupants(){
    const result=new Map();
    blocks.forEach((pose,i)=>{for(const cell of cells(i,pose))result.set(cell,i);});
    return result;
  }
  let body=occupants();
  function reset(){arena.blocks.forEach((p,i)=>{blocks[i]=p.slice();});body=occupants();}
  function objectAt(i,occupant){
    if(wall(i%width,Math.floor(i/width)))return 'wall';
    if(body.has(i))return pieces[body.get(i)].pinned?'blockC':'blockB';
    return occupant?'ant':'empty';
  }
  function proposal(piece,team,taken){
    const {dx,dy,ants}=team,[x,y]=blocks[piece];
    const lever=ants.reduce((sum,a)=>sum+(a.x-x)*dy-(a.y-y)*dx,0);
    const band=pieces[piece].pinned?0:centerBand;
    const spin=Math.abs(lever)>band*ants.length?Math.sign(lever):0;
    if(!spin && (pieces[piece].pinned || ants.length<slideAnts))return;
    const plan=contactMotion(board,pieces,blocks,body,piece,{dx:spin?0:dx,dy:spin?0:dy,spin},true);
    if(!plan || [...plan.swept].some(cell=>taken.has(cell)))return;
    const walkers=spin?[]:ants;
    // A turn that the slide sets off can swing in behind the load, onto a pusher's next tile.
    if(walkers.length && plan.poses.size>1){
      const arriving=new Set(walkers.map(a=>index(a.x+dx,a.y+dy)));
      for(const [i,pose] of plan.poses)if(cells(i,pose).some(cell=>arriving.has(cell)))return;
    }
    return {...plan,walkers,dx,dy};
  }
  // moves[id] is the [dx, dy] an ant steps, or undefined.
  function resolve(ants,moves){
    const teams=pieces.map(()=>new Map()),walkers=[];
    for(const ant of ants){
      const move=moves[ant.id];
      if(!move)continue;
      const [dx,dy]=move,x=ant.x+dx,y=ant.y+dy;
      if(wall(x,y))continue;
      const piece=body.get(index(x,y));
      if(piece===undefined){walkers.push(ant);continue;}
      const groups=teams[piece],key=dx+','+dy;
      if(!groups.has(key))groups.set(key,{dx,dy,ants:[]});
      groups.get(key).ants.push(ant);
    }
    const taken=new Set(ants.map(a=>index(a.x,a.y))),proposals=[];
    teams.forEach((groups,i)=>{
      const qualified=[...groups.values()].filter(t=>t.ants.length>=2);
      if(qualified.length===1){
        const p=proposal(i,qualified[0],taken);
        if(p)proposals.push(p);
      }
    });
    // Two motions that want the same tile, the same piece or each other's pushers both fail.
    function conflict(p,other){
      if(p===other)return false;
      return [...p.swept].some(cell=>other.swept.has(cell)) || [...p.poses.keys()].some(i=>other.poses.has(i)) ||
        p.walkers.some(a=>other.swept.has(index(a.x+p.dx,a.y+p.dy))) ||
        other.walkers.some(a=>p.swept.has(index(a.x+other.dx,a.y+other.dy)));
    }
    for(const p of proposals.filter(p=>!proposals.some(other=>conflict(p,other)))){
      for(const [i,pose] of p.poses)blocks[i]=pose;
      for(const a of p.walkers){a.x+=p.dx;a.y+=p.dy;taken.add(index(a.x,a.y));}
    }
    if(proposals.length)body=occupants();
    // A walker's tile was free of loads when the turn began, and must still be.
    for(const a of walkers){
      const x=a.x+moves[a.id][0],y=a.y+moves[a.id][1],i=index(x,y);
      if(body.has(i) || taken.has(i))continue;
      taken.add(i);a.x=x;a.y=y;
    }
  }
  // Congruent pieces may exchange targets. Each piece must cover an entire individual pad, and
  // a pinned part with a goal must stand at its angle.
  function solved(){
    if(pieces.some((piece,i)=>piece.pinned && piece.goal && blocks[i][2]!==piece.goal[2]))return false;
    if(unit){
      // A packing: the free pieces fill the green area exactly, each square to its grid.
      const covered=new Set();
      for(const [i,pose] of blocks.entries()){
        if(pieces[i].pinned)continue;
        if(pose[2]%90!==0)return false;
        const mask=cells(i,pose);
        const left=Math.min(...mask.map(cell=>cell%width)),top=Math.min(...mask.map(cell=>Math.floor(cell/width)));
        if((left-packingX)%unit!==0 || (top-packingY)%unit!==0)return false;
        for(const cell of mask){if(!packing.has(cell))return false;covered.add(cell);}
      }
      return covered.size===packing.size;
    }
    return blocks.every((pose,i)=>{
      if(pieces[i].pinned)return true;
      const mask=cells(i,pose);
      return loosePads.some(pad=>pad.size===mask.length && mask.every(cell=>pad.has(cell)));
    });
  }
  return {blocks,objectAt,resolve,reset,solved,target:(x,y)=>target.has(index(x,y))};
}
