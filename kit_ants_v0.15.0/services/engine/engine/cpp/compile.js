// Clang itself runs in WebAssembly with its packaged sysroot, one API header and
// a virtual input file. Never invoke a host compiler on a submitted program.
import {runClang} from '@yowasp/clang';
import fs from 'node:fs';

const header=fs.readFileSync(new URL('./ants.hpp',import.meta.url),'utf8');
const source=fs.readFileSync(0,'utf8');
const wrapper=`#include "ants.hpp"
Action step();
extern "C" int ants_step() { return step(); }
#include "program.cpp"
`;
let messages='';
try {
  // Load resources before the driver probes its command line, keeping stdout binary.
  await runClang(null, {}, {fetchProgress(){}});
  // Pin Clang's built-in time macros to the Unix epoch for every submission.
  const files=await runClang(['clang++','-std=c++17','-O2','-Werror=return-type','-fno-exceptions','-fno-rtti',
    '-Xclang','-source-date-epoch','-Xclang','0',
    '-Wl,--import-memory','-Wl,--export-memory','-mexec-model=reactor','-Wl,--export=ants_step','-Wl,--max-memory=16777216',
    '-Wl,-z,stack-size=65536','-Wl,--strip-all','-ferror-limit=3','entry.cpp','-o','ants.wasm'],
    {'ants.hpp':header,'entry.cpp':wrapper,'program.cpp':source},
    {stdout:null,stdin:null,fetchProgress(){},stderr:bytes=>{
      if(bytes && messages.length<4096)messages+=new TextDecoder().decode(bytes.subarray(0,4096));
    }});
  const wasm=files['ants.wasm'];
  if(!(wasm instanceof Uint8Array) || wasm.length>2**21)throw Error('Compiled program exceeds 2 MiB');
  process.stdout.write(wasm);
} catch(error) {
  const message=messages.trim() || error.message;
  process.stderr.write(message.slice(0,4000));
  process.exitCode=2;
}
