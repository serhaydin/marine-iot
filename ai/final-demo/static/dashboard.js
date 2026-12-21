'use strict';
const $=id=>document.getElementById(id), C=[{name:'Water temperature',unit:'°C',digits:2,model:'HGB · 6h + calendar'},{name:'Salinity',unit:'PSU',digits:2,model:'E1 · persistence'},{name:'pH',unit:'pH',digits:2,model:'HGB · 24h history'},{name:'Turbidity',unit:'FNU*',digits:1,model:'HGB · 24h history'}];
const fmt=(v,j)=>v==null||!Number.isFinite(v)?'—':v.toFixed(C[j].digits), esc=s=>String(s??'').replace(/[&<>"']/g,a=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[a]));
const base=Date.parse('2023-01-01T05:00:00Z'), local=i=>new Date(base+i*1800000-18000000), time=i=>local(i).toISOString().slice(0,16).replace('T',' '), short=i=>local(i).toISOString().slice(11,16), day=i=>local(i).toISOString().slice(5,10), sign=(v,j)=>v==null?'—':(v>0?'+':'')+fmt(v,j);
const outsideBand=c=>c.actual!=null&&c.band[0]!=null&&c.band[1]!=null&&(c.actual<c.band[0]||c.actual>c.band[1]);
const terminal=e=>['CLOSED','RESOLVED','INCONCLUSIVE'].includes(e.state);
const activeChange=j=>frame.events.find(e=>e.channel===j&&e.kind==='change'&&!terminal(e));
const activeBand=j=>frame.events.find(e=>e.channel===j&&e.kind==='band'&&!terminal(e));
const stateLabel=e=>({WATCH:'BAND WATCH',CONTINUING:'CONTINUING',OPEN:e.kind==='quality'?'QUALITY FLAG':'REVIEW',PERSISTENT:'PERSISTENT',RECOVERING:'RECOVERING',RESOLVED:'RESOLVED',INCONCLUSIVE:'INCONCLUSIVE',CLOSED:e.kind==='band'?'ENDED':'CLEARED'}[e.state]);
let meta,frame,idx=0,span=48,selected=null,expanded=false,playing=false,timer=null,seq=0,chosen=null,view='monitor',offline=null,eventLimit=40,eventKind='priority';
/* v1.5 presentation state. Motion bookkeeping only: nothing in the data path reads it. */
const fx={motion:'jump',signalStep:false,prevIdx:null,prevKey:'',prevExp:false,tones:[],prevTone:[],prevVal:[],seen:new Map(),prevActive:0,prevStation:null,num:new Map(),meter:new Map(),reduce:matchMedia('(prefers-reduced-motion: reduce)')};
const slideMs=()=>Math.min(460,Math.round((playing?Number($('speed').value):520)*.82));
function motionKey(){const key=[view,span,expanded,selected].join();fx.motion=fx.prevIdx==null||key!==fx.prevKey?'jump':idx===fx.prevIdx+1?'step':idx===fx.prevIdx?'same':'jump';fx.prevIdx=idx;fx.prevKey=key;
 const rail=$('rail-fill');if(rail&&meta)rail.style.transform=`scaleX(${(idx+1)/meta.total})`}
function tween(el,from,to,f,ms=420){if(fx.reduce.matches||!Number.isFinite(from)||from===to){el.textContent=f(to);return}cancelAnimationFrame(el._raf);const t0=performance.now();
 const run=now=>{if(!el.isConnected)return;const u=Math.min(1,(now-t0)/ms),e=1-Math.pow(1-u,3);el.textContent=f(from+(to-from)*e);if(u<1)el._raf=requestAnimationFrame(run)};el.textContent=f(from);el._raf=requestAnimationFrame(run)}
function settleReadings(){document.querySelectorAll('.reading-num').forEach(el=>{const j=+el.dataset.j,to=Number(el.dataset.v),ok=el.dataset.v!==''&&Number.isFinite(to);if(ok&&fx.motion==='step'&&!fx.reduce.matches&&fx.prevVal[j]!==to)el.animate([{opacity:.68},{opacity:1}],{duration:slideMs(),easing:'ease-out'});fx.prevVal[j]=ok?to:null});
 if(expanded!==fx.prevExp){document.querySelector('.chart-card.selected')?.classList.add('morph');fx.prevExp=expanded}}
async function api(path){let r=await fetch(path);if(!r.ok)throw Error('Request failed: '+r.status);return r.json()}
function error(e, retry){
 stop();
 $('error-message').textContent='Replay error: '+e.message;
 $('retry').onclick=retry;
 $('error').hidden=false;
}
function clearSignalMotion(){document.querySelectorAll('.chart-card.tone-enter,.event.fresh,.station-state.shift,.count.bump').forEach(el=>el.classList.remove('tone-enter','fresh','shift','bump'))}
function stop(){seq++;playing=false;clearTimeout(timer);$('play').textContent='▶ Start';clearSignalMotion();updateMode()}
async function seek(i,advance=false){if(!meta)return;const token=++seq;i=Math.max(0,Math.min(meta.total-1,i));try{let f=await api(`/api/frame?i=${i}&span=${span}&analytics=1&limit=${eventLimit}&kind=${eventKind}&inspect=${encodeURIComponent(chosen?.id??'')}`);if(token!==seq)return;const advanced=advance&&i===idx+1;idx=i;frame=f;if(chosen)chosen=frame.events.find(e=>e.id===chosen.id)||frame.archive.items.find(e=>e.id===chosen.id)||null;render(advanced);$('error').hidden=true;if(playing&&idx>=meta.total-1)stop()}catch(e){if(token===seq)error(e,()=>seek(i,advance))}}
function schedule(){clearTimeout(timer);if(playing)timer=setTimeout(async()=>{await seek(idx+1,true);schedule()},Number($('speed').value))}
function start(){if(!frame)return;if(playing){stop();return}playing=true;$('play').textContent='Ⅱ Pause';updateMode();schedule()}
function scene(name){if(!meta)return;stop();chosen=null;expanded=false;selected=name==='normal'?null:meta.scenes[name].channel;return seek(meta.scenes[name].i)}
function render(advanced=false){fx.signalStep=advanced;if(!advanced)clearSignalMotion();const cur=frame.current;motionKey();$('clock').textContent=time(idx);updateProgress();$('range24').setAttribute('aria-pressed',span===48);$('range7').setAttribute('aria-pressed',span===336);updateStation();if(view==='analytics'){renderAnalytics();return;} $('charts').classList.toggle('expanded',expanded);
 $('channel-switch').hidden=!expanded; $('channel-switch').innerHTML=expanded?C.map((c,j)=>`<button data-select="${j}" aria-pressed="${selected===j}">${c.name}</button>`).join(''):'';document.querySelectorAll('[data-select]').forEach(b=>b.onclick=()=>{selected=+b.dataset.select;chosen=null;render()});
 $('charts').innerHTML=C.map((c,j)=>{const v=cur.channels[j], bad=v.status!=='VALID',fallback=v.age!=null&&v.age>0&&v.safe!=null, change=activeChange(j),watch=activeBand(j),outside=!bad&&outsideBand(v),signal=change?`<span class="signal">${stateLabel(change)}</span>`:outside?`<span class="signal outside">${watch?.state==='CONTINUING'?'CONTINUING BAND':'OUTSIDE BAND'}</span>`:'',tone=bad?'quality':change?change.state.toLowerCase():outside?'band':'normal',toneEnter=fx.signalStep&&fx.prevTone[j]!==undefined&&fx.prevTone[j]!==tone&&tone!=='normal';fx.prevTone[j]=tone;fx.tones[j]=tone;return `<article class="chart-card ${selected===j?'selected':''} tone-${tone}${toneEnter?' tone-enter':''}" data-channel="${j}" tabindex="0" role="group" aria-label="${esc(c.name)} chart"><div class="chart-top"><button class="channel-title select-channel" aria-pressed="${selected===j}"><span class="channel-index" aria-hidden="true">0${j+1}</span>${c.name}</button><div class="status-stack">${signal}<span class="status ${bad?'bad':''}">${v.status}</span></div></div><div class="reading"><span class="reading-num" data-j="${j}" data-v="${v.actual??''}">${fmt(v.actual,j)}</span> <span class="unit">${c.unit}</span></div><div class="forecast-strip"><span>+30m <b>${fmt(v.p30.value,j)}</b></span><span>+3h <b>${fmt(v.p3.value,j)}</b></span><button class="expand-chart" aria-label="${expanded?'Collapse':'Expand'} ${c.name} chart">${expanded?'↙ Collapse':'↗ Expand'}</button></div><svg class="plot" id="plot${j}" role="img" aria-label="${esc(c.name)} time series"></svg><div class="card-foot"><span class="${bad?'bad-text':''}">${fallback?'Held value · '+v.age+' min old':bad?esc(v.reason.replaceAll('_',' ')):''}</span><span>${j===3?'*source Turb · EXO2 FNU':c.model}</span></div></article>`}).join('');
 document.querySelectorAll('.chart-card').forEach(el=>{const j=+el.dataset.channel;
 const select=()=>{if(selected===j&&!chosen)return;selected=j;chosen=null;render()};
 el.addEventListener('click',select);el.querySelector('.select-channel').onclick=e=>{e.stopPropagation();select()};
 el.querySelector('.expand-chart').onclick=e=>{e.stopPropagation();expanded=!(expanded&&selected===j);selected=j;chosen=null;render();document.querySelector(`.chart-card[data-channel="${j}"] .expand-chart`)?.focus()};
 el.addEventListener('keydown',e=>{if(e.target===el&&(e.key==='Enter'||e.key===' ')){e.preventDefault();select()}});
 if(!expanded||selected===j)chart(j)});settleReadings();assessment();eventList();}
function chart(j){const svg=$('plot'+j),W=expanded?720:360,H=expanded?315:153,L=43,R=12,T=12,B=26;svg.setAttribute('viewBox',`0 0 ${W} ${H}`);svg.setAttribute('preserveAspectRatio','xMidYMid meet');const first=frame.history[0].i,last=idx+6,points=frame.history.map(r=>({i:r.i,a:r.channels[j].actual,p:r.channels[j].expected,lo:r.channels[j].band[0],hi:r.channels[j].band[1],outside:r.channels[j].status==='VALID'&&outsideBand(r.channels[j])})),f=frame.future.map(r=>({i:r.target,a:null,p:r.channels[j].value,lo:r.channels[j].lo,hi:r.channels[j].hi}));let all=points.concat(f);let vals=all.flatMap(p=>[p.a,p.p,p.lo,p.hi]).filter(Number.isFinite);let min=vals.length?Math.min(...vals):0,max=vals.length?Math.max(...vals):1;const pad=(max-min||Math.max(.1,Math.abs(max)*.05))*.10;min-=pad;max+=pad;const x=i=>L+(i-first)/Math.max(1,last-first)*(W-L-R),y=v=>T+(max-v)/(max-min)*(H-T-B);const line=(ps,k)=>{let d='',pen=false;for(const p of ps){if(!Number.isFinite(p[k])){pen=false;continue}d+=(pen?'L':'M')+x(p.i).toFixed(2)+' '+y(p[k]).toFixed(2)+' ';pen=true}return d};
 function band(ps){let groups=[],a=[];for(const p of ps){if(Number.isFinite(p.lo)&&Number.isFinite(p.hi))a.push(p);else if(a.length){groups.push(a);a=[]}}if(a.length)groups.push(a);return groups.map(g=>g.length<2?'':`<path d="${line(g,'hi')} ${g.slice().reverse().map(p=>'L'+x(p.i).toFixed(2)+' '+y(p.lo).toFixed(2)).join(' ')}Z" fill="#a4baf2" opacity=".13"/><path class="band-edge" d="${line(g,'hi')}"/><path class="band-edge" d="${line(g,'lo')}"/>`).join('')}
 const area=(ps,k)=>{let out='',seg=[];const flush=()=>{if(seg.length>1)out+=`M${seg[0][0]} ${H-B}L`+seg.map(q=>q.join(' ')).join('L')+`L${seg.at(-1)[0]} ${H-B}Z`;seg=[]};for(const p of ps){if(Number.isFinite(p[k]))seg.push([x(p.i).toFixed(2),y(p[k]).toFixed(2)]);else flush()}flush();return out};
 /* motion: a step slides the series one sample to the left; a jump draws the series in */
 const uid='pl'+j,ms=slideMs(),slide=fx.motion==='step'&&ms>=160&&!fx.reduce.matches,reveal=fx.motion==='jump'&&!fx.reduce.matches,stepPx=((W-L-R)/Math.max(1,last-first)).toFixed(2);
 let s=`<defs><linearGradient id="${uid}-a" gradientUnits="userSpaceOnUse" x1="0" y1="${T}" x2="0" y2="${H-B}"><stop offset="0" stop-color="#79e3d3" stop-opacity=".2"/><stop offset="1" stop-color="#79e3d3" stop-opacity="0"/></linearGradient><clipPath id="${uid}-c"><rect x="${L}" y="${T-5}" width="${W-L-R+1}" height="${H-T-B+10}"/></clipPath></defs><rect x="${x(idx)}" y="${T}" width="${W-R-x(idx)}" height="${H-T-B}" fill="#7797dc" opacity=".045"/>`;
 for(let k=0;k<4;k++){let v=max-(max-min)*k/3,yy=y(v);s+=`<line x1="${L}" x2="${W-R}" y1="${yy}" y2="${yy}" stroke="#30454f" stroke-dasharray="2 4"/><text x="${L-5}" y="${yy+3}" text-anchor="end">${Math.abs(v)>100?v.toFixed(0):v.toFixed(j===2?2:1)}</text>`}
 const ticks=span===48?4:5;for(let k=0;k<ticks;k++){let i=Math.round(first+(idx-first)*k/(ticks-1));if(k===ticks-1)continue;s+=`<text x="${x(i)}" y="${H-7}" text-anchor="${k===0?'start':'middle'}">${span===48?short(i):day(i)}</text>`}
 s+=`<line x1="${x(idx)}" x2="${x(idx)}" y1="${T}" y2="${H-B}" stroke="#79e3d3" opacity=".75" stroke-dasharray="2 3"/><g clip-path="url(#${uid}-c)"><g class="plot-data${slide?' slide':''}${reveal?' reveal':''}" style="--dx:${stepPx}px;--dur:${ms}ms">`;
 s+=band(points)+band([points.at(-1),...f]);
 s+=`<path class="area" d="${area(points,'a')}" fill="url(#${uid}-a)"/><path d="${line(points,'p')}" fill="none" stroke="#9aafde" stroke-width="1.2" opacity=".68" stroke-dasharray="3 3"/><path class="obs" pathLength="1" d="${line(points,'a')}" fill="none" stroke="#79e3d3" stroke-width="1.9" stroke-linejoin="round" stroke-linecap="round"/><path class="fcst" d="${line([points.at(-1),...f],'p')}" fill="none" stroke="#b6c9fb" stroke-width="1.9" stroke-dasharray="5 4"/>`;
 for(const p of points){if(p.outside&&Number.isFinite(p.a))s+=`<circle class="excursion-dot" cx="${x(p.i)}" cy="${y(p.a)}" r="${expanded?2.8:2.1}" fill="#edc17d" opacity=".9"><title>Outside empirical forecast band · ${fmt(p.a,j)} ${C[j].unit}</title></circle>`}
 for(const e of frame.events){if(e.kind==='band'&&chosen?.id!==e.id)continue;if(e.channel!==j||e.start<first||e.start>idx)continue;let a=points[e.start-first]?.a;let yy=Number.isFinite(a)?y(a):T+4;let color=e.kind==='quality'?'#ff7a6b':'#edc17d';s+=`<circle cx="${x(e.start)}" cy="${yy}" r="${chosen?.id===e.id?5:3.1}" fill="${color}" stroke="#101c22" stroke-width="1.1"/>`;if(chosen?.id===e.id)s+=`<line x1="${x(e.start)}" x2="${x(e.start)}" y1="${T}" y2="${H-B}" stroke="${color}" stroke-dasharray="2 2"/>`}
 const p=points.at(-1);if(Number.isFinite(p.a)){const col=p.outside||frame.events.some(e=>e.channel===j&&e.start===idx)?'#edc17d':'#79e3d3';
  if(fx.tones[j]&&fx.tones[j]!=='normal')s+=`<circle class="now-ring" cx="${x(idx)}" cy="${y(p.a)}" r="3.2" style="animation-delay:-${Math.round(performance.now()%2600)}ms"/>`;
  s+=`<circle cx="${x(idx)}" cy="${y(p.a)}" r="3.2" fill="${col}" stroke="#122028"/>`}
 s+=`</g></g><text class="now-label" x="${x(idx)-3}" y="${T+9}" text-anchor="end">NOW</text><text x="${W-R}" y="${H-7}" text-anchor="end">+3h</text><g class="tooltip" visibility="hidden" pointer-events="none"></g>`;svg.innerHTML=s;
 svg.addEventListener('pointermove',e=>{const pt=svg.createSVGPoint();pt.x=e.clientX;pt.y=e.clientY;let loc=pt.matrixTransform(svg.getScreenCTM().inverse()),i=Math.max(first,Math.min(last,Math.round(first+(loc.x-L)/(W-L-R)*(last-first)))),p=all.find(v=>v.i===i);if(!p)return;let tx=Math.min(W-136,Math.max(0,x(i)-65)),ty=T+12;let tip=svg.querySelector('.tooltip');tip.setAttribute('visibility','visible');tip.innerHTML=`<line x1="${x(i)}" x2="${x(i)}" y1="${T}" y2="${H-B}" stroke="#dae8ed" opacity=".5"/>${i<=idx&&Number.isFinite(p.a)?`<circle cx="${x(i)}" cy="${y(p.a)}" r="3.6" fill="#79e3d3" stroke="#06151a" stroke-width="1.3"/>`:''}<rect x="${tx}" y="${ty}" width="134" height="60" rx="6"/><text x="${tx+7}" y="${ty+13}">${day(i)} ${short(i)} EST</text><text x="${tx+7}" y="${ty+27}">${i>idx?'Future forecast only':'Observed: '+fmt(p.a,j)}</text><text x="${tx+7}" y="${ty+40}">3h @ ${short(i-6)} · ${fmt(p.p,j)}</text><text x="${tx+7}" y="${ty+53}">Band: ${fmt(p.lo,j)} – ${fmt(p.hi,j)}</text>`});svg.addEventListener('pointerleave',()=>svg.querySelector('.tooltip').setAttribute('visibility','hidden'));
}
function assessment(){
 if(selected===null){
  const s=$('assess-state'),n=frame.active_counts,valid=frame.current.channels.filter(c=>c.status==='VALID').length;
  const tone=document.querySelector('.station').dataset.tone,quality=valid< C.length;
  s.textContent=quality||tone==='quality'?'QUALITY FLAG':tone==='persistent'?'PERSISTENT':tone==='review'?'REVIEW':tone==='recovering'?'RECOVERING':tone==='band'?'BAND WATCH':'MONITORING';
  s.classList.toggle('warn',quality||!!n.quality||!!n.change);s.classList.toggle('band-watch',!quality&&!n.quality&&!n.change&&!!n.band);s.classList.toggle('recovering',!quality&&tone==='recovering');
  $('assessment-title').textContent='System overview';
  $('assessment-content').innerHTML=`<div class="compare"><div><small>VALID CHANNELS</small><strong>${valid} / ${C.length}</strong></div><div><small>ACTIVE EPISODES</small><strong>${frame.active}</strong></div></div><div class="delta"><span>Change reviews</span><b>${n.change}</b></div><div class="delta"><span>Data reliability</span><b>${n.quality}</b></div><div class="delta"><span>Band watches</span><b>${n.band}</b></div><p class="explain">Select a sensor for details.</p><div class="model-note">Valid data does not imply safe water.</div>`;
  return;
 }
 const j=selected,c=frame.current.channels[j],s=$('assess-state'),change=activeChange(j),watch=activeBand(j),outside=outsideBand(c),valid=c.status==='VALID',hasBand=c.band.every(Number.isFinite);
 s.textContent=!valid?'QUALITY FLAG':change?stateLabel(change):outside?'BAND DEVIATION':!hasBand?'WARM-UP':'MONITORING';s.classList.toggle('warn',!valid||!!change);s.classList.toggle('band-watch',valid&&!change&&outside);s.classList.toggle('recovering',change?.state==='RECOVERING'&&valid);$('assessment-title').textContent=C[j].name;
 const reason=!valid?`Quality check: ${c.reason.replaceAll('_',' ')}. ${c.age!=null&&c.age>0&&c.safe!=null?'Last usable value held for '+c.age+' min.':'Affected observation is not trusted as normal.'}`:change?change.why:outside?'Outside the empirical band, but the robust review threshold was not met. This is not a confirmed anomaly.':!hasBand?'Not enough completed forecasts to establish a band.':'Within the expected band.';
 const b=c.band,inspected=chosen||change||watch;
 let detail='';
 if(chosen){
  const ob=inspected.onset_band||[null,null],z=Number.isFinite(inspected.onset_z)?Math.abs(inspected.onset_z).toFixed(2):'—';
  detail=`<div class="event-detail"><button id="clear-event">Clear</button><small>HISTORICAL EPISODE · ONSET EVIDENCE</small><b>${esc(inspected.title)}</b><br>Onset: ${time(inspected.start)} EST<br>Observed ${fmt(inspected.actual,j)} · Expected ${fmt(inspected.expected,j)}<br>Band at onset ${fmt(ob[0],j)} – ${fmt(ob[1],j)} · |z| ${z}<br>Duration ${inspected.duration_min} min · Peak deviation ${sign(inspected.peak_delta,j)}<br>${inspected.kind==='change'?`In-band recovery: ${Math.min(2,inspected.in_band_count)}/2 reliable samples<br>`:''}${inspected.kind==='band'?`Outside-band samples: ${inspected.samples}${priorityNote(inspected)}<br>`:''}${esc(inspected.why)}${inspected.start<frame.history[0].i?'<p class="note">Onset predates the current chart window.</p><button id="replay-onset" class="onset-button">Replay onset ↗</button>':''}</div>`;
 }else if(change){detail=`<div class="event-detail compact-detail"><b>${esc(change.title)}</b><br>Since ${short(change.start)} · Peak ${sign(change.peak_delta,j)}<br>In-band recovery: ${Math.min(2,change.in_band_count)}/2 reliable samples</div>`}
 else if(watch){detail=`<div class="event-detail compact-detail"><b>${watch.samples} outside-band sample${watch.samples===1?'':'s'}</b> · since ${short(watch.start)} EST</div>`}
 $('assessment-content').innerHTML=`<div class="compare"><div><small>OBSERVED NOW</small><strong>${fmt(c.actual,j)}</strong></div><div><small>EXPECTED NOW</small><strong class="forecast-val">${fmt(c.expected,j)}</strong></div></div><div class="delta"><span>Deviation · ${C[j].unit}</span><b class="${c.review?'alert':''}">${sign(c.delta,j)}</b></div><div class="band"><small>Expected band · 3h earlier</small><strong>${!hasBand?'Not enough history':displayBand(c,j)}</strong></div>${evidence(c,j)}<p class="explain">${esc(reason)}</p>${detail}<details class="model-note"><summary>Model &amp; band details</summary>3h: ${C[j].model} · 30m: E1<br>Empirical 90% error quantile · not a safety limit.</details>`;
 if(chosen)$('clear-event').onclick=()=>{chosen=null;render()};if($('replay-onset'))$('replay-onset').onclick=()=>{stop();seek(chosen.start)};
}
function displayBand(c,j){
 const a=c.actual;
 return c.band.map(b=>{
  if(!outsideBand(c)||fmt(b,j)!==fmt(a,j))return fmt(b,j);
  return b.toFixed(Math.min(6,C[j].digits+2))
 }).join(' – ')
}
function evidence(c,j){
 const b=c.band, comparable=c.actual!=null&&b[0]!=null&&b[1]!=null, trusted=c.status==='VALID';
 if(!comparable)return '<div class="evidence muted-evidence">Band comparison unavailable</div>';
 const distance=c.actual<b[0]?b[0]-c.actual:c.actual>b[1]?c.actual-b[1]:0;
 const position=c.actual<b[0]?'Below lower bound':c.actual>b[1]?'Above upper bound':'Inside expected band';
 const z=Number.isFinite(c.z)?Math.abs(c.z):null;
 const precision=10**-C[j].digits;
 const gap=distance>0&&distance<precision?'&lt;'+fmt(precision,j):fmt(distance,j);
 const score=z==null?'Not ready':(z<6&&z.toFixed(2)==='6.00'?'&lt;6.00':z.toFixed(2))+' / 6';
 return `<div class="evidence ${!trusted?'muted-evidence':distance?'evidence-outside':''}"><div><span>${trusted?position:'Flagged observation · not trusted'}</span><b>${distance?gap+' '+C[j].unit:trusted?'In band':'—'}</b></div><div><span>Robust residual score</span><b>${score}</b></div><small>Review requires both |z| ≥ 6 and a band exit.</small></div>`
}
function updateStation(){
 const changes=frame.events.filter(e=>e.kind==='change'&&!terminal(e));const n=frame.active_counts;
 const tone=changes.some(e=>e.state==='PERSISTENT')?'persistent':n.quality?'quality':changes.some(e=>e.state==='OPEN')?'review':changes.some(e=>e.state==='RECOVERING')?'recovering':n.band?'band':'normal';
 const labels={persistent:'Persistent change candidate',quality:'Measurement quality flag',review:'Review candidate',recovering:'Recovery watch',band:'Outside forecast band',normal:'Monitoring'};
 const station=document.querySelector('.station');station.dataset.tone=tone;$('station-state').dataset.tone=tone;if(fx.signalStep&&fx.prevStation!==null&&fx.prevStation!==tone&&!fx.reduce.matches){const el=$('station-state');el.classList.remove('shift');void el.offsetWidth;el.classList.add('shift')}fx.prevStation=tone;window.waterFx&&waterFx.setTone(tone);$('station-status').textContent=labels[tone];$('map-status').textContent=labels[tone];
 $('station-summary').textContent=frame.active?`${n.change} review · ${n.quality} quality · ${n.band} band`:'No active signals';
}
function priorityNote(e){
 if(e.kind!=='band'||e.priority_at==null)return '';
 const reason={large:'Large deviation', sustained:'Outside for 1h', concurrent:'Multiple channels'}[e.priority_reason];
 return '<br>Priority · '+reason+' · '+day(e.priority_at)+' '+short(e.priority_at)+' EST';
}
function eventList(){
 const a=frame.archive, es=a.items,list=$('event-list'),scroll=list.scrollTop;
 $('active-count').textContent=a.active+' active';if(fx.signalStep&&a.active>fx.prevActive){const c=$('active-count');c.classList.remove('bump');void c.offsetWidth;c.classList.add('bump')}fx.prevActive=a.active;$('event-window').textContent=`Since Jan 1 · ${a.total.toLocaleString()} episodes · ${es.length} shown`;
 $('event-filter').value=eventKind;const fresh=new Set(fx.signalStep?es.filter(e=>(e.at===idx||e.priority_at===idx)&&fx.seen.get(e.id)!==e.state).map(e=>e.id):[]);
 list.innerHTML=es.length?es.map(e=>`<button class="event ${e.kind} ${terminal(e)?'closed':''} ${fresh.has(e.id)?'fresh':''} state-${e.state.toLowerCase()} ${chosen?.id===e.id?'event-selected':''}" data-id="${esc(e.id)}"><div class="event-head"><span>${day(e.start)} ${short(e.start)} · EST</span><span class="event-state">${stateLabel(e)}</span></div><b>${esc(e.title)}</b><small>${C[e.channel].name} · ${esc(e.direction.replaceAll('_',' '))}${e.kind==='band'?' · '+e.samples+' sample'+(e.samples===1?'':'s'):''}</small></button>`).join(''):'<div class="empty">No matching episodes so far.<br>Monitoring continues.</div>';
 fx.seen=new Map(es.map(e=>[e.id,e.state]));list.scrollTop=scroll;$('event-more').hidden=es.length>=a.total;$('event-more').textContent=`Show older events · ${a.total-es.length} remaining ↓`;
 document.querySelectorAll('.event').forEach(el=>el.onclick=()=>{stop();chosen=es.find(e=>e.id===el.dataset.id);selected=chosen.channel;expanded=true;render();document.querySelector('.assessment').scrollTop=document.querySelector('.assessment').scrollHeight});
}
function updateProgress(){
 if(meta&&frame){
  const done=idx===meta.total-1;
  $('play').disabled=done;
  $('step').disabled=done;
  $('next').textContent='Next alert →';
  $('next').disabled=done;
 }
 if(meta&&frame)$('progress').textContent=`${idx===meta.total-1?'Finished':playing?'Playing':'Paused'} · ${(idx+1).toLocaleString('en-US')} / ${meta.total.toLocaleString('en-US')}`}
function updateMode(){updateProgress();if($('analytics-mode'))$('analytics-mode').textContent=playing?'Replay running':'Replay paused';$('analytics-page').classList.toggle('running',playing);document.body.classList.toggle('is-playing',playing)}
function switchView(next){if(view===next)return;view=next;window.scrollTo(0,0);$('monitor-page').hidden=view!=='monitor';$('analytics-page').hidden=view!=='analytics';$('monitor').setAttribute('aria-pressed',view==='monitor');$('stats').setAttribute('aria-pressed',view==='analytics');const el=$(view==='monitor'?'monitor-page':'analytics-page');el.classList.remove('enter-view');void el.offsetWidth;el.classList.add('enter-view');if(frame)render();updateMode();if(view==='analytics'&&!offline)api('/api/offline').then(off=>{offline=off;renderOffline()}).catch(e=>{$('offline-stats').textContent='Offline benchmark unavailable: '+e.message});}
function statTable(headers,body){return `<table class="stat-table"><thead><tr>${headers.map(x=>`<th>${x}</th>`).join('')}</tr></thead><tbody>${body.map(r=>'<tr>'+r.map(v=>`<td>${v}</td>`).join('')+'</tr>').join('')}</tbody></table>`}
function renderOffline(){if(!offline)return;$('offline-stats').innerHTML=statTable(['Channel / horizon','Model','MAE','E1 MAE','Paired n','Forecast coverage'],offline.metrics.map(m=>[C[m.channel].name+' / '+m.horizon+'m',esc(m.model),`<span class="${m.mae<m.baseline?'better':''}">${m.mae.toFixed(4)}</span>`,m.baseline.toFixed(4),m.n,`<span class="cov" title="Paired predictions / eligible QC0 targets; not interval coverage"><i style="width:${(m.coverage*100).toFixed(1)}%"></i></span><span class="cov-val">${(m.coverage*100).toFixed(1)}%</span>`]))}
function trendSvg(daily,j,block=false){const full=block?6:48;const W=320,H=112,L=39,R=15,T=12,B=23;let vals=daily.map(d=>d.mean).filter(Number.isFinite);if(!vals.length)return '<div class="empty">No reliable observations</div>';let lo=Math.min(...vals),hi=Math.max(...vals),pad=Math.max((hi-lo)*.15,Math.abs(hi)*.005,.01);lo-=pad;hi+=pad;let x=k=>L+(k+.5)*(W-L-R)/daily.length,y=v=>T+(hi-v)/(hi-lo)*(H-T-B);
 let path='',pen=false,area='',seg=[];const flush=()=>{if(seg.length>1)area+=`M${seg[0][0].toFixed(1)} ${H-B}L`+seg.map(q=>q[0].toFixed(1)+' '+q[1].toFixed(1)).join('L')+`L${seg.at(-1)[0].toFixed(1)} ${H-B}Z`;seg=[]};
 daily.forEach((d,k)=>{if(d.mean==null){pen=false;flush();return}path+=(pen?'L':'M')+x(k)+' '+y(d.mean)+' ';pen=true;seg.push([x(k),y(d.mean)])});flush();
 const uid=`ta${j}${block?'b':'d'}`,reveal=fx.motion==='jump'&&!fx.reduce.matches;
 let s=`<svg class="trend-svg${reveal?' reveal':''}" viewBox="0 0 ${W} ${H}" role="img" aria-label="${C[j].name} ${block?'3-hour block':'Daily'} mean in ${C[j].unit}"><defs><linearGradient id="${uid}" gradientUnits="userSpaceOnUse" x1="0" y1="${T}" x2="0" y2="${H-B}"><stop offset="0" stop-color="#79e3d3" stop-opacity=".22"/><stop offset="1" stop-color="#79e3d3" stop-opacity="0"/></linearGradient></defs>`;
 for(let t=0;t<3;t++){let v=lo+(hi-lo)*t/2;s+=`<line x1="${L}" x2="${W-R}" y1="${y(v)}" y2="${y(v)}" stroke="#30454f" stroke-dasharray="2 4"/><text x="${L-5}" y="${y(v)+3}" text-anchor="end">${fmt(v,j)}</text>`}
 s+=`<path class="trend-area" d="${area}" fill="url(#${uid})"/><path class="trend-line" pathLength="1" d="${path}" stroke="#79e3d3" stroke-width="2" fill="none" stroke-linejoin="round" stroke-linecap="round"/>`;
 daily.forEach((d,k)=>{if(d.mean!=null)s+=`<circle class="trend-dot" style="--i:${k}" cx="${x(k)}" cy="${y(d.mean)}" r="3.5" fill="#79e3d3" ${d.total<full?'stroke="#edc17d" stroke-width="1.5"':''}><title>${d.date}: ${fmt(d.mean,j)} ${C[j].unit}, ${d.n}/${d.total} reliable</title></circle>`;if(daily.length<5||k%2===0||k===daily.length-1)s+=`<text x="${x(k)}" y="${H-5}" text-anchor="middle">${block?d.date.slice(11,16):d.date.slice(5)}${d.total<full?'*':''}</text>`});return s+'</svg>'}
/* Day / night position strip: where each mean sits inside the range of the series above it. */
function dnStrip(d,series){const vals=series.map(q=>q.mean).concat([d.day.mean,d.night.mean]).filter(Number.isFinite);if(vals.length<2||d.day.mean==null||d.night.mean==null)return '';const lo=Math.min(...vals),hi=Math.max(...vals),sp=hi-lo||1,pd=100*(d.day.mean-lo)/sp,pn=100*(d.night.mean-lo)/sp;
 return `<div class="dn-strip" aria-hidden="true"><i class="dn-link" style="left:${Math.min(pd,pn)}%;width:${Math.abs(pd-pn)}%"></i><i class="dn-dot day" style="left:${pd}%"></i><i class="dn-dot night" style="left:${pn}%"></i></div>`}
function settleAnalytics(){const root=$('analytics-page');
 const ms=[...root.querySelectorAll('.meter i[data-m]')];ms.forEach(i=>{const from=fx.motion==='jump'?0:(fx.meter.get(i.dataset.m)??0);i.style.width=from+'%'});void root.offsetWidth;ms.forEach(i=>{i.style.width=i.dataset.w+'%';fx.meter.set(i.dataset.m,+i.dataset.w)});
 root.querySelectorAll('.num[data-k]').forEach(el=>{const k=el.dataset.k,j=+el.dataset.j,to=Number(el.dataset.v),ok=el.dataset.v!==''&&Number.isFinite(to);if(ok&&fx.motion==='step')tween(el,fx.num.get(k),to,v=>fmt(v,j),slideMs());fx.num.set(k,ok?to:null)})}
function renderAnalytics(){let a=frame.analytics;if(!a)return;let n=frame.history.length;let period=span===48?'24-hour':'7-day';$('trend-heading').textContent=(span===48?'3-hour':'Daily')+' means & day / night comparison';$('analytics-period').textContent=`${period} window · ${time(a.first)} → ${time(a.through)} EST · ${n} of ${span} scheduled steps`;updateMode();
 $('analytics-summary').innerHTML=a.channels.map((d,j)=>{let delta=d.current.mean!=null&&d.previous.mean!=null?d.current.mean-d.previous.mean:null;return `<article class="panel summary-card"><div class="section-title">${C[j].name}<span class="subtle">${C[j].unit}</span></div><div class="summary-value"><b class="num" data-k="sv${j}" data-j="${j}" data-v="${d.current.mean??''}">${fmt(d.current.mean,j)}</b> <span>${C[j].unit}</span></div><div class="summary-comparison"><span>Previous window</span><b>${fmt(d.previous.mean,j)}</b><span class="neutral-delta">${sign(delta,j)}</span></div><div class="coverage-label"><span>Reliable coverage</span><b>${(100*d.current.n/n).toFixed(1)}%</b></div><div class="meter"><i data-m="cov${j}" data-w="${100*d.current.n/n}" style="width:${100*d.current.n/n}%"></i></div><div class="note">${d.current.n}/${n} VALID · ${d.observed} observed · previous ${d.previous.n}/${a.previous_n}</div></article>`}).join('');
 $('analytics-trends').innerHTML=a.channels.map((d,j)=>{const series=span===48?d.blocks:d.daily;return `<article class="panel trend-card"><div class="trend-head"><h4>${C[j].name}</h4><span class="subtle">${span===48?'3h block':'Daily'} mean · ${C[j].unit}</span></div>${trendSvg(series,j,span===48)}${dnStrip(d,series)}<div class="daynight"><div><small>☀ DAY · 06–18</small><b>${fmt(d.day.mean,j)} <span>${C[j].unit}</span></b><small>${d.day.n} reliable</small></div><div><small>☾ NIGHT · 18–06</small><b>${fmt(d.night.mean,j)} <span>${C[j].unit}</span></b><small>${d.night.n} reliable</small></div><div class="day-delta"><small>DAY − NIGHT</small><b>${sign(d.day.mean!=null&&d.night.mean!=null?d.day.mean-d.night.mean:null,j)}</b></div></div><p class="note">* Partial ${span===48?'3h block':'calendar day'}; flagged readings excluded.</p></article>`}).join('');
 $('analytics-performance').innerHTML=a.channels.map((d,j)=>{let max=Math.max(d.mae??0,d.baseline_mae??0,.000001),gain=d.baseline_mae>0&&d.mae!=null?100*(1-d.mae/d.baseline_mae):null;return `<article class="panel performance-card"><h4>${C[j].name} <span class="subtle">${C[j].unit}</span></h4><div class="note">${C[j].model}</div><div class="bar-label"><span>Selected · MAE</span><b>${fmt(d.mae,j)}</b></div><div class="meter"><i data-m="mae${j}" data-w="${100*(d.mae??0)/max}" style="width:${100*(d.mae??0)/max}%"></i></div><div class="bar-label"><span>E1 · MAE</span><b>${fmt(d.baseline_mae,j)}</b></div><div class="meter baseline"><i data-m="base${j}" data-w="${100*(d.baseline_mae??0)/max}" style="width:${100*(d.baseline_mae??0)/max}%"></i></div><div class="note">${d.paired_n} paired targets · <span class="gain ${gain==null||Math.abs(gain)<.05?'':gain>0?'up':'down'}">${d.paired_n&&j===1?'E1 is the selected model':gain==null?'No comparison':Math.abs(gain)<.05?'Same MAE at shown precision':Math.abs(gain).toFixed(1)+'% '+(gain>0?'lower':'higher')+' MAE vs E1'}</span></div></article>`}).join('');renderOffline();settleAnalytics();}
$('play').onclick=start;$('step').onclick=()=>{stop();chosen=null;seek(idx+1,true)};$('next').onclick=nextAlert;
async function nextAlert(){
 if(!frame)return;
 stop();
 const token=seq;
 try{
  const p=await api('/api/next?i='+idx);
  if(token!==seq)return;
  if(p.i===idx){
   $('error').hidden=true;
   $('next').textContent='No later alerts';
   $('next').disabled=true;
   return;
  }
  chosen=null;
  await seek(p.i);
 }catch(e){if(token===seq)error(e,nextAlert)}
}
$('reset').onclick=()=>{span=48;eventLimit=40;eventKind='priority';$('event-list').scrollTop=0;scene('normal')};$('event-filter').onchange=()=>{eventKind=$('event-filter').value;eventLimit=40;$('event-list').scrollTop=0;seek(idx)};$('event-more').onclick=()=>{eventLimit+=40;seek(idx)};$('range24').onclick=()=>{span=48;seek(idx)};$('range7').onclick=()=>{span=336;seek(idx)};$('speed').onchange=()=>{if(playing)schedule()};$('stats').onclick=()=>switchView('analytics');$('monitor').onclick=()=>switchView('monitor');document.querySelectorAll('[data-scene]').forEach(b=>b.onclick=()=>scene(b.dataset.scene));
async function initialize(){
 try{meta=await api('/api/meta');await scene('normal')}
 catch(e){error(e,initialize)}
}
initialize();

// Hover preview with explicit click/keyboard pinning; no external map requests.
(()=>{const host=$('map-interaction'),trigger=$('map-trigger'),preview=$('map-preview'),station=host.closest('.station');let pinned=false,open=false,leaveTimer;
 const setOpen=v=>{open=v;station.classList.toggle('map-open',v);trigger.setAttribute('aria-expanded',String(v));preview.setAttribute('aria-hidden',String(!v));window.waterFx&&waterFx.setDetail(v)};
 const close=()=>{clearTimeout(leaveTimer);pinned=false;setOpen(false)};
 host.addEventListener('pointerenter',e=>{if(e.pointerType==='mouse'||e.pointerType==='pen'){clearTimeout(leaveTimer);setOpen(true)}});
 host.addEventListener('pointerleave',()=>{if(!pinned)leaveTimer=setTimeout(()=>setOpen(false),120)});
 trigger.addEventListener('click',()=>{clearTimeout(leaveTimer);if(pinned){close()}else{pinned=true;setOpen(true)}});
 document.addEventListener('pointerdown',e=>{if(open&&!host.contains(e.target))close()});
 document.addEventListener('keydown',e=>{if(e.key==='Escape'&&open)close()});
})();

/* ========================================================================
   Living water surface · v1.5
   Procedural canvas renderer for the schematic station map. No external
   requests, no libraries. The SVG map stays on top (land, shoreline, labels,
   station); this layer only paints the water underneath it.
   Public API: waterFx.setTone(name) · waterFx.setDetail(isOpen)
   ======================================================================== */
/* Ambient/intro presentation only. No replay state or API interaction. */
(()=>{
 const intro=document.getElementById('boot-intro');
 if(!intro || typeof intro.showModal!=='function')return;
 const reduce=matchMedia('(prefers-reduced-motion: reduce)');
 let closing=false,timer=0,exitTimer=0,restoreFocus=false;
 function finish(){clearTimeout(timer);clearTimeout(exitTimer);if(intro.open)intro.close();}
 function dismiss(keyboard=false){if(closing)return;closing=true;restoreFocus=keyboard===true;clearTimeout(timer);if(reduce.matches){finish();return;}intro.classList.add('boot-leaving');exitTimer=setTimeout(finish,380);}
 intro.querySelector('#boot-skip').addEventListener('click',e=>dismiss(e.detail===0));
 intro.addEventListener('cancel',e=>{e.preventDefault();dismiss(true);});
 intro.addEventListener('close',()=>{clearTimeout(timer);clearTimeout(exitTimer);if(restoreFocus)document.getElementById('play')?.focus({preventScroll:true});});
 document.addEventListener('visibilitychange',()=>document.body.classList.toggle('motion-hidden',document.hidden));
 try{intro.showModal();timer=setTimeout(dismiss,reduce.matches?1500:5500);}catch(e){console.warn('Intro unavailable',e);}
})();

window.waterFx=(()=>{
const W0=220,H0=140,SX=133,SY=85,TAU=Math.PI*2,K=4096/TAU,NS=64,NM=63;
const COAST='M0 0H220V32 C198 30 189 41 172 39 S148 29 135 43 S116 69 94 62 S68 48 52 60 S23 79 0 73Z';
const reduce=matchMedia('(prefers-reduced-motion: reduce)');
const SIN=new Float32Array(4096);for(let i=0;i<4096;i++)SIN[i]=Math.sin(i/K);
const sn=p=>SIN[(p*K)&4095];

/* Tileable two-octave value noise, sampled bilinearly. */
const NZ=new Float32Array(NS*NS);
(()=>{let a=0x9e3779b9;const rnd=()=>{a=(a+0x6D2B79F5)|0;let t=Math.imul(a^a>>>15,1|a);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296};
 const oct=G=>{const g=new Float32Array(G*G).map(rnd),o=new Float32Array(NS*NS);
  for(let y=0;y<NS;y++)for(let x=0;x<NS;x++){const u=x/NS*G,v=y/NS*G,i0=Math.floor(u),j0=Math.floor(v),fu=u-i0,fv=v-j0,su=fu*fu*(3-2*fu),sv=fv*fv*(3-2*fv),
   A=g[(j0%G)*G+i0%G],B=g[(j0%G)*G+(i0+1)%G],C=g[((j0+1)%G)*G+i0%G],D=g[((j0+1)%G)*G+(i0+1)%G];o[y*NS+x]=A+(B-A)*su+(C-A)*sv+(A-B-C+D)*su*sv}return o};
 const a1=oct(8),a2=oct(16);for(let i=0;i<NZ.length;i++)NZ[i]=a1[i]*.82+a2[i]*.18})();
function ns(u,v){u*=NS;v*=NS;const iu=Math.floor(u),iv=Math.floor(v),fu=u-iu,fv=v-iv,x0=iu&NM,y0=iv&NM,x1=(x0+1)&NM,y1=(y0+1)&NM,
 a=NZ[y0*NS+x0],b=NZ[y0*NS+x1],c=NZ[y1*NS+x0],d=NZ[y1*NS+x1];return a+(b-a)*fu+(c-a)*fv+(a-b-c+d)*fu*fv}

/* Station-state look. Everything here is purely presentational. */
const TONES={
 normal:    {c:[121,227,211],amp:1.00,rip:.20,spd:1.0,tint:.07,dir:1, irr:0 ,foam:1.00},
 band:      {c:[237,193,125],amp:1.08,rip:.42,spd:1.1,tint:.12,dir:1, irr:0 ,foam:1.05},
 review:    {c:[237,193,125],amp:1.16,rip:.58,spd:1.2,tint:.15,dir:1, irr:.2,foam:1.10},
 quality:   {c:[255,141,126],amp:1.08,rip:.68,spd:1.5,tint:.17,dir:1, irr:1 ,foam:1.00},
 persistent:{c:[255,141,126],amp:1.30,rip:.95,spd:1.8,tint:.23,dir:1, irr:.4,foam:1.18},
 recovering:{c:[155,197,243],amp:.72,rip:.48,spd:.8,tint:.14,dir:-1,irr:0 ,foam:.80}};
const cur={cr:121,cg:227,cb:211,amp:1,rip:.2,spd:1,tint:.07,dir:1,irr:0,foam:1};
let goal=TONES.normal;

/* Wave components: unit direction, wavelength, angular speed, amplitude. */
const WAVES=[[-.25,-.97,26,.85,.62],[.35,-.94,16,1.1,.36],[-.7,-.7,10,1.45,.15],[.9,-.4,6.5,1.75,.07]];
const KS=TAU/17,WS=.8,KR=TAU/10,RW=2.3;
const LX=-.45,LY=-.55,LZ=.70,HL=Math.hypot(LX,LY,LZ+1),HX=LX/HL,HY=LY/HL,HZ=(LZ+1)/HL;

/* Shore distance field (viewBox units), built once from the same coast path as the SVG. */
let F=null;
function buildField(){
 const S=2,bw=W0*S,bh=H0*S,cv=document.createElement('canvas');cv.width=bw;cv.height=bh;const cx=cv.getContext('2d');
 cx.scale(S,S);cx.fillStyle='#fff';cx.fill(new Path2D(COAST));
 const px=cx.getImageData(0,0,bw,bh).data,D=new Float32Array(bw*bh);
 for(let i=0;i<D.length;i++)D[i]=px[i*4+3]>127?0:1e9;
 for(let y=0;y<bh;y++)for(let x=0;x<bw;x++){const i=y*bw+x;let v=D[i];
  if(x>0)v=Math.min(v,D[i-1]+1);if(y>0){v=Math.min(v,D[i-bw]+1);if(x>0)v=Math.min(v,D[i-bw-1]+1.414);if(x<bw-1)v=Math.min(v,D[i-bw+1]+1.414)}D[i]=v}
 for(let y=bh-1;y>=0;y--)for(let x=bw-1;x>=0;x--){const i=y*bw+x;let v=D[i];
  if(x<bw-1)v=Math.min(v,D[i+1]+1);if(y<bh-1){v=Math.min(v,D[i+bw]+1);if(x<bw-1)v=Math.min(v,D[i+bw+1]+1.414);if(x>0)v=Math.min(v,D[i+bw-1]+1.414)}D[i]=v}
 const T=new Float32Array(D.length);
 for(let pass=0;pass<2;pass++){for(let y=1;y<bh-1;y++)for(let x=1;x<bw-1;x++){const i=y*bw+x;if(D[i]===0){T[i]=0;continue}
   T[i]=(D[i-bw-1]+D[i-bw]+D[i-bw+1]+D[i-1]+D[i]+D[i+1]+D[i+bw-1]+D[i+bw]+D[i+bw+1])/9}
  for(let y=0;y<bh;y++)for(let x=0;x<bw;x++){const i=y*bw+x;if(x===0||y===0||x===bw-1||y===bh-1)T[i]=D[i];D[i]=T[i]}}
 for(let i=0;i<D.length;i++)D[i]/=S;
 return {bw,bh,S,D}}

const mix=(a,b,t)=>a+(b-a)*t,cl=(v,a,b)=>v<a?a:v>b?b:v;
function hydro(d){const t=cl(d/85,0,1);let r,g,b;
 if(t<.45){const u=t/.45;r=mix(33,24,u);g=mix(92,68,u);b=mix(115,93,u)}else{const u=(t-.45)/.55;r=mix(24,15,u);g=mix(68,43,u);b=mix(93,62,u)}return [r,g,b]}

function makeTarget(canvas,s){
 const w=Math.round(W0*s),h=Math.round(H0*s),N=w*h;canvas.width=w;canvas.height=h;
 const ctx=canvas.getContext('2d',{alpha:false}),img=ctx.createImageData(w,h);
 const T={canvas,ctx,img,w,h,s,N,D:new Float32Array(N),PX:new Float32Array(N),PY:new Float32Array(N),R:new Float32Array(N),RF:new Float32Array(N),
  EX:new Float32Array(N),G:new Float32Array(N),BR:new Float32Array(N),BG:new Float32Array(N),BB:new Float32Array(N),WP:new Float32Array(N),H:new Float32Array(N),
  PH:WAVES.map(()=>new Float32Array(N)),C1:new Float32Array(N),C2:new Float32Array(N),shown:false};
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){const i=y*w+x,px=(x+.5)/s,py=(y+.5)/s;
  const bx=cl(px*F.S-.5,0,F.bw-1.001),by=cl(py*F.S-.5,0,F.bh-1.001),x0=Math.floor(bx),y0=Math.floor(by),fx=bx-x0,fy=by-y0,j=y0*F.bw+x0;
  const d=mix(mix(F.D[j],F.D[j+1],fx),mix(F.D[j+F.bw],F.D[j+F.bw+1],fx),fy);
  T.D[i]=d;T.PX[i]=px;T.PY[i]=py;const r=Math.hypot(px-SX,py-SY);T.R[i]=r;T.RF[i]=r<48?Math.exp(-r/22)*(1-r/48):0;
  T.EX[i]=Math.exp(-d*.055);T.G[i]=Math.exp(-r*r/800);
  const c=hydro(d);T.BR[i]=c[0];T.BG[i]=c[1];T.BB[i]=c[2];
  WAVES.forEach((wv,k)=>{T.PH[k][i]=TAU/wv[2]*(wv[0]*px+wv[1]*py)+k*1.7});
  T.C1[i]=px*.21+py*.13;T.C2[i]=-px*.17+py*.24;
  const o=i*4;img.data[o]=c[0];img.data[o+1]=c[1];img.data[o+2]=c[2];img.data[o+3]=255}
 return T}

/* Pointer ripples: rings that spread from the cursor, fade out and never cross land. */
const ripples=[],LIFE=2.4,RSP=26;
function applyRipples(T){const {w,h,s,D,H}=T;
 for(const r of ripples){const age=time-r.t0;if(age<0||age>LIFE)continue;const rad=age*RSP,k=1-age/LIFE,fade=k*k*r.a,reach=rad+5;
  const x0=Math.max(0,Math.floor((r.x-reach)*s)),x1=Math.min(w-1,Math.ceil((r.x+reach)*s)),y0=Math.max(0,Math.floor((r.y-reach)*s)),y1=Math.min(h-1,Math.ceil((r.y+reach)*s));
  for(let y=y0;y<=y1;y++)for(let x=x0;x<=x1;x++){const i=y*w+x;if(D[i]<=0)continue;
   const dx=(x+.5)/s-r.x,dy=(y+.5)/s-r.y,u=Math.sqrt(dx*dx+dy*dy)-rad;if(u>4||u<-15)continue;
   H[i]+=fade*Math.exp(-u*u/(u>0?2.5:55))*sn(u*.8)}}}
function poke(host,e,big){if(failed||reduce.matches||!started)return;const b=host.querySelector('[data-water]')?.getBoundingClientRect();if(!b?.width||!b.height)return;
 const x=(e.clientX-b.left)/b.width*W0,y=(e.clientY-b.top)/b.height*H0;
 if(x<0||x>=W0||y<0||y>=H0||F.D[Math.floor(y*F.S)*F.bw+Math.floor(x*F.S)]<=0){host._lp=null;return}
 const lp=host._lp,moved=lp?Math.hypot(x-lp.x,y-lp.y):99,dt=lp?time-lp.t:1;
 if(!big&&moved<5&&dt<.25)return;const sp=lp?Math.min(1,moved/(Math.max(.03,dt)*90)):.4;host._lp={x,y,t:time};
 ripples.push({x,y,t0:time,a:big?2.4:.65+.9*sp});if(ripples.length>16)ripples.shift();kick()}
function watch(host){if(!host||host._w)return;host._w=1;host.addEventListener('pointermove',e=>poke(host,e,false));host.addEventListener('pointerdown',e=>poke(host,e,true));host.addEventListener('pointerleave',()=>{host._lp=null})}

let ripPhase=0,time=0,ripEnv=1;
function paint(T){
 const {w,h,s,N,D,PX,PY,R,RF,EX,G,BR,BG,BB,WP,H,PH,C1,C2,img,ctx}=T,data=img.data,t=time;
 const amp=cur.amp,rip=cur.rip*ripEnv,[P1,P2,P3,P4]=PH;
 const a1=WAVES[0][4]*amp,a2=WAVES[1][4]*amp,a3=WAVES[2][4]*amp,a4=WAVES[3][4]*amp,as=.7*amp;
 const w1=WAVES[0][3],w2=WAVES[1][3],w3=WAVES[2][3],w4=WAVES[3][3];
 const f1=t*.0075*.9,f2=t*.0075*.35,f3=t*.0062*.5;
 for(let i=0;i<N;i++){const d=D[i];if(d<=0){H[i]=0;continue}
  const x=PX[i],y=PY[i];
  const wp=(ns(x*.0075+f1,y*.0075+f2)-.5)*2.4;WP[i]=wp;
  const md=.6+.8*ns(x*.0062+.37-f3,y*.0062+.11+f2*.3);
  let hh=a1*sn(P1[i]-w1*t+wp)*md+a2*sn(P2[i]-w2*t-wp*.7)*(1.3-md*.5)+a3*sn(P3[i]-w3*t+wp*1.4)+a4*sn(P4[i]-w4*t);
  const grp=.25+1.5*ns(x*.0042-t*.012,y*.0042+t*.007);
  hh+=as*grp*(.3+.9*EX[i])*sn(KS*(d+wp*1.6)+WS*t);
  if(RF[i]>0)hh+=rip*.55*RF[i]*sn(KR*R[i]-ripPhase);
  H[i]=hh}
 if(ripples.length)applyRipples(T);
 const SL=s*.5*.9,cr=cur.cr,cg=cur.cg,cb=cur.cb,tint=cur.tint,foamK=cur.foam;
 for(let y=0;y<h;y++){const yy=y===0?1:y===h-1?h-2:y;for(let x=0;x<w;x++){const i=y*w+x;const d=D[i];if(d<=0)continue;
  const xx=x===0?1:x===w-1?w-2:x,j=yy*w+xx;
  const c0=H[j],hE=D[j+1]>0?H[j+1]:c0,hW=D[j-1]>0?H[j-1]:c0,hS=D[j+w]>0?H[j+w]:c0,hN=D[j-w]>0?H[j-w]:c0;
  const gx=(hE-hW)*SL,gy=(hS-hN)*SL,inv=1/Math.sqrt(1+gx*gx+gy*gy),nx=-gx*inv,ny=-gy*inv;
  const dif=nx*LX+ny*LY+inv*LZ-LZ;
  let sp=(nx*HX+ny*HY+inv*HZ-.958)*24;sp=sp>0?(sp>1?1:sp):0;sp*=sp;
  const px=PX[i],py=PY[i],wp=WP[i];
  /* slow current filaments: stretched noise drifting along the flow */
  const st=ns(px*.0042-t*.011,py*.034+t*.003);let sf=(st-.56)*5;sf=sf>0?(sf>1?1:sf):0;
  let br=1+dif*.8+sf*.05+.045*(1-(px/W0+py/H0)*.5);
  let r=BR[i]*br,g=BG[i]*br,b=BB[i]*br;
  if(d<30){ /* light caustics in the shallows */
   const c=sn(C1[i]+t*.62+wp*2)+sn(C2[i]-t*.47+wp*2);let rg=1-Math.abs(c)*.5;rg*=rg;rg*=rg;const ca=rg*EX[i]*.5;
   r+=(150-r)*ca*.22;g+=(225-g)*ca*.22;b+=(225-b)*ca*.22}
  if(d<10){ /* swash foam that follows the incoming swell */
   const ps=KS*(d+wp*1.6)+WS*t,sw=.5+.5*sn(ps+1.2),edge=2.4+4.2*sw;let f=1-(d-.4)/edge;
   if(f>0){f=f>1?1:f;f*=Math.sqrt(f);const ln=ns(px*.11+t*.03,py*.11-t*.02);let lace=(ln-.35)*3.2;lace=lace>0?(lace>1?1:lace):0;
    const fa=f*(.3+.7*lace)*.72*foamK;r+=(214-r)*fa;g+=(240-g)*fa;b+=(243-b)*fa}
   let cf=(sn(ps)-.78)*4.5;cf=cf>0?(cf>1?1:cf):0;cf*=cl(1-d/18,0,1)*.3*foamK;r+=(214-r)*cf;g+=(240-g)*cf;b+=(243-b)*cf}
  const gt=G[i]*tint;if(gt>.004){r+=(cr-r)*gt*.85;g+=(cg-g)*gt*.85;b+=(cb-b)*gt*.85}
  if(sp>0){const k=sp*.5;r+=k*140;g+=k*185;b+=k*195}
  const o=i*4;data[o]=r;data[o+1]=g;data[o+2]=b}}
 ctx.putImageData(img,0,0);
 if(!T.shown){T.shown=true;canvas_host(T.canvas).classList.add('has-water')}}
const canvas_host=c=>c.closest('.map-stage,.map-trigger')||c.parentElement;

/* Runtime ---------------------------------------------------------------- */
const tg={thumb:null,detail:null},vis={thumb:true,detail:false};let raf=0,last=0,failed=false,started=false;
function ease(dt){const k=1-Math.exp(-dt*1.7);cur.cr=mix(cur.cr,goal.c[0],k);cur.cg=mix(cur.cg,goal.c[1],k);cur.cb=mix(cur.cb,goal.c[2],k);
 for(const p of ['amp','rip','spd','tint','dir','irr','foam'])cur[p]=mix(cur[p],goal[p],k)}
function snap(){cur.cr=goal.c[0];cur.cg=goal.c[1];cur.cb=goal.c[2];for(const p of ['amp','rip','spd','tint','dir','irr','foam'])cur[p]=goal[p]}
function envelope(){ /* quality-flag pulses are irregular, like a link searching for signal */
 const irr=cur.irr;if(irr<.01)return 1;const e=.5+.5*sn(time*1.9)*sn(time*.63+1);return 1-irr+irr*(.25+1.5*e*e)}
function active(){return (tg.thumb&&vis.thumb)||(tg.detail&&vis.detail)}
function frame(dt){time+=dt;while(ripples.length&&time-ripples[0].t0>LIFE)ripples.shift();ease(dt);ripPhase+=cur.dir*dt*RW*cur.spd;ripEnv=envelope();
 if(tg.thumb&&vis.thumb)paint(tg.thumb);if(tg.detail&&vis.detail)paint(tg.detail)}
function loop(ts){raf=0;if(document.hidden||!active()||reduce.matches)return;
 if(ts-last>=33){frame(Math.min(.1,(ts-last)/1000));last=ts}raf=requestAnimationFrame(loop)}
function kick(){if(failed)return;if(reduce.matches){snap();ripEnv=1;time=time||3.7;if(tg.thumb&&vis.thumb)paint(tg.thumb);if(tg.detail&&vis.detail)paint(tg.detail);return}
 if(!raf&&active()&&!document.hidden){last=performance.now();raf=requestAnimationFrame(loop)}}

function init(){try{
 const ct=document.querySelector('[data-water=thumb]');if(!ct)return;F=buildField();tg.thumb=makeTarget(ct,1);watch(ct.closest('.map-trigger'));
 if('IntersectionObserver' in window)new IntersectionObserver(es=>{vis.thumb=es[es.length-1].isIntersecting;kick()}).observe(ct);
 document.addEventListener('visibilitychange',kick);reduce.addEventListener?.('change',()=>{snap();kick()});
 time=3.7;frame(0);started=true;kick()}catch(e){failed=true;console.warn('Water layer unavailable, using flat fallback:',e)}}
function setTone(name){goal=TONES[name]||TONES.normal;if(reduce.matches){snap();kick()}else kick()}
function setDetail(open){if(failed||!started)return;vis.detail=!!open;
 if(open&&!tg.detail){const cd=document.querySelector('[data-water=detail]');if(cd){try{tg.detail=makeTarget(cd,1.5);watch(cd.closest('.map-stage'))}catch(e){console.warn(e)}}}
 if(open&&tg.detail){paint(tg.detail)}kick()}
if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',init);else init();
return {setTone,setDetail};
})();
