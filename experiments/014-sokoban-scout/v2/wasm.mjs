import fs from 'node:fs'; import {instanceFactory} from '/srv/engine/cpp/instance.js'; import {initialPages} from '/srv/engine/cpp/linear-memory.js';
const no=()=>0; let id=0, mem={}, imports;
const key=a=>{const h=new Uint8Array(imports.env.memory.buffer);let e=a;while(h[e])e++;return Buffer.from(h.subarray(a,e)).toString();};
function open(file){const bytes=fs.readFileSync(file);imports={env:{memory:null},ants:{id:()=>id,tile:()=>0,read:(c,a,e)=>{const k=key(a);return c!==-1||!(k in mem)?0:e?1:mem[k];},write:(a,v)=>{mem[key(a)]=v;},clear(){mem={};}},wasi_snapshot_preview1:{fd_close:no,fd_seek:no,fd_write:no}};console.log(file,'start pages',initialPages(bytes));return instanceFactory(bytes,new WebAssembly.Module(bytes),imports);}
let prepare=open('/tmp/round.wasm');
for(id=0;id<11;id++){mem={};const t=performance.now();const a=prepare();a._initialize();a.ants_step();const pages=imports.env.memory.buffer.byteLength/65536;console.log(JSON.stringify({...mem,pages_at_end:pages,seconds:+((performance.now()-t)/1000).toFixed(2)}));}
prepare=open('/tmp/program.wasm');id=0;
const run=n=>{const t=performance.now();for(let i=0;i<n;i++){mem={};const a=prepare();a._initialize();a.ants_step();}return ((performance.now()-t)/n).toFixed(4)+' ms a call';};
run(300);console.log('real program, first turn on open floor, before growth',run(1500));
const a=prepare();a._initialize();const t=performance.now();console.log('grown from',imports.env.memory.grow(192),'by 192 pages');new Uint8Array(imports.env.memory.buffer).fill(1);console.log('writing all of it',(performance.now()-t).toFixed(1),'ms');
run(300);console.log('after growth',run(1500));
