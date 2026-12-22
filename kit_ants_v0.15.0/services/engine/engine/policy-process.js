// One request at a time. Stop the worker process group if a deadline expires.
import {spawn} from 'node:child_process';
import {MAX_REPLY} from './turn-buffer.js';
import {TaskFailure} from './world.js';

export class InvalidProgramError extends Error {}
export class EvaluationTimeout extends TaskFailure {
  constructor(){super('Verification time limit reached');}
}

export function startWorker(label,executable,args){
  const child=spawn(executable,args,{cwd:'/',env:{},detached:true,stdio:['pipe','pipe','inherit'],
    ...(process.getuid()===0?{uid:65534,gid:65534}:{})});
  const stopped=new Promise(resolve=>child.once('close',resolve));
  let pending,closed=false;
  function close(reason){
    if(closed)return;
    closed=true;
    // EOF lets an idle worker exit normally.
    if(!pending && reason===undefined){
      child.stdin.end();
      return;
    }
    if(pending){
      clearTimeout(pending.timer);
      pending.reject(reason instanceof Error?reason:Error(label+' worker stopped'));
      pending=null;
    }
    if(child.pid)try{process.kill(-child.pid,'SIGKILL');}catch(error){if(error.code!=='ESRCH')throw error;}
    child.stdin.destroy();child.stdout.destroy();
  }
  child.once('error',close);
  child.once('exit',(code,signal)=>close(Error(label+' worker exited ('+(signal??code)+')')));
  child.stdin.on('error',close);child.stdout.on('error',close);
  child.stdout.on('data',chunk=>{
    if(!pending || pending.size+chunk.length>pending.limit+4)return close(new TaskFailure('Invalid '+label+' response'));
    pending.parts.push(chunk);pending.size+=chunk.length;
    if(pending.size<4)return;
    if(pending.expected===undefined){
      const first=pending.parts[0];
      const header=first.length>=4?first:Buffer.concat(pending.parts,4);
      pending.expected=4+header.readUInt32BE();
    }
    if(pending.expected>pending.limit+4 || pending.size>pending.expected)return close(new TaskFailure('Invalid '+label+' response'));
    if(pending.size<pending.expected)return;
    const data=pending.parts.length===1?chunk:Buffer.concat(pending.parts,pending.size);
    let reply;
    try{reply=pending.binary?data.subarray(4):JSON.parse(data.toString('utf8',4));}
    catch{return close(new TaskFailure('Invalid '+label+' response'));}
    clearTimeout(pending.timer);pending.resolve(reply);pending=null;
  });
  return {close,stopped,request(message,deadline,evaluationDeadline=Infinity,binary=false){
    if(closed || pending)return Promise.reject(Error(label+' worker unavailable'));
    const remaining=Math.min(deadline,evaluationDeadline)-performance.now();
    const expired=()=>evaluationDeadline<=deadline?new EvaluationTimeout():new TaskFailure(label+' worker timed out');
    if(remaining<=0){const error=expired();close(error);return Promise.reject(error);}
    return new Promise((resolve,reject)=>{
      const timer=setTimeout(()=>close(expired()),remaining);
      const limit=binary?MAX_REPLY:4096;
      pending={resolve,reject,timer,limit,binary,parts:[],size:0};
      const data=Buffer.from(JSON.stringify(message)), header=Buffer.alloc(4);
      header.writeUInt32BE(data.length);
      child.stdin.write(Buffer.concat([header,data]));
    });
  }};
}
