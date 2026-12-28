// generated from web/panel.html, do not edit
static const char* const PANEL_HTML[] = {
R"LGD(<!DOCTYPE html>
<html lang="en-GB">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>LogGuard control panel</title>
<style>
:root{color-scheme:light;--page:#f6f6f5;--surface:#fff;--ink:#191919;--ink2:#5f5f5f;--line:#e4e4e2;--hover:#efefed;--accent:#1b6ac4;--on:#fff;--good:#0a7d1c;--warn:#8a5a00;--bad:#c22f2f;--soft:#e8f0fb;--goodbg:#e7f5e9;--badbg:#fbeaea;--warnbg:#fbf2de}
:root.dark{color-scheme:dark;--page:#111;--surface:#191919;--ink:#efefef;--ink2:#a6a6a6;--line:#2e2e2e;--hover:#242424;--accent:#5ea6f5;--on:#0b1420;--good:#4fc862;--warn:#e0a93b;--bad:#f27777;--soft:#1a2a3d;--goodbg:#15291a;--badbg:#331c1c;--warnbg:#2e2513}
*{box-sizing:border-box}
html,body{height:100%}
body{margin:0;background:var(--page);color:var(--ink);font:14px/1.5 "Segoe UI",system-ui,sans-serif;display:flex;overflow:hidden}
h1{font-size:22px;line-height:1.3;margin:0;font-weight:600}h2{font-size:15px;margin:0 0 4px;font-weight:600}p{margin:0}
.sub{color:var(--ink2)}
:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
svg.i{width:20px;height:20px;flex:none;fill:none;stroke:currentColor;stroke-width:1.7;stroke-linecap:round;stroke-linejoin:round}
/* sidebar */
#side{width:232px;flex:none;background:var(--surface);border-right:1px solid var(--line);display:flex;flex-direction:column;transition:width .2s ease,transform .2s ease;overflow:hidden;z-index:20}
#brand{height:60px;display:flex;align-items:center;gap:12px;padding:0 20px;font-weight:600;font-size:16px;white-space:nowrap}
#side nav{padding:8px 12px;display:grid;gap:2px}
#side a{display:flex;align-items:center;gap:12px;min-height:40px;padding:0 10px;border-radius:6px;color:var(--ink2);text-decoration:none;white-space:nowrap}
#side a:hover{background:var(--hover);color:var(--ink)}#side a[aria-current]{background:var(--soft);color:var(--accent);font-weight:600}
#foot{margin-top:auto;border-top:1px solid var(--line);padding:12px;display:grid;gap:2px}
#foot button{justify-content:flex-start;padding:0 10px;gap:12px;border:0;background:none;color:var(--ink2);width:100%;white-space:nowrap}#foot button:hover{background:var(--hover);color:var(--ink)}
.rail #side{width:64px}.rail #side span{opacity:0;pointer-events:none}
#shade{display:none;position:fixed;inset:0;background:#0007;z-index:15}
#col{flex:1;min-width:0;display:flex;flex-direction:column}
#top{height:60px;flex:none;display:flex;align-items:center;gap:12px;padding:0 24px 0 12px;background:var(--surface);border-bottom:1px solid var(--line)}
#where{margin-left:auto;display:flex;gap:16px;color:var(--ink2);white-space:nowrap;overflow:hidden}
main{flex:1;overflow:auto;padding:24px}
.page{max-width:1240px;margin:0 auto;display:grid;gap:16px}.page[hidden]{display:none}
.head{display:flex;flex-wrap:wrap;gap:12px;align-items:flex-end;justify-content:space-between}
.card{background:var(--surface);border:1px solid var(--line);border-radius:8px;padding:20px;min-width:0}
.grid{display:grid;gap:16px;grid-template-columns:repeat(3,minmax(0,1fr))}
.row{display:flex;flex-wrap:wrap;gap:16px 24px;align-items:flex-end}
/* controls */
button,.btn{font:inherit;font-weight:600;min-height:40px;padding:0 16px;border-radius:6px;border:1px solid var(--line);background:var(--surface);color:var(--ink);cursor:pointer;display:inline-flex;align-items:center;justify-content:center;gap:8px;text-decoration:none}
button:hover,.btn:hover{background:var(--hover)}button:disabled{opacity:.5;cursor:not-allowed}
.pri{background:var(--accent);border-color:var(--accent);color:var(--on)}.pri:hover:not(:disabled){background:var(--accent);filter:brightness(1.1)}
.stop{color:var(--bad);border-color:var(--bad)}.icon{width:40px;padding:0;border:0;background:none}
label.f{display:grid;gap:4px;font-weight:600;font-size:13px}
input[type=text],select{font:inherit;min-height:40px;padding:0 12px;border:1px solid var(--line);border-radius:6px;background:var(--surface);color:var(--ink);min-width:170px}
fieldset{border:0;margin:0;padding:0;min-width:0}legend{font-weight:600;font-size:13px;padding:0;margin-bottom:4px}
.seg{display:inline-flex;border:1px solid var(--line);border-radius:6px;overflow:hidden}.seg label{position:relative;cursor:pointer}
.seg input{position:absolute;opacity:0;inset:0;width:100%;height:100%;margin:0;cursor:pointer}
.seg span{display:flex;align-items:center;min-height:38px;min-width:44px;justify-content:center;padding:0 14px;border-right:1px solid var(--line)}.seg label:last-child span{border:0}
.seg input:checked+span{background:var(--soft);color:var(--accent);font-weight:600}.seg input:focus-visible+span{outline:2px solid var(--accent);outline-offset:-3px}.seg input:disabled+span{opacity:.45}
.jobs{display:grid;gap:12px;grid-template-columns:repeat(4,minmax(0,1fr));margin:0 0 20px}
.jobs label{position:relative;cursor:pointer}.jobs input{position:absolute;opacity:0}
.jobs div{height:100%;border:1px solid var(--line);border-radius:8px;padding:14px 16px}.jobs div b{display:block;margin-bottom:2px}.jobs div:hover{background:var(--hover)}
.jobs input:checked+div{border-color:var(--accent);box-shadow:inset 0 0 0 1px var(--accent);background:var(--soft)}.jobs input:focus-visible+div{outline:2px solid var(--accent);outline-offset:2px}
.chk{display:flex;align-items:center;gap:8px;min-height:40px}.chk input{width:18px;height:18px;accent-color:var(--accent)}
.err{color:var(--bad);font-weight:600}
.note{border-radius:8px;padding:12px 16px;display:flex;flex-wrap:wrap;gap:8px 16px;align-items:center;border:1px solid var(--line);background:var(--surface)}
.note.good{background:var(--goodbg)}.note.bad{background:var(--badbg)}.note.warn{background:var(--warnbg)}.note[hidden],[hidden]{display:none!important}
.tag{display:inline-flex;align-items:center;gap:6px;white-space:nowrap;font-weight:600}.tag::before{content:"";width:9px;height:9px;border-radius:50%;background:currentColor}
.g{color:var(--good)}.b{color:var(--bad)}.w{color:var(--warn)}.m{color:var(--ink2)}
.steps{list-style:none;margin:12px 0 0;padding:0;display:grid}.steps li{display:flex;flex-wrap:wrap;gap:8px 16px;align-items:center;padding:10px 0;border-top:1px solid var(--line)}.steps li>div{flex:1;min-width:220px}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}th{position:sticky;top:0;background:var(--surface);text-align:left;font-size:13px;color:var(--ink2);z-index:1}
th,td{padding:9px 14px 9px 0;border-bottom:1px solid var(--line);vertical-align:top}.n{text-align:right}td.nw{white-space:nowrap}
th button{all:unset;cursor:pointer;font-weight:600;padding:4px 0}th button:focus-visible{outline:2px solid var(--accent)}
.scroll{overflow:auto;max-height:62vh}
iframe{border:0;width:100%;height:900px;display:block}
pre{margin:12px 0 0;padding:14px;background:var(--page);border:1px solid var(--line);border-radius:6px;overflow:auto;height:56vh;font:12.5px/1.5 Consolas,monospace;white-space:pre-wrap;overflow-wrap:anywhere}
.kv{display:grid;grid-template-columns:auto 1fr;gap:4px 16px;margin:12px 0}.kv dt{color:var(--ink2)}.kv dd{margin:0;overflow-wrap:anywhere}
dialog{border:1px solid var(--line);border-radius:10px;background:var(--surface);color:var(--ink);padding:24px;max-width:440px}dialog::backdrop{background:#0008}dialog .row{justify-content:flex-end;margin-top:20px;gap:12px}
#toast{position:fixed;right:24px;bottom:24px;z-index:40;display:grid;gap:8px;max-width:min(420px,calc(100vw - 48px))}#toast .note{box-shadow:0 4px 16px #0004}
.spin{width:16px;height:16px;border:2px solid var(--line);border-top-color:var(--accent);border-radius:50%;animation:s 1s linear infinite;flex:none}@keyframes s{to{transform:rotate(1turn)}}
.meter{display:inline-flex;align-items:center;gap:8px;white-space:nowrap}.meter i{width:64px;height:8px;border-radius:4px;background:var(--line);overflow:hidden}.meter i b{display:block;height:100%;background:var(--accent);transition:width .4s}
.cmp{display:grid;grid-template-columns:auto auto auto 1fr;gap:2px 20px;font-variant-numeric:tabular-nums)LGD",
R"LGD(}.cmp code,.cmd{font:13px/1.5 Consolas,monospace}.cmd{display:block;margin-top:4px;color:var(--ink2);overflow-wrap:anywhere}
#con{height:260px;margin:12px 0 0}.tabs{display:flex;flex-wrap:wrap;gap:4px}.tabs button{min-height:36px;border:0;background:none;color:var(--ink2);padding:0 12px}.tabs button[aria-selected=true]{background:var(--soft);color:var(--accent)}
.prog{height:8px;border-radius:4px;background:var(--line);overflow:hidden;margin-top:6px;max-width:420px}.prog i{display:block;height:100%;background:var(--accent);transition:width .4s}
.hb{display:grid;grid-template-columns:auto 1fr auto auto;gap:10px 14px;align-items:center;margin-top:12px;max-width:820px}.hb i{display:block;height:18px;border-radius:0 4px 4px 0;background:var(--accent);min-width:2px}.hb i.base{background:var(--ink2)}.hb b{text-align:right;font-variant-numeric:tabular-nums}
@media (max-width:1240px){.meter{display:none!important}}
@media (max-width:640px){.cmp{grid-template-columns:auto auto}}
@media (max-width:1100px){.jobs{grid-template-columns:repeat(2,minmax(0,1fr))}.grid{grid-template-columns:1fr}}
@media (max-width:1023px){#side{position:fixed;inset:0 auto 0 0;transform:translateX(-100%);visibility:hidden}.open #side{transform:none;visibility:visible}.open #shade{display:block}.rail #side{width:232px}.rail #side span{opacity:1}#top{padding-right:12px}main{padding:16px}}
@media (max-width:560px){.jobs{grid-template-columns:1fr}#where .m{display:none}.card{padding:16px}label.f,label.f select,label.f input{width:100%}}
@media (prefers-reduced-motion:reduce){*{transition:none!important;animation-duration:3s!important}}
</style>
</head>
<body>
<aside id="side">
  <div id="brand"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z"/><path d="M8.5 12l2.5 2.5 4.5-5"/></svg><span>LogGuard</span></div>
  <nav aria-label="Main" id="nav">
    <a href="#run" title="Run a job"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><path d="M7 4l13 8-13 8z"/></svg><span>Run a job</span></a>
    <a href="#nodes" title="Nodes"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="4" width="18" height="6" rx="1.5"/><rect x="3" y="14" width="18" height="6" rx="1.5"/><path d="M7 7h.01M7 17h.01"/></svg><span>Nodes</span></a>
    <a href="#data" title="Data"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><ellipse cx="12" cy="5.5" rx="8" ry="2.5"/><path d="M4 5.5v13c0 1.4 3.600 2.5 8 2.5s8-1.100 8-2.5v-13M4 12c0 1.4 3.600 2.5 8 2.5s8-1.100 8-2.5"/></svg><span>Data</span></a>
    <a href="#results" title="Results"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><path d="M4 20V4M4 20h16M9 16v-5M14 16V7M19 16v-3"/></svg><span>Results</span></a>
    <a href="#logs" title="Logs"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><path d="M5 6h14M5 12h14M5 18h9"/></svg><span>Logs</span></a>
  </nav>
  <div id="foot">
    <button id="theme" title="Change theme"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="8"/><path d="M12 4v16a8 8 0 0 0 0-16z" fill="currentColor"/></svg><span>Change theme</span></button>
    <button id="quit" title="Shut down"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><path d="M12 4v8M7 7a7 7 0 1 0 10 0"/></svg><span>Shut down</span></button>
  </div>
</aside>
<div id="shade"></div>
<div id="col">
  <div id="top"><button class="icon" id="menu" aria-controls="side"><svg class="i" viewBox="0 0 24 24" aria-hidden="true"><path d="M4 7h16M4 12h16M4 17h16"/></svg></button><div id="where" role="status"></div></div>
  <main id="main" tabindex="-1">
    <div class="page"><div class="note bad" id="gone" hidden><b>The control panel program does not answer.</b><span>Start LogGuard.bat again. This page reconnects by itself.</span></div></div>

    <section class="page" id="p-run">
      <div class="head"><div><h1>Run a job</h1><p class="sub">Choose a job, start it and watch the nodes work.</p></div></div>
      <div class="card" id="todo" hidden><h2>Before the first job</h2><ul class="steps" id="steps"></ul></div>
      <form class="card" id="form">
        <fieldset><legend>Job</legend><div class="jobs" id="kinds"></div></fieldset>
        <div class="row">
          <fieldset><legend>Nodes</legend><div class="seg" id="ncount"></div></fieldset>
          <label class="f" id="fcrash">Crash during the job<select id="crash"></select></label>
          <label class="f" id="frate">Input rate<select id="rate"><option value="50000">50,000 lines/s</option><option value="100000">100,000 lines/s</option><option value="200000">200,000 lines/s</option><option value="300000" selected>300,000 lines/s</option><option value="1000000">1 million lines/s</option><option value="0">As fast as possible</option></select></label>
          <label class="chk" id="fslow"><input type="checkbox" id="slow" checked>Slow down on this PC, for viewing</label>
          <div style="margin-left:auto;display:flex;gap:12px"><button type="button" class="stop" id="stop" hidden>Stop job</button><button class="pri" id="go">Start job</button></div>
        </div>
        <p class="sub" id="hint" style="margin-top:12px"></p>
      </form>
      <div class="note" id="res" hidden role="status"></div>
      <div class="card" id="chk" hidden><h2>Answer check</h2><p class="sub" id="ckt"></p><div class="cmp" id="ckv" style="margin-top:8px"></div></div>
      <iframe id="live" title="Live view of the job"></iframe>
      <div class="card" id="out" hidden><h2>What the programs report</h2><p class="sub">Started by the panel with this command:</p><code class="cmd" id="cmd"></code>
        <div class="tabs" role="tablist" aria-label="Program" id="tabs" style="margin-top:12px"></div><pre id="con" tabindex="0" aria-label="Output of the chosen program"></pre></div>
    </section>

    <section class="page" id="p-nodes" hidden>
      <div class="head"><div><h1>Nodes</h1><p class="sub">The programs that do the work, on this PC or on several PCs.</p></div></div>
      <form class="card" id="cfg" novalidate>
        <div class="row">
          <fieldset><legend>Cluster</legend><div class="seg"><label><input type="radio" name="lan" value="0"><span>This PC only</span></label><label><input type="radio" name="lan" value="1"><span>Several PCs</span></label></div></fieldset>
          <fieldset class="net"><legend>This PC is</legend><div class="seg" id="me"></div></fieldset>
          <button class="pri" id="save" style="margin-left:auto">Save</button>
        </div>
        <div class="row net" style="margin-top:16px" id="ips"></div>
        <p class="sub net" style="margin-top:12px" id="myip"></p>
        <p class="err" id="cfgerr" role="alert" hidden></p>
      </form>
      <div class="note net" id="fw"><div style="flex:1;min-width:240px"><b>Windows Firewall: </b><span id="fwt"></span></div><button id="fwb" type="button"></button></div>
      <div class="grid" id="pcs"></div>
    </section>

    <section class="page" id="p-data" hidden>
      <div class="head"><div><h1>Data</h1><p class="sub">Every PC makes the same log files itself, so nothing large crosses the network.</p></div><button class="pri" id="mk">Create data</button></div>
      <div class="note" id="dstat" role="status"></div>
      <div class="card" id="dsc" hidden><h2>Steps</h2><ul class="steps" id="dsteps"></ul></div>
      <div class="card scroll"><table><thead><tr><th>File</th><th>Content</th><th class="n">Lines</th><th class="n">Size</th></tr></thead><tbody id="files"></tbody></table></div>
      <div class="card"><h2>Correct answers</h2><p class="sub">Each report is compared with the report of the one-thread program. These times are also the basis of the speed-up.</p><dl class="kv" id="base"></dl></div>
    </section>

    <section class="page" id="p-results" hidden>
      <div class="head"><div><h1>Results</h1><p class="sub">Every finished job, checked against the correct answer.</p></div><div class="row" style="gap:12px"><label class="f">Show<select id)LGD",
R"LGD(="filter"><option value="">All jobs</option></select></label><a class="btn" href="/api/results.csv" id="csv">Download table (CSV)</a></div></div>
      <div class="card" id="best" hidden><div class="head"><div><h2>Fastest run per number of nodes</h2><p class="sub">Full speed only: slowed-down runs and runs with a crash are left out.</p></div><label class="f">Job<select id="bk"><option value="batch">Failed logins</option><option value="shuffle">All rules</option></select></label></div><div class="hb" id="bars"></div></div>
      <div class="card scroll" id="rtab"><table><thead><tr id="rh"></tr></thead><tbody id="rows"></tbody></table></div>
      <div class="card" id="rnone"><h2>No results yet</h2><p class="sub">Finished jobs appear here.</p><p style="margin-top:12px"><a class="btn" href="#run">Run a job</a></p></div>
    </section>

    <section class="page" id="p-logs" hidden>
      <div class="head"><div><h1>Logs</h1><p class="sub">What the programs on this PC report.</p></div><label class="f">Program<select id="lf"></select></label></div>
      <div class="card"><pre id="lt" tabindex="0" aria-label="Log text"></pre></div>
    </section>

    <section class="page" id="p-none" hidden><h1>Page not found</h1><p><a class="btn" href="#run">Go to Run a job</a></p></section>
  </main>
</div>
<div id="toast" role="alert"></div>
<dialog id="dlg" aria-labelledby="dt"><h2 id="dt"></h2><p id="dm" class="sub"></p><div class="row"><button id="dn">Cancel</button><button id="dy" class="pri"></button></div></dialog>
<script>
const $=i=>document.getElementById(i),root=document.documentElement;
const el=(t,txt,c)=>{const e=document.createElement(t);if(txt!==undefined)e.textContent=txt;if(c)e.className=c;return e};
const int=n=>Math.round(n).toLocaleString('en-GB'),gb=n=>(n/1e9).toFixed(2)+' GB',sec=t=>t.toFixed(2)+' s';
const get=k=>{try{return localStorage.getItem(k)}catch(e){return null}},put=(k,v)=>{try{localStorage.setItem(k,v)}catch(e){}};
const KIND={batch:['Failed logins','Counts failed logins and finds brute-force attackers.'],shuffle:['All rules','SSH and web logs together, with a shuffle between the nodes.'],stream:['Real time','Alerts appear while the log is being read.'],failover:['Coordinator crash','The coordinator is killed and PC2 takes over.']};
let S=null,prevRun=false,shownRes='',editing=false,busy=false,sortK='when',sortD=-1;

/* theme and sidebar */
function theme(t){root.className=t;put('lg-theme',t);const f=$('live');if(f.dataset.t!==t){f.dataset.t=t;f.src='/live?embed&'+t}}
theme(get('lg-theme')||(matchMedia('(prefers-color-scheme:dark)').matches?'dark':'light'));
$('theme').onclick=()=>theme(root.className==='dark'?'light':'dark');
const wide=matchMedia('(min-width:1024px)'),B=document.body;
function menu(){const o=wide.matches?!B.classList.contains('rail'):B.classList.contains('open');$('menu').setAttribute('aria-expanded',o);$('menu').setAttribute('aria-label',o?'Collapse sidebar':'Expand sidebar')}
function shut(f){if(B.classList.contains('open')){B.classList.remove('open');menu();if(f)$('menu').focus()}}
if(get('lg-rail')==='1')B.classList.add('rail');
$('menu').onclick=()=>{if(wide.matches)put('lg-rail',B.classList.toggle('rail')?'1':'0');else if(B.classList.toggle('open'))setTimeout(()=>$('nav').querySelector('a').focus(),210);menu()};
$('shade').onclick=()=>shut(true);addEventListener('keydown',e=>{if(e.key==='Escape')shut(true)});wide.onchange=()=>{B.classList.remove('open');menu()};menu();
const PAGES=['run','nodes','data','results','logs'];
function route(){const h=location.hash.slice(1)||'run',p=PAGES.includes(h)?h:'none';for(const x of[...PAGES,'none'])$('p-'+x).hidden=x!==p;
  $('nav').querySelectorAll('a').forEach(a=>a.hash==='#'+p?a.setAttribute('aria-current','page'):a.removeAttribute('aria-current'));
  document.title=(p==='none'?'Page not found':$('p-'+p).querySelector('h1').textContent)+' - LogGuard';shut(false);$('main').scrollTop=0;if(p==='nodes')editing=false;if(S)draw();if(p==='logs')log()}
addEventListener('hashchange',route);

/* talking to the program */
function toast(m,c){const t=el('div',m,'note '+(c||'good'));$('toast').append(t);setTimeout(()=>t.remove(),c==='bad'?8000:4000)}
async function post(path,o,btn){
  if(busy)return false;busy=true;if(btn)btn.disabled=true;
  try{const r=await fetch(path,{method:'POST',headers:{'X-LogGuard':'1'},body:Object.entries(o||{}).map(([k,v])=>k+'='+v).join('&')}),j=await r.json();if(!r.ok)throw new Error(j.error||'The request failed.');return true}
  catch(e){post.err=e.message==='Failed to fetch'?'The control panel program does not answer.':e.message;return false}
  finally{busy=false;if(btn)btn.disabled=false;await poll()}
}
const act=async(p,o,b,ok)=>{const r=await post(p,o,b);if(r){if(ok)toast(ok)}else if(post.err)toast(post.err,'bad');return r};
function ask(t,m,y){$('dt').textContent=t;$('dm').textContent=m;$('dy').textContent=y;const d=$('dlg');d.returnValue='';d.showModal();$('dn').focus();return new Promise(r=>{$('dy').onclick=()=>d.close('y');$('dn').onclick=()=>d.close('');d.onclose=()=>r(d.returnValue==='y')})}

/* run page */
for(const k in KIND){const l=el('label'),i=el('input'),d=el('div');i.type='radio';i.name='kind';i.value=k;i.checked=k==='batch';d.append(el('b',KIND[k][0]),el('span',KIND[k][1],'sub'));l.append(i,d);$('kinds').append(l);$('filter').append(new Option(KIND[k][0],k))}
const seg=(box,name,vals,sel)=>{for(const[v,t]of vals){const l=el('label'),i=el('input');i.type='radio';i.name=name;i.value=v;i.checked=v===sel;l.append(i,el('span',t));$(box).append(l)}};
seg('ncount','n',[1,2,3].map(i=>[String(i),String(i)]),'3');seg('me','me',[1,2,3].map(i=>[String(i),'PC'+i]),'1');
for(const i of[1,2,3]){const l=el('label',`IP address of PC${i}`+(i===3?' (optional)':''),'f'),x=el('input');x.type='text';x.id='ip'+i;x.placeholder='192.168.1.1'+i;x.autocomplete='off';x.inputMode='decimal';l.append(x);$('ips').append(l)}
const val=n=>document.querySelector(`input[name=${n}]:checked`).value,nodesReady=()=>!S.lan||S.pcs[0].on&&S.me===1;
function formState(){
  const k=val('kind'),nr=document.getElementsByName('n');nr[0].disabled=k==='failover';if(k==='failover'&&nr[0].checked)nr[1].checked=true;
  const have=S&&S.lan?S.pcs.filter(p=>p.ip).length:3;for(let i=0;i<3;i++){if(i>=have)nr[i].disabled=true;else if(i)nr[i].disabled=false}
  if(document.querySelector('input[name=n]:checked').disabled)nr[Math.max(1,have-1)].checked=true;
  const n=+val('n'),c=$('crash'),old=c.value,opts=[['0','No crash']];if(n>1)for(let i=1;i<=n;i++)if(!(k==='stream'&&S&&S.lan&&i>1))opts.push([String(i),'PC'+i+' crashes']);
  const key=JSON.stringify(opts);if(c.dataset.k!==key){c.dataset.k=key;c.replaceChildren(...opts.map(o=>new Option(o[1],o[0])));c.value=opts.some(o=>o[0]===old)?old:'0'}
  $('fcrash').hidden=k==='failover';$('frate').hidden=k!=='stream';$('fslow').hidden=k!=='batch';
  const r=+$('rate').value,L=S?S.data.siem_lines*2:0;
  $('hint').textContent=k==='batch'?($('slow').checked?'Slowed down so that you can follow it. Clear the tick to measure the real speed.':'Runs at full speed and may be over in about a second.'):k==='shuffle'?'This job takes only a second or two. The result stays on the page.':k==='stream'?(r?`About ${Math.max(1,Math.round(L/r))} s for ${int(L)} lines.`:'Runs as fast as the nodes allow.')+(S&&S.lan?' If the delay keeps growing, the network is too slow for this rate: choose a lower one. To show a crash, switch PC2 or PC3 off on its own panel.':''):'The coordinator on PC1 is killed after 8 results. The standby on PC2 finishes the job.';
}
$('form').onchange=formState;
$('form').onsubmit=e=>{e.preventDefault();const k=val('kind');act('/api/job/start',{kind:k,nodes:val('n'),crash:$('fcrash').hidden?0:$('crash').value||0,rate:$('rate').value,slow:k==='batch'&&$('slow').checked?1:0},$('go'))};
$('stop').onclick=()=>act('/api/job/stop',{},$('stop'),'The job was stopped.');

/* nodes page */
$('cfg').oninput=()=>{editing=true;netVis()};
const netVis=()=>{const l=val)LGD",
R"LGD(('lan')==='1';document.querySelectorAll('.net').forEach(x=>x.hidden=!l)};
$('cfg').onsubmit=async e=>{e.preventDefault();const o={lan:val('lan'),me:val('me')};for(const i of[1,2,3])o['ip'+i]=$('ip'+i).value.trim().replace(/[^0-9.]/g,'x');
  const ok=await post('/api/settings',o,$('save'));$('cfgerr').hidden=ok;if(ok){editing=false;toast('Settings saved.');draw()}else{$('cfgerr').textContent=post.err;const m=/PC(\d)/.exec(post.err);if(m&&o.lan==='1')$('ip'+m[1]).focus()}};
$('fwb').onclick=async()=>{const o=!S.firewall;if(o||await ask('Close the firewall again?','Other PCs can then no longer reach LogGuard on this PC.','Close it'))act('/api/firewall',{open:o?1:0},$('fwb'),o?'The firewall is open for LogGuard on this network.':'The firewall rule was removed.')};
async function power(i,on){if(!on&&S.job.running&&!await ask(`Switch PC${i} off now?`,'A job is running. The other nodes take over its work.','Switch off'))return;act('/api/node',{n:i,on:on?1:0})}
const PN={worker:'Failed logins',ha:'Coordinator crash job',mr:'All rules',detector:'Real time',standby:'Standby coordinator'};
function nodes(){
  if(!editing){document.querySelector(`input[name=lan][value="${S.lan?1:0}"]`).checked=true;document.querySelector(`input[name=me][value="${S.me}"]`).checked=true;for(const i of[1,2,3])$('ip'+i).value=S.pcs[i-1].ip}
  netVis();$('myip').textContent=S.ips.length?`The address of this PC (${S.host}) is ${S.ips.join(' or ')}. Enter the same addresses on every PC.`:'This PC is not connected to a network.';
  $('fw').className='note net '+(S.firewall?'':'warn');$('fwt').textContent=S.firewall?'open for LogGuard, for PCs of this network only.':'the LogGuard rule is not set. Other PCs may not reach this PC. Windows asks for your permission.';$('fwb').textContent=S.firewall?'Close again':'Open for LogGuard';
  const key=JSON.stringify([S.pcs.map(p=>({...p,programs:p.programs.map(x=>({...x,mem:Math.round(x.mem/1048576)}))})),S.lan,S.me,S.data.exists,S.job.running]);if($('pcs').dataset.k===key)return;$('pcs').dataset.k=key;const f=document.activeElement&&document.activeElement.dataset.pc;
  $('pcs').replaceChildren(...S.pcs.map((p,k)=>{const i=k+1,c=el('div',undefined,'card'),h=el('div',undefined,'head'),d=el('dl',undefined,'kv'),none=S.lan&&!p.local&&!p.ip;
    h.append(el('h2','PC'+i+(S.lan&&p.local?' (this PC)':'')),el('span',none?'Not used':p.on?'On':'Off','tag '+(none?'m':p.on?'g':'b')));c.append(h);
    if(S.lan)d.append(el('dt','Address'),el('dd',p.ip||'-'));if(p.local){d.append(el('dt','Threads'),el('dd',p.threads));for(const x of p.programs){const s=el('dd');s.append(el('span',x.up?'Ready':'Starting','tag '+(x.up?'g':'w')));if(x.up)s.append(el('div',`process ${x.pid}, ${Math.round(x.mem/1048576)} MB of memory`,'sub'));d.append(el('dt',PN[x.name]||x.name),s)}}
    c.append(d);
    if(p.local){const b=el('button',p.on?'Switch off':'Switch on',p.on?'stop':'pri');b.type='button';b.dataset.pc=i;b.disabled=!S.data.exists;b.onclick=()=>power(i,!p.on);c.append(b);if(!S.data.exists){const n=el('p','Create the data first.','sub');n.style.marginTop='8px';c.append(n)}}
    else if(!none)c.append(el('p',p.on?'Answers over the network.':'Does not answer. Open LogGuard on that PC, save the same addresses and switch it on.','sub'));
    return c}));
  if(f){const b=$('pcs').querySelector(`[data-pc="${f}"]`);if(b)b.focus()}
}

/* data page */
$('mk').onclick=async()=>{if(!S.data.exists||await ask('Create the data again?','The log files on this PC are replaced by identical new ones. This takes about 20 seconds.','Create again'))act('/api/data',{create:1},$('mk'))};
function data(){const d=S.data;$('mk').disabled=d.busy||S.job.running;$('mk').textContent=d.exists?'Create again':'Create data';
  const n=$('dstat');n.className='note '+(d.busy?'':d.error?'bad':d.ready?'good':'warn');n.replaceChildren();if(d.busy)n.append(el('span',undefined,'spin'));
  n.append(d.busy?d.stage:d.error?d.error:d.ready?'The data is ready.':`There is no data on this PC yet. About ${Math.ceil((d.auth_lines*107+d.siem_lines*226)/1e9)} GB are needed; ${gb(S.free)} are free.`);
  $('dsc').hidden=!d.steps.length;$('dsteps').replaceChildren(...d.steps.map((x,i)=>{const l=el('li'),b=el('div');b.append(el('div',`${i+1}. ${x.name}`));if(x.expect&&x.state!=='wait'){const k=x.state==='done'?1:Math.min(.99,x.written/x.expect),p=el('div',undefined,'prog'),q=el('i');q.style.width=k*100+'%';p.append(q);b.append(p,el('div',`${gb(x.written)} written`,'sub'))}
    l.append(b,el('span',x.state==='done'?`Done, ${x.sec.toFixed(1)} s`:x.state==='run'?`Running, ${x.sec.toFixed(1)} s`:x.state==='failed'?'Failed':'Waiting','tag '+(x.state==='done'?'g':x.state==='run'?'w':x.state==='failed'?'b':'m')));return l}));
  const L=[['Failed SSH logins',d.auth_lines],['SSH log for all rules',d.siem_lines],['Web server log for all rules',d.siem_lines]];
  $('files').replaceChildren(...d.files.map((f,i)=>{const r=el('tr');r.append(el('td',f.name),el('td',L[i][0]),el('td',f.size?int(L[i][1]):'-','n'),el('td',f.size?gb(f.size):'-','n'));return r}));
  $('base').replaceChildren(el('dt','Failed logins, one thread'),el('dd',d.t_seq?sec(d.t_seq):'-'),el('dt','All rules, one thread'),el('dd',d.t_siem?sec(d.t_siem):'-'))}

/* results page */
const COLS=[['when','Time'],['kind','Job'],['cluster','Cluster'],['nodes','Nodes',1],['t','Seconds',1],['sp','Speed-up',1],['alerts','Alerts',1],['correct','Answer'],['note','Note']];
for(const[k,t,n]of COLS){const h=el('th',undefined,n?'n':''),b=el('button',t);b.type='button';b.onclick=()=>{sortD=sortK===k?-sortD:k==='when'?-1:1;sortK=k;results(true)};h.dataset.k=k;h.append(b);$('rh').append(h)}
$('filter').onchange=()=>results(true);$('bk').onchange=()=>best();
function best(){const k=$('bk').value,R=S.rows.filter(r=>r.kind===k&&r.correct===1&&!r.losses&&r.base>0),any=S.rows.some(r=>(r.kind==='batch'||r.kind==='shuffle')&&r.correct===1&&!r.losses&&r.base>0);$('best').hidden=!any;if(!any)return;
  const L=[];if(R.length)L.push(['One thread',R[R.length-1].base,1,true]);for(const c of['one PC','network'])for(const n of[1,2,3]){const v=R.filter(r=>r.nodes===n&&r.cluster===c);if(v.length){const b=v.reduce((a,r)=>r.t<a.t?r:a);L.push([`${n} node${n>1?'s':''}, ${c}`,b.t,b.base/b.t])}}
  const m=Math.max(...L.map(l=>l[1]),.001);$('bars').replaceChildren(...L.flatMap(l=>{const i=el('i',undefined,l[3]?'base':'');i.style.width=l[1]/m*100+'%';return[el('span',l[0]),i,el('b',sec(l[1])),el('span',l[3]?'':l[2].toFixed(1)+' x','sub')]}));if(!L.length)$('bars').replaceChildren(el('span','No full-speed run of this job yet.','sub'))}
const answer=r=>el('span',r.correct===1?'Correct':r.correct===0?'Wrong':'Not checked','tag '+(r.correct===1?'g':r.correct===0?'b':'m'));
function results(force){const all=S.rows.map((r,i)=>({...r,i,sp:r.base&&r.t?r.base/r.t:0})),key=all.length+'';best();$('rtab').hidden=!all.length;$('rnone').hidden=!!all.length;$('csv').hidden=!all.length;if(!force&&$('rows').dataset.k===key)return;$('rows').dataset.k=key;
  $('rh').querySelectorAll('th').forEach(h=>h.setAttribute('aria-sort',h.dataset.k===sortK?(sortD>0?'ascending':'descending'):'none'));
  const v=all.filter(r=>!$('filter').value||r.kind===$('filter').value).sort((a,b)=>(a[sortK]<b[sortK]?-1:a[sortK]>b[sortK]?1:a.i-b.i)*sortD);
  $('rows').replaceChildren(...v.map(r=>{const t=el('tr'),q=el('td');q.append(answer(r));t.append(el('td',r.when,'nw'),el('td',(KIND[r.kind]||[r.kind])[0],'nw'),el('td',r.cluster,'nw'),el('td',r.nodes,'n'),el('td',r.t.toFixed(2),'n'),el('td',r.sp?r.sp.toFixed(1)+' x':'-','n'),el('td',int(r.alerts),'n'),q,el('td',r.note||'','sub'));return t}));
  if(!v.length){const t=el('tr'),d=el('td','No result for this job yet.','sub');d.colSpan=COLS.length;t.append(d);$('rows').append(t)}}

/* logs page */
async function log(){const f=$('lf').value,p=$('lt');if(!f||$('p-logs').hidden)return;try{const r=await fetch('/api/log?f='+f),t=await r.text(),end=p.scrollTop+p.clientHeight>p.scrollHeight-20;p.textContent=t.trim()||'This progr)LGD",
R"LGD(am has not written anything yet.';if(end)p.scrollTop=p.scrollHeight}catch(e){}}
$('lf').onchange=()=>{$('lt').scrollTop=0;log()};
function logs(){const o=[['job','Job (coordinator)']];S.pcs.forEach((p,i)=>p.programs.forEach(x=>o.push([`pc${i+1}_${x.name}`,`PC${i+1}: ${PN[x.name]||x.name}`])));for(const x of['data_auth','data_siem','ref_batch','ref_siem'])o.push([x,'Data: '+x]);
  const k=JSON.stringify(o),s=$('lf'),v=s.value;if(s.dataset.k!==k){s.dataset.k=k;s.replaceChildren(...o.map(a=>new Option(a[1],a[0])));if(o.some(a=>a[0]===v))s.value=v;log()}}

/* output of the programs, under the live view */
let tab='job';
const FP=h=>h?h.replace(/(.{4})(?=.)/g,'$1 '):'-';
function tabs(){const o=[['job','Coordinator']];if(S.job.kind){const p=S.job.kind==='batch'?'worker':S.job.kind==='failover'?'ha':S.job.kind==='shuffle'?'mr':'detector';S.pcs.forEach((x,i)=>{if(i<S.job.nodes&&x.programs.some(q=>q.name===p))o.push([`pc${i+1}_${p}`,'PC'+(i+1)])});if(S.job.kind==='failover'&&S.pcs[1].programs.length)o.push(['pc2_standby','Standby'])}
  if(!o.some(x=>x[0]===tab))tab='job';const k=JSON.stringify([o,tab]),t=$('tabs');if(t.dataset.k===k)return;t.dataset.k=k;t.replaceChildren(...o.map(([v,n])=>{const b=el('button',n);b.type='button';b.role='tab';b.setAttribute('role','tab');b.setAttribute('aria-selected',v===tab);b.onclick=()=>{tab=v;tabs();con()};return b}))}
async function con(){if($('p-run').hidden||$('out').hidden)return;try{const r=await fetch('/api/log?f='+tab),t=(await r.text()).trim()||'Nothing written yet.',p=$('con');if(p.textContent===t)return;const end=p.scrollTop+p.clientHeight>p.scrollHeight-24;p.textContent=t;if(end)p.scrollTop=p.scrollHeight}catch(e){}}
function checked(){const c=S.check;const ms=c.ms<1?'less than 1 ms':Math.round(c.ms)+' ms';$('chk').hidden=!c.state;if(!c.state)return;const k=JSON.stringify(c);if($('chk').dataset.k===k)return;$('chk').dataset.k=k;
  $('ckt').textContent=c.state==='running'?'Comparing the report with the result of the one-thread program ...':c.how==='bytes'?`Both reports were compared byte by byte in ${ms}.`:c.how==='alerts'?`Every alert (rule, attacker, first minute) was compared in ${ms}.`:`The fingerprint of the standby's report was compared in ${ms}.`;
  const v=c.state!=='done'?[]:[['This job',c.na,c.a],['Correct answer',c.nb,c.b]];$('ckv').replaceChildren(...v.flatMap(([n,z,h],i)=>[el('span',n),el('span',z?c.how==='alerts'?int(z)+' alerts':int(z)+' bytes':''),el('code','fingerprint '+FP(h)),i?el('span',c.ok?'Identical':'Different','tag '+(c.ok?'g':'b')):el('span')]))}
setInterval(con,700);

/* drawing */
function run(){const d=S.data,r=S.job.running;$('stop').hidden=!r;$('go').hidden=r;$('go').disabled=busy||!d.ready||!nodesReady();document.querySelectorAll('#form input,#form select').forEach(x=>{if(x.name!=='n')x.disabled=r});if(r)document.getElementsByName('n').forEach(x=>x.disabled=true);else formState();
  const st=[];if(!d.ready)st.push([d.busy?d.stage:'Create the log files on this PC.',d.busy?null:'Go to Data','#data']);if(S.lan&&S.me!==1)st.push(['Jobs are started on PC1. Switch this PC on and leave the panel open.','Go to Nodes','#nodes']);else if(S.lan&&!S.pcs[0].on)st.push(['Switch this PC on.','Go to Nodes','#nodes']);
  if(S.lan&&S.me===1)S.pcs.forEach((p,i)=>{if(i&&p.ip&&!p.on&&!r)st.push([`PC${i+1} does not answer yet. Switch it on there.`,'Go to Nodes','#nodes'])});
  const k=JSON.stringify(st);$('todo').hidden=!st.length;if($('steps').dataset.k!==k){$('steps').dataset.k=k;$('steps').replaceChildren(...st.map(s=>{const l=el('li');l.append(el('div',s[0]));if(s[1]){const a=el('a',s[1],'btn');a.href=s[2];l.append(a)}else l.append(el('span',undefined,'spin'));return l}))}
  const R=$('res'),last=S.rows[S.rows.length-1];
  if(r){R.hidden=true}else if(S.job.note){R.hidden=false;R.className='note '+(S.job.note==='stopped'?'warn':'bad');R.textContent=S.job.note==='stopped'?'The job was stopped before it finished.':S.job.note}
  else if(S.job.kind&&last){const key=last.when+last.kind+S.job.id;R.hidden=false;if(shownRes!==key){shownRes=key;R.className='note '+(last.correct?'good':'bad');R.replaceChildren(el('b',last.correct?'The answer is correct.':'The answer is wrong.'),el('span',`${KIND[last.kind][0]}: ${int(last.lines)} lines on ${last.nodes} node${last.nodes>1?'s':''} in ${sec(last.t)}`+(last.base?(last.t<last.base*.95?`, ${(last.base/last.t).toFixed(1)} times as fast as one thread`:`; one thread needs ${sec(last.base)}`):'')+'.'));if(last.note)R.append(el('span',last.note[0].toUpperCase()+last.note.slice(1)+'.','sub'));if(last.kind!=='stream'){const b=el('button','Replay slowly');b.type='button';b.onclick=()=>{const f=$('live'),d=f.contentDocument;$('main').scrollTo({top:$('main').scrollTop+f.getBoundingClientRect().top-68,behavior:'smooth'});if(d.getElementById('play').textContent!=='Pause')d.getElementById('play').click()};R.append(b)}if(last.kind!=='failover'){const a=el('a','Download report');a.href='/api/report?k='+last.kind;a.style.color='var(--accent)';R.append(a)}}}
  else R.hidden=true;
  if(prevRun&&!r&&$('p-run').hidden)toast(S.job.note?(S.job.note==='stopped'?'The job was stopped.':S.job.note):'The job has finished.',S.job.note?'bad':'good');prevRun=r;
  $('live').hidden=$('out').hidden=!S.job.kind;checked();if(S.job.kind){tabs();if($('cmd').textContent!==S.job.cmd)$('cmd').textContent=S.job.cmd}
  try{const w=$('live').contentWindow;if(w.setCheck)w.setCheck(S.check)}catch(e){}}
const meter=(n,p,t)=>{const m=el('span',undefined,'meter'),i=el('i'),b=el('b');b.style.width=Math.min(100,p)+'%';i.append(b);m.append(n,i,t);return m};
function draw(){const on=S.pcs.filter(p=>p.on).length;$('where').replaceChildren(el('span',S.lan?`Several PCs, this is PC${S.me}`:'This PC only','m'),el('span',`${on} node${on===1?'':'s'} on`,'tag '+(on?'g':'m')),el('span',S.job.running?KIND[S.job.kind][0]+' is running':'No job running','tag '+(S.job.running?'g':'m')),meter('Processor',S.sys.cpu,Math.round(S.sys.cpu)+'%'),meter('Memory',S.sys.ram_all?S.sys.ram_used/S.sys.ram_all*100:0,`${(S.sys.ram_used/2**30).toFixed(1)} of ${(S.sys.ram_all/2**30).toFixed(0)} GB`));
  run();if(!$('p-nodes').hidden)nodes();if(!$('p-data').hidden)data();if(!$('p-results').hidden)results();if(!$('p-logs').hidden)logs()}
let inPoll=null;
function poll(){return inPoll||(inPoll=(async()=>{try{S=await(await fetch('/api/state',{cache:'no-store'})).json();if(!$('gone').hidden){$('gone').hidden=true;$('cfgerr').hidden=true}draw()}catch(e){if(e instanceof TypeError&&/fetch/i.test(e.message)){$('gone').hidden=false;$('go').disabled=true}else throw e}finally{inPoll=null}})())}
$('quit').onclick=async()=>{if(await ask('Shut LogGuard down?','All nodes on this PC are switched off'+(S&&S.job.running?' and the running job ends.':'.'),'Shut down')){await post('/api/quit');toast('LogGuard was shut down.')}};
setInterval(()=>{try{const b=$('live').contentDocument.querySelector('main');if(b)$('live').style.height=b.offsetHeight+8+'px'}catch(e){}},500);
setInterval(log,1500);
(async function loop(){try{await poll()}finally{setTimeout(loop,600)}})();
route();
</script>
</body>
</html>
)LGD",
nullptr};
