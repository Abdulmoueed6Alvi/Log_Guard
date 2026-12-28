// generated from web/dashboard.html, do not edit
static const char* const DASHBOARD_HTML[] = {
R"LGD(<!DOCTYPE html>
<html lang="en-GB">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>LogGuard live</title>
<style>
:root{color-scheme:light;--page:#f6f6f5;--surface:#fff;--ink:#191919;--ink2:#5f5f5f;--line:#e4e4e2;--soft:#e8f0fb;--accent:#1b6ac4;--on:#fff;--s1:#257de0;--s2:#f47230;--s3:#00b894;--s4:#f2a600;--s5:#ee7fac;--s6:#008a17;--s7:#6a4ce2;--s8:#ec4647;--good:#0a7d1c;--warn:#b87700;--serious:#d9622b;--crit:#c22f2f;--idle:#e4e4e2}
:root.dark{color-scheme:dark;--page:#111;--surface:#191919;--ink:#efefef;--ink2:#a6a6a6;--line:#2e2e2e;--soft:#1a2a3d;--accent:#5ea6f5;--on:#0b1420;--s1:#338ced;--s2:#e76624;--s3:#00a888;--s4:#d28e05;--s5:#e24d8b;--s6:#0aac23;--s7:#9887ef;--s8:#eb6263;--good:#4fc862;--warn:#e0a93b;--serious:#f18a59;--crit:#f27777;--idle:#333}
.embed header{display:none}.embed main{max-width:none;padding:0}.embed body{background:none}
*{box-sizing:border-box}[hidden]{display:none!important}
body{margin:0;background:var(--page);color:var(--ink);font:14px/1.45 "Segoe UI",system-ui,sans-serif}
header{display:flex;flex-wrap:wrap;gap:8px 20px;align-items:baseline;padding:16px 24px;background:var(--surface);border-bottom:1px solid var(--line)}
h1{font-size:18px;margin:0}
h2{font-size:15px;margin:0 0 12px;font-weight:600}
#job{color:var(--ink2)}
#link{margin-left:auto}
main{max-width:1320px;margin:0 auto;padding:16px 24px 40px;display:grid;gap:16px;grid-template-columns:repeat(12,minmax(0,1fr))}
.card{background:var(--surface);border:1px solid var(--line);border-radius:8px;padding:16px;min-width:0}
.kpi{grid-column:span 2}.kpi b{display:block;font-size:24px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.kpi span{color:var(--ink2);font-size:13px}
.w12{grid-column:span 12}.w8{grid-column:span 8}.w6{grid-column:span 6}.w4{grid-column:span 4}
@media (max-width:900px){.kpi{grid-column:span 4}.w8,.w6,.w4{grid-column:span 12}}
@media (max-width:560px){.kpi{grid-column:span 6}main{padding:12px}}
button,select{font:inherit;min-height:36px;border-radius:6px;border:1px solid var(--line);background:var(--surface);color:var(--ink);padding:0 12px;cursor:pointer}button{font-weight:600}button.pri{background:var(--accent);border-color:var(--accent);color:var(--on)}
:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
/* steps */
#steps{list-style:none;margin:0;padding:0;display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(145px,1fr))}
#steps li{position:relative;padding-top:38px;min-width:0}
#steps li::after{content:"";position:absolute;top:13px;left:34px;right:-6px;height:2px;background:var(--line)}#steps li:last-child::after{display:none}#steps li.done::after{background:var(--good)}
#steps .n{position:absolute;top:0;left:0;width:28px;height:28px;border-radius:50%;display:grid;place-items:center;font-weight:600;font-size:13px;border:2px solid var(--line);color:var(--ink2);background:var(--surface);z-index:1}
#steps li.done .n{background:var(--good);border-color:var(--good);color:var(--surface)}#steps li.run .n{border-color:var(--accent);color:var(--accent)}#steps li.run .n::before{content:"";position:absolute;inset:-2px;border-radius:50%;border:2px solid transparent;border-top-color:var(--surface);animation:turn 1s linear infinite}@keyframes turn{to{transform:rotate(1turn)}}
#steps li.bad .n{background:var(--crit);border-color:var(--crit);color:var(--surface)}
#steps b{display:block}#steps li.wait b{color:var(--ink2)}#steps time{font-weight:600;font-variant-numeric:tabular-nums}#steps p{margin:0;color:var(--ink2);font-size:13px;overflow-wrap:anywhere}
/* cluster */
.top{display:flex;gap:16px;justify-content:center;align-items:stretch}.box{border:1px solid var(--line);border-radius:8px;padding:12px 14px;min-width:0}.box.main{border-color:var(--accent);background:var(--soft)}
#wire,#wire2{display:block;width:100%;overflow:visible}#wire path,#wire2 path,.rep path{fill:none;stroke-width:2;stroke:var(--line)}
.flow{stroke-dasharray:3 9;stroke-linecap:round;stroke-width:4!important;animation:fl .7s linear infinite}@keyframes fl{to{stroke-dashoffset:-12}}
#nds{display:grid;gap:16px;grid-auto-flow:column;grid-auto-columns:minmax(0,1fr)}
#nds .box{border-top:3px solid var(--c)}#nds .box.dead{border-style:dashed;border-top-style:solid}#nds .hd{display:flex;gap:8px;justify-content:space-between;font-weight:600}#nds dl{margin:8px 0 0;display:grid;grid-template-columns:auto 1fr;gap:2px 12px;font-size:13px}#nds dt{color:var(--ink2)}#nds dd{margin:0;text-align:right;font-variant-numeric:tabular-nums;overflow-wrap:anywhere}
#nds .now{margin-top:8px;padding:6px 8px;border-radius:6px;background:var(--page);font-size:13px;min-height:50px}
@media (max-width:700px){#nds{grid-auto-flow:row}#wire,#wire2{display:none}.top{margin-bottom:12px}}
/* time line */
.bar2{display:flex;flex-wrap:wrap;gap:8px 12px;align-items:center;margin-bottom:12px}.bar2 h2{margin:0;margin-right:auto}.bar2 input{flex:0 1 220px;min-width:120px;accent-color:var(--accent)}
#gt text{font-size:12px;fill:var(--ink2)}#gt .in{fill:#fff;font-size:11px;font-weight:600;pointer-events:none}#gt .nm{fill:var(--ink);font-weight:600;font-size:13px}#gt .ev{fill:var(--crit);font-weight:600}
.track{height:12px;border-radius:4px;background:var(--idle);overflow:hidden}.track i{display:block;height:100%;width:0;background:var(--s1)}
.cells{display:flex;flex-wrap:wrap;gap:2px;margin-top:12px}.cells i{width:14px;height:14px;border-radius:3px;background:var(--idle)}
.cells i.run{opacity:.45;animation:p 1s infinite alternate}@keyframes p{to{opacity:.9}}
@media (prefers-reduced-motion:reduce){.cells i.run,.flow,#steps li.run .n::before{animation:none}}
.legend{display:flex;flex-wrap:wrap;gap:6px 16px;margin-top:12px;color:var(--ink2);font-size:13px}.legend i{display:inline-block;width:10px;height:10px;border-radius:3px;margin-right:6px}
.scroll{overflow:auto;max-height:340px}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}
th{position:sticky;top:0;background:var(--surface);text-align:left;font-weight:600;color:var(--ink2);font-size:13px}
th,td{padding:6px 12px 6px 0;border-bottom:1px solid var(--line);vertical-align:top}td.n,th.n{text-align:right}
.st{white-space:nowrap}.st i{display:inline-block;width:9px;height:9px;border-radius:50%;margin-right:6px}
.muted{color:var(--ink2)}
#ev div{display:grid;grid-template-columns:64px 1fr;padding:4px 0;border-bottom:1px solid var(--line)}#ev time{color:var(--ink2);display:inline-block;width:64px;font-variant-numeric:tabular-nums}
svg.ch{display:block;width:100%;height:200px}svg.ch text{fill:var(--ink2);font-size:12px}
.hb{display:grid;grid-template-columns:auto 1fr auto;gap:8px 12px;align-items:center}.hb>i{display:block;height:14px;border-radius:0 4px 4px 0;min-width:2px;background:var(--s1)}.hb span:nth-child(3n){text-align:right;font-weight:600;font-variant-numeric:tabular-nums}
#tip{position:fixed;pointer-events:none;background:var(--surface);color:var(--ink);border:1px solid var(--line);border-radius:6px;padding:6px 10px;font-size:13px;display:none;box-shadow:0 2px 8px #0003;white-space:pre-line;max-width:320px;z-index:9}
</style>
</head>
<body>
<header><h1>LogGuard live</h1><span id="job">Waiting for data</span><span id="link" class="st" role="status"></span></header>
<main>
  <section class="card w12"><h2>Steps of the job</h2><ol id="steps"></ol></section>
  <section class="card kpi"><b id="k1">-</b><span>Phase</span></section>
  <section class="card kpi"><b id="k2">-</b><span>Elapsed</span></section>
  <section class="card kpi"><b id="k3">-</b><span>Log lines processed</span></section>
  <section class="card kpi"><b id="k4">-</b><span id="k4l">Lines per second</span></section>
  <section class="card kpi"><b id="k5">-</b><span>Nodes alive</span></section>
  <section class="card kpi"><b id="k6">-</b><span id="k6l">Alerts</span></section>
  <section class="card w8" id="cl"><h2>Cluster</h2><div class="top"><div class="box main" id="co"></div><div c)LGD",
R"LGD(lass="box" id="sb" hidden></div></div><svg id="wire" height="64" aria-hidden="true"></svg><div id="nds"></div><svg id="wire2" height="46" role="img" aria-label="Data that moved between the nodes"></svg></section>
  <section class="card w4"><h2>Events</h2><div class="scroll" id="ev" style="max-height:430px"></div></section>
  <section class="card w12" id="tl"><div class="bar2"><h2 id="th">Time line: which node worked on which task</h2><label id="rl" hidden>Time <input type="range" id="pos" min="0" max="1000" value="1000" aria-label="Time in the job"></label><output id="rt"></output><select id="spd" aria-label="Length of the replay" hidden><option value="10">10 s replay</option><option value="20" selected>20 s replay</option><option value="40">40 s replay</option></select><button class="pri" id="play" hidden>Replay slowly</button></div><svg id="gt" width="100%" role="img" aria-label="Time line of all tasks per node"></svg><div class="legend" id="gl"></div></section>
  <section class="card w12"><h2 id="ph">Progress</h2><div class="track"><i id="bar"></i></div><div class="cells" id="cells"></div><div class="legend" id="leg"></div></section>
  <section class="card w6"><h2 id="cht">Speed, million lines per second</h2><svg class="ch" id="ch" role="img" aria-label="Processing speed over time"></svg></section>
  <section class="card w6" id="dly" hidden><h2>Delay from arrival to answer, milliseconds</h2><svg class="ch" id="ch2" role="img" aria-label="Delay over time"></svg></section>
  <section class="card w6" id="brc"><h2 id="brh">Alerts by rule</h2><div class="hb" id="br"></div></section>
  <section class="card w12"><h2>Nodes</h2><div class="scroll"><table><thead><tr><th>Node</th><th>State</th><th class="n">Threads</th><th class="n">Work done</th><th class="n">In progress</th><th class="n">Lines</th><th class="n">Share</th><th>Detail</th></tr></thead><tbody id="nodes"></tbody></table></div></section>
  <section class="card w12"><h2 id="alh">Alerts, newest first</h2><div class="scroll"><table><thead><tr><th>Severity</th><th>Rule</th><th>Subject</th><th>Detail</th><th class="n">At</th></tr></thead><tbody id="al"></tbody></table></div></section>
</main>
<div id="tip"></div>
<script>
const $=i=>document.getElementById(i),col=i=>{const n=D&&D.nodes&&D.nodes[i],m=n&&/^PC(\d)$/.exec(n.name);return`var(--s${((m?+m[1]-1:i)%8+8)%8+1})`},NS='http://www.w3.org/2000/svg';
const fmt=n=>n>=1e9?(n/1e9).toFixed(2)+'B':n>=999950?(n/1e6).toFixed(2)+'M':n>=1e4?(n/1e3).toFixed(1)+'K':Math.round(n).toLocaleString('en-GB');
const mb=n=>n>=1e9?(n/1e9).toFixed(2)+' GB':n>=1e5?(n/1e6).toFixed(1)+' MB':(n/1e3).toFixed(1)+' KB',s2=t=>t.toFixed(2)+' s';
const el=(t,txt,c)=>{const e=document.createElement(t);if(txt!==undefined)e.textContent=txt;if(c)e.className=c;return e};
const sv=(t,a,txt)=>{const e=document.createElementNS(NS,t);for(const k in a)e.setAttribute(k,a[k]);if(txt!==undefined)e.textContent=txt;return e};
const dot=(c,txt)=>{const s=el('span',undefined,'st'),i=el('i');i.style.background=c;s.append(i,txt);return s};
const Q=location.search;document.documentElement.className=(Q.includes('light')||(!Q.includes('dark')&&!matchMedia('(prefers-color-scheme:dark)').matches)?'light':'dark')+(Q.includes('embed')?' embed':'');
let raw=[],hist=[],dl=[],last=null,job='',shown='',D=null,view=null,playing=0,check=null,seen={};
const STATE={alive:['var(--good)','Alive'],suspected:['var(--warn)','\u25b2 Suspected'],dead:['var(--crit)','\u2715 Lost'],finished:['var(--good)','\u2713 Finished']};
const RULE={BRUTE_SSH:'SSH brute force',SLOW_SSH:'Slow SSH attack',LOGIN_AFTER:'Login after attack',WEB_INJECT:'Web injection',BOTNET:'Botnet',WEB_LOGIN:'Web login attack',WEB_SCAN:'Web scan',MULTI_VECTOR:'SSH and web attack'};
const SEV={CRITICAL:['var(--crit)','CRITICAL'],HIGH:['var(--serious)','HIGH'],MEDIUM:['var(--warn)','MEDIUM']};
const tip=(ev,t)=>{const p=$('tip');if(!t){p.style.display='none';return}p.textContent=t;p.style.display='block';p.style.left=Math.min(ev.clientX+14,innerWidth-p.offsetWidth-8)+'px';p.style.top=Math.min(ev.clientY+14,innerHeight-p.offsetHeight-8)+'px'};

/* spans from the server: [task,node,sent,answered,work,fetch,state,lines] -> objects with the real start of the work */
function spans(d){
  const end={},nm=d.n_map===undefined?1e9:d.n_map;
  return(d.spans||[]).map(a=>({task:a[0],node:a[1],t0:a[2],t1:a[3],work:a[4],fetch:a[5],st:a[6],lines:a[7],red:a[0]>=nm})).sort((a,b)=>(a.t1<0?1e9:a.t1)-(b.t1<0?1e9:b.t1)||a.t0-b.t0).map(s=>{
    const e=end[s.node]||0;s.ws=s.red?(s.work>0?Math.max(s.t0,s.t1-s.work):s.t0):Math.max(s.t0,Math.min(e,s.work>0?s.t1-s.work:e));s.we=s.red||!(s.work>0)?null:Math.min(s.t1,s.ws+s.work);s.fe=s.fetch>0?s.ws+s.fetch:s.ws;
    if(!s.red&&end['p'+s.node]&&end['p'+s.node].t1>s.ws)end['p'+s.node].te=s.ws;s.te=s.t1;if(!s.red)end['p'+s.node]=s;s.queued=!s.red&&end['q'+s.node]===true&&(s.t1<0||s.st==='x');if(!s.red&&(s.t1<0||s.st==='x'))end['q'+s.node]=true;if(!s.red&&s.t1>0&&s.st!=='x')end[s.node]=s.t1;return s})}
const lostAt=(d,i)=>{const n=d.nodes[i];const e=(d.events||[]).find(e=>e.level==='bad'&&e.msg.startsWith(n.name+' lost'));return e?e.t:Infinity};
/* the job as it was t seconds after its start, rebuilt from what the coordinator recorded */
function at(d,t){
  if(t>=d.elapsed)return{...d,sp:spans(d),T:d.elapsed};
  const all=spans(d),loss=d.nodes.map((n,i)=>lostAt(d,i)),sp=all.filter(s=>s.t0<=t).map(s=>({...s,st:s.t1>t||s.t1<0?'r':s.st==='o'&&t<loss[s.node]?'d':s.st,t1:s.t1>t?-1:s.t1,queued:(s.t1>t||s.t1<0)&&!s.red&&(s.queued||s.ws>t)}));
  const own=[...d.towner],had=new Set(all.map(s=>s.task)),st=[...d.tstate].map((c,i)=>had.has(i)?'.':c);
  for(const s of sp){if(s.st==='d'){st[s.task]='d';own[s.task]=s.node}else if(s.st==='r'&&st[s.task]!=='d'){st[s.task]='r';own[s.task]=s.node}}
  const ln=k=>sp.filter(s=>(s.st==='d'||s.st==='o')&&(k===undefined||s.node===k)).reduce((a,s)=>a+s.lines,0),base=d.lines-all.filter(s=>s.st==='d').reduce((a,s)=>a+s.lines,0);
  const steps=(d.steps||[]).map(s=>({...s,state:t<s.t0?'wait':t<s.t1?'run':'done',info:t<s.t1?'':s.info})),run=steps.find(s=>s.state==='run');
  const doneL=sp.filter(s=>s.st==='d').reduce((a,s)=>a+s.lines,0);
  return{...d,sp,T:t,elapsed:t,replay:true,steps,phase:run?run.name.split(':')[0].toLowerCase():'',tstate:st.join(''),towner:own,done:st.filter(c=>c==='d').length,lines:base+doneL,events:d.events.filter(e=>e.t<=t),alerts:d.alerts.filter(a=>a.t<=t),
    nodes:d.nodes.map((n,i)=>({...n,state:t>=loss[i]?'dead':'alive',done:sp.filter(s=>s.node===i&&(s.st==='d'||s.st==='o')).length,busy:sp.filter(s=>s.node===i&&s.st==='r').length,lines:ln(i),info:''}))}}

function line(s,h,unit,key){
  const W=s.clientWidth||600,H=200,L=44,R=60,T=10,B=24;s.setAttribute('viewBox',`0 0 ${W} ${H}`);
  if(h.length<2){s.replaceChildren();return}
  const x0=h[0].t,x1=h[h.length-1].t,m=Math.max(...h.map(p=>p.v),1e-6),p=10**Math.floor(Math.log10(m)),top=[1,2,2.5,5,10].map(k=>k*p).find(k=>k>=m*.999);
  const X=t=>L+(t-x0)/(x1-x0||1)*(W-L-R),Y=v=>T+(1-v/top)*(H-T-B),o=[];
  for(const f of[0,.5,1])o.push(sv('line',{x1:L,x2:W-R,y1:Y(top*f),y2:Y(top*f),stroke:'var(--line)'}),sv('text',{x:L-6,y:Y(top*f)+4,'text-anchor':'end'},+(top*f).toPrecision(3)));
  const d=h.map((q,i)=>(i?'L':'M')+X(q.t).toFixed(1)+' '+Y(q.v).toFixed(1)).join(''),e=h[h.length-1];
  o.push(sv('path',{d:`${d}L${X(x1)} ${Y(0)}L${X(x0)} ${Y(0)}Z`,fill:'var(--s1)',opacity:.1}),sv('path',{d,fill:'none',stroke:'var(--s1)','stroke-width':2,'stroke-linejoin':'round'}),
    sv('circle',{cx:X(e.t),cy:Y(e.v),r:5,fill:'var(--s1)',stroke:'var(--surface)','stroke-width':2}),sv('text',{x:X(e.t)+10,y:Y(e.v)+4},e.v>=100?Math.round(e.v):e.v.toFixed(2)),
    sv('text',{x:L,y:H-6},x0.toFixed(1)+' s'),sv('text',{x:W-R,y:H-6,'text-anchor':'end'},x1.toFixed(1)+' s'));
  const xh=sv('line',{y1:T,y2:H-B,stroke:'var(--ink2)',visibility:'hidden'});o.push(xh);s.replaceChildren(...o);
  s.onmousemove=ev=>{const r=s.getBoundingClientRect(),t=x0+(ev.clientX-r.left-L)/(W-L-R))LGD",
R"LGD(*(x1-x0),q=h.reduce((a,b)=>Math.abs(b.t-t)<Math.abs(a.t-t)?b:a);xh.setAttribute('x1',X(q.t));xh.setAttribute('x2',X(q.t));xh.setAttribute('visibility','visible');tip(ev,`${q.t.toFixed(2)} s: ${q.v.toFixed(2)} ${unit}`)};
  s.onmouseleave=()=>{tip();xh.setAttribute('visibility','hidden')}}
/* speed of a finished job: the lines of every task are spread over the time it was worked on */
function speed(sp,end){const N=60,w=end/N,b=new Array(N).fill(0);for(const s of sp)if(s.lines&&s.t1>s.ws)for(let i=Math.max(0,Math.floor(s.ws/w));i<N&&i*w<s.t1;i++)b[i]+=s.lines*Math.max(0,Math.min(s.t1,(i+1)*w)-Math.max(s.ws,i*w))/(s.t1-s.ws);return b.map((v,i)=>({t:(i+.5)*w,v:v/w/1e6}))}

function steps(d){
  const L=(d.steps||[]).slice();if(document.documentElement.classList.contains('embed')&&L.length){const c=!d.replay&&check||{};L.push({name:'Compare with correct answer',state:c.state==='done'?(c.ok?'done':'bad'):c.state==='running'?'run':'wait',ms:c.ms,info:c.state==='done'?(c.ok?'identical to the one-thread result':'different from the one-thread result'):'one-thread program as the judge'})}
  const box=$('steps');while(box.children.length>L.length)box.lastChild.remove();while(box.children.length<L.length){const l=el('li');l.append(el('span','','n'),el('b'),el('time'),el('p'));box.append(l)}
  L.forEach((s,i)=>{const l=box.children[i],[n,b,t,p]=l.children,now=d.T===undefined?d.elapsed:d.T;if(l.className!==s.state)l.className=s.state;n.textContent=s.state==='done'?'\u2713':s.state==='bad'?'\u2715':i+1;b.textContent=s.name;
    t.textContent=s.state==='wait'?'Waiting':s.ms!==undefined&&s.state!=='run'?(s.ms<1?'Under 1 ms':s.ms.toFixed(0)+' ms'):s.state==='run'?(s.t0===undefined?'Running':'Running, '+s2(Math.max(0,now-s.t0))):s2(Math.max(0,s.t1-s.t0));p.textContent=(s.info||'').replace(/\b\d{5,}\b/g,x=>(+x).toLocaleString('en-GB'))})}

const range=(d,i)=>{const f=d.input;if(!f)return'';let k=0,b,e;if(f.ranges){if(!f.ranges[i])return'';[k,b,e]=f.ranges[i]}else{b=i*f.task_bytes;e=Math.min(f.bytes,b+f.task_bytes)}return`${f.files[k].split(/[\\/]/).pop()}, ${(b/1e6).toFixed(0)} to ${(e/1e6).toFixed(0)} MB`};
function cluster(d,sp){
  const nd=d.nodes||[],stream=!d.spans,co=$('co'),total=d.total,open=sp.filter(s=>s.st==='r').length;
  co.replaceChildren(el('b',d.role==='new primary'?'Coordinator (standby on PC2 took over)':stream?'Agent: reads the logs':'Coordinator'+(d.role==='standby'?' (standby)':'')),el('div',stream?`${fmt(d.lines)} lines read, ${fmt(d.events_sent||0)} events routed, ${d.batches||0} batches`:`${d.done} of ${total} tasks finished, ${open} handed out, ${Math.max(0,total-d.done-open)} waiting`,'muted'));
  const r=d.replica;$('sb').hidden=!r;if(r)$('sb').replaceChildren(el('b','Standby coordinator'),el('div',r.on?`${r.sent} results copied, ${mb(r.bytes)}`:'not connected yet','muted'));
  const live=d.phase!=='done';
  $('nds').replaceChildren(...nd.map((n,i)=>{const b=el('div',undefined,'box'+(n.state==='dead'?' dead':'')),h=el('div',undefined,'hd'),st=STATE[n.state]||STATE.alive,now=el('div',undefined,'now'),l=el('dl');b.style.setProperty('--c',col(i));h.append(el('span',n.name),dot(st[0],st[1]));
    const op=sp.filter(s=>s.node===i&&s.st==='r'),cur=op.filter(s=>!s.queued),q=op.filter(s=>s.queued),kv=(k,v)=>l.append(el('dt',k),el('dd',v));
    if(n.state==='dead')now.append(el('b','Switched off or crashed'),el('div','Its work goes to the other nodes.','muted'));
    else if(stream)now.append(el('b',live?n.busy?`${n.busy} batch${n.busy===1?'':'es'} in work`:'Waiting for the next batch':'Finished'),el('div',(n.info||'').split(';')[0],'muted'));
    else if(!cur.length)now.append(el('b',live&&d.elapsed>0?'Waiting for work':live?'Ready':'Finished'),el('div',' ','muted'));
    else if(cur[0].red){const f=cur.filter(s=>s.fetch>0&&d.T<s.fe).length;now.append(el('b',`${cur.length} reduce task${cur.length===1?'':'s'}`),el('div','Key groups '+cur.slice(0,5).map(s=>s.task-d.n_map).join(', ')+(cur.length>5?' and more':'')+(f?`; ${f} fetching`:''),'muted'))}
    else now.append(el('b',`${d.n_map!==undefined?'Map task':'Task'} ${cur[0].task}`+(q.length?`, next: ${q.map(s=>s.task).join(', ')}`:'')),el('div',range(d,cur[0].task),'muted'));
    if(n.threads)kv('Threads',n.threads);kv(stream?'Alerts raised':'Tasks finished',n.done);kv(stream?'Events':'Lines counted',fmt(n.lines));
    if(!d.replay){if(n.in!==undefined)kv(d.n_map!==undefined?'Pulled from others':'Sent back',mb(n.in));if(n.out!==undefined)kv('Received',mb(n.out));if(live&&n.heard>=0)kv('Last sign of life',n.heard<.01?'just now':n.heard.toFixed(2)+' s ago')}
    b.append(h,now,l);return b}));
  // wires: tasks go down, results come up. Moving dashes mean that something is under way.
  const W=$('cl').clientWidth-32,k=nd.length,g=16,cw=(W-g*(k-1))/k,a=[];$('wire').setAttribute('viewBox',`0 0 ${W} 64`);
  nd.forEach((n,i)=>{const x=cw*(i+.5)+g*i,c=W/2+(i-(k-1)/2)*36,dn=`M${c-5} 0C${c-5} 34 ${x-7} 30 ${x-7} 64`,up=`M${x+7} 64C${x+7} 30 ${c+5} 34 ${c+5} 0`,key=d.job+i,was=seen[key]||[0,0],moved=n.done>was[0]||(n.answers||0)>was[1];if(!d.replay)seen[key]=[n.done,n.answers||0];
    a.push(sv('path',{d:dn}),sv('path',{d:up}));if(n.state!=='dead'&&live){if(n.busy)a.push(sv('path',{d:dn,class:'flow',style:`stroke:${col(i)}`}));if(moved||d.replay&&sp.some(s=>s.node===i&&s.t1>0&&d.T-s.t1<.02*D.elapsed))a.push(sv('path',{d:up,class:'flow',style:'stroke:var(--good)'}))}});
  $('wire').replaceChildren(...a);
  const w2=$('wire2'),ex=d.n_map!==undefined&&k>1,b=[];w2.style.display=ex?'':'none';
  if(ex){w2.setAttribute('viewBox',`0 0 ${W} 46`);const on=sp.some(s=>s.red&&s.st==='r');for(let i=0;i<k-1;i++){const x1=cw*(i+.5)+g*i,x2=cw*(i+1.5)+g*(i+1),p=`M${x1} 2C${x1} 28 ${x2} 28 ${x2} 2`;b.push(sv('path',{d:p}));if(on&&live)b.push(sv('path',{d:p,class:'flow',style:'stroke:var(--s1)'}))}
    b.push(sv('text',{x:W/2,y:42,'text-anchor':'middle',fill:'var(--ink2)','font-size':13},d.replay?'Shuffle: nodes fetch key groups from each other':`Shuffle: ${mb(d.moved||0)} moved between nodes, ${mb(d.kept||0)} stayed on its node`))}
  w2.replaceChildren(...b)}

function gantt(d,sp){
  const s=$('gt'),nd=d.nodes||[],end=Math.max(D.phase==='done'?D.elapsed:d.elapsed,.05),W=s.clientWidth||900,L=58,R=12,T=22,X=t=>L+Math.max(0,Math.min(t,end))/end*(W-L-R),o=[];let y=T;
  const defs=sv('defs',{}),pt=sv('pattern',{id:'hx',width:6,height:6,patternUnits:'userSpaceOnUse',patternTransform:'rotate(45)'});pt.append(sv('rect',{width:6,height:6,fill:'var(--crit)',opacity:.25}),sv('rect',{width:2,height:6,fill:'var(--crit)'}));defs.append(pt);o.push(defs);
  const step=[.05,.1,.2,.25,.5,1,2,5,10,20,50,100].find(q=>end/q<=(W<600?5:10))||end/8,grid=[];for(let t=0;t<=end+1e-9;t+=step)grid.push(t);
  const bars=[];let pale=false;
  nd.forEach((n,i)=>{const mine=sp.filter(q=>q.node===i&&!q.queued&&q.ws<=d.T),y0=y;
    for(const red of[false,true]){const g=mine.filter(q=>q.red===red).sort((a,b)=>a.ws-b.ws),lanes=[],h=red?5:22;if(!g.length&&!(red===false))continue;
      for(const q of g){const e=q.t1<0?d.T:q.te;let k=lanes.findIndex(x=>x<=q.ws+1e-4);if(k<0){k=lanes.length;lanes.push(0)}lanes[k]=e;const x=X(q.ws),w=Math.max(1.5,X(e)-x-(red?.5:1)),yy=y+k*(h+(red?1:2)),bad=q.st==='x',lo=q.st==='o';
        const r=sv('rect',{x,y:yy,width:w,height:h,rx:red?1:3,fill:bad?'url(#hx)':col(i),opacity:q.st==='r'?.5:lo?.3:q.we!==null&&(e-q.we)/end*(W-L-R)>2?.35:1,...(bad||lo?{stroke:'var(--crit)','stroke-width':1}:{})});bars.push(r);if(!bad&&!lo&&q.t1>0&&q.we!==null&&(e-q.we)/end*(W-L-R)>2){bars.push(sv('rect',{x,y:yy,width:Math.max(1.5,X(q.we)-x),height:h,rx:2,fill:col(i),style:'pointer-events:none'}));pale=true}if(red&&q.fe>q.ws)bars.push(sv('rect',{x,y:yy,width:Math.min(w,Math.max(1,X(Math.min(q.fe,e))-x)),height:h,fill:'var(--surface)',opacity:.55,style:'pointer-events:none'}));
        const nm=red?`Reduce task, key group ${q.task-d.n_map}`:`${d.n_map!==undefined?'Map task':'Task'} ${q.task}`;r.onmousemove=ev=>tip(ev,`${nm} on ${n.name}\n${red?'':range(d,q.task)LGD",
R"LGD()+'\n'}${s2(q.ws)} to ${q.t1<0?'now':s2(q.t1)} (${((e-q.ws)*1e3).toFixed(0)} ms)${!red&&q.we!==null&&q.t1>0?`\n${(q.work*1e3).toFixed(0)} ms of it counting`:''}${q.fe>q.ws?`\n${(1e3*(q.fe-q.ws)).toFixed(0)} ms of it fetching`:''}${q.lines?`\n${fmt(q.lines)} lines`:''}${bad?'\nLost with the node, done again elsewhere':lo?'\nFinished, but the output was lost with the node':q.st==='u'?'\nAnother node was faster':''}`);r.onmouseleave=()=>tip();
        if(!red&&w>24&&h>14)bars.push(sv('text',{x:x+w/2,y:yy+15,'text-anchor':'middle',class:'in',...(bad||pale||q.st==='o'?{style:'fill:var(--ink)'}:{})},q.task))}
      y+=Math.max(1,lanes.length)*(h+(red?1:2))+(red?0:4)}
    bars.push(sv('text',{x:0,y:y0+15,class:'nm'},n.name.slice(0,8)));y+=10;if(i<nd.length-1)bars.push(sv('line',{x1:0,x2:W,y1:y-6,y2:y-6,stroke:'var(--line)'}))});
  const H=Math.max(y,60)+22;for(const t of grid)o.push(sv('line',{x1:X(t),x2:X(t),y1:T-4,y2:H-20,stroke:'var(--line)'}),sv('text',{x:X(t),y:H-6,'text-anchor':t===0?'start':X(t)>W-40?'end':'middle'},+t.toFixed(2)+' s'));
  const seenX=[];for(const e of d.events||[])if(e.level==='bad'&&/ lost/.test(e.msg)&&e.t>0){const x=X(e.t),near=x>W-150;bars.push(sv('line',{x1:x,x2:x,y1:T-6,y2:H-20,stroke:'var(--crit)','stroke-width':2}),sv('text',{x:near?x-6:x+6,y:14,'text-anchor':near?'end':'start',class:'ev'},'\u2715 '+e.msg.split(' (')[0]))}
  if(d.replay)bars.push(sv('line',{x1:X(d.T),x2:X(d.T),y1:T-6,y2:H-20,stroke:'var(--ink)','stroke-width':1.5}));
  s.setAttribute('height',H);s.setAttribute('viewBox',`0 0 ${W} ${H}`);s.replaceChildren(...o,...bars);
  const lg=[];nd.forEach((n,i)=>lg.push([col(i),n.name]));const L2=lg.map(([c,t])=>{const e=el('span'),k=el('i');k.style.background=c;e.append(k,t);return e});if(sp.some(q=>q.red))L2.push(el('span','Tall bars: map. Thin bars: reduce, the pale part is time spent fetching from other nodes.'));if(pale)L2.push(el('span','Solid: counting. Pale: sending the result, or slowed down on purpose.'));if(sp.some(q=>q.st==='x'))L2.push(el('span','Red hatching: work lost in the crash.'));if(sp.some(q=>q.st==='o'))L2.push(el('span','Pale with red edge: finished, but its output was lost.'));$('gl').replaceChildren(...L2)}

function draw(d){
  const pct=d.total?d.done/d.total*100:0,sp=d.sp||[],stream=!d.spans;
  $('job').textContent=d.title+(d.role?`, ${d.role}, epoch ${d.epoch}`:'');steps(d);
  $('k1').textContent=d.phase?d.phase[0].toUpperCase()+d.phase.slice(1):'-';$('k2').textContent=d.elapsed<10?s2(d.elapsed):d.elapsed.toFixed(1)+' s';$('k3').textContent=fmt(d.lines);
  $('k4').textContent=d.elapsed>0?fmt(d.lines/d.elapsed):'-';$('k4l').textContent='Mean lines per second';
  const nd=d.nodes||[],al=nd.filter(n=>n.state!=='dead').length;$('k5').textContent=`${al} of ${nd.length}`;
  $('k6').textContent=d.replay?'-':fmt(d.n_alerts||0);$('k6l').textContent=d.replay?'Alerts, at the end':`Alerts, ${fmt(d.n_critical||0)} critical`;
  cluster(d,sp);$('tl').hidden=stream;if(!stream)gantt(d,sp);
  $('ph').textContent=d.total?`Progress: ${d.done} of ${d.total} ${d.unit}`:'Progress: continuous stream, the 64 partitions and their owners';$('bar').style.width=(d.total?pct:100)+'%';
  const c=$('cells'),ts=d.tstate||'',ow=d.towner||[];
  while(c.children.length<ts.length)c.append(el('i'));while(c.children.length>ts.length)c.lastChild.remove();
  const nm=i=>nd[i]?nd[i].name:'-',copied=d.role==='new primary',had=new Set(copied?spans(D).map(s=>s.task):[]);
  for(let i=0;i<ts.length;i++){const e=c.children[i],s=ts[i],k=s==='r'?'run':'',cp=copied&&s==='d'&&!had.has(i),b=s==='.'?'':cp?'var(--ink2)':col(ow[i]);if(e.className!==k)e.className=k;if(e.dataset.b!==b){e.dataset.b=b;e.style.background=b}e.title=`${stream?'Partition':d.n_map!==undefined?i<d.n_map?'Map task':'Reduce task':'Task'} ${d.n_map!==undefined&&i>=d.n_map?i-d.n_map:i}: ${cp?'copied from the first coordinator before it died':s==='d'?(stream?'owned by ':'done by ')+nm(ow[i]):s==='r'?'running on '+nm(ow[i]):'waiting'}`}
  $('leg').replaceChildren(...nd.map((n,i)=>dotSq(col(i),n.name)),...(copied?[dotSq('var(--ink2)','Copied from the first coordinator')]:[]),...(stream?[]:[dotSq('var(--idle)','Waiting')]));
  const tot=nd.reduce((a,n)=>a+n.lines,0)||1;
  $('nodes').replaceChildren(...nd.map(n=>{const r=el('tr'),st=STATE[n.state]||STATE.alive,q=el('td');q.append(dot(st[0],st[1]));
    r.append(el('td',n.name),q,el('td',n.threads||'-','n'),el('td',n.done,'n'),el('td',n.busy,'n'),el('td',fmt(n.lines),'n'),el('td',Math.round(n.lines/tot*100)+'%','n'),el('td',n.info||'','muted'));return r}));
  $('ev').replaceChildren(...(d.events||[]).slice().reverse().map(e=>{const r=el('div');r.append(el('time',e.t.toFixed(2)+' s'),(e.level==='bad'?'\u2715 ':e.level==='good'?'\u2713 ':'')+e.msg);r.replaceChildren(r.firstChild,el('span',r.childNodes[1].data));return r}));
  const br=d.replay?[]:(d.by_rule||[]).slice().sort((a,b)=>b[2]-a[2]),mx=br.length?br[0][2]:1;$('brh').textContent='Alerts by rule';
  $('br').replaceChildren(...br.flatMap(r=>{const s=SEV[r[1]]||SEV.HIGH,a=dot(s[0],RULE[r[0]]||r[0]),i=el('i');a.title=s[1];i.style.width=r[2]/mx*100+'%';i.style.background='var(--s1)';return[a,i,el('span',fmt(r[2]))]}));if(!br.length)$('br').replaceChildren(el('span',d.replay?'Shown at the end of the replay.':d.phase==='done'?'No alerts.':'No alerts yet.','muted'));
  const key=(d.alerts||[]).length+'/'+(d.n_alerts||0)+d.job+!!d.replay;
  if(key!==shown){shown=key;const A=d.alerts||[];$('alh').textContent=!d.replay&&d.n_alerts>A.length?`Alerts, the newest ${A.length} of ${fmt(d.n_alerts)}`:'Alerts, newest first';$('al').replaceChildren(...A.slice().reverse().map(a=>{const r=el('tr'),s=SEV[a.sev]||SEV.HIGH,q=el('td');q.append(dot(s[0],s[1]));
    r.append(q,el('td',RULE[a.rule]||a.rule),el('td',a.subject),el('td',a.info,'muted'),el('td',a.t.toFixed(2)+' s','n'));return r}))}
  if(!stream&&(d.replay||d.phase==='done')&&sp.length){const h=speed(spans(D),D.elapsed);$('cht').textContent=`Speed, million lines per second (slices of ${(D.elapsed/60*1e3).toFixed(0)} ms)`;line($('ch'),d.replay?h.filter(p=>p.t<=d.T):h,'M lines/s')}
  else{$('cht').textContent='Speed, million lines per second (mean of the last 2 s)';line($('ch'),hist,'M lines/s')}
  $('dly').hidden=!stream;$('brc').className='card '+(stream?'w12':'w6');if(stream)line($('ch2'),dl,'ms');
}
const dotSq=(c,t)=>{const s=el('span'),k=el('i');k.style.background=c;s.append(k,t);return s};

/* replay */
const canReplay=()=>D&&D.phase==='done'&&(D.spans||[]).length>0;
function controls(){const r=canReplay();$('play').hidden=$('spd').hidden=$('rl').hidden=!r;$('play').textContent=playing?'Pause':view===null?'Replay slowly':'Continue';$('rt').textContent=r&&view!==null?`${s2(view)} of ${s2(D.elapsed)}`:''}
function seek(t){view=t>=D.elapsed?null:Math.max(0,t);if(view===null)playing=0;$('pos').value=view===null?1000:Math.round(view/D.elapsed*1000);draw(at(D,view===null?D.elapsed:view));controls()}
function play(){if(!canReplay())return;if(playing){playing=0;controls();return}let t0=view===null?0:view,w0=performance.now();const id=playing=Math.random()+1;const f=()=>{if(playing!==id)return;seek(t0+(performance.now()-w0)/1e3*D.elapsed/ +$('spd').value);if(playing===id)setTimeout(f,60)};f()}
$('play').onclick=play;$('pos').oninput=()=>{playing=0;seek($('pos').value/1000*D.elapsed)};
window.setCheck=c=>{const k=JSON.stringify(c);if(k!==window.ck){window.ck=k;check=c;if(D)steps(view===null?D:at(D,view))}};
addEventListener('resize',()=>{if(D)draw(at(D,view===null?1e9:view))});

/* nodes join in any order: show PC1, PC2, PC3 always in the same place and colour */
function order(d){const n=d.nodes||[];if(!n.length||d.ordered||!n.every(x=>/^PC\d$/.test(x.name)))return;const p=n.map((x,i)=>i).sort((a,b)=>n[a].name<n[b].name?-1:n[a].name>n[b].name?1:a-b),to=[];p.forEach((o,i)=>to[o]=i);d.nodes=p.map(i=>n[i]);d.towner=(d.towner||[]).map(i=>i in to?to[i]:i);for(const s of d.spans||[])s[1]=to[s[1]];d.ordered=true}
function show(d){
  if(!d.title)return;)LGD",
R"LGD(order(d);
  if(d.job!==job||(last&&d.elapsed<last.elapsed-0.5)){hist=[];raw=[];dl=[];last=null;job=d.job;view=null;playing=0;seen={};$('pos').value=1000}
  if(d.phase!=='done'&&(!last||d.elapsed>last.elapsed)){raw.push({t:d.elapsed,n:d.lines});const f=raw.find(x=>x.t>=d.elapsed-2);if(d.elapsed-f.t>.2)hist.push({t:d.elapsed,v:Math.max(0,(d.lines-f.n)/(d.elapsed-f.t)/1e6)});if(d.delay_ms!==undefined)dl.push({t:d.elapsed,v:d.delay_ms});for(const h of[hist,dl])if(h.length>600)h.shift();if(raw.length>700)raw.shift()}
  last={elapsed:d.elapsed,lines:d.lines};const was=D&&D.phase==='done'&&d.phase==='done'&&D.job===d.job&&D.elapsed===d.elapsed;D=d;if(was||view!==null)return;
  d.sp=spans(d);d.T=d.phase==='done'?d.elapsed:d.elapsed;draw(d);controls();
}
async function tick(){
  try{const r=await fetch('/api/status',{cache:'no-store'});show(await r.json());$('link').replaceChildren(dot('var(--good)','Connected'))}
  catch(e){if(!(e instanceof TypeError&&/fetch/i.test(e.message)))console.error(e);$('link').replaceChildren(dot('var(--crit)','\u2715 No answer from the coordinator'))}
  setTimeout(tick,250);
}
tick();
</script>
</body>
</html>
)LGD",
nullptr};
