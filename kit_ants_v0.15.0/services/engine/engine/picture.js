// Plain final tile layers, without goal evaluation or instructional captions.
export function picture({board,frames}){
  const last=frames.at(-1);
  const tiles=board.rows.map(row=>[...row]);
  for(const [x,y] of board.targets??[])tiles[y][x]='.';
  const start=Math.max(0,frames.findLastIndex(frame=>frame.clearPaint));
  for(let i=start;i<frames.length;i++){
    for(const [x,y,color] of frames[i].paint)tiles[y][x]=String(color);
  }
  if(board.blocks){
    last.blocks.forEach(([x,y,index=0],i)=>{
      const {object,masks}=board.blocks[i];
      const symbol={BlockA:'$',BlockB:'&',BlockC:'%'}[object];
      for(const [u,v] of masks[index])tiles[y+v][x+u]=symbol;
    });
    for(const [x,y] of last.players)tiles[y][x]='@';
  }
  return tiles.map(row=>row.join(''));
}
