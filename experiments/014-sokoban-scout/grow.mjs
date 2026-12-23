// Does memory.grow work in the kit's own instance code, and what does a call cost afterwards? No board, no game.
import fs from 'node:fs'; import {instanceFactory} from '/srv/engine/cpp/instance.js';
const bytes=fs.readFileSync('/tmp/a.wasm'), noIO=()=>0; let asked=0;
const imports={env:{memory:null},ants:{id:()=>asked,tile:()=>0,read:()=>0,write(){},clear(){}},wasi_snapshot_preview1:{fd_close:noIO,fd_seek:noIO,fd_write:noIO}};
const prepare=instanceFactory(bytes,new WebAssembly.Module(bytes),imports);
const run=(id,n)=>{asked=id;const t=performance.now();let r;for(let i=0;i<n;i++){const a=prepare();a._initialize();r=a.ants_step();}return [r,((performance.now()-t)/n*1000).toFixed(1)+' us a call'];};
run(0,2000);console.log('before growth',...run(0,2000));console.log('one call that grows by 128 pages and writes all of it',...run(1,1));console.log('after growth',...run(0,2000));
