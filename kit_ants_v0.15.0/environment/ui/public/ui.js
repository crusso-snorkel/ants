// Write a program, run it on a practice task and download it as a submission.
import {MAX_SOURCE_BYTES, score, sourceBytes} from './scoring.js';
import {practiceRuns} from './practice-runs.js';
import {defaultLimits,practiceRequest,progressText,runBudgetMs} from './practice-client.js';
import {boardPreview, displayReason, el, expectedOutput, grid, gridUnit, player} from './player.js';
const $=s=>document.querySelector(s);
const app=$('#app');
const pageBack=$('#page-back');
const escape=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const fmt=new Intl.NumberFormat('en-US').format;
const paths={
  copy:'<rect x="8" y="8" width="12" height="13" rx="2"/><path d="M15 8V5a2 2 0 0 0-2-2H5a2 2 0 0 0-2 2v9a2 2 0 0 0 2 2h3"/>',
  check:'<path d="m4 12 5 5L20 6"/>',
  download:'<path d="M12 3v12m-5-5 5 5 5-5M4 16v4h16v-4"/>',
  info:'<circle cx="12" cy="12" r="9"/><path d="M12 11v6"/><circle cx="12" cy="7.5" r="1" fill="currentColor" stroke="none"/>',
  close:'<path d="m6 6 12 12M18 6 6 18"/>',book:'<path d="M12 6c-3-2-6-2-9-1v14c3-1 6-1 9 1 3-2 6-2 9-1V5c-3-1-6-1-9 1Zm0 0v14"/>',next:'<path d="m8 4 8 8-8 8"/>',play:'<path d="m6 3 14 9-14 9z"/>'};
const icon=n=>'<svg class="icon" aria-hidden="true" viewBox="0 0 24 24">'+paths[n]+'</svg>';
const dismiss=autofocus=>'<form method="dialog"><button class="dismiss" aria-label="Close" title="Close"'+(autofocus?' autofocus':'')+'>'+icon('close')+'</button></form>';
const ext='.cpp', draftKey='ants-program-cpp', defaultSource='';
const stopOnFailureKey='ants-stop-on-failure';
const removeIdleFramesKey='ants-remove-idle-frames';
const selectedTaskKey='ants-selected-practice-task';
let epoch=0, catalogPromise, dispose=()=>{};
function taskPreview(task,limit){
  return boardPreview(task.preview.board,task.preview.frame,limit);
}
const api=(...args)=>practiceRequest('',...args);
const elapsedText=ms=>(ms/1000).toFixed(3)+' s';
// The catalog numbers and names the practice tasks. A task's board comes when something draws it.
function catalog(){return catalogPromise??=api('tasks').then(list=>list.tasks).catch(e=>{catalogPromise=null;throw e;});}
const boards=new Map();
function board(number){
  if(!boards.has(number))boards.set(number,api('tasks/'+number+'?preview=1').catch(e=>{boards.delete(number);throw e;}));
  return boards.get(number);
}
// Puts a task's thumbnail first in `holder` once its board arrives, unless the holder has been
// given another task by then.
const wanted=new WeakMap();
function thumbnail(holder,number,limit){
  const request={};wanted.set(holder,request);
  board(number).then(task=>{
    if(wanted.get(holder)!==request)return;
    const preview=task.map||task.extraTests?taskPreview(task,limit):grid(task.input,limit);
    preview.style.removeProperty('width');
    preview.setAttribute('aria-hidden','true');
    holder.prepend(preview);
  },()=>{});
}
// Load board previews as their cards approach the visible part of the list.
function thumbnailObserver(){
  const observer=new IntersectionObserver(entries=>{
    for(const {target,isIntersecting,boundingClientRect} of entries){
      if(!isIntersecting || !target.isConnected || !boundingClientRect.width)continue;
      const pixels=Math.ceil(boundingClientRect.width*window.devicePixelRatio);
      thumbnail(target,Number(target.dataset.thumbnail),pixels);
      observer.unobserve(target);
    }
  },{rootMargin:'200px'});
  return observer;
}
let toastTimer;
function notice(msg){$('#notice').textContent=msg;clearTimeout(toastTimer);toastTimer=setTimeout(()=>$('#notice').textContent='',6000);}
function bind(id,fn){
  $(id).onclick=async event=>{
    const button=event.currentTarget;button.disabled=true;
    try{await fn(event);}catch(e){notice(e.message);}finally{button.disabled=false;}
  };
}
function bindImport(ext,onImport){
  const button=$('#import-source'),input=$('#source-file');
  button.onclick=()=>input.click();
  input.onchange=async()=>{
    const file=input.files[0];
    if(!file)return;
    input.value='';
    button.disabled=true;
    try{
      if(!file.name.toLowerCase().endsWith(ext))throw Error('Choose a '+ext+' file.');
      if(file.size>10*MAX_SOURCE_BYTES)throw Error('That file is over 1 MB. A program can have at most '+fmt(MAX_SOURCE_BYTES)+' bytes.');
      const buffer=await file.arrayBuffer();
      let source;
      try{source=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(buffer);}
      catch{throw Error('Choose a source file saved as UTF-8.');}
      if(input.isConnected)onImport(source);
    }catch(error){if(input.isConnected)notice(error.message);}
    finally{button.disabled=false;}
  };
}
function download(name,text,type){
  const url=URL.createObjectURL(new Blob([text],{type:type+';charset=utf-8'}));
  const link=document.createElement('a');
  link.href=url;link.download=name;
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(()=>URL.revokeObjectURL(url),30000);
}
function section(title,body){return '<article class="panel task-panel"><h3>'+title+'</h3>'+body+'</article>';}
const practiceTaskLabel=number=>'Practice Task '+number;
function rememberTask(task){
  try{localStorage.setItem(selectedTaskKey,task.id);}
  catch{notice('This browser couldn’t save your selected task.');}
}

function taskCard(number,previews){
  const thumb=el('span',{className:'thumb'});
  thumb.dataset.thumbnail=number;
  const card=el('button',{type:'button',className:'task'},thumb,el('b',{},practiceTaskLabel(number)));
  previews.observe(thumb);
  return card;
}

function taskBrowser(container,library,selected,onSelect){
  let kind=selected.kind;
  container.innerHTML='<div class="tabs" id="editions" role="group" aria-label="Kind of task"></div>'+
    '<div class="gallery" id="tiles"></div>';
  const tabs=container.querySelector('#editions');
  const tiles=container.querySelector('.gallery');
  const previews=thumbnailObserver();
  const kinds=[...new Set(library.map(t=>t.kind))];
  tabs.innerHTML=kinds.map(kind=>'<button data-kind="'+kind+'">'+kind+'</button>').join('');
  function draw(){
    previews.disconnect();
    const matches=library.filter(t=>t.kind===kind);
    for(const button of tabs.children)button.setAttribute('aria-pressed',String(button.dataset.kind===kind));
    tiles.replaceChildren(...matches.map(t=>{
      const card=taskCard(t.task,previews);
      card.onclick=()=>onSelect(t);
      if(t.task===selected.task)card.setAttribute('aria-current','true');
      return card;
    }));
    if(!matches.length)tiles.textContent='No matching tasks.';
    tiles.scrollTop=0;
  }
  tabs.onclick=e=>{
    const tab=e.target.closest('button');if(!tab)return;
    kind=tab.dataset.kind;
    draw();
  };
  draw();
  return ()=>previews.disconnect();
}
function arenaDetail(t){
  const {board,frame}=t.preview;
  app.innerHTML='<section class="arena-detail" aria-labelledby="arena-title"><div class="arena-detail-heading"><h1 id="arena-title"></h1>'+
    '</div><div class="arena-stage"></div></section>';
  app.querySelector('h1').textContent=practiceTaskLabel(t.task)+' · '+t.kind;
  const stage=app.querySelector('.arena-stage');
  const observer=new ResizeObserver(([entry])=>{
    const {width,height}=entry.contentRect;
    if(width>0 && height>0)stage.replaceChildren(boardPreview(board,frame,width,height,window.devicePixelRatio||1));
  });
  observer.observe(stage);
  dispose=()=>observer.disconnect();
}
async function detail(number,version){
  if(!/^\d+$/.test(number))throw Error('Task not found');
  const t=await board(Number(number));if(version!==epoch)return;
  rememberTask(t);
  if(t.map){arenaDetail(t);return;}
  const pair=(a,b)=>'<div class="pair"><figure data-grid="'+a+'"><figcaption>Input</figcaption></figure>'+icon('next')+
    (b===undefined?'':'<figure data-grid="'+b+'"><figcaption>Output</figcaption></figure>')+'</div>';
  const grids=[], tests=[t,...(t.extraTests??[])];
  const examples=t.train.map(([input,output],i)=>{
    const n=grids.push(input,output);
    return section('Example '+(i+1),pair(n-2,n-1));
  }).join('');
  const questions=tests.map((test,i)=>{
    const index=grids.push(test.input)-1;
    return section(tests.length===1?'Test':'Test '+(i+1),pair(index));
  }).join('');
  app.innerHTML='<div class="page-head"><h1>'+practiceTaskLabel(t.task)+'</h1><p>'+t.kind+'</p></div>'+
    '<div class="task-detail">'+examples+'<div class="task-tests">'+questions+'</div></div>';
  const limit=130;
  for(const figure of app.querySelectorAll('[data-grid]'))figure.prepend(grid(grids[figure.dataset.grid],limit));
  const panels=app.querySelectorAll('.task-tests .pair');
  tests.forEach((test,i)=>{
    const answer=expectedOutput(test.solution,limit);
    const button=answer.querySelector('button'),unit=gridUnit(test.width,test.height,limit);
    button.style.width=Math.max(44,test.width*unit)+'px';
    button.style.height=Math.max(44,test.height*unit)+'px';
    answer.append(answer.querySelector('figcaption'));
    panels[i].append(answer);
  });
}
function bindExample(snippet){
  const code=snippet.querySelector('code');
  const label=icon('copy')+'Copy code';
  const button=el('button',{type:'button',className:'copy-example',innerHTML:label});
  button.setAttribute('aria-live','polite');
  snippet.querySelector('.snippet-bar').append(button);
  let timer;
  button.onclick=async()=>{
    try{
      await navigator.clipboard.writeText(code.textContent);
      button.innerHTML=icon('check')+'Copied';
    }catch{
      window.getSelection().selectAllChildren(code);
      button.textContent='Press Ctrl+C or ⌘C';
    }
    clearTimeout(timer);
    timer=setTimeout(()=>{button.innerHTML=label;},2000);
  };
}
function bindApi(opener){
  const dialog=$('#api-template').content.firstElementChild.cloneNode(true);
  app.append(dialog);
  dialog.querySelectorAll('.api-snippet').forEach(bindExample);
  const tabs=[...dialog.querySelectorAll('[role="tab"]')];
  function select(tab){
    for(const item of tabs){
      const selected=item===tab;
      item.setAttribute('aria-selected',String(selected));
      item.tabIndex=selected?0:-1;
      dialog.querySelector('#'+item.getAttribute('aria-controls')).hidden=!selected;
    }
    tab.focus({preventScroll:true});
  }
  tabs.forEach((tab,index)=>{
    tab.onclick=()=>select(tab);
    tab.onkeydown=event=>{
      let next;
      switch(event.key){
        case 'ArrowRight': next=(index+1)%tabs.length; break;
        case 'ArrowLeft': next=(index+tabs.length-1)%tabs.length; break;
        case 'Home': next=0; break;
        case 'End': next=tabs.length-1; break;
        default: return;
      }
      event.preventDefault();
      select(tabs[next]);
    };
  });
  opener.onclick=()=>{
    dialog.showModal();
    dialog.querySelector('[aria-selected="true"]').focus({preventScroll:true});
  };
  dialog.onclose=()=>opener.focus({preventScroll:true});
}
// Adds Export video to a player's controls. Returns a function that stops an export under way.
function videoExport(view,data,task){
  const save=el('button',{type:'button',textContent:'Export video'});
  const status=el('span',{className:'export-status sub',role:'status'});
  let worker=null;
  function end(message=''){
    worker?.terminate();worker=null;save.textContent='Export video';status.textContent=message;
  }
  save.onclick=()=>{
    if(worker){end();return;}
    const {speed,frameCount}=view.state();
    try{
      worker=new Worker('/replay-video.js');
      save.textContent='Cancel export';status.textContent='0%';
      worker.onerror=()=>end('Video export failed. Try again.');
      worker.onmessage=({data:result})=>{
        if(result.error){end(result.error);return;}
        if(!result.video){status.textContent=result.progress+'%';return;}
        const url=URL.createObjectURL(result.video),link=document.createElement('a');
        link.download='ants-task-'+task+'-'+speed+'x.mp4';link.href=url;
        document.body.append(link);link.click();link.remove();
        setTimeout(()=>URL.revokeObjectURL(url),60000);end();
      };
      worker.postMessage({board:data.board,frames:data.frames.slice(0,frameCount),speed});
    }catch{end('Video export failed. Try again.');}
  };
  view.extra.append(save,status);
  return end;
}
// Mounts a replay in `target`, or says why there is none. Returns its cleanup.
function mountReplay(target,data,task){
  if(!data.frames){target.append(el('p',{className:'replay-loading',textContent:'Replay unavailable · '+displayReason(data.reason)}));return ()=>{};}
  const view=player(data,{
    trimIdleEnding:localStorage.getItem(removeIdleFramesKey)!=='false',
    onTrimChange(enabled){
      try{localStorage.setItem(removeIdleFramesKey,String(enabled));}
      catch{notice('This browser couldn’t save your replay preference.');}
    }
  });
  const stopExport=videoExport(view,data,task);
  target.append(view.node);view.start();
  return ()=>{stopExport();view.dispose();};
}
function openTaskReplay(runs,task,opener,fromSuite=false){
  const stop=new AbortController();
  const dialog=document.createElement('dialog');
  dialog.className='expanded-replay';dialog.setAttribute('aria-labelledby','expanded-replay-title');
  dialog.innerHTML='<div class="expanded-heading"><h2 id="expanded-replay-title"></h2><button class="close-replay dismiss" autofocus aria-label="Close replay" title="Close">'+icon('close')+'</button></div>'+
    '<div class="row replay-loading"><p role="status">Loading replay…</p><button type="button">Stop run</button></div>';
  dialog.querySelector('h2').textContent='Replay · '+practiceTaskLabel(task);
  const loading=dialog.querySelector('.replay-loading'), message=loading.querySelector('p');
  let unmount=()=>{};
  function close(){
    if(!dialog.isConnected)return;
    stop.abort();unmount();dialog.close();dialog.remove();dialog.replaceChildren();unmount=()=>{};
    if(opener.isConnected)opener.focus({preventScroll:true});
  }
  dialog.querySelector('.close-replay').onclick=close;
  loading.querySelector('button').onclick=close;
  dialog.oncancel=event=>{event.preventDefault();close();};
  document.body.append(dialog);dialog.showModal();
  const signal=AbortSignal.any([stop.signal,AbortSignal.timeout(runBudgetMs)]);
  runs.simulate(task,true,signal,p=>{message.textContent=progressText(p);},fromSuite).then(data=>{
    if(!dialog.open)return;
    unmount=mountReplay(dialog,data,task);
    const sampled=data.frames && data.frames.length<data.ticks+1;
    dialog.querySelector('h2').append(el('span',{className:'sub'},
      ' · '+displayReason(data.reason)+' · '+elapsedText(data.elapsedMs)+(data.cached?' · cached':'')+(sampled?' · sampled':'')));
    loading.remove();
  }).catch(error=>{
    if(dialog.open)message.textContent=error.message;
    loading.querySelector('button').hidden=true;
  });
  return close;
}
function openPracticeSuite(title,tasks,runs,stopOnFailure,opener){
  const dialog=$('#suite-results-template').content.firstElementChild.cloneNode(true);
  const status=dialog.querySelector('[role="status"]'), stopButton=dialog.querySelector('.stop-suite');
  const progress=dialog.querySelector('progress'), estimate=dialog.querySelector('.suite-estimate');
  const cards=dialog.querySelector('.suite-gallery'), filters=dialog.querySelector('.suite-filters');
  const empty=dialog.querySelector('.suite-empty'), previews=thumbnailObserver();
  const scoreField=dialog.querySelector('[data-score]'), passedField=dialog.querySelector('[data-passed]');
  const failedField=dialog.querySelector('[data-failed]');
  const stop=new AbortController();
  const signal=AbortSignal.any([stop.signal,AbortSignal.timeout(runBudgetMs)]);
  const showKind=tasks.some(entry=>entry.kind!==tasks[0].kind);
  let passed=0,failed=0,prefix=0;
  let filter='all';
  let closeReplay=()=>{};
  progress.max=tasks.length;
  dialog.querySelector('h2').textContent=title;
  function updateEmpty(){
    empty.hidden=!(filter==='passed' && !passed || filter==='failed' && !failed);
  }
  filters.onclick=event=>{
    const button=event.target.closest('button');
    if(!button || button.dataset.filter===filter)return;
    filter=button.dataset.filter;
    for(const tab of filters.children)tab.setAttribute('aria-pressed',String(tab===button));
    for(const card of cards.children)card.hidden=filter!=='all' && card.dataset.outcome!==filter;
    cards.scrollTop=0;
    empty.textContent='No '+filter+' tasks.';
    updateEmpty();
  };
  function finish(message){
    status.textContent=message+' · '+fmt(passed+failed)+' of '+fmt(tasks.length)+' run';
    estimate.textContent='';
    if(document.activeElement===stopButton)dialog.querySelector('.dismiss').focus();
    stopButton.hidden=true;
    dialog.querySelector('.suite-progress').hidden=passed+failed===tasks.length;
  }
  stopButton.onclick=()=>{
    stop.abort();
    finish('Stopped');
  };
  dialog.onclose=()=>{
    stop.abort();
    previews.disconnect();
    closeReplay();
    dialog.remove();
    if(opener.isConnected)opener.focus({preventScroll:true});
  };
  document.body.append(dialog);
  dialog.showModal();
  async function run(){
    try{
      const report=p=>{estimate.textContent=progressText(p);};
      const bytes=await runs.check(signal,report);
      if(!dialog.open || stop.signal.aborted)return;
      scoreField.textContent='0';
      let elapsed=0,newTasks=0;
      estimate.textContent='Estimating…';
      for(const {task,kind} of tasks){
        status.textContent='Running '+practiceTaskLabel(task)+' · '+fmt(passed+failed)+' of '+fmt(tasks.length)+' run';
        const cached=runs.hasResult(task), started=performance.now();
        const result=await runs.simulate(task,false,signal,report);
        if(!dialog.open || stop.signal.aborted)return;
        if(!cached){elapsed+=performance.now()-started;newTasks++;}
        if(result.passed){
          passed++;
          if(!failed)prefix++;
        }else failed++;
        scoreField.textContent=fmt(score(prefix,bytes));
        passedField.textContent=fmt(passed);
        failedField.textContent=fmt(failed);
        const card=taskCard(task,previews);
        const outcome=result.passed?'Passed':'Failed', turns=fmt(result.ticks)+(result.ticks===1?' turn':' turns');
        card.dataset.outcome=outcome.toLowerCase();
        card.ariaHasPopup='dialog';
        card.ariaLabel='Watch replay for '+practiceTaskLabel(task);
        card.ariaDescription=outcome+' · '+turns+(showKind?' · '+kind:'');
        card.append(el('span',{className:'suite-card-meta'},el('strong',{},outcome),el('span',{},turns)));
        card.append(el('span',{className:'suite-card-detail'},elapsedText(result.elapsedMs)+(cached?' · cached':'')));
        if(result.reason.includes('timed out'))card.append(el('span',{className:'suite-card-detail'},'Timed out'));
        if(showKind)card.append(el('span',{className:'suite-card-detail'},kind));
        card.hidden=filter!=='all' && card.dataset.outcome!==filter;
        card.onclick=()=>{
          closeReplay();
          closeReplay=openTaskReplay(runs,task,card,true);
        };
        cards.append(card);
        updateEmpty();
        progress.value=passed+failed;
        if(stopOnFailure && !result.passed){finish('Stopped at first failure');return;}
        if(newTasks){
          const seconds=Math.ceil(elapsed/1000*(tasks.length-progress.value)/newTasks);
          estimate.textContent=seconds<60?'≈ '+seconds+' sec left':'≈ '+fmt(Math.ceil(seconds/60))+' min left';
        }
      }
      finish('Complete');
    }catch(error){
      if(dialog.open && !stop.signal.aborted)finish(displayReason(error.message));
    }
  }
  run();
  return ()=>{stop.abort();dialog.close();};
}
function bindSimulatorPicker(button,tasks,onChange){
  const dialog=$('#sim-task-dialog');
  // The button's value is the chosen task's number.
  function choose(task){
    if(button.value!==String(task.task)){
      button.value=task.task;
      const label=task.kind+' · '+practiceTaskLabel(task.task);
      button.querySelector('.sim-current').textContent=label;
      button.setAttribute('aria-label','Choose a practice task, '+label);
      onChange(task);
    }
    if(dialog.open)dialog.close();
  }
  const savedId=localStorage.getItem(selectedTaskKey);
  choose(tasks.find(task=>task.id===savedId)??tasks[0]);
  let disposeBrowser=()=>{};
  button.onclick=()=>{
    const chosen=tasks[Number(button.value)-1];
    disposeBrowser();
    disposeBrowser=taskBrowser(dialog.querySelector('.task-browser'),tasks,chosen,task=>{rememberTask(task);choose(task);});
    dialog.showModal();
    dialog.querySelector('[aria-current="true"]')?.focus();
  };
  dialog.onclose=()=>{if(dialog.open)return;disposeBrowser();if(button.isConnected)button.focus({preventScroll:true});};
  return ()=>disposeBrowser();
}
async function workspace(version){
  const [tasks,{createEditor}]=await Promise.all([catalog(),import('./editor.js')]);
  if(version!==epoch)return;
  let source=localStorage.getItem(draftKey)??defaultSource,alive=true,saveTimer;
  let runs;
  function currentRuns(){
    const form=$('#practice-limits');
    if(!form.reportValidity())return;
    const maxTurns=form.elements.maxTurns.valueAsNumber, timeout=form.elements.timeout.valueAsNumber;
    if(runs?.limits.maxTurns!==maxTurns || runs.limits.timeout!==timeout)
      runs=practiceRuns(source,tasks,api,notice,{maxTurns,timeout});
    return runs;
  }
  function setSource(text){
    if(text===source)return;
    runs?.discard();runs=null;
    source=text;
  }
  $('#program-actions').insertAdjacentHTML('afterbegin','<button id="open-api" class="ghost" aria-label="C++17 API" title="C++17 API" aria-haspopup="dialog" aria-controls="api-dialog">'+icon('book')+'<span>API</span></button>');
  app.innerHTML='<div class="program-workspace"><section class="program-source" aria-label="Program editor">'+
  '<div class="panel editor"><div class="editor-top"><div class="toolbar"><b>program'+ext+'</b></div><span class="sub" id="bytes"></span></div><div id="source" class="source-editor"></div>'+
  '<div class="editor-bottom"><div class="toolbar"><button type="button" class="ghost" id="import-source">Import '+ext+'</button><input type="file" id="source-file" accept="'+ext+'" hidden>'+
  '<button class="ghost" id="download-source">Download '+ext+'</button></div></div></div></section>'+
  '<section class="program-results" aria-label="Simulator">'+
  '<div class="panel simulator-panel"><div class="sim-header"><h3>Simulator</h3><div class="toolbar">'+
    '<button id="simtask" aria-label="Choose a practice task" aria-haspopup="dialog" aria-controls="sim-task-dialog"><span class="sim-current"></span>'+icon('next')+'</button>'+
    '<button class="solid" id="simulate" aria-haspopup="dialog">'+icon('play')+'Run task</button></div></div>'+
    '<div id="preview" class="sim-preview"></div>'+
    '<form id="practice-limits" aria-label="Practice limits per task">'+
      '<label>Max turns <input class="field" type="number" name="maxTurns" min="1" max="'+Number.MAX_SAFE_INTEGER+'" required value="'+defaultLimits.maxTurns+'"></label>'+
      '<label>Timeout (s) <input class="field" type="number" name="timeout" min="0.001" step="0.001" max="'+defaultLimits.timeout+'" required value="'+defaultLimits.timeout+'"></label>'+
      '<button type="reset" class="ghost">Reset limits</button></form></div>'+
  '<div class="practice-panels"><section class="panel suite-controls" aria-labelledby="suites-heading"><div class="suite-options"><h3 id="suites-heading">Practice suites</h3>'+
    '<label class="setting-toggle">Stop on first failure<input id="stop-on-failure" type="checkbox" role="switch" checked></label></div>'+
    '<div class="suite-actions"><button id="run-category" aria-haspopup="dialog">'+icon('play')+'<span></span></button>'+
    '<button id="run-tasks" aria-haspopup="dialog">'+icon('play')+'Run all '+fmt(tasks.length)+' practice tasks</button></div></section>'+
  '<section class="panel save-submission" aria-labelledby="save-submission-heading">'+
    '<div class="submission-heading"><h3 id="save-submission-heading">Save submission</h3>'+
    '<button type="button" class="ghost" id="submission-info" aria-label="About saved submissions" aria-haspopup="dialog" aria-controls="submission-info-dialog">'+icon('info')+'</button></div>'+
    '<button type="button" class="solid" id="download-submission">'+icon('download')+'Download submission</button></section></div>'+
  '<dialog id="submission-info-dialog" aria-labelledby="submission-info-title" aria-describedby="submission-info-text" closedby="any">'+
    '<div class="row"><h2 id="submission-info-title">Hidden tasks</h2>'+dismiss(true)+'</div>'+
    '<p id="submission-info-text">Verification runs hidden tasks in order and stops at the first failure.</p></dialog>'+
  '<dialog id="sim-task-dialog" aria-labelledby="sim-picker-title" closedby="any"><div class="row sim-dialog-heading">'+
    '<h2 id="sim-picker-title">Choose a practice task</h2>'+dismiss()+'</div><div class="task-browser"></div></dialog>'+
  '</section></div>';
  bindApi($('#open-api'));
  const sim=$('#simtask');
  const preview=$('#preview');
  const categoryButton=$('#run-category');
  const stopOnFailure=$('#stop-on-failure');
  stopOnFailure.checked=localStorage.getItem(stopOnFailureKey)!=='false';
  stopOnFailure.onchange=()=>{
    try{localStorage.setItem(stopOnFailureKey,String(stopOnFailure.checked));}
    catch{notice('This browser couldn’t save your suite preference.');}
  };
  let closeSuite=()=>{};
  function startSuite(title,entries,button){
    const session=currentRuns();
    if(session)closeSuite=openPracticeSuite(title,entries,session,stopOnFailure.checked,button);
  }
  $('#run-tasks').onclick=event=>startSuite('All practice tasks',tasks,event.currentTarget);
  const disposePicker=bindSimulatorPicker(sim,tasks,async ({task,kind})=>{
    const categoryTasks=tasks.filter(entry=>entry.kind===kind);
    categoryButton.querySelector('span').textContent='Run '+kind+' · '+fmt(categoryTasks.length)+' tasks';
    categoryButton.onclick=()=>startSuite(kind,categoryTasks,categoryButton);
    preview.textContent='Loading board…';
    try{
      const t=await board(task);
      if(!alive || Number(sim.value)!==task)return;
      const canvas=taskPreview(t,640);
      canvas.style.removeProperty('width');
      preview.replaceChildren(el('div',{className:'preview-board'},canvas));
    }catch(error){
      if(alive && Number(sim.value)===task)preview.textContent=error.message;
    }
  });
  function updateBytes(){
    const bytes=sourceBytes(source);
    $('#bytes').textContent=fmt(bytes)+' / '+fmt(MAX_SOURCE_BYTES)+' bytes'+(bytes>MAX_SOURCE_BYTES?' · over the cap':'');
  }
  // The draft lives in this browser: the engine keeps nothing, and the UI can't reach your files.
  function keep(){try{localStorage.setItem(draftKey,source);}catch{notice('This browser couldn’t save the draft. Download it to keep it.');}}
  function flushDraft(){
    if(!saveTimer)return;
    clearTimeout(saveTimer);saveTimer=undefined;keep();
  }
  window.addEventListener('pagehide',flushDraft);
  const codeEditor=createEditor($('#source'),source,text=>{
    setSource(text);
    clearTimeout(saveTimer);saveTimer=setTimeout(flushDraft,400);
    updateBytes();
  });
  bind('#download-source',()=>download('program'+ext,source,'text/plain'));
  bind('#submission-info',()=>$('#submission-info-dialog').showModal());
  bind('#download-submission',()=>download('submission.json',JSON.stringify({language:'cpp',program:source}),'application/json'));
  bindImport(ext,imported=>{
    if(source===imported){codeEditor.focus();return;}
    if(source!==defaultSource && !confirm('Replace the current editor contents with the imported file?'))return;
    codeEditor.dispatch({
      changes:{from:0,to:codeEditor.state.doc.length,insert:imported},
      selection:{anchor:0},scrollIntoView:true
    });
    // Keep the original file's bytes (including its line endings) until edited.
    setSource(imported);
    keep();updateBytes();
    codeEditor.focus();
  });
  let closeReplay=()=>{};
  $('#simulate').onclick=event=>{
    closeReplay();
    const session=currentRuns();
    if(session)closeReplay=openTaskReplay(session,Number(sim.value),event.currentTarget);
  };
  dispose=()=>{
    alive=false;window.removeEventListener('pagehide',flushDraft);flushDraft();
    disposePicker();closeReplay();closeSuite();
    codeEditor.destroy();
  };
  updateBytes();
}
async function route(){
  // Old task-list bookmarks open the simulator. Numbered previews still work.
  if(/^#\/?tasks\/?$/.test(location.hash))history.replaceState(history.state,'','#/');
  dispose();dispose=()=>{};
  $('#open-api')?.remove();
  const v=++epoch,[page,id]=location.hash.replace(/^#\/?/,'').split('/');
  window.scrollTo(0,0);app.innerHTML='<p role="status">Loading…</p>';
  pageBack.hidden=page!=='tasks';
  document.title=page==='tasks' && /^\d+$/.test(id)?practiceTaskLabel(id)+' · Ants':'Ants';
  try{
    if(!page)await workspace(v);
    else if(page==='tasks')await detail(id,v);
    else throw Error('Page not found');
  }catch(e){if(v===epoch)app.innerHTML='<p role="alert">'+escape(e.message)+'</p><a href="#/" class="button">Home</a>';}
}
pageBack.onclick=()=>{location.hash='/';};
$('#open-help').onclick=()=>$('#help-dialog').showModal();
window.addEventListener('hashchange',route);
route();
