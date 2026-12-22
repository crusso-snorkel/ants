// Checks the engine rules the maze design relies on, on small synthetic boards that use the
// kit's own rules code.  Run: node tests/engine_rules.mjs
import assert from 'node:assert/strict';
import test from 'node:test';
const kit=new URL('../kit_ants_v0.15.0/services/engine/',import.meta.url);
const {boardTurns}=await import(new URL('engine/world.js',kit));
const {arenaBoard}=await import(new URL('public/arena.js',kit));

const W={type:'wait'},D={type:'done'},R={type:'reset'},P=c=>({type:'paint',value:c});
const M=Object.fromEntries(Object.entries({N:[0,-1],E:[1,0],S:[0,1],W:[-1,0]}).map(([k,v])=>[k,{type:'move',value:v}]));
// A 20 x 20 room. Crates are 4 x 4, given by their top-left corner.
function game(starts,crates,pads,maxTurns=100){
  const size=20,rows=Array.from({length:size},(_,y)=>Array.from({length:size},(_,x)=>
    x===0||y===0||x===size-1||y===size-1?'#':' ').join(''));
  const shape=Array(4).fill('####');
  const board=arenaBoard({map:rows,mapScale:1,fixedStarts:starts,
    mazeLoads:crates.map((start,i)=>({shape,start,target:pads[i]}))});
  const g=boardTurns(board,starts,maxTurns);
  let state=g.next();
  return {
    play(...acts){state=g.next(acts);return state;},
    at:()=>state.value.ants.map(a=>[a.x,a.y]),
    // The crate's top-left corner, found by looking from an ant.
    see:(id,dx,dy)=>state.value.tile(state.value.ants[id],dx,dy),
  };
}
const face=[[4,5],[4,6],[4,7],[4,8]]; // west face of a crate at 5,5

test('four ants push a crate and follow it; the goal tile stays visible under a crate',()=>{
  const g=game(face,[[5,5]],[[6,5]]);
  assert.equal(g.see(0,1,0)[1],'blockA');
  g.play(M.E,M.E,M.E,M.E);
  assert.deepEqual(g.at(),[[5,5],[5,6],[5,7],[5,8]]);
  assert.deepEqual(g.see(0,1,0).slice(0,2),['target','blockA']);
});
test('three ants do not move a crate',()=>{
  const g=game(face,[[5,5]],[[12,12]]);
  g.play(M.E,M.E,M.E,W);
  assert.deepEqual(g.at(),face);
});
test('an ant in front stops the push, and so does an ant leaving that tile this turn',()=>{
  const g=game([...face,[9,6]],[[5,5]],[[12,12]]);
  g.play(M.E,M.E,M.E,M.E,W);
  assert.deepEqual(g.at().slice(0,4),face);
  g.play(M.E,M.E,M.E,M.E,M.E);
  assert.deepEqual(g.at(),[...face,[10,6]]);
  g.play(M.E,M.E,M.E,M.E,W);
  assert.deepEqual(g.at()[0],[5,5]);
});
test('one ant pushing another face does not cancel four; four against four does',()=>{
  const a=game([...face,[6,4]],[[5,5]],[[12,12]]);
  a.play(M.E,M.E,M.E,M.E,M.S);
  assert.deepEqual(a.at(),[[5,5],[5,6],[5,7],[5,8],[6,4]]);
  const starts=[...face,[5,4],[6,4],[7,4],[8,4]];
  const b=game(starts,[[5,5]],[[12,12]]);
  b.play(...Array(4).fill(M.E),...Array(4).fill(M.S));
  assert.deepEqual(b.at(),starts);
});
test('the lower ID wins a contested empty tile, whatever the direction',()=>{
  const g=game([[4,15],[2,15],[3,16]],[[5,5]],[[12,12]]);
  g.play(M.W,M.E,M.N);
  assert.deepEqual(g.at(),[[3,15],[2,15],[3,16]]);
});
test('no ant enters a tile that was occupied at the start of the turn; a one-tile gap works',()=>{
  const g=game([[4,15],[3,15],[1,15]],[[5,5]],[[12,12]]);
  g.play(M.E,M.E,M.E);
  assert.deepEqual(g.at(),[[5,15],[3,15],[2,15]]);
  const h=game([[5,15],[3,15],[1,15]],[[5,5]],[[12,12]]);
  h.play(M.E,M.E,M.E);
  assert.deepEqual(h.at(),[[6,15],[4,15],[2,15]]);
});
test('done and reset do nothing until every ant returns them; reset keeps paint',()=>{
  const g=game([[4,15],[3,15]],[[5,5]],[[12,12]]);
  g.play(P(3),M.N);
  assert.equal(g.play(D,M.N).done,false);
  assert.equal(g.play(R,W).done,false);
  assert.deepEqual(g.at(),[[4,15],[3,13]]);
  g.play(R,R);
  assert.deepEqual(g.at(),[[4,15],[3,15]]);
  assert.equal(g.see(0,0,0)[2],3);
  assert.equal(g.play(D,D).done,true);
});
test('a crate moves before a walker, who then stays put',()=>{
  const g=game([...face,[9,4]],[[5,5]],[[12,12]]);
  g.play(M.E,M.E,M.E,M.E,M.S);
  assert.deepEqual(g.at(),[[5,5],[5,6],[5,7],[5,8],[9,4]]);
});
test('paint under a crate is visible, so a pusher can tell success from failure',()=>{
  const g=game([...face,[9,6]],[[5,5]],[[12,12]]);
  g.play(P(1),P(1),P(1),P(1),W);
  assert.equal(g.see(0,1,0)[2],-1);
  g.play(M.E,M.E,M.E,M.E,W);
  assert.equal(g.see(0,0,0)[2],1);      // blocked by the fifth ant: still on our mark
  g.play(W,W,W,W,M.E);
  g.play(M.E,M.E,M.E,M.E,M.E);
  assert.equal(g.see(0,0,0)[2],-1);     // moved
});
test('two joint resets in a row wipe paint; two with a turn between them do not',()=>{
  const g=game([[4,15],[3,15]],[[5,5]],[[12,12]]);
  g.play(P(3),W);g.play(R,R);g.play(W,W);g.play(R,R);
  assert.equal(g.see(0,0,0)[2],3);
  g.play(R,R);
  assert.equal(g.see(0,0,0)[2],-1);
});
// Joint shortest time for four ants to go from one face of a crate to another, with nothing
// else nearby but a one-tile ring of floor (the maze corridors). Breadth-first over joint
// positions; every step uses the rules checked above.
function changeFace(to){
  const ring=(x,y)=>x>=-1&&x<=4&&y>=-1&&y<=4&&!(x>=0&&x<4&&y>=0&&y<4);
  const code=p=>p.map(([x,y])=>(y+1)*6+x+1).sort((a,b)=>a-b).join();
  const goal=code(to);let edge=[[[-1,0],[-1,1],[-1,2],[-1,3]]],seen=new Set([code(edge[0])]);
  for(let t=0;t<60;t++){
    if(edge.some(p=>code(p)===goal))return t;
    const next=[];
    for(const p of edge){
      const held=new Set(p.map(String));
      const go=(i,q)=>{
        if(i===4){const c=code(q);if(!seen.has(c)){seen.add(c);next.push(q);}return;}
        go(i+1,[...q,p[i]]);
        for(const [dx,dy] of [[0,-1],[1,0],[0,1],[-1,0]]){
          const n=[p[i][0]+dx,p[i][1]+dy];
          if(ring(...n)&&!held.has(String(n))&&!q.some(o=>String(o)===String(n)))go(i+1,[...q,n]);
        }
      };
      go(0,[]);
    }
    edge=next;
  }
}
test('turns to change faces in a one-tile ring',()=>{
  const side=changeFace([[0,-1],[1,-1],[2,-1],[3,-1]]),back=changeFace([[4,0],[4,1],[4,2],[4,3]]);
  console.log('face change: adjacent',side,'turns, opposite',back,'turns');
  assert.ok(side<=10&&back<=15);
});
