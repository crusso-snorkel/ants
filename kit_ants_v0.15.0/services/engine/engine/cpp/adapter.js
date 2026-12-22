import {execFile} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {startWorker,InvalidProgramError,EvaluationTimeout} from '../policy-process.js';
import {openPolicy} from '../verify-policy.js';

const file=name=>fileURLToPath(new URL(name,import.meta.url));
const dropIds=process.getuid()===0?{uid:65534,gid:65534}:{};
const COMPILE_TIMEOUT_MS=300_000;
// Practice often plays the same source hundreds of times. Keep only the most
// recent binary, never a running module or any state derived from a task.
let last;
function compile(source,deadline,signal){
  if(last?.source===source)return last.binary;
  const remaining=deadline-performance.now();
  if(remaining<=0)throw new EvaluationTimeout();
  return new Promise((resolve,reject)=>{
    const proc=execFile(process.execPath,[
      '--single-threaded','--max-old-space-size=256','--wasm-max-mem-pages=8192',file('compile.js')
    ],{env:{},cwd:'/',...dropIds,encoding:'buffer',maxBuffer:2**21,
      signal,killSignal:'SIGKILL',timeout:Math.ceil(Math.min(COMPILE_TIMEOUT_MS,remaining))},
    (error,stdout,stderr)=>{
      if(signal?.aborted)return reject(signal.reason);
      if(performance.now()>=deadline)return reject(new EvaluationTimeout());
      if(error){
        // compile.js reports user diagnostics with exit 2. Surface a broken
        // compiler installation as an engine failure.
        if(!error.killed && error.code!==2 && !error.signal)return reject(error);
        const message=error.killed?'Compiler timed out':stderr.toString().trim().slice(0,300);
        return reject(new InvalidProgramError(message||'C++ compilation failed'));
      }
      last={source,binary:stdout.toString('base64')};
      resolve(last.binary);
    });
    proc.stdin.on('error',error=>{if(error.code!=='EPIPE')reject(error);});
    proc.stdin.end(source);
  });
}

export async function open(source,deadline,signal){
  signal?.throwIfAborted();
  const binary=await compile(source,deadline,signal);
  const create=()=>startWorker('C++',process.execPath,[
    '--single-threaded','--max-old-space-size=96','--wasm-max-mem-pages=256','--wasm-max-table-size=65536',file('worker.js')
  ]);
  return openPolicy(binary,create,deadline,signal,'C++');
}
