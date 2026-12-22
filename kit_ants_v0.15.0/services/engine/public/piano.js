// A pose is [pivot tile x, pivot tile y, clockwise degrees]. Local tile centers
// rotate around the center of the shape diagram. The resulting mask is the solid.
const footprints=new Map(),sweeps=new Map();
export const wrapAngle=degrees=>((degrees%360)+360)%360;
export const pianoPieces=piano=>[piano,...(piano.others??[])];

export function pianoFootprint(shape,degrees){
  const angle=wrapAngle(degrees),key=shape.join('/')+':'+angle;
  if(footprints.has(key))return footprints.get(key);
  const cx=(shape[0].length-1)/2,cy=(shape.length-1)/2;
  const radius=Math.ceil(Math.hypot(cx+.5,cy+.5));
  const scale=1000000,rad=angle*Math.PI/180;
  const cos=Math.round(Math.cos(rad)*scale),sin=Math.round(Math.sin(rad)*scale);
  const tiles=[];
  for(let y=-radius;y<=radius;y++)for(let x=-radius;x<=radius;x++){
    const u=Math.floor((x*cos+y*sin)/scale+cx+.5);
    const v=Math.floor((y*cos-x*sin)/scale+cy+.5);
    if(shape[v]?.[u]==='#')tiles.push([x,y]);
  }
  footprints.set(key,tiles);
  return tiles;
}

// Author a pose using the upper-left corner of its rotated footprint.
export function pianoPoseAt(shape,left,top,angle=0){
  const tiles=pianoFootprint(shape,angle);
  return [left-Math.min(...tiles.map(p=>p[0])),top-Math.min(...tiles.map(p=>p[1])),angle];
}

// Check every one-degree mask crossed by a turn; only the final pose can be occupied.
export function pianoTurnSweep(shape,degrees,delta){
  const start=wrapAngle(delta>0?degrees:degrees+delta);
  const key=shape.join('/')+':'+start+'+'+Math.abs(delta);
  if(sweeps.has(key))return sweeps.get(key);
  const tiles=new Map();
  for(let i=0;i<=Math.abs(delta);i++)for(const p of pianoFootprint(shape,start+i))tiles.set(p.join(','),p);
  const swept=[...tiles.values()];sweeps.set(key,swept);return swept;
}
