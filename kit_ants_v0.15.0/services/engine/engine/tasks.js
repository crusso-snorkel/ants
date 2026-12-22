// The tasks, in the order they are played. A folder holds one <id>.json per task and order.txt
// with one ID per line. A task's number is its place in that order, counting from 1.
import fs from 'node:fs';
import path from 'node:path';

const names={maze:'Mazes',sokoban:'Sokoban',piano:'Piano Movers',arc1:'ARC-AGI-1',arc2:'ARC-AGI-2'};
// A board with walls and loads names its family; an ARC puzzle has its edition instead.
export const family=task=>names[task.family??'arc'+task.edition];

// Practice and verification read the original ARC digits unchanged.
export function readTasks(root) {
  return fs.readFileSync(path.join(root,'order.txt'),'utf8').split('\n').filter(Boolean)
    .map(id=>JSON.parse(fs.readFileSync(path.join(root,id+'.json'),'utf8')));
}
