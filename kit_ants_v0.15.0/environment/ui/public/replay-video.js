// Encodes a replay as an MP4 of the board alone. It works from the replay's ticks, so the result
// doesn't depend on the viewer's refresh rate or playhead.
self.onmessage=async({data})=>{
  let encoder;
  try{
    importScripts('/mp4-encoder.js');
    const {boardRenderer,ticksPerSecond}=await import('./player.js');
    const {board,frames,speed}=data;
    const {width,height}=board;
    // An even unit keeps both sides even, as H.264 needs.
    const unit=Math.max(2,2*Math.floor(720/(2*Math.max(width,height))));
    const canvas=new OffscreenCanvas(width*unit,height*unit);
    const ctx=canvas.getContext('2d',{alpha:false,willReadFrequently:true});
    const render=boardRenderer(board,frames),rate=ticksPerSecond*speed;
    const fps=Math.min(60,Math.ceil(rate));
    const turn=i=>frames[i].turn??i;
    const count=Math.max(Math.min(2,frames.length),Math.ceil((turn(frames.length-1)+1)*fps/rate));
    encoder=await HME.createH264MP4Encoder();
    encoder.width=canvas.width;encoder.height=canvas.height;encoder.frameRate=fps;
    encoder.speed=8;encoder.quantizationParameter=22;encoder.initialize();
    let progress=0,frame=0;
    for(let i=0;i<count;i++){
      while(frame+1<frames.length && turn(frame+1)<=i*rate/fps)frame++;
      render(ctx,i===count-1?frames.length-1:frame,unit,1);
      encoder.addFrameRgba(ctx.getImageData(0,0,canvas.width,canvas.height).data);
      const percent=Math.floor((i+1)*100/count);
      if(percent!==progress){progress=percent;self.postMessage({progress});}
    }
    encoder.finalize();
    const video=new Blob([encoder.FS.readFile(encoder.outputFilename)],{type:'video/mp4'});
    self.postMessage({video});
  }catch(error){
    self.postMessage({error:'Video export failed: '+error.message});
  }finally{encoder?.delete();}
};
