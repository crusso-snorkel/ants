// The rules of one task: the ants all act at once on the board as
// it stood when the turn began. Most boards have four ants. Mazes add two per crate, and Piano
// Movers boards 10 and 14 have 48 and five ants respectively.
import {arenaBoard} from '../public/arena.js';
import {arcAntCount,arcBoard,arcTests} from '../public/arc.js';
import {MEMORY_BYTES,RULES_VERSION} from '../public/scoring.js';
import {drawingReplay} from './drawing-board.js';
import {solidLayer} from './solids.js';

export const RULES={ants:arcAntCount, memoryBytes:MEMORY_BYTES, practiceTurns:20_000, evalTurns:20_000, version:RULES_VERSION};
// An adjudicated failure ends a task and preserves credit for earlier passes.
export class TaskFailure extends Error {}
export function layout(task) {
  const count=task.antCount??RULES.ants;
  if(!Array.isArray(task.fixedStarts) || task.fixedStarts.length!==count)throw Error(task.id+' needs '+count+' player positions');
  return task.map?arenaBoard(task):arcBoard(task);
}

export function practicePreview(task){
  const start=layout(task);
  const {board,frames}=drawingReplay(start,[{ants:task.fixedStarts,blocks:start.arena?.blocks,paint:[]}]);
  return {board,frame:frames[0]};
}

export function turns(task,replay,maxTurns=RULES.practiceTurns) {
  return boardTurns(layout(task),task.fixedStarts,maxTurns,task,replay);
}

// Retain every turn while the replay fits. Double the interval as needed,
// carrying paint across skipped turns and always keeping the final state.
function recording(replay,frame){
  const frames=[frame([])], pending=new Map();
  let stride=1, last=0, cleared=false, tiles=0, limit=20_000;
  function merge(paint,clear){
    if(clear){pending.clear();cleared=true;}
    for(const tile of paint)pending.set(tile[1]*65536+tile[0],tile);
  }
  function apply(snapshot,turn){
    snapshot.turn=turn;
    snapshot.paint=[...pending.values()];
    if(cleared)snapshot.clearPaint=true;
    pending.clear();cleared=false;
  }
  function compact(){
    frames[0].turn=0;
    tiles=0;
    for(let i=2;i<frames.length;i+=2){
      const a=frames[i-1], b=frames[i];
      merge(a.paint,a.clearPaint);
      merge(b.paint,b.clearPaint);
      apply(b,i*stride);
      tiles+=b.paint.length;
      frames[i/2]=b;
    }
    frames.length=(frames.length+1)/2;
    stride*=2;
  }
  function save(turn,paint,clear,memory){
    if(replay==='final' || stride>1){
      merge(paint,clear);
      if(replay==='final' || turn%stride)return;
    }
    const next=frame(paint);
    if(stride>1)apply(next,turn);
    else if(clear)next.clearPaint=true;
    frames.push(next);last=turn;
    // Bound both large memory dictionaries and long runs of changing paint.
    if(replay===true){
      const chars=memory.reduce((n,text)=>n+text.length,0);
      limit=Math.min(limit,Math.floor(64*1024*1024/chars));
    }
    tiles+=next.paint.length;
    if(frames.length%2===1 && (frames.length>limit+1 || tiles>1_000_000))compact();
  }
  function finish(turn){
    if(turn!==last){
      const next=frame([]);
      if(replay==='final' || stride>1)apply(next,turn);
      frames.push(next);
    }
    return frames;
  }
  return {save,finish};
}

// The worker can advance a copy of the playable board without access to
// the task, its answer or the scorer. Only the scorer can check the goal.
export function* boardTurns(board,starts,maxTurns,task=null,replay=false) {
  const {panels,arena}=board, scale=board.paintScale;
  const width=board.width*scale, height=board.height*scale;
  const solids=solidLayer(board);
  // -1 is unpainted, including on targets. ARC digit 0 is black.
  const cells=new Int8Array(width*height).fill(-1);
  // ARC: every tile's role, and the colors of every grid but the answer.
  const kinds=arena?null:Array(board.width*board.height).fill('floor');
  if(kinds)for(const panel of panels){
    panel.rows.forEach((row,y)=>{
      const start=(panel.y+y)*board.width+panel.x;
      kinds.fill(panel.kind,start,start+row.length);
      if(panel.kind==='answer')return;
      for(let dy=0;dy<scale;dy++){
        const left=((panel.y+y)*scale+dy)*width+panel.x*scale;
        for(let x=0;x<row.length;x++)cells.fill(Number(row[x]),left+x*scale,left+(x+1)*scale);
      }
    });
  }
  function role(i) {
    const x=i%width, y=Math.floor(i/width);
    if(arena)return solids.target(x,y)?'target':'floor';
    return kinds[Math.floor(y/scale)*board.width+Math.floor(x/scale)];
  }
  function painted() {
    const answers=panels.filter(p=>p.kind==='answer');
    return arcTests(task).every(({solution},i)=>{
      const answer=answers[i];
      for(let y=0;y<solution.length*scale;y++){
        const row=solution[Math.floor(y/scale)];
        const start=(answer.y*scale+y)*width+answer.x*scale;
        for(let x=0;x<row.length*scale;x++){
          if(cells[start+x]!==Number(row[Math.floor(x/scale)]))return false;
        }
      }
      return true;
    });
  }
  // Positions are absolute tile coordinates in ant ID order. Check them once at setup.
  const occupied=new Set();
  const ants=starts.map(([x,y],id)=>{
    const i=y*width+x;
    if(!Number.isInteger(x) || !Number.isInteger(y) || x<0 || x>=width || y<0 || y>=height ||
       solids.objectAt(i,occupied.has(i))!=='empty')throw Error('Invalid starting tile for player '+id);
    occupied.add(i);
    return {id,x,y};
  });
  // What every ant shows the others in a turn: its memory as the turn began. now is each
  // ant's memory after its own step.
  let shown=ants.map(()=>'{}'), now=shown;
  const frame=paint=>({ants:ants.map(a=>[a.x,a.y]),...(replay===true?{memory:now.map(JSON.parse)}:{}),
    paint,...(arena?{blocks:solids.blocks.map(p=>p.slice())}:{})});
  const log=replay?recording(replay,frame):null;
  const finish=(reason,ticks,passed=false)=>({reason,ticks,passed,...(log?{board,frames:log.finish(ticks)}:{})});
  // The host also needs an index into the start-of-turn snapshots. Only the
  // first four fields are visible through sense().
  function tile(a,dx,dy){
    const x=a.x+dx, y=a.y+dy;
    // Outside the board, all fields match a wall on ordinary white floor.
    if(x<0 || y<0 || x>=width || y>=height)return ['floor','wall',-1,null,0];
    const i=y*width+x, other=ants.find(b=>b.x===x && b.y===y);
    return [role(i),solids.objectAt(i,other),cells[i],other?shown[other.id]:null,other?other.id+1:0];
  }
  // Snapshot on the first change so a double reset also restores ARC examples and inputs.
  let tick=0, previousReset=false, originalColors;
  try {
    for(tick=1;tick<=maxTurns;tick++){
      now=shown.slice();
      const actions=yield {ants,now,tile,board,starts,shown};
      // Paint first, where the ants stood.
      const paint=[];
      for(const a of ants){
        const act=actions[a.id], i=a.y*width+a.x;
        if(act.type!=='paint' || cells[i]===act.value)continue;
        originalColors??=cells.slice();
        cells[i]=act.value;paint.push([a.x,a.y,act.value]);
      }
      const reset=actions.every(act=>act.type==='reset');
      const clearPaint=reset && previousReset && originalColors!==undefined;
      if(reset){
        solids.reset();
        for(const a of ants){[a.x,a.y]=starts[a.id];}
        if(clearPaint){cells.set(originalColors);originalColors=undefined;}
      }else solids.resolve(ants,actions.map(act=>act.type==='move'?act.value:undefined));
      previousReset=reset;
      shown=now;
      if(log)log.save(tick,paint,clearPaint,now);
      if(actions.every(act=>act.type==='done')){
        const met=task!==null && (arena?solids.solved():painted());
        return finish(met?'Solved':'Goal not met',tick,met);
      }
    }
    return finish('Turn limit',maxTurns);
  } catch(error){
    // The last frame of a turn that failed: each ant's memory as far as its step got.
    return finish(error.message,tick);
  }
}

// The scorer owns the board, simultaneous action resolution, and every replay frame.
export async function verifyTask(task,playTurn,replay=true,maxTurns=RULES.practiceTurns){
  const game=turns(task,replay,maxTurns);
  let turn=game.next();
  while(!turn.done){
    try{turn=game.next(await playTurn(turn.value));}
    catch(error){
      if(!(error instanceof TaskFailure))throw error;
      return game.throw(error).value;
    }
  }
  return turn.value;
}
