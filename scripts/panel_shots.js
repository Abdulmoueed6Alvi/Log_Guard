// Screenshots of the control panel for the report. Needs Chrome, a running panel and its nodes.
//   node scripts/panel_shots.js <out-dir> [chrome.exe]
const { spawn } = require("child_process"), fs = require("fs"), os = require("os"), path = require("path");
const out = process.argv[2], exe = process.argv[3] || "C:/Program Files/Google/Chrome/Application/chrome.exe", U = "http://127.0.0.1:8070/";
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
(async () => {
  const prof = fs.mkdtempSync(path.join(os.tmpdir(), "lgshot"));
  const c = spawn(exe, ["--headless=new", "--remote-debugging-port=0", "--user-data-dir=" + prof, "--no-first-run", "about:blank"], { stdio: ["ignore", "ignore", "pipe"] });
  const port = await new Promise((r) => { let b = ""; c.stderr.on("data", (d) => { b += d; const m = /127\.0\.0\.1:(\d+)/.exec(b); if (m) r(m[1]); }); });
  const tab = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find((t) => t.type === "page");
  const ws = new WebSocket(tab.webSocketDebuggerUrl); await new Promise((r) => (ws.onopen = r));
  let id = 0; const wait = {}; ws.onmessage = (m) => { const d = JSON.parse(m.data); if (wait[d.id]) wait[d.id](d.result || d.error); };
  const cmd = (method, params = {}) => new Promise((r) => { wait[++id] = r; ws.send(JSON.stringify({ id, method, params })); });
  const js = async (e) => (await cmd("Runtime.evaluate", { expression: e, awaitPromise: true, returnByValue: true })).result.value;
  const size = (h) => cmd("Emulation.setDeviceMetricsOverride", { width: 1110, height: h, deviceScaleFactor: 2, mobile: false });
  const shot = async (n) => { fs.writeFileSync(path.join(out, n + ".png"), Buffer.from((await cmd("Page.captureScreenshot", { format: "png" })).data, "base64")); console.log(n); };
  const open = async (p, h) => { await size(h); await js(`location.hash='${p}'`); await sleep(1800); };
  await cmd("Emulation.setEmulatedMedia", { features: [{ name: "prefers-color-scheme", value: "light" }] });
  await size(1000); await cmd("Page.navigate", { url: U + "#run" }); await sleep(3000);
  await js("document.getElementById('menu').click()"); await sleep(500);   // narrow sidebar: larger text on paper
  await js(`document.querySelector('input[name=kind][value=batch]').click();document.querySelector('input[name=n][value="3"]').click();if(!slow.checked)slow.click();crash.value='3';crash.dispatchEvent(new Event('change',{bubbles:true}));go.click()`);
  for (let i = 0; i < 100; i++) { const s = JSON.parse(await js("fetch('/api/status').then(r=>r.text())")); if (s.phase !== "done" && s.done > 34 && s.done < 60 && (s.nodes || []).some((n) => n.state === "dead")) break; await sleep(150); }
  await sleep(250); await shot("ui_run");
  for (let i = 0; i < 100 && (await js("S.job.running")); i++) await sleep(300);
  await sleep(1500); await shot("ui_done"); await open("nodes", 740); await shot("ui_nodes"); await open("results", 1080); await shot("ui_results"); await open("data", 640); await shot("ui_data");
  ws.close(); c.kill(); await sleep(800); fs.rmSync(prof, { recursive: true, force: true, maxRetries: 5 });
})();
