"""Benchmarks of the extended system.  python scripts/bench_ext.py part [part ...]
parts: engines mapreduce ablation stream stream_affinity failover quality real      -> results/ext/<part>.json (every run is kept)"""
import glob, hashlib, json, os, statistics as stt, subprocess, sys, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(ROOT); sys.path[:0] = ["scripts", "tests"]
from cluster import BIN, EXE, run_cluster
from mr_cluster import local, run_mr
from stream_cluster import run_stream
from ha_cluster import run_ha
import siem_reference as ref
OUT = "results/ext"; T = "results/tmp/bench"; os.makedirs(OUT, exist_ok=True); os.makedirs(T, exist_ok=True)
A = lambda k: f"../data/auth_{k}.log"; S = "../data/siem12M_ssh.log,../data/siem12M_web.log"; o = T + "/o.txt"
sha = lambda p: hashlib.sha256(open(p, "rb").read()).hexdigest()
med = lambda v: round(stt.median(v), 4)

def power():
    if os.name == "nt":
        s = subprocess.run(["powershell", "-c", "(Get-CimInstance Win32_Battery).BatteryStatus"], capture_output=True, text=True).stdout.strip()
        assert s in ("2", ""), "on battery: results would be wrong"

def save(n, rows):
    json.dump(rows, open(f"{OUT}/{n}.json", "w"), indent=1)

def prog(n, *a, env=None):
    return json.loads(subprocess.run([os.path.join(BIN, n + EXE), *map(str, a)], capture_output=True, text=True, check=True, env=env).stdout.strip().split("\n")[-1])

def engines():
    env = dict(os.environ, LG_NVRTC=os.path.abspath("../tools/pyenv/Lib/site-packages/nvidia/cu13/bin/x86_64/nvrtc64_130_0.dll"))
    jenv = dict(os.environ, JAVA_HOME=os.path.abspath(glob.glob("../tools/jdk/jdk-17*")[0])); rows = []
    for d in ("12M", "48M"):
        f = A(d); prog("lg_seq", "--data", f, "--out", o); h = sha(o)
        v = {"sequential": lambda: prog("lg_seq", "--data", f, "--out", o)}
        for t in (8, 24): v[f"OpenMP, {t} threads"] = lambda t=t: prog("lg_par", "--data", f, "--out", o, "--threads", t, "--agg", "sharded")
        v["3 nodes x 8 threads"] = lambda: run_cluster(f, o, 3, 8, log_dir=T)[0]
        v["GPU"] = lambda: prog("lg_gpu", "--data", f, "--out", o, env=env)
        for _ in range(5):          # interleaved, so that a slow moment hits all versions alike
            for n, fn in v.items():
                if n == "sequential" and _ > 2: continue
                j = fn(); assert sha(o) == h, n; rows.append({"data": d, "engine": n, "t": j["t_total"], "detail": {k: x for k, x in j.items() if k.startswith("t_")}}); save("engines", rows)
        r = subprocess.run([os.path.abspath("../tools/pyenv/Scripts/python.exe"), "spark/spark_logguard.py", "--data", f, "--out", o, "--cores", "24", "--repeat", "4"], env=jenv, capture_output=True, text=True, check=True)
        j = json.loads([x for x in r.stdout.split("\n") if x.startswith("{")][0]); assert sha(o) == h
        rows.append({"data": d, "engine": "Spark, first run with start-up", "t": j["t_first_with_startup"]}); rows += [{"data": d, "engine": "Spark, warm", "t": x} for x in j["t_runs"][1:]]; save("engines", rows)
        for n in dict.fromkeys(r["engine"] for r in rows): print(d, n, med([r["t"] for r in rows if r["engine"] == n and r["data"] == d]), flush=True)

def mapreduce():
    local(S, o, 1); h = sha(o); rows = []
    def add(n, j, k=None): assert sha(o) == h, n; rows.append({"config": n, "t": j["t_total"], **{x: j.get(x) for x in ("t_map", "t_reduce", "shuffle_remote", "map_output", "input_bytes", "maps_redone", "sum_fetch")}}); save("mapreduce", rows)
    for r in range(5):
        if r < 3: add("sequential", local(S, o, 1))
        for t in (8, 24): add(f"OpenMP, {t} threads", local(S, o, t))
        for n in (1, 2, 3): add(f"{n} node" + "s" * (n > 1), run_mr(S, o, n, 8, log_dir=T))
        add("3 nodes, crash in map", run_mr(S, o, 3, 8, node_extra={2: ["--die-after-maps", "8"]}, log_dir=T)); add("3 nodes, crash in reduce", run_mr(S, o, 3, 8, node_extra={2: ["--die-in-reduce"]}, log_dir=T))
        add("3 nodes, one freezes", run_mr(S, o, 3, 8, node_extra={2: ["--hang-after-sec", "0.3"]}, log_dir=T))
    for n in dict.fromkeys(r["config"] for r in rows): print(n, med([r["t"] for r in rows if r["config"] == n]), flush=True)

def ablation():
    """Sites analyse only the log of their own servers (16 servers over K sites), without a shuffle."""
    f = S.split(",")[0]; local(f, o, 24); kv = lambda: {tuple(k.split("|")[:2]) for k in ref.report_keys(o)}; full = kv(); rows = []
    for K in (3, 8, 16):
        fs = [open(f"{T}/srv{i}.log", "wb", 1 << 20) for i in range(K)]
        for line in open(f, "rb"): fs[int(line[24:26]) % K].write(line)
        got = set()
        for i in range(K): fs[i].close(); local(f"{T}/srv{i}.log", o, 24); got |= kv(); os.remove(f"{T}/srv{i}.log")
        for r in ("BRUTE_SSH", "SLOW_SSH", "BOTNET", "LOGIN_AFTER"): rows.append({"sites": K, "rule": r, "with_shuffle": sum(k[0] == r for k in full), "without": sum(k[0] == r for k in full & got), "extra": sum(k[0] == r for k in got - full)})
    save("ablation", rows); [print(r) for r in rows]

def stream():
    local(S, o, 24); full = ref.report_keys(o); rows = []; P = T + "/s.txt"; s1 = S.replace("12M", "1M")
    def add(n, j, chk=True):
        if chk: assert ref.report_keys(P) == full, n
        rows.append({"config": n, **j}); save("stream", rows); print(n, {k: j[k] for k in ("lines_per_s", "lat_p50_ms", "lat_p99_ms", "lat_max_ms", "alert_p99_ms", "t_recover_ms", "events_replayed")}, flush=True)
    for r in range(3):
        for n in (1, 2, 3): add(f"max, {n} detector" + "s" * (n > 1), run_stream(S, P, n, rate=0, log_dir=T))
    for q in (100_000, 500_000, 1_000_000, 2_000_000, 3_000_000):
        add(f"rate {q}", run_stream(S, P, 3, rate=q, extra=["--max-lines", str(min(24_000_000, q * 8))], log_dir=T), False)
    for r in range(3):
        add("crash", run_stream(S, P, 3, rate=2_000_000, kill=1, kill_after=3, log_dir=T)); add("freeze", run_stream(S, P, 3, rate=2_000_000, freeze=1, kill_after=3, log_dir=T))

def stream_affinity():
    """Windows, i9-13980HX only: agent fixed to the fast cores (logical 0-15) or to the slow ones (16-31)."""
    import ctypes, stream_cluster as sc
    k = ctypes.windll.kernel32; k.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]; Popen = subprocess.Popen; mask = 0; rows = []
    class Pinned(Popen):
        def __init__(s, cmd, **kw):
            super().__init__(cmd, **kw)
            if cmd[1] == "agent": assert k.SetProcessAffinityMask(int(s._handle), mask)
    sc.subprocess.Popen = Pinned
    try:
        for _ in range(3):
            for n, mask in (("P-cores", 0xFFFF), ("E-cores", 0xFFFF0000)):
                j = run_stream(S, T + "/s.txt", 3, rate=0, log_dir=T); rows.append({"agent_on": n, **j}); save("stream_affinity", rows); print(n, j["lines_per_s"], flush=True)
    finally: sc.subprocess.Popen = Popen

def failover():
    f = A("48M"); rows = []; h = None
    for r in range(5):
        for n, k in (("no standby", dict(standby=False)), ("with standby", {}), ("primary killed", dict(fault="kill")), ("primary frozen", dict(fault="freeze"))):
            j = run_ha(f, o, log_dir=T, **k); x = sha(j["report"]); h = h or x; assert x == h, n
            rows.append({"config": n, "t": j["wall"] if n.startswith("primary") else j["t_total"], "t_takeover": j["t_takeover"], "replicated": j["replicated_in"], "repl_bytes": j["repl_bytes"]}); save("failover", rows)
    for n in dict.fromkeys(r["config"] for r in rows): print(n, med([r["t"] for r in rows if r["config"] == n]), med([r["t_takeover"] for r in rows if r["config"] == n]), flush=True)

def quality():
    local(S, o, 24); al = [k.split("|") for k in ref.report_keys(o)]; tr = [x.rstrip("\n").split("\t") for x in open("../data/siem12M_truth.tsv")]
    g = lambda k: {t[1] for t in tr if t[0] == k}; f = lambda r: {a[1] for a in al if a[0] == r}
    bad = g("fast") | g("slow") | g("bot") | g("weblogin") | g("webscan") | g("webinject"); rows = []
    for r, k in (("BRUTE_SSH", None), ("SLOW_SSH", "slow"), ("BOTNET", "botnet"), ("WEB_LOGIN", "weblogin"), ("WEB_SCAN", "webscan"), ("WEB_INJECT", "webinject"), ("LOGIN_AFTER", None), ("MULTI_VECTOR", None)):
        a = f(r); ok = a & (g("botnet") if r == "BOTNET" else bad)
        rows.append({"rule": r, "alerts": len(a), "false": len(a - ok), "injected": len(g(k)) if k else None, "found": len(a & g(k)) if k else None})
    c = {t[1]: (int(t[2]), int(t[3])) for t in tr if t[0] == "botnet"}
    from datetime import datetime
    d = [int((datetime.strptime(a[2], "%Y-%m-%dT%H:%M") - datetime(2026, 11, 1)).total_seconds()) // 3600 - c[a[1]][0] for a in al if a[0] == "BOTNET" and a[1] in c]
    save("quality", {"rules": rows, "botnet_hours_after_start": d}); [print(r) for r in rows]; print(sorted(d))

def real():
    f = "../tools/ssh_dataset/x/SSH.log"; C = ["--syslog-year", "2017", "--syslog-first-month", "12"]; q = {}
    for n, x in (("with", C), ("without", C + ["--no-repeats"])):
        local(f, o, 1, x); t = open(o).read().split("\n"); q[n] = {"line1": t[1], "line2": t[2], "alerts": ref.report_keys(o)}
    local(f, o, 1, C); q["t_seq"] = med([local(f, o, 1, C)["t_total"] for _ in range(5)]); q["top"] = sorted((x for x in open(o).read().split("[ALERTS]")[1].split("\n") if "SLOW" in x))
    save("real", q); print(q["with"]["line1"], q["with"]["line2"], q["without"]["line1"], q["without"]["line2"], q["top"])

if __name__ == "__main__":
    for p in sys.argv[1:]: power(); print("==", p, flush=True); globals()[p]()
