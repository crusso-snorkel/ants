import {MEMORY_BYTES} from '../public/scoring.js';

// Bound the amount of work and the largest reply between deadline checks.
// A record contains a one-byte action, a u16 byte count and changed UTF-8
// memory only. The error sentinel ends the batch at the first failed step.
export const ERROR=255, MAX_ANTS=63, BATCH_TURNS=32;
export const MAX_REPLY=BATCH_TURNS*MAX_ANTS*(3+MEMORY_BYTES);

export const actions=[{type:'wait'},{type:'done'},{type:'reset'},
  ...[[0,-1],[1,0],[0,1],[-1,0]].map(value=>({type:'move',value})),
  ...Array.from({length:10},(_,value)=>({type:'paint',value}))];

// Match ants.hpp and keep the remaining role and object codes stable.
const roles={floor:0,target:1,input:3,output:4,test:5,answer:6};
const objects={empty:0,ant:4,wall:1,blockA:2,blockB:6,blockC:3};

// Store paint + 1 in four bits so an unpainted tile (-1) encodes as zero.
// Low ten bits are the ants.hpp tile value. The top six locate a visible
// ant's immutable dictionary in the worker. Never expose them to the guest.
export function fillViews(views,ants,tile){
  let pos=0;
  for(const ant of ants){
    for(let y=-2;y<=2;y++)for(let x=-2;x<=2;x++){
      const [role,object,paint,,index]=tile(ant,x,y);
      views[pos++]=roles[role] | (objects[object]<<3) | ((paint+1)<<6) | (index<<10);
    }
  }
}
