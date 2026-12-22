import {InvalidProgramError} from './policy-process.js';
import {open} from './cpp/adapter.js';

export async function openProgram(source,language,deadline=Infinity,signal){
  if(language!=='cpp')throw new InvalidProgramError('Expected language "cpp" for a C++17 program');
  return open(source,deadline,signal);
}
