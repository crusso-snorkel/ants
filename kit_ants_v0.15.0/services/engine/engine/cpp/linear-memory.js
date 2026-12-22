// Cursor for the validated binary's 32-bit LEB128 fields, after the header.
export class WasmReader {
  constructor(bytes){this.bytes=bytes;this.pos=8;}
  uint(){
    let n=0;
    for(let shift=0;shift<35 && this.pos<this.bytes.length;shift+=7){
      const b=this.bytes[this.pos++];
      n+=(b&127)*2**shift;
      if(b<128)return n;
    }
    throw Error('Invalid WebAssembly integer');
  }
}

// The pinned linker puts env.memory first. Read its initial page count from
// the already validated module. Reject any other flags, maximum or layout.
export function initialPages(bytes){
  const reader=new WasmReader(bytes);
  while(reader.pos<bytes.length){
    const section=bytes[reader.pos++], size=reader.uint();
    if(section!==2){reader.pos+=size;continue;}
    reader.uint(); // number of imports
    for(let i=0;i<2;i++){
      const length=reader.uint();
      reader.pos+=length; // module and field names checked by WebAssembly.Module.imports
    }
    if(bytes[reader.pos++]!==2 || reader.uint()!==1)break; // bounded, unshared 32-bit memory
    const initial=reader.uint(), maximum=reader.uint();
    if(initial>maximum || maximum!==256)break;
    return initial;
  }
  throw Error('Invalid C++ memory import');
}

// Only the allocation is reused. Every byte is scrubbed before a new instance
// initializes its own data segments. A grown or detached allocation is discarded.
// No guest table, stack, mutable global or function survives an ant call.
export function linearMemory(initial){
  // Above 8 MiB, fresh demand-zero pages are cheaper than writing the
  // entire region, particularly for large, mostly unused static arrays.
  const allocate=()=>new WebAssembly.Memory({initial,maximum:256});
  if(initial>128)return allocate;
  let memory, view;
  return function cleanMemory(){
    if(!view || view.byteLength!==initial*65536 || memory.buffer!==view.buffer){
      memory=allocate();
      view=new Uint8Array(memory.buffer);
    }else view.fill(0);
    return memory;
  };
}
