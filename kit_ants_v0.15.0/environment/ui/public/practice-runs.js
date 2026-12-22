// Summaries and replay frames are separate so reopening a suite only loads its small results.
import {RULES_VERSION,sourceBytes} from './scoring.js';
let database;
function openDatabase(){
  return database??=new Promise((resolve,reject)=>{
    const request=indexedDB.open('ants-practice-runs',1);
    request.onupgradeneeded=()=>{
      const db=request.result;
      db.createObjectStore('programs',{autoIncrement:true}).createIndex('source','source',{unique:true});
      db.createObjectStore('results');
      db.createObjectStore('replays');
    };
    request.onerror=()=>reject(request.error);
    request.onsuccess=()=>resolve(request.result);
  });
}

function read(request){
  return new Promise((resolve,reject)=>{
    request.onsuccess=()=>resolve(request.result);
    request.onerror=()=>reject(request.error);
  });
}

async function transaction(names,mode,work){
  const db=await openDatabase(), tx=db.transaction(names,mode);
  const committed=new Promise((resolve,reject)=>{
    tx.oncomplete=resolve;
    tx.onabort=()=>reject(tx.error);
  });
  const [value]=await Promise.all([work(tx),committed]);
  return value;
}

// Each saved entry is keyed by program revision and a string identifying its task.
const programRange=id=>IDBKeyRange.bound([id],[id,[]]);

export function practiceRuns(source,catalog,api,notice,limits){
  const sourceKey=['cpp',source];
  const summaries=new Map();
  let ready,revision,checked=false,discarded=false,warned=false,lastReplay;
  function storageError(){
    if(!warned && !discarded)notice('Run storage is unavailable. Results may need to be rerun after a refresh.');
    warned=true;
  }
  function load(){
    return ready??=transaction(['programs','results'],'readwrite',async tx=>{
      const programs=tx.objectStore('programs');
      revision=await read(programs.index('source').getKey(sourceKey))??await read(programs.add({source:sourceKey}));
      const saved=await read(tx.objectStore('results').getAll(programRange(revision)));
      for(const {key,result} of saved)summaries.set(key,result);
    }).catch(storageError);
  }
  // A board can gain players without changing its ID or the game rules.
  function taskKey(task){
    const {id,playerCount}=catalog[task-1];
    return JSON.stringify([RULES_VERSION,id,playerCount,limits.maxTurns,limits.timeout]);
  }

  async function check(signal,report){
    await load();
    signal.throwIfAborted();
    if(!checked){
      await api('check',{language:'cpp',source},signal,report);
      checked=true;
    }
    return sourceBytes(source);
  }

  async function simulate(task,replay,signal,report,fromSuite=false){
    await load();
    signal.throwIfAborted();
    const key=taskKey(task), dbKey=[revision,key];
    if(!replay && summaries.has(key))return summaries.get(key);
    // A timeout depends on load. Let a suite open that replay, but always
    // retry timed-out tasks when the user starts another run.
    if(replay && (fromSuite || summaries.has(key))){
      if(lastReplay?.key===key)return {...lastReplay.data,cached:true};
      if(revision!==undefined){
        const saved=await transaction('replays','readonly',tx=>read(tx.objectStore('replays').get(dbKey))).catch(storageError);
        const data=saved instanceof Blob?await new Response(saved.stream().pipeThrough(new DecompressionStream('gzip'))).json():saved;
        signal.throwIfAborted();
        if(data){lastReplay={key,data};return {...data,cached:true};}
      }
    }
    const data=await api('simulate?view=display',{language:'cpp',source,task,replay:true,...limits},signal,report);
    signal.throwIfAborted();
    if(discarded || ['Cancelled','Engine error','Out of memory'].includes(data.reason))return data;
    const {passed,ticks,reason,elapsedMs}=data, result={passed,ticks,reason,elapsedMs};
    const cacheable=!reason.includes('timed out');
    if(cacheable)summaries.set(key,result);
    if(data.frames)lastReplay={key,data};
    if(revision!==undefined){
      let saved=data;
      if(data.frames && typeof CompressionStream==='function' && typeof DecompressionStream==='function'){
        const stream=new Blob([JSON.stringify(data)]).stream().pipeThrough(new CompressionStream('gzip'));
        saved=await new Response(stream).blob().catch(()=>data);
      }
      await transaction(['programs','results','replays'],'readwrite',async tx=>{
        // An edit in another tab can retire this revision while the simulation is running.
        if(!await read(tx.objectStore('programs').count(revision)))return;
        if(cacheable)tx.objectStore('results').put({key,result},dbKey);
        if(data.frames)tx.objectStore('replays').put(saved,dbKey);
      }).catch(storageError);
    }
    return replay?data:result;
  }

  function discard(){
    discarded=true;
    summaries.clear();lastReplay=undefined;
    transaction(['programs','results','replays'],'readwrite',async tx=>{
      const programs=tx.objectStore('programs');
      const id=revision??await read(programs.index('source').getKey(sourceKey));
      if(id===undefined)return;
      programs.delete(id);
      tx.objectStore('results').delete(programRange(id));
      tx.objectStore('replays').delete(programRange(id));
    }).catch(storageError);
  }
  return {check,simulate,discard,limits,hasResult:(task)=>summaries.has(taskKey(task))};
}
