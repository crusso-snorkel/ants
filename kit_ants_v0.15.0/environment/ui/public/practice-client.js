// Shared by the browser and the ants command. Progress travels on the same
// connection as the result, so cancelling the request also stops the worker.
export const defaultLimits={maxTurns:20_000,timeout:7200};
export const runBudgetMs=1000*defaultLimits.timeout;

export function progressText({phase,ticks,elapsedMs}){
  const state=phase==='running'?ticks.toLocaleString('en-US')+' confirmed turns':phase;
  return state+' · '+(elapsedMs/1000).toFixed(1)+' s elapsed';
}

async function readProgress(response,report){
  let pending='',result;
  for await(const chunk of response.body.pipeThrough(new TextDecoderStream())){
    // A replay can be large. Scan each chunk once for complete lines.
    let start=0;
    for(let end=chunk.indexOf('\n');end>=0;end=chunk.indexOf('\n',start)){
      const line=JSON.parse(pending+chunk.slice(start,end));
      if(line.progress)report(line.progress);
      else result=line;
      start=end+1;pending='';
    }
    pending+=chunk.slice(start);
  }
  if(!result)throw Error('Practice stopped before the engine returned a result.');
  return result;
}

export async function practiceRequest(base,route,data,signal,report){
  if(report)route+=(route.includes('?')?'&':'?')+'progress=1';
  const response=await fetch(base+'/api/'+route,{
    method:data?'POST':'GET',headers:data?{'Content-Type':'application/json'}:{},
    body:data?JSON.stringify(data):undefined,signal
  }).catch(error=>{
    if(signal?.aborted)throw signal.reason;
    throw Error(base?'No Ants engine at '+base:error.message);
  });
  const streamed=response.headers.get('content-type')?.includes('application/x-ndjson');
  const result=streamed?await readProgress(response,report):await response.json();
  if(!response.ok || result.error)throw Error(result.error||'Request failed');
  return result;
}
