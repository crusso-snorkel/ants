// Trusted worker. A turn travels in one message, but each call
// receives only the current ant's ID and 25 observations.
import {MEMORY_BYTES} from '../../public/scoring.js';
import {actions,BATCH_TURNS,MAX_REPLY,MAX_ANTS,ERROR,fillViews} from '../turn-buffer.js';
import {boardTurns} from '../world.js';
import {instanceFactory} from './instance.js';

function noIO(){throw Error('System I/O is unavailable');}
const disabledIO={fd_close:noIO,fd_seek:noIO,fd_write:noIO};
// A leading U+FEFF is part of a memory key.
const decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});

function compile(bytes){
  const compiled=new WebAssembly.Module(bytes);
  const [first,...rest]=WebAssembly.Module.imports(compiled);
  if(first?.kind!=='memory' || first.module!=='env' || first.name!=='memory')
    throw Error('Expected C++ memory import');
  for(const {module,name,kind} of rest){
    if(kind==='function' && module==='ants' && ['id','tile','read','write','clear'].includes(name))continue;
    if(kind==='function' && module==='wasi_snapshot_preview1' && Object.hasOwn(disabledIO,name))continue;
    throw Error('Unsupported C++ import '+module+'.'+name);
  }

  // Imports are synchronous. They have access only to the active call.
  let id,view,offset,start,snapshots,memory,dirty,writes,heap;
  const own=()=>memory??=start==='{}'?Object.create(null):Object.setPrototypeOf(JSON.parse(start),null);
  function keyAt(address){
    const data=imports.env.memory.buffer;
    if(!Number.isInteger(address)||address<0||address>=data.byteLength)throw Error('Invalid memory key');
    if(heap?.buffer!==data)heap=new Uint8Array(data);
    // The common one-letter ASCII keys need no UTF-8 decoder or temporary view.
    if(heap[address]<128 && heap[address+1]===0)return heap[address]?String.fromCharCode(heap[address]):'';
    const bytes=heap.subarray(address,address+MEMORY_BYTES+1);
    const end=bytes.indexOf(0);
    if(end<0)throw Error('Memory key is too long');
    return decoder.decode(bytes.subarray(0,end));
  }
  const ants={
    id:()=>id,
    tile(x,y){
      if(!Number.isInteger(x)||!Number.isInteger(y)||Math.abs(x)>2||Math.abs(y)>2)
        throw Error('sense() needs offsets between -2 and 2');
      // Strip the host-only memory index before returning the tile.
      return view[offset+12+5*y+x]&1023;
    },
    read(cell,address,exists){
      const key=keyAt(address);
      let dict;
      if(cell===-1)dict=own();
      else{
        if(!Number.isInteger(cell)||cell<0||cell>=25)return 0;
        const index=view[offset+cell]>>>10;
        if(!index)return 0;
        dict=snapshots.parsed[index-1]??=JSON.parse(snapshots.text[index-1]);
      }
      if(!Object.hasOwn(dict,key))return 0;
      return exists?1:dict[key];
    },
    write(address,value){
      if(!Number.isInteger(value)||(value|0)!==value)throw Error('Expected a 32-bit integer');
      own()[keyAt(address)]=value;
      dirty=true;
      if(++writes===4096){
        writes=Object.keys(memory).length;
        if(writes>=4096)throw Error('Too many temporary memory keys');
      }
    },
    clear(){memory=Object.create(null);dirty=true;writes=0;}
  };
  const imports={env:{memory:null},ants,wasi_snapshot_preview1:disabledIO};
  const prepare=instanceFactory(bytes,compiled,imports);
  return function step(ant,observation,memories){
    id=ant;
    view=observation;
    offset=25*ant;
    snapshots=memories;
    start=memories.text[ant];
    memory=undefined;
    dirty=false;
    writes=0;
    const api=prepare();
    api._initialize();
    const code=api.ants_step();
    if(!Number.isInteger(code)||code<0||code>=actions.length)throw Error('Invalid action');
    // An unchanged dictionary is already held and validated by the scorer.
    const saved=dirty?JSON.stringify(memory):null;
    if(saved!==null && Buffer.byteLength(saved)>MEMORY_BYTES)throw Error('Memory holds '+MEMORY_BYTES+' bytes of JSON');
    return [code,saved];
  };
}

let step, ready=false;
function handshake(data){
  const message=JSON.parse(data.toString('utf8',4));
  if(!step){
    try{
      step=compile(Buffer.from(message.source,'base64'));
      return {compiled:true};
    }catch(error){return {invalidProgram:error.message.slice(0,300)};}
  }
  if(message!==null)throw Error('Invalid handshake');
  ready=true;
  return {ready:true};
}

// Advance a private board copy and report every action and memory change.
// A single outstanding request bounds the output buffer and keeps the parent
// in charge of the deadline, validation, replay and score.
const output=Buffer.alloc(4+MAX_REPLY);
const views=new Uint16Array(MAX_ANTS*25);
let game,turn;
function respond(request){
  if(request!==null){
    const {board,starts,maxTurns}=request;
    if(starts.length>MAX_ANTS)throw Error('Unsupported player count');
    game=boardTurns(board,starts,maxTurns);
    turn=game.next();
  }
  let pos=4;
  for(let tick=0;tick<BATCH_TURNS && !turn.done;tick++){
    const {ants,tile,now,shown}=turn.value;
    fillViews(views,ants,tile);
    const snapshots={text:shown,parsed:[]},moves=[];
    for(const ant of ants){
      let code,text;
      try{[code,text]=step(ant.id,views,snapshots);}
      catch(error){code=ERROR;text='C++: '+error.message.slice(0,240);}
      const length=text===null?0:output.write(text,pos+3);
      output[pos]=code;
      output.writeUInt16LE(length,pos+1);
      pos+=3+length;
      if(code===ERROR)break;
      if(text!==null)now[ant.id]=text;
      moves.push(actions[code]);
    }
    if(moves.length!==ants.length)break;
    turn=game.next(moves);
  }
  output.writeUInt32BE(pos-4);
  return output.subarray(0,pos);
}

// Only one request in flight, so the response buffer is safe to reuse.
let pending;
process.stdin.on('data',chunk=>{
  const data=pending?Buffer.concat([pending,chunk]):chunk;
  if(data.length<4){pending=data;return;}
  const length=data.readUInt32BE();
  if(length>3*1024*1024 || data.length>length+4)throw Error('Oversize worker request');
  if(data.length<length+4){pending=data;return;}
  pending=null;
  if(ready)process.stdout.write(respond(JSON.parse(data.toString('utf8',4))));
  else{
    const reply=Buffer.from(JSON.stringify(handshake(data)));
    const header=Buffer.alloc(4);
    header.writeUInt32BE(reply.length);
    process.stdout.write(Buffer.concat([header,reply]));
  }
});
