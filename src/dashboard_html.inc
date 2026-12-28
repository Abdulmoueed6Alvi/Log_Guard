// generated from web/dashboard.html, do not edit
static const char* const DASHBOARD_HTML[] = {
R"LGD(<!DOCTYPE html>
<html lang="en-GB">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>LogGuard live</title>
<style>
:root{color-scheme:light;--page:#f6f6f5;--surface:#fff;--ink:#191919;--ink2:#666;--line:#e4e4e2;--s1:#257de0;--s2:#f47230;--s3:#00b894;--s4:#f2a600;--s5:#ee7fac;--s6:#008a17;--s7:#6a4ce2;--s8:#ec4647;--good:#0aac23;--warn:#fbb315;--serious:#f18a59;--crit:#dc3c3d;--idle:#e4e4e2}
:root.dark{color-scheme:dark;--page:#111;--surface:#191919;--ink:#efefef;--ink2:#9c9c9c;--line:#2e2e2e;--s1:#338ced;--s2:#e76624;--s3:#00a888;--s4:#d28e05;--s5:#e24d8b;--s6:#0aac23;--s7:#9887ef;--s8:#eb6263;--idle:#333}
.embed header{display:none}.embed main{max-width:none;padding:0}.embed body{background:none}
*{box-sizing:border-box}
body{margin:0;background:var(--page);color:var(--ink);font:14px/1.45 "Segoe UI",system-ui,sans-serif}
header{display:flex;flex-wrap:wrap;gap:8px 20px;align-items:baseline;padding:16px 24px;background:var(--surface);border-bottom:1px solid var(--line)}
h1{font-size:18px;margin:0}
h2{font-size:14px;margin:0 0 12px;font-weight:600}
#job{color:var(--ink2)}
#link{margin-left:auto}
main{max-width:1320px;margin:0 auto;padding:16px 24px 40px;display:grid;gap:16px;grid-template-columns:repeat(12,minmax(0,1fr))}
.card{background:var(--surface);border:1px solid var(--line);border-radius:8px;padding:16px;min-width:0}
.kpi{grid-column:span 2}.kpi b{display:block;font-size:24px;font-weight:600;white-space:nowrap}.kpi span{color:var(--ink2);font-size:13px}
.w12{grid-column:span 12}.w8{grid-column:span 8}.w6{grid-column:span 6}.w4{grid-column:span 4}
@media (max-width:900px){.kpi{grid-column:span 4}.w8,.w6,.w4{grid-column:span 12}}
@media (max-width:560px){.kpi{grid-column:span 6}main{padding:12px}}
.track{height:12px;border-radius:4px;background:var(--idle);overflow:hidden}.track i{display:block;height:100%;width:0;background:var(--s1)}
.cells{display:flex;flex-wrap:wrap;gap:2px;margin-top:12px}.cells i{width:14px;height:14px;border-radius:3px;background:var(--idle)}
.cells i.run{opacity:.45;animation:p 1s infinite alternate}@keyframes p{to{opacity:.9}}
@media (prefers-reduced-motion:reduce){.cells i.run{animation:none}}
.legend{display:flex;flex-wrap:wrap;gap:6px 16px;margin-top:12px;color:var(--ink2);font-size:13px}.legend i{display:inline-block;width:10px;height:10px;border-radius:3px;margin-right:6px}
.scroll{overflow:auto;max-height:340px}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}
th{position:sticky;top:0;background:var(--surface);text-align:left;font-weight:600;color:var(--ink2);font-size:13px}
th,td{padding:6px 12px 6px 0;border-bottom:1px solid var(--line);vertical-align:top}td.n,th.n{text-align:right}
.st{white-space:nowrap}.st i{display:inline-block;width:9px;height:9px;border-radius:50%;margin-right:6px}
.muted{color:var(--ink2)}
#ev div{padding:4px 0;border-bottom:1px solid var(--line)}#ev time{color:var(--ink2);display:inline-block;width:64px;font-variant-numeric:tabular-nums}
svg{display:block;width:100%;height:200px}svg text{fill:var(--ink2);font-size:12px}
#tip{position:fixed;pointer-events:none;background:var(--surface);color:var(--ink);border:1px solid var(--line);border-radius:6px;padding:6px 10px;font-size:13px;display:none;box-shadow:0 2px 8px #0003}
</style>
</head>
<body>
<header><h1>LogGuard live</h1><span id="job">Waiting for data</span><span id="link" class="st" role="status"></span></header>
<main>
  <section class="card kpi"><b id="k1">-</b><span>Phase</span></section>
  <section class="card kpi"><b id="k2">-</b><span>Elapsed</span></section>
  <section class="card kpi"><b id="k3">-</b><span>Log lines processed</span></section>
  <section class="card kpi"><b id="k4">-</b><span id="k4l">Lines per second</span></section>
  <section class="card kpi"><b id="k5">-</b><span>Nodes alive</span></section>
  <section class="card kpi"><b id="k6">-</b><span id="k6l">Alerts</span></section>
  <section class="card w12"><h2 id="ph">Progress</h2><div class="track"><i id="bar"></i></div><div class="cells" id="cells"></div><div class="legend" id="leg"></div></section>
  <section class="card w8"><h2>Speed, million lines per second (mean of the last 2 s)</h2><svg id="ch" viewBox="0 0 800 200" preserveAspectRatio="none" role="img" aria-label="Processing speed over time"></svg></section>
  <section class="card w4"><h2>Events</h2><div class="scroll" id="ev" style="max-height:200px"></div></section>
  <section class="card w12"><h2>Nodes</h2><div class="scroll"><table><thead><tr><th>Node</th><th>State</th><th class="n">Threads</th><th class="n">Work done</th><th class="n">In progress</th><th class="n">Lines</th><th class="n">Share</th><th>Detail</th></tr></thead><tbody id="nodes"></tbody></table></div></section>
  <section class="card w12"><h2 id="alh">Alerts, newest first</h2><div class="scroll"><table><thead><tr><th>Severity</th><th>Rule</th><th>Subject</th><th>Detail</th><th class="n">At</th></tr></thead><tbody id="al"></tbody></table></div></section>
</main>
<div id="tip"></div>
<script>
const $=i=>document.getElementById(i),col=i=>`var(--s${i%8+1})`;
const fmt=n=>n>=1e9?(n/1e9).toFixed(2)+'B':n>=1e6?(n/1e6).toFixed(2)+'M':n>=1e4?(n/1e3).toFixed(1)+'K':Math.round(n).toLocaleString('en-GB');
const el=(t,txt,c)=>{const e=document.createElement(t);if(txt!==undefined)e.textContent=txt;if(c)e.className=c;return e};
const dot=(c,txt)=>{const s=el('span',undefined,'st'),i=el('i');i.style.background=c;s.append(i,txt);return s};
const Q=location.search;document.documentElement.className=(Q.includes('light')||(!Q.includes('dark')&&!matchMedia('(prefers-color-scheme:dark)').matches)?'light':'dark')+(Q.includes('embed')?' embed':'');
let raw=[],hist=[],last=null,job='',shown='';
const STATE={alive:['var(--good)','Alive'],suspected:['var(--warn)','\u25b2 Suspected'],dead:['var(--crit)','\u2715 Lost'],finished:['var(--good)','\u2713 Finished']};
const SEV={CRITICAL:['var(--crit)','CRITICAL'],HIGH:['var(--serious)','HIGH'],MEDIUM:['var(--warn)','MEDIUM']};
function chart(){
  const s=$('ch'),W=s.clientWidth||800,H=200,L=44,R=64,T=10,B=24;s.setAttribute('viewBox',`0 0 ${W} ${H}`);
  if(hist.length<2){s.innerHTML='';return}
  const x0=hist[0].t,x1=hist[hist.length-1].t,m=Math.max(...hist.map(h=>h.v),1e-6);
  const p=10**Math.floor(Math.log10(m)),top=[1,2,2.5,5,10].map(k=>k*p).find(k=>k>=m);
  const X=t=>L+(t-x0)/(x1-x0||1)*(W-L-R),Y=v=>T+(1-v/top)*(H-T-B);
  let o='';for(const f of[0,.5,1])o+=`<line x1="${L}" x2="${W-R}" y1="${Y(top*f)}" y2="${Y(top*f)}" stroke="var(--line)"/><text x="${L-6}" y="${Y(top*f)+4}" text-anchor="end">${+(top*f).toPrecision(3)}</text>`;
  const d=hist.map((h,i)=>(i?'L':'M')+X(h.t).toFixed(1)+' '+Y(h.v).toFixed(1)).join('');
  const e=hist[hist.length-1];
  o+=`<path d="${d}L${X(x1)} ${Y(0)}L${X(x0)} ${Y(0)}Z" fill="var(--s1)" opacity=".1"/><path d="${d}" fill="none" stroke="var(--s1)" stroke-width="2" stroke-linejoin="round"/>`;
  o+=`<circle cx="${X(e.t)}" cy="${Y(e.v)}" r="5" fill="var(--s1)" stroke="var(--surface)" stroke-width="2"/><text x="${X(e.t)+10}" y="${Y(e.v)+4}">${e.v.toFixed(2)}</text>`;
  o+=`<text x="${L}" y="${H-6}">${x0.toFixed(1)} s</text><text x="${W-R}" y="${H-6}" text-anchor="end">${x1.toFixed(1)} s</text><line id="xh" y1="${T}" y2="${H-B}" stroke="var(--ink2)" visibility="hidden"/>`;
  s.innerHTML=o;
  s.onmousemove=ev=>{const r=s.getBoundingClientRect(),t=x0+(ev.clientX-r.left-L)/(W-L-R)*(x1-x0);const h=hist.reduce((a,b)=>Math.abs(b.t-t)<Math.abs(a.t-t)?b:a);
    const q=$('xh');if(q){q.setAttribute('x1',X(h.t));q.setAttribute('x2',X(h.t));q.setAttribute('visibility','visible')}
    const tip=$('tip');tip.textContent=`${h.t.toFixed(1)} s: ${h.v.toFixed(2)} M lines/s`;tip.style.display='block';tip.style.left=ev.clientX+14+'px';tip.style.top=ev.clientY+14+'px'};
  s.onmouseleave=()=>{$('tip').style.display='none';const q=$('xh');if(q)q.setAttribute('visibility','hidden')};
}
function show(d){
  if(!d.title)return;
  i)LGD",
R"LGD(f(d.job!==job||(last&&d.elapsed<last.elapsed-0.5)){hist=[];raw=[];last=null;job=d.job}
  const pct=d.total?d.done/d.total*100:0;
  $('job').textContent=d.title+(d.role?`, ${d.role}, epoch ${d.epoch}`:'');
  $('k1').textContent=d.phase;$('k2').textContent=d.elapsed.toFixed(1)+' s';$('k3').textContent=fmt(d.lines);
  if(d.phase!=='done'&&(!last||d.elapsed>last.elapsed)){raw.push({t:d.elapsed,n:d.lines});const f=raw.find(x=>x.t>=d.elapsed-2);if(d.elapsed-f.t>.2)hist.push({t:d.elapsed,v:Math.max(0,(d.lines-f.n)/(d.elapsed-f.t)/1e6)});if(hist.length>600)hist.shift();if(raw.length>700)raw.shift()}
  last={elapsed:d.elapsed,lines:d.lines};
  $('k4').textContent=d.elapsed>0?fmt(d.lines/d.elapsed):'-';$('k4l').textContent='Mean lines per second';
  const nd=d.nodes||[],al=nd.filter(n=>n.state!=='dead').length;$('k5').textContent=`${al} of ${nd.length}`;
  $('k6').textContent=fmt(d.n_alerts||0);$('k6l').textContent=`Alerts, ${fmt(d.n_critical||0)} critical`;
  $('ph').textContent=d.total?`Progress: ${d.done} of ${d.total} ${d.unit}`:'Progress: continuous stream';$('bar').style.width=(d.total?pct:100)+'%';
  const c=$('cells'),ts=d.tstate||'',ow=d.towner||[];
  while(c.children.length<ts.length)c.append(el('i'));while(c.children.length>ts.length)c.lastChild.remove();
  const nm=i=>nd[i]?nd[i].name:'-';
  for(let i=0;i<ts.length;i++){const e=c.children[i],s=ts[i];e.className=s==='r'?'run':'';e.style.background=s==='.'?'':col(ow[i]);e.title=`${d.unit} ${i}: ${s==='d'?'done by '+nm(ow[i]):s==='r'?'running on '+nm(ow[i]):'waiting'}`}
  const lg=$('leg');lg.replaceChildren(...nd.map((n,i)=>{const s=el('span'),k=el('i');k.style.background=col(i);s.append(k,n.name);return s}));
  const tot=nd.reduce((a,n)=>a+n.lines,0)||1;
  $('nodes').replaceChildren(...nd.map(n=>{const r=el('tr'),st=STATE[n.state]||STATE.alive,q=el('td');q.append(dot(st[0],st[1]));
    r.append(el('td',n.name),q,el('td',n.threads||'-','n'),el('td',n.done,'n'),el('td',n.busy,'n'),el('td',fmt(n.lines),'n'),el('td',Math.round(n.lines/tot*100)+'%','n'),el('td',n.info||'','muted'));return r}));
  $('ev').replaceChildren(...(d.events||[]).slice().reverse().map(e=>{const r=el('div');r.append(el('time',e.t.toFixed(2)+' s'),(e.level==='bad'?'\u2715 ':e.level==='good'?'\u2713 ':'')+e.msg);return r}));
  const key=(d.n_alerts||0)+'/'+(d.n_critical||0)+d.job;
  if(key!==shown){shown=key;$('al').replaceChildren(...(d.alerts||[]).slice().reverse().map(a=>{const r=el('tr'),s=SEV[a.sev]||SEV.HIGH,q=el('td');q.append(dot(s[0],s[1]));
    r.append(q,el('td',a.rule),el('td',a.subject),el('td',a.info,'muted'),el('td',a.t.toFixed(2)+' s','n'));return r}))}
  chart();
}
async function tick(){
  try{const r=await fetch('/api/status',{cache:'no-store'});show(await r.json());$('link').replaceChildren(dot('var(--good)','Connected'))}
  catch(e){$('link').replaceChildren(dot('var(--crit)','\u2715 No answer from the coordinator'))}
  setTimeout(tick,250);
}
tick();
</script>
</body>
</html>
)LGD",
nullptr};
