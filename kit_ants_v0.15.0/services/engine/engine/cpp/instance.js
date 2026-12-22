// A snapshot is safe only if we can enumerate and restore every stateful part
// of the module. Inspect the validated linker's output, never the C++ source.
// The caller has already checked for exactly one imported, unshared memory
// and only the allowlisted function imports.
import {WasmReader,initialPages,linearMemory} from './linear-memory.js';

function leb(value){
  const out=[];
  do{
    const byte=value&127;
    value>>>=7;
    out.push(value?byte|128:byte);
  }while(value);
  return out;
}

function snapshotModule(bytes){
  const reader=new WasmReader(bytes);
  let exportSection, table=false, start;
  const globals=[];
  const sections=[bytes.subarray(0,8)];
  while(reader.pos<bytes.length){
    const from=reader.pos, section=bytes[reader.pos++], size=reader.uint(), end=reader.pos+size;
    switch(section){
      case 0: case 1: case 2: case 3: case 10:
        // Custom metadata, types, checked imports, functions and code.
        reader.pos=end;
        break;
      case 4:
        // Only the linker's one fixed, initially null funcref slot.
        if(!bytes.subarray(reader.pos,end).equals(Buffer.from([1,0x70,1,1,1])))return;
        table=true;
        reader.pos=end;
        break;
      case 6:{
        const count=reader.uint();
        if(count>16)return;
        for(let i=0;i<count;i++){
          if(bytes[reader.pos++]!==0x7f)return; // only i32 globals
          if(bytes[reader.pos++])globals.push(i);
          if(bytes[reader.pos++]!==0x41)return; // i32.const ... end
          reader.uint();
          if(bytes[reader.pos++]!==0x0b)return;
        }
        break;
      }
      case 7:{
        const count=reader.uint();
        exportSection={index:sections.length,count,entries:bytes.subarray(reader.pos,end)};
        reader.pos=end;
        break;
      }
      case 8:
        // Defer start until after restoring the image, so even a start
        // function that calls ants imports runs once per ant with its view.
        start=reader.uint();
        if(reader.pos!==end)return;
        continue;
      case 11:{
        const count=reader.uint();
        for(let i=0;i<count;i++){
          if(reader.uint()!==0 || bytes[reader.pos++]!==0x41)return; // active, memory 0
          reader.uint();
          if(bytes[reader.pos++]!==0x0b)return;
          const length=reader.uint();
          reader.pos+=length;
        }
        break;
      }
      // In particular, no extra memories, element or passive data segments,
      // tags or future kinds of state. Use fresh instances for those modules.
      default:return;
    }
    if(reader.pos!==end)return;
    sections.push(bytes.subarray(from,end));
  }
  if(!exportSection)return;

  // Add private host exports. Never replace a guest export. Duplicate names
  // fail validation and select the original module instead.
  const extra=[];
  function expose(name,kind,index){
    extra.push(Buffer.from([name.length,...Buffer.from(name),kind,...leb(index)]));
  }
  if(start!==undefined)expose('$start',0,start);
  if(table)expose('$table',1,0);
  for(const i of globals)expose('$global'+i,3,i);
  const {index,count,entries}=exportSection;
  const payload=Buffer.concat([Buffer.from(leb(count+extra.length)),entries,...extra]);
  sections[index]=Buffer.concat([Buffer.from([7,...leb(payload.length)]),payload]);
  return {module:new WebAssembly.Module(Buffer.concat(sections)),globals,table,start};
}

export function instanceFactory(bytes,compiled,imports){
  const initial=initialPages(bytes), cleanMemory=linearMemory(initial);
  function fresh(){
    imports.env.memory=cleanMemory();
    return new WebAssembly.Instance(compiled,imports).exports;
  }

  // Limit the image to 1 MiB. Large, sparse heaps stay on the allocation path.
  if(initial>16)return fresh;
  let plan;
  try{plan=snapshotModule(bytes);}
  catch(error){if(!(error instanceof WebAssembly.CompileError))throw error;}
  if(!plan)return fresh;
  const memory=imports.env.memory=cleanMemory();
  const api=new WebAssembly.Instance(plan.module,imports).exports;
  const heap=new Uint8Array(memory.buffer), image=heap.slice();
  const globals=plan.globals.map(i=>api['$global'+i]);
  const values=globals.map(g=>g.value);
  const table=plan.table?api.$table:null;
  const start=plan.start===undefined?null:api.$start;
  return function restore(){
    // Memory growth (even grow(0) on a detaching engine) makes this instance
    // unsuitable for reuse. Stay on the original fresh path from then on.
    if(heap.byteLength!==image.byteLength || memory.buffer!==heap.buffer)return fresh();
    heap.set(image);
    for(let i=0;i<globals.length;i++)globals[i].value=values[i];
    if(table)table.set(0,null);
    if(start)start();
    return api;
  };
}
