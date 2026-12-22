export const arcAntCount=4;

// The first question lives on the task. More questions follow in source order.
export const arcTests=task=>[task,...(task.extraTests??[])];

// Each pair occupies one row of panels. Only the output dimensions are public.
export function arcBoard(task) {
  const tests=arcTests(task).map(({input,width,height})=>[input,Array(height).fill(' '.repeat(width))]);
  const pairs=[...task.train,...tests];
  const right=2+Math.max(...pairs.map(([grid])=>grid[0].length));
  const width=right+Math.max(...pairs.map(([,grid])=>grid[0].length));
  let height=0;
  const panels=[];
  pairs.forEach(([input,output],i)=>{
    const test=i>=task.train.length;
    panels.push({x:0,y:height,rows:input,kind:test?'test':'input'},
                {x:right,y:height,rows:output,kind:test?'answer':'output'});
    height+=Math.max(input.length,output.length)+2;
  });
  return {width,height:height-2,paintScale:4,panels};
}
