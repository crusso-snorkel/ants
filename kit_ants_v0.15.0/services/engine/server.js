// The Ants engine as a service: it runs a program on a practice task and says everything that
// happened. The agent practises through it. Submissions go to the platform, and the eval scores
// them in its own image (verifier/), which alone has the test tasks.
import http from 'node:http';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {picture} from './engine/picture.js';
import {practicePreview,TaskFailure} from './engine/world.js';
import {runPractice} from './engine/practice.js';
import {InvalidProgramError} from './engine/policy-process.js';
import {numbered,practiceTask,replayView} from './engine/task-view.js';
import {readTasks} from './engine/tasks.js';
import {MAX_SOURCE_BYTES,sourceBytes} from './public/scoring.js';

const tasks=process.env.TASKS??fileURLToPath(new URL('./tasks/',import.meta.url));
const practice=readTasks(path.join(tasks,'practice'));
const catalog=practice.map(numbered);
const previews=practice.map(practicePreview);
const details=practice.map((task,i)=>practiceTask(task,i,previews[i]));

// Bound the request bodies held while waiting for the practice worker.
const MAX_REQUESTS=8;
// JSON may encode a single source byte as a six-character Unicode escape.
const MAX_REQUEST_BYTES=6*MAX_SOURCE_BYTES+4096;
let held=0;
const reject=(message,status=400)=>{throw Object.assign(Error(message),{status});};

async function body(request) {
  const chunks=[];let bytes=0;
  for await(const part of request){
    bytes+=part.length;
    if(bytes>MAX_REQUEST_BYTES)reject('Request is too large',413);
    chunks.push(part);
  }
  try{return JSON.parse(Buffer.concat(chunks).toString('utf8'))??{};}catch{reject('Invalid JSON');}
}
function program(source) {
  if(typeof source!=='string')reject('Expected program source text');
  const bytes=sourceBytes(source);
  if(bytes>MAX_SOURCE_BYTES)reject('The program is '+bytes+' bytes, and the cap is '+MAX_SOURCE_BYTES);
  return source;
}
// Practice workers share a UID. Hand the single slot to the next connected request.
let active=false;
const waiting=[];
async function run(source,task,replay,signal,language,options){
  signal.throwIfAborted();
  if(!active)active=true;
  else await new Promise((resolve,reject)=>{
    const take=()=>{signal.removeEventListener('abort',leave);resolve();};
    const leave=()=>{waiting.splice(waiting.indexOf(take),1);reject(signal.reason);};
    waiting.push(take);
    signal.addEventListener('abort',leave,{once:true});
  });
  if(options.progress)options.progress.phase='compiling';
  try{return await runPractice(source,task,replay,signal,language,options);}
  catch(error){
    if(error instanceof InvalidProgramError || error instanceof TaskFailure)reject(error.message);
    throw error;
  }finally{
    if(waiting.length)waiting.shift()();
    else active=false;
  }
}
async function route(request,signal,{pathname:at,searchParams},progress) {
  const {method}=request;
  if(method==='GET'){
    if(at==='/api/languages')return {languages:['cpp']};
    if(at==='/health')return {ok:true};
    if(at==='/api/tasks')return {tasks:catalog};
    const i=Number(at.match(/^\/api\/tasks\/(\d+)$/)?.[1])-1;
    if(details[i])return searchParams.get('preview')==='1'?{...details[i],preview:previews[i]}:details[i];
  }
  if(method==='POST' && at==='/api/check'){
    const data=await body(request), source=program(data.source);
    await run(source,undefined,false,signal,data.language,{progress});
    return {bytes:sourceBytes(source)};
  }
  if(method==='POST' && at==='/api/simulate'){
    const {source,task:number,replay,language,maxTurns,timeout}=await body(request), task=practice[Number(number)-1];
    if(!task)reject('Unknown practice task '+number);
    const display=searchParams.get('view')==='display';
    const mode=replay==='final'?'final':replay===true && (display?'display':true);
    const result=await run(program(source),task,mode,signal,language,{maxTurns,timeout,progress});
    const {reason,ticks,passed}=result, outcome={reason,ticks,passed};
    if(!result.frames)return outcome;
    const view=replayView(task,result.board,result.frames);
    const final=picture(view);
    return mode==='final'?{...outcome,picture:final}:{...outcome,...view,picture:final};
  }
  reject('Not found',404);
}

const server=http.createServer(async(request,response)=>{
  const gone=new AbortController(), posted=request.method==='POST';
  response.on('close',()=>gone.abort());
  const url=URL.parse(request.url,'http://engine');
  if(!url)return response.writeHead(400,{'Content-Type':'application/json'}).end('{"error":"Invalid URL"}');
  const stream=posted && url.searchParams.get('progress')==='1';
  const headers={'Content-Type':stream?'application/x-ndjson':'application/json','Cache-Control':'no-store'};
  const started=performance.now(), elapsed=()=>Math.round(performance.now()-started);
  let status=200,value,timer;
  if(posted && held>=MAX_REQUESTS){
    request.resume(); // read and drop the body, so the client hears the answer
    status=503;value={error:'The engine is busy. Wait for your other requests to finish.'};
  }else{
    held+=posted;
    // One line per second, even if a guest never returns from step(). The last
    // line is the usual result or error. Ordinary JSON requests are unchanged.
    const progress=stream?{phase:'queued',ticks:0}:undefined;
    if(stream)timer=setInterval(()=>{
      if(response.destroyed || response.writableNeedDrain)return;
      if(!response.headersSent)response.writeHead(200,headers);
      response.write(JSON.stringify({progress:{...progress,elapsedMs:elapsed()}})+'\n');
    },1000);
    try{value=await route(request,gone.signal,url,progress);}
    catch(error){
      if(gone.signal.aborted)return;
      status=error.status??500;
      if(!error.status)console.error(error);
      value={error:error.status?error.message:'The engine could not complete this request.'};
    }finally{clearInterval(timer);held-=posted;}
  }
  if(!response.headersSent)response.writeHead(status,headers);
  if(stream)value.elapsedMs=elapsed();
  response.end(JSON.stringify(value)+(stream?'\n':''));
});
// Exercise the same sandbox used by both POST endpoints before announcing readiness.
try{
  await runPractice('Action step(){return done();}',undefined,false,AbortSignal.timeout(30_000),'cpp');
}
catch(cause){throw Error('Practice sandbox failed its startup check',{cause});}
server.listen(Number(process.env.PORT??8080),()=>console.log('Ants engine ready on port '+server.address().port));
