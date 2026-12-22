// Allowlist the practice data at the file and HTTP boundaries. Never serialize a
// source task, simulation board or author annotations into the public view.
import {practicePreview} from './world.js';
import {drawingReplay} from './drawing-board.js';

const groups={maze:'A',sokoban:'B',piano:'C',arc1:'D',arc2:'E'};
export function numbered(task,i){
  const group=groups[task.family??'arc'+task.edition];
  return {task:i+1,id:String(i+1),kind:'Group '+group,playerCount:task.fixedStarts.length};
}

const question=({input,width,height,solution})=>({input,width,height,solution});
const extra=task=>task.extraTests?{extraTests:task.extraTests.map(question)}:{};

export function practiceTask(task,i,preview){
  const info={...numbered(task,i),fixedStarts:task.fixedStarts};
  if(!task.map)return {...info,train:task.train,...question(task),...extra(task)};
  const {board,frame}=preview??practicePreview(task);
  const {width,height,rows,targets}=board;
  const blocks=board.blocks.map(({object,masks},j)=>{
    const [x,y]=frame.blocks[j];
    return {object,tiles:masks[0].map(([u,v])=>[x+u,y+v])};
  });
  return {...info,width,height,map:rows,targets,blocks};
}

export function replayView(task,board,frames){
  const drawing=drawingReplay(board,frames);
  if(task.map)return drawing;
  return {...drawing,reference:{examples:task.train,testInput:task.input},solution:task.solution,...extra(task)};
}
