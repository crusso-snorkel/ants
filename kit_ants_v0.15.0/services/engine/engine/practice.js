import {openProgram} from './program.js';
import {InvalidProgramError} from './policy-process.js';
import {RULES} from './world.js';

export async function runPractice(source,task,replay,signal,language,options={}){
  const {maxTurns=RULES.practiceTurns,timeout=7200,progress}=options;
  if(!Number.isSafeInteger(maxTurns) || maxTurns<1)
    throw new InvalidProgramError('maxTurns must be a positive safe integer');
  if(!Number.isFinite(timeout) || timeout<0.001 || timeout>7200)
    throw new InvalidProgramError('timeout must be between 0.001 and 7200 seconds');
  const policy=await openProgram(source,language,Infinity,signal);
  try{
    if(!task)return {};
    if(progress)progress.phase='running';
    return await policy.run(task,replay,undefined,{maxTurns,timeout,progress});
  }
  finally{await policy.close();}
}
