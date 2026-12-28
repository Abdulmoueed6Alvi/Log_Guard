// Reads every measured value used in the reports.
const fs = require("fs");
const R = "../logguard_siem/results/ext/", R3 = "../logguard/results/part3/";
const load = (n) => JSON.parse(fs.readFileSync(R + n + ".json", "utf8"));
const median = (v) => { const s = [...v].sort((a, b) => a - b), m = s.length >> 1; return s.length % 2 ? s[m] : (s[m - 1] + s[m]) / 2; };
const stat = (rows, f = "t") => { if (!rows.length) throw new Error("no rows for " + f); const v = rows.map((r) => r[f]); return { med: median(v), min: Math.min(...v), max: Math.max(...v), n: v.length }; };
function csv(path) {
  const split = (l) => l.match(/("([^"]|"")*"|[^,]*)(,|$)/g).slice(0, -1).map((x) => x.replace(/,$/, "").replace(/^"|"$/g, "").replace(/""/g, '"'));
  const lines = fs.readFileSync(path, "utf8").replace(/^\ufeff/, "").trim().split(/\r?\n/), head = split(lines[0]);
  return lines.slice(1).map((l) => { const v = split(l), o = {}; head.forEach((h, i) => (o[h] = v[i] === "" || isNaN(+v[i]) ? v[i] : +v[i])); return o; });
}
const eng = load("engines"), mr = load("mapreduce"), abl = load("ablation"), str = load("stream"), fo = load("failover"), q = load("quality"), real = load("real");
module.exports = {
  fs, median, stat, csv,
  E: (d, n) => stat(eng.filter((r) => r.data === d && r.engine === n)),
  Ed: (d, n, k) => median(eng.filter((r) => r.data === d && r.engine === n && r.detail && r.detail[k] !== undefined).map((r) => r.detail[k])),
  M: (n, f) => stat(mr.filter((r) => r.config === n), f), S: (n, f) => stat(str.filter((r) => r.config === n), f), F: (n, f) => stat(fo.filter((r) => r.config === n), f),
  AB: (k, r) => abl.find((x) => x.sites === k && x.rule === r), Q: (r) => q.rules.find((x) => x.rule === r), real,
  st: csv(R3 + "summary_strong.csv"), wk: csv(R3 + "summary_weak.csv"), ft: csv(R3 + "summary_fault.csv"), nd: csv(R3 + "summary_node.csv"),
  f2: (x) => (+x).toFixed(2), f3: (x) => (+x).toFixed(3), f1: (x) => (+x).toFixed(1), n0: (x) => Math.round(x).toLocaleString("en-GB"),
};
