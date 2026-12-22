import {RULES,TaskFailure,verifyTask} from './world.js';
import {InvalidProgramError} from './policy-process.js';
import {actions,BATCH_TURNS,ERROR} from './turn-buffer.js';

function validMemory(text){
  if(typeof text!=='string')return false;
  if(Buffer.byteLength(text)>RULES.memoryBytes)throw new TaskFailure('Memory holds '+RULES.memoryBytes+' bytes of JSON');
  try{
    const value=JSON.parse(text);
    return value!==null && typeof value==='object' && !Array.isArray(value) &&
      Object.values(value).every(n=>Number.isInteger(n) && (n|0)===n);
  }catch{return false;}
}

export async function openPolicy(source,createProcess,evaluationDeadline=Infinity,signal,label){
  signal?.throwIfAborted();
  // Evaluation supplies one absolute deadline for the entire submission.
  const evaluating=Number.isFinite(evaluationDeadline);
  // The practice handshake is separate from the user-selected play time.
  const worker=createProcess(), startupDeadline=evaluating?Infinity:performance.now()+30_000;
  const cancel=()=>worker.close(signal.reason);
  signal?.addEventListener('abort',cancel,{once:true});
  async function close(){
    signal?.removeEventListener('abort',cancel);
    worker.close();
    await worker.stopped;
  }
  try{
    const compile=await worker.request({source},startupDeadline,evaluationDeadline);
    if(typeof compile?.invalidProgram==='string')throw new InvalidProgramError(compile.invalidProgram);
    if(compile?.compiled!==true)throw Error('Could not start '+label);
    const check=await worker.request(null,startupDeadline,evaluationDeadline);
    if(typeof check?.error==='string')throw new InvalidProgramError(check.error);
    if(check?.ready!==true)throw Error(label+' sandbox did not start');
  }catch(error){await close();throw error;}
  return {close,run(task,replay=true,record,practice={}){
    const maxTurns=evaluating?RULES.evalTurns:practice.maxTurns??RULES.practiceTurns;
    const deadline=evaluating?Infinity:performance.now()+1000*(practice.timeout??7200);
    // Send only the playable layout. Re-apply every validated action here,
    // where the task's solution, score and replay remain private.
    let reply, pos=0, tick=0;
    return verifyTask(task,async({ants,now,board,starts})=>{
      if(tick%BATCH_TURNS===0){
        // Report only turns already applied by the host, even if the next step hangs.
        if(practice.progress)practice.progress.ticks=tick;
        const request=tick===0?{board,starts,maxTurns}:null;
        reply=await worker.request(request,deadline,evaluationDeadline,true);
        pos=0;
      }
      tick++;
      const moves=[];
      for(const ant of ants){
        if(pos+3>reply.length)throw new TaskFailure('Invalid '+label+' response');
        const code=reply[pos++], length=reply.readUInt16LE(pos);
        pos+=2;
        if(length>RULES.memoryBytes || pos+length>reply.length)throw new TaskFailure('Invalid '+label+' response');
        const saved=length?reply.toString('utf8',pos,pos+length):null;
        pos+=length;
        if(code===ERROR && saved)throw new TaskFailure(saved.slice(0,300));
        if(!actions[code] || (saved!==null && !validMemory(saved)))
          throw new TaskFailure('Invalid '+label+' action or memory');
        if(saved!==null)now[ant.id]=saved;
        moves.push(actions[code]);
      }
      const last=tick%BATCH_TURNS===0 || tick===maxTurns || moves.every(a=>a.type==='done');
      if((pos===reply.length)!==last)throw new TaskFailure('Invalid '+label+' response');
      record?.(moves);
      return moves;
    },replay,maxTurns);
  }};
}
