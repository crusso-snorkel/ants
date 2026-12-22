// Shared canvas player for previews, playback and video export.
export const palette=['#000000','#0074d9','#ff4136','#2ecc40','#ffdc00','#aaaaaa','#f012be','#ff851b','#7fdbff','#870c25'];
const blockColors={BlockA:'#ff851b',BlockB:'#1e93ff',BlockC:'#a356d6'};
export const ticksPerSecond=1000/55;

export function el(tag,props,...children) {
  const node=Object.assign(document.createElement(tag),props);
  node.append(...children);
  return node;
}

export const gridUnit=(width,height,limit)=>Math.max(1,Math.floor(limit/Math.max(width,height)));

export function grid(rows,limit=116,colors=palette) {
  const w=rows[0].length, h=rows.length, unit=gridUnit(w,h,limit);
  const canvas=el('canvas',{className:'grid',width:w*unit,height:h*unit,role:'img',ariaLabel:w+' by '+h+' grid'});
  const c=canvas.getContext('2d');
  rows.forEach((row,y)=>[...row].forEach((v,x)=>{
    c.fillStyle=v===' '?'#fff':colors[parseInt(v,16)];c.fillRect(x*unit,y*unit,unit,unit);
    if(unit>=6){c.strokeStyle=v===' '?'#d8ded6':'#ffffff24';c.lineWidth=1;c.strokeRect(x*unit+.5,y*unit+.5,unit,unit);}
  }));
  return canvas;
}

// The whole board at turn zero, fitted into width × height CSS pixels.
export function boardPreview(board,frame,width,height=width,dpr=1) {
  const unit=Math.max(1,Math.floor(dpr*Math.min(width/board.width,height/board.height)));
  const canvas=el('canvas',{className:'grid',width:unit*board.width,height:unit*board.height,role:'img',
    ariaLabel:'Starting board with '+frame.players.length+' players'});
  canvas.style.width=Math.min(width,height*board.width/board.height)+'px';
  boardRenderer(board,[frame])(canvas.getContext('2d'),0,unit,dpr);
  return canvas;
}

// The expected output behind a button, so nobody sees the answer by accident.
export function expectedOutput(solution,limit=112,colors=palette) {
  const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
  const path=document.createElementNS(svg.namespaceURI,'path');
  svg.setAttribute('viewBox','0 0 24 24');
  path.setAttribute('d','M3 3l18 18M10.6 10.6a2 2 0 0 0 2.8 2.8M6.4 6.4A17 17 0 0 0 2 12s3.6 7 10 7c2 0 3.8-.6 5.3-1.6M10 5.2c.7-.1 1.3-.2 2-.2 6.4 0 10 7 10 7a19 19 0 0 1-2.7 3.6');
  svg.append(path);
  const button=el('button',{type:'button',className:'expected-output'},svg,grid(solution,limit,colors));
  function show(visible) {
    button.ariaExpanded=String(visible);
    button.title=button.ariaLabel=visible?'Hide expected output':'Reveal expected output';
  }
  button.onclick=()=>show(button.ariaExpanded==='false');
  show(false);
  return el('figure',{},el('figcaption',{textContent:'Expected output'}),button);
}

function reference({reference,solution,extraTests=[],board}) {
  const tests=[{input:reference.testInput,solution},...extraTests];
  const aside=(...children)=>el('aside',{className:'replay-reference',ariaLabel:'Task reference'},...children);
  const figure=(rows,label)=>el('figure',{},el('figcaption',{textContent:label}),grid(rows,112,board.colors));
  const arrow=()=>el('span',{textContent:'→',ariaHidden:'true'});
  return aside(
    ...tests.map(({input,solution},i)=>el('div',{className:'reference-test reference-pair'},
      figure(input,tests.length===1?'Test input':'Test '+(i+1)),arrow(),expectedOutput(solution,112,board.colors))),
    el('div',{className:'reference-pairs'},...reference.examples.map(([input,output],i)=>el('section',{},
      el('h4',{textContent:'Example '+(i+1)}),
      el('div',{className:'reference-pair'},figure(input,'Input'),arrow(),figure(output,'Output'))))));
}

// Keep memory diagnostics consistent across replay formats.
export function displayReason(reason) {
  return reason?.replace(/^Memory holds (\d+) bytes of JSON(?:, .*)?$/, 'Player memory exceeds the $1-byte limit.');
}

function drawPlayers(ctx,positions,size,onBlack) {
  ctx.beginPath();
  ctx.fillStyle='#eee';
  for(const [x,y] of positions){
    const left=Math.round(x*size), top=Math.round(y*size);
    const right=Math.round((x+1)*size), bottom=Math.round((y+1)*size);
    const width=Math.max(1,right-left), height=Math.max(1,bottom-top);
    if(onBlack(x,y))ctx.fillRect(left-1,top-1,width+2,height+2);
    ctx.rect(left,top,width,height);
  }
  ctx.fillStyle='#000';
  ctx.fill();
}

function drawPaint(ctx,painted,width,unit,colors) {
  painted.forEach((color,i)=>{
    ctx.fillStyle=colors[color];
    const x=i%width, y=Math.floor(i/width), left=Math.round(x*unit), top=Math.round(y*unit);
    ctx.fillRect(left,top,Math.round((x+1)*unit)-left,Math.round((y+1)*unit)-top);
  });
}

function drawGridLines(ctx,width,height,unit,dpr) {
  ctx.beginPath();
  ctx.strokeStyle='rgba(105,121,112,.24)';
  ctx.lineWidth=Math.min(unit*.15,dpr*.7);
  for(let i=0;i<=width;i++){const x=i*unit;ctx.moveTo(x,0);ctx.lineTo(x,height*unit);}
  for(let i=0;i<=height;i++){const y=i*unit;ctx.moveTo(0,y);ctx.lineTo(width*unit,y);}
  ctx.stroke();
}

function replayPaint(width,frames) {
  const colors=new Map();
  function apply(paint){
    for(const [x,y,color] of paint)colors.set(y*width+x,color);
  }
  let last=-1;
  return {
    atTick(tick) {
      if(tick<last){colors.clear();last=-1;}
      for(let i=last+1;i<=tick;i++){
        if(frames[i].clearPaint){
          colors.clear();
          apply(frames[0].paint);
        }
        apply(frames[i].paint);
      }
      last=tick;
    },
    colors
  };
}

export function boardRenderer(board,frames) {
  const {rows,width,height,blocks,colors=palette}=board;
  const black=colors.indexOf('#000000'), paint=replayPaint(width,frames);
  const spans=rows.flatMap((row,y)=>Array.from(row.matchAll(/([#0-9A-F])\1*/g),run=>
    [run.index,y,run[0].length,run[1]]));
  return (ctx,tick,unit,dpr)=>{
    function fill(x,y,w=1,h=1) {
      const left=Math.round(x*unit),top=Math.round(y*unit);
      ctx.fillRect(left,top,Math.round((x+w)*unit)-left,Math.round((y+h)*unit)-top);
    }
    ctx.fillStyle='#fff';ctx.fillRect(0,0,ctx.canvas.width,ctx.canvas.height);
    ctx.fillStyle='#4fcc30';
    for(const [x,y] of board.targets??[])fill(x,y);
    for(const [x,y,w,c] of spans){
      if(c==='#')continue;
      ctx.fillStyle=colors[parseInt(c,16)];
      fill(x,y,w);
    }
    paint.atTick(tick);
    drawPaint(ctx,paint.colors,width,unit,colors);
    drawGridLines(ctx,width,height,unit,dpr);
    ctx.fillStyle='#333333';
    for(const [x,y,w,c] of spans)if(c==='#')fill(x,y,w);
    const touching=blocks?.length>1?new Map():null;
    frames[tick].blocks?.forEach(([x,y,index=0],i)=>{
      const {object,masks}=blocks[i];
      ctx.fillStyle=blockColors[object];
      for(const [u,v] of masks[index]){
        fill(x+u,y+v);
        touching?.set((y+v)*width+x+u,i);
      }
    });
    if(touching){
      ctx.beginPath();ctx.strokeStyle='#0008';ctx.lineWidth=Math.min(unit/5,dpr);
      for(const [cell,i] of touching){
        const x=cell%width,y=Math.floor(cell/width);
        if(x+1<width && touching.has(cell+1) && touching.get(cell+1)!==i){
          ctx.moveTo((x+1)*unit,y*unit);ctx.lineTo((x+1)*unit,(y+1)*unit);
        }
        if(touching.has(cell+width) && touching.get(cell+width)!==i){
          ctx.moveTo(x*unit,(y+1)*unit);ctx.lineTo((x+1)*unit,(y+1)*unit);
        }
      }
      ctx.stroke();
    }
    drawPlayers(ctx,frames[tick].players,unit,(x,y)=>
      (paint.colors.get(y*width+x)??parseInt(rows[y]?.[x],16))===black);
  };
}

// Keep every turn through the last visible change, then one frame for the final board.
function endWithoutIdleTail(frames) {
  function samePositions(a,b) {
    return a===b || (a && b && a.length===b.length && a.every((p,i)=>
      p.length===b[i].length && p.every((v,j)=>v===b[i][j])));
  }
  const end=frames.length-1;
  let i=end;
  for(;i>0;i--){
    const current=frames[i], previous=frames[i-1];
    if(current.clearPaint || current.paint.length || !samePositions(current.players,previous.players) ||
      !samePositions(current.blocks,previous.blocks))break;
  }
  return Math.min(i+1,end);
}

// A replay with playback controls and its task reference. `data` is what the engine
// answers to a simulation with replay on, or a task of the eval's replay, whose frames are a
// sample, each with the turn it shows. Give `node` a height, call start() once it's on the page
// and dispose() when it leaves. Practice replays pass the initial idle-frame preference.
export function player(data,{trimIdleEnding,onTrimChange}={}) {
  const {board,frames}=data, {width,height}=board;
  const fullEnd=frames.length-1, trimmedEnd=trimIdleEnding===undefined?fullEnd:endWithoutIdleTail(frames);
  let last=trimIdleEnding?trimmedEnd:fullEnd;
  const render=boardRenderer(board,frames), turn=i=>frames[i].turn??i;
  const canvas=el('canvas',{role:'img',ariaLabel:'Replay board'});
  const ctx=canvas.getContext('2d');
  const stage=el('div',{className:'output-stage'},canvas);
  const play=el('button',{type:'button',className:'play',textContent:'Play',disabled:!last});
  const slider=el('input',{type:'range',className:'timeline',min:0,max:last,value:0,disabled:!last,ariaLabel:'Replay turn'});
  const tickLabel=el('span',{className:'replay-tick'});
  const formatTurn=new Intl.NumberFormat('en-US');
  // Each third of the slider covers one decade, with 20 keyboard steps per decade.
  const stepsPerDecade=20;
  const speed=el('input',{type:'range',min:0,max:3*stepsPerDecade,step:1,value:0,ariaLabel:'Replay speed',ariaValueText:'1×'});
  let multiplier=1;
  const speedLabel=el('span',{className:'speed-value',textContent:'1×'});
  const stops=el('span',{className:'speed-stops',ariaHidden:'true'},...[1,10,100,1000].map(n=>el('span',{},n+'×')));
  const extra=el('span',{className:'replay-extra'});
  const node=el('div',{className:'replay'},
    el('div',{className:data.reference?'replay-layout':'replay-layout single-board'},
      el('section',{className:'replay-arena'},stage),
      ...(data.reference?[reference(data)]:[])),
    el('div',{className:'replay-controls'},
      el('div',{className:'replay-transport'},play,
        el('label',{className:'replay-seek'},el('span',{className:'replay-field-heading'},'Turn',tickLabel),slider)),
      el('div',{className:'replay-actions'},
        el('label',{className:'replay-speed'},el('span',{className:'replay-field-heading'},'Speed',speedLabel),
          speed,stops),extra)));
  let animation=null, position=0, previousTime=0;
  if(trimIdleEnding!==undefined){
    const trim=el('input',{type:'checkbox',role:'switch',checked:trimIdleEnding,disabled:trimmedEnd===fullEnd});
    const label=el('label',{className:'setting-toggle'},'Remove idle frames',trim);
    if(trim.disabled)label.title='This replay has no idle turns to remove.';
    extra.before(label);
    trim.onchange=()=>{
      const playing=animation!==null;
      const tick=slider.valueAsNumber;
      pause();
      last=trim.checked?trimmedEnd:fullEnd;
      slider.max=last;
      slider.value=Math.min(tick,last);
      onTrimChange?.(trim.checked);
      draw();
      if(playing && slider.valueAsNumber<last)start();
    };
  }

  function draw() {
    const tick=slider.valueAsNumber;
    const cssUnit=Math.min(stage.clientWidth/width,stage.clientHeight/height);
    if(cssUnit<=0)return;
    const dpr=Math.min(devicePixelRatio||1,2), unit=cssUnit*dpr;
    const cw=Math.max(1,Math.round(width*unit)), ch=Math.max(1,Math.round(height*unit));
    if(canvas.width!==cw || canvas.height!==ch){canvas.width=cw;canvas.height=ch;}
    canvas.style.width=width*cssUnit+'px';canvas.style.height=height*cssUnit+'px';
    render(ctx,tick,unit,dpr);
    const shownTurn=formatTurn.format(turn(tick)), totalTurns=formatTurn.format(turn(last));
    tickLabel.textContent=shownTurn+' / '+totalTurns;
    slider.ariaValueText='Turn '+shownTurn+' of '+totalTurns;
  }
  function pause() {cancelAnimationFrame(animation);animation=null;play.textContent='Play';}
  function advance(now) {
    position+=(now-previousTime)*ticksPerSecond*multiplier/1000;
    previousTime=now;
    let tick=slider.valueAsNumber;
    while(tick<last && turn(tick+1)<=position)tick++;
    if(tick!==slider.valueAsNumber){slider.value=tick;draw();}
    if(tick===last)pause();else animation=requestAnimationFrame(advance);
  }
  function start() {
    if(!last || animation!==null)return;
    if(slider.valueAsNumber===last){slider.value=0;draw();}
    position=turn(slider.valueAsNumber);previousTime=performance.now();play.textContent='Pause';
    animation=requestAnimationFrame(advance);
  }
  slider.oninput=()=>{pause();draw();};
  play.onclick=()=>animation===null?start():pause();
  speed.oninput=()=>{
    multiplier=Number((10**(speed.valueAsNumber/stepsPerDecade)).toPrecision(2));
    speedLabel.textContent=speed.ariaValueText=multiplier+'×';
  };
  const onVisibility=()=>{if(document.hidden)pause();};
  document.addEventListener('visibilitychange',onVisibility);
  const observer=new ResizeObserver(draw);observer.observe(stage);
  draw();
  // `extra` is a slot at the end of the controls; state() is what's on screen, for an export.
  return {node,extra,start,state:()=>({speed:multiplier,frameCount:last+1}),
    dispose() {pause();observer.disconnect();document.removeEventListener('visibilitychange',onVisibility);}};
}
