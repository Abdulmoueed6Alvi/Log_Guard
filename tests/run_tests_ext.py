"""Tests of the extended system.  python tests/run_tests_ext.py [group ...]
groups: rules mapreduce stream failover slownet dashboard panel gpu real spark        (default: all but spark)
Each group writes to its own directory, so groups may run at the same time."""
import hashlib, json, os, subprocess, sys, time, urllib.request
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(ROOT)
sys.path[:0] = ["scripts", "tests"]
import siem_reference as ref
from cluster import BIN, EXE, free_port
from mr_cluster import local, run_mr
from stream_cluster import run_stream
D = os.path.join("..", "data"); S1 = ",".join(os.path.join(D, f"siem1M_{k}.log") for k in ("ssh", "web")); S12 = S1.replace("1M", "12M")
SSH = os.path.join("..", "tools", "ssh_dataset", "x", "SSH.log"); CX = ["--syslog-year", "2017", "--syslog-first-month", "12"]
res = []
def check(n, ok, d=""): res.append(ok); print(("PASS " if ok else "FAIL ") + n + (f"  [{d}]" if d else ""), flush=True)
rd = lambda p: open(p, "rb").read()
def tmp(g): p = os.path.join("results", "tmp", "t_" + g); os.makedirs(p, exist_ok=True); return p

def rules():
    import make_edge
    t = tmp("rules"); d, want = make_edge.write(t); o = os.path.join(t, "o.txt")
    for th in (1, 8):
        local(d, o, th); got = ref.report_keys(o); check(f"hand-computed answers, {th} thread(s)", got == want, "" if got == want else str(set(got) ^ set(want)))
    check("reference agrees with the hand-computed answers", ref.alerts(d.split(",")) == want)
    check("3 malformed lines counted", "malformed=3" in rd(o).decode())
    local(S1, o, 1); a = rd(o); check("reference on 2M generated lines", ref.report_keys(o) == ref.alerts(S1.split(",")))
    for th in (2, 8, 24): local(S1, o, th); check(f"parallel == sequential, {th} threads", rd(o) == a)

def mapreduce():
    t = tmp("mr"); b, o = os.path.join(t, "b.txt"), os.path.join(t, "o.txt"); local(S12, b, 24); a = rd(b); k = dict(log_dir=t)
    for n, r, mb in ((1, 48, 64), (2, 48, 64), (3, 48, 64), (3, 1, 256), (3, 200, 16)):
        run_mr(S12, o, n, 8, extra=["--reducers", str(r), "--task-mb", str(mb)], **k); check(f"{n} nodes, {r} reducers, {mb} MB tasks", rd(o) == a)
    s = run_mr(S12, o, 3, 8, node_extra={1: ["--die-after-maps", "4"]}, **k); check("node crash in the map phase", rd(o) == a and s["maps_redone"] > 0, f"{s['maps_redone']} finished maps redone")
    s = run_mr(S12, o, 3, 8, node_extra={2: ["--die-in-reduce"]}, **k); check("node crash in the reduce phase", rd(o) == a and s["losses"] == 1, f"{s['maps_redone']} finished maps redone")
    s = run_mr(S12, o, 3, 8, node_extra={2: ["--hang-after-sec", "0.3"]}, **k); check("frozen node", rd(o) == a and s["losses"] == 1)
    s = run_mr(S12, o, 3, 8, node_extra={0: ["--die-after-maps", "2"], 1: ["--die-in-reduce"]}, **k); check("two of three nodes lost", rd(o) == a and s["losses"] == 2)

def stream():
    t = tmp("stream"); b, o = os.path.join(t, "b.txt"), os.path.join(t, "o.txt"); local(S1, b, 8); a = ref.report_keys(b); k = dict(log_dir=t)
    same = lambda: ref.report_keys(o) == a
    for n in (1, 2, 3): run_stream(S1, o, n, rate=0, **k); check(f"stream == batch, {n} detector(s)", same())
    r = run_stream(S1, o, 3, rate=500000, kill=1, **k); check("detector crash", same() and r["losses"] == 1, f"{r['events_replayed']} events replayed")
    r = run_stream(S1, o, 3, rate=500000, freeze=1, **k); check("frozen detector", same() and r["losses"] == 1)
    r = run_stream(S1, o, 3, rate=500000, det_extra={0: ["--die-after-batches", "100"], 2: ["--die-after-batches", "300"]}, **k); check("two of three detectors lost", same() and r["losses"] == 2)
    f = os.path.join(t, "live.log"); src = open(S1.split(",")[0], "rb").read(6_000_000); src = src[:src.rfind(b"\n") + 1]   # growing file, torn lines
    open(f, "wb").write(src[:1000]); p = free_port(); q = dict(stderr=subprocess.DEVNULL)
    ST = os.path.join(BIN, "lg_stream" + EXE)
    det = subprocess.Popen([ST, "detector", "--bind", "127.0.0.1", "--port", str(p)], **q)
    ag = subprocess.Popen([ST, "agent", "--detectors", f"127.0.0.1:{p}", "--data", f, "--follow", "--idle-exit-sec", "1.5", "--out", o], stdout=subprocess.PIPE, **q)
    with open(f, "ab") as h:
        for i in range(1000, len(src), 300_007): h.write(src[i:i + 300_007]); h.flush(); time.sleep(0.03)
    ag.wait(30); det.wait(5); local(f, b, 1); check("--follow on a growing file", ref.report_keys(o) == ref.report_keys(b) and len(ref.report_keys(o)) > 0)

def failover():
    from ha_cluster import run_ha
    t = tmp("ha"); big = os.path.join(D, "auth_48M.log"); H = "31ad100565d2"; o = os.path.join(t, "o.txt")
    h = lambda r: hashlib.sha256(rd(r["report"])).hexdigest()[:12] == H
    r = run_ha(big, o, log_dir=t); check("no fault: primary writes, standby stands down", h(r) and r["standby_exit"] == 0)
    r = run_ha(big, o, fault="kill", log_dir=t); check("primary killed: standby finishes the job", h(r) and r["replicated_in"] > 0, f"takeover {r['t_takeover']} s")
    r = run_ha(big, o, fault="kill", kill_worker_too=True, log_dir=t); check("primary and one worker killed", h(r))
    r = run_ha(big, o, fault="freeze", thaw_after=3.0, worker_extra=["--slow", "4"], log_dir=t)
    check("primary frozen, wakes up later: only one report", h(r) and r["old_primary_exit"] == 5 and not r["old_primary_wrote_report"])

def dashboard():
    t = tmp("dash"); p, h = free_port(), free_port(); d = os.path.join(D, "auth_1M.log"); q = dict(stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
    c = subprocess.Popen([os.path.join(BIN, "lg_coord" + EXE), "--data", d, "--port", str(p), "--bind", "127.0.0.1", "--expect", "1", "--out", os.path.join(t, "o.txt"), "--http", str(h), "--http-linger", "4"], **q)
    time.sleep(0.5); u = f"http://127.0.0.1:{h}"
    w = subprocess.Popen([os.path.join(BIN, "lg_worker" + EXE), "--coord", f"127.0.0.1:{p}", "--data", d, "--name", '<b>"x'], **q); w.wait(20); time.sleep(0.5)
    s = json.load(urllib.request.urlopen(u + "/api/status")); check("status is valid JSON and complete", s["phase"] == "done" and s["done"] == s["total"] and s["lines"] == 1000000)
    check("hostile worker name arrives as plain text", s["nodes"][0]["name"] == '<b>"x'); check("page is served", b"LogGuard live" in urllib.request.urlopen(u + "/").read())
    try: urllib.request.urlopen(urllib.request.Request(u + "/", data=b"x")); ok = False
    except urllib.error.HTTPError as e: ok = e.code == 405
    check("POST is refused", ok); c.wait(20)
    p, h = free_port(), free_port(); o = os.path.join(t, "m.txt"); MR = os.path.join(BIN, "lg_mr" + EXE)
    c = subprocess.Popen([MR, "coord", "--data", S12, "--port", str(p), "--bind", "127.0.0.1", "--expect", "3", "--out", o, "--http", str(h), "--http-linger", "4"], **q)
    ws = [subprocess.Popen([MR, "node", "--coord", f"127.0.0.1:{p}", "--data", S12, "--threads", "4", "--name", f"n{i}"] + (["--die-after-maps", "4"] if i == 1 else []), **q) for i in range(3)]
    for w in ws: w.wait(60)
    time.sleep(0.5); s = json.load(urllib.request.urlopen(f"http://127.0.0.1:{h}/api/status")); n = len(ref.report_keys(o))
    check("shuffle job with a lost node: page totals equal the report", s["phase"] == "done" and s["lines"] == 24_000_000 and s["n_alerts"] == n and any(x["state"] == "dead" for x in s["nodes"]), f"{s['lines']} lines, {s['n_alerts']} and {n} alerts"); c.wait(20)

def slownet():
    from slow_link import SlowLink
    t = tmp("slow"); d = os.path.join(D, "auth_12M.log"); b = os.path.join(t, "b.txt")
    subprocess.run([os.path.join(BIN, "lg_seq" + EXE), "--data", d, "--out", b], check=True, capture_output=True)
    def go(**k):
        p = free_port(); L = SlowLink(p, **k); o = os.path.join(t, "o.txt")
        if os.path.exists(o): os.remove(o)
        c = subprocess.Popen([os.path.join(BIN, "lg_coord" + EXE), "--data", d, "--port", str(p), "--bind", "127.0.0.1", "--expect", "2", "--task-mb", "32", "--out", o], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        w = [subprocess.Popen([os.path.join(BIN, "lg_worker" + EXE), "--coord", f"127.0.0.1:{q}", "--data", d, "--threads", "4", "--name", n] + (["--slow", "6"] if n == "near" else []), stderr=subprocess.DEVNULL) for n, q in (("near", p), ("far", L.port))]
        try: j = json.loads(c.communicate(timeout=40)[0].splitlines()[-1])
        except subprocess.TimeoutExpired: c.kill(); c.communicate(); return None
        finally:
            for x in w: x.kill()
            L.close()
        return j if rd(o) == rd(b) else None
    j = go(); check("worker behind a slow link (2 MB/s): same report, not declared dead", j and j["failures"] == 0, j and f"{j['t_total']} s")
    j = go(stall_after=5_000_000); # a fast PC redoes the silent node's work before the 3 s timeout: then the node is only suspected, never declared dead
    check("link stalls in the middle of a result: job still finishes", j and j["failures"] + j["suspects"] >= 1, j and f"{j['t_total']} s, {j['suspects']} suspected, {j['failures']} lost")

def panel():
    """The control panel from a private copy of the kit. Its ports are moved by 2000, so an open panel does not disturb it."""
    import shutil, urllib.error
    t = tmp("panel"); os.makedirs(os.path.join(t, "bin"), exist_ok=True); port = free_port(); U = f"http://127.0.0.1:{port}"
    for f in os.listdir(BIN):
        if f.endswith(".dll") or f in [x + EXE for x in ("lg_ui", "lg_coord", "lg_worker", "lg_mr", "lg_stream", "lg_seq", "lg_gen", "lg_gensiem")]: shutil.copy2(os.path.join(BIN, f), os.path.join(t, "bin"))
    def req(path, body=None, **h):
        try: r = urllib.request.urlopen(urllib.request.Request(U + path, None if body is None else "&".join(f"{k}={v}" for k, v in body.items()).encode(), h), timeout=20); return r.status, r.read().decode()
        except urllib.error.HTTPError as e: return e.code, e.read().decode()
    post = lambda path, **b: (lambda r: (r[0], json.loads(r[1])["error"]))(req(path, b, **{"X-LogGuard": "1"}))
    state = lambda: json.loads(req("/api/state")[1])
    def until(f, sec=60):
        e = time.time() + sec
        while time.time() < e:
            s = state()
            if f(s): return s
            time.sleep(0.2)
        raise TimeoutError(str(s)[:600])
    def job(**k):
        n = len(state()["rows"]); c, e = post("/api/job/start", **k)
        if c != 200: raise RuntimeError(e)
        s = until(lambda s: not s["job"]["running"]); return s["rows"][-1] if len(s["rows"]) > n else {"correct": 0, "losses": -1, "note": s["job"]["note"]}
    def look(k, lost):   # what the page shows must add up: steps, time line, answer check
        s = json.loads(req("/api/status")[1]); c = state()["check"]; ok = all(x["state"] == "done" for x in s["steps"]) and c["state"] == "done" and c["ok"] and c["a"] == c["b"]
        if k["kind"] != "stream":
            sp = s["spans"]; good = [x for x in sp if x[6] == "d"]; ok = ok and sorted(x[0] for x in good) == list(range(s["total"])) and sum(x[7] for x in good) == s["lines"] and all(0 <= x[2] <= x[3] <= s["elapsed"] + 0.01 for x in sp) and any(x[6] in "xo" for x in sp) == bool(lost)
        check("  steps, time line and answer check add up", ok)
    ui = subprocess.Popen([os.path.abspath(os.path.join(t, "bin", "lg_ui" + EXE)), "--no-browser", "--port", str(port), "--port-shift", "2000", "--auth-lines", "6000000", "--siem-lines", "3000000"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        time.sleep(1); post("/api/settings", lan=0, me=1)
        check("page is served", "LogGuard" in req("/")[1]); check("command without the page's header, or for another host name, is refused", req("/api/job/stop", {})[0] == 403 and req("/api/state", Host="evil.example")[0] == 403)
        check("log names cannot leave the log folder", req("/api/log?f=../config")[0] == 404)
        if not state()["data"]["ready"]: post("/api/data", create=1); until(lambda s: s["data"]["ready"] or s["data"]["error"], 90)
        check("data is prepared from the page", state()["data"]["ready"])
        bad = [post("/api/job/start", **b)[0] for b in ({"kind": "x", "nodes": 3}, {"kind": "batch", "nodes": 9}, {"kind": "failover", "nodes": 1}, {"kind": "batch", "nodes": 1, "crash": 1})]; check("impossible jobs are refused", bad == [409] * 4)
        for name, k, lost in (("batch, 3 nodes", dict(kind="batch", nodes=3), 0), ("batch, slowed down, node crash", dict(kind="batch", nodes=3, crash=2, slow=1), 1), ("batch after that crash", dict(kind="batch", nodes=3), 0),
                              ("shuffle, node crash", dict(kind="shuffle", nodes=3, crash=3), 1), ("stream, node crash", dict(kind="stream", nodes=3, crash=3, rate=500000), 1)):
            r = job(**k); look(k, lost); check("job from the page: " + name, r["correct"] == 1 and r["losses"] == lost, f"{r.get('t')} s, {r['losses']} lost {r['note']}")
        r = job(kind="failover", nodes=2); s = json.loads(req("/api/status")[1]); check("failover on 2 nodes: right report, third node stays out", r["correct"] == 1 and {x["name"] for x in s["nodes"]} == {"PC1", "PC2"}, r["note"])
        post("/api/job/start", kind="stream", nodes=3, rate=100000); time.sleep(1.5); post("/api/job/stop"); s = until(lambda s: not s["job"]["running"], 15); check("stop ends a running job", True, s["job"]["note"])
        ids = subprocess.run(["powershell", "-NoProfile", "-Command", f"(Get-CimInstance Win32_Process -Filter 'ParentProcessId={ui.pid}' | Where-Object Name -like 'lg_*').ProcessId"], capture_output=True, text=True).stdout.split()
        ui.kill(); ui.wait(); time.sleep(1); left = [i for i in ids if i in subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout.replace('"', "").replace("\n", ",").split(",")]
        check("closing the panel ends every node program", len(ids) >= 10 and not left, f"{len(ids)} programs")
    finally:
        if ui.poll() is None: ui.kill()

def gpu():
    t = tmp("gpu"); o, b = os.path.join(t, "g.txt"), os.path.join(t, "b.txt"); env = dict(os.environ)
    env.setdefault("LG_NVRTC", os.path.abspath(r"..\tools\pyenv\Lib\site-packages\nvidia\cu13\bin\x86_64\nvrtc64_130_0.dll"))
    import make_edge; e = make_edge.write(t)[0].split(",")[0]
    for f, c in ((e, 256), (os.path.join(D, "auth_1M.log"), 256), (os.path.join(D, "auth_1M.log"), 1), (os.path.join(D, "auth_12M.log"), 100), (os.path.join(D, "auth_48M.log"), 256)):
        subprocess.run([os.path.join(BIN, "lg_gpu" + EXE), "--data", f, "--out", o, "--chunk-mb", str(c)], env=env, check=True, capture_output=True)
        subprocess.run([os.path.join(BIN, "lg_par" + EXE), "--data", f, "--out", b, "--threads", "24"], check=True, capture_output=True)
        check(f"GPU == CPU, {os.path.basename(f)}, {c} MB chunks", rd(o) == rd(b))

def real():
    t = tmp("real"); a, o = os.path.join(t, "a.txt"), os.path.join(t, "o.txt"); local(SSH, a, 1, CX); k = ref.report_keys(a)
    check("Loghub SSH log: reference agrees", ref.alerts([SSH], 2017, 12) == k, f"{len(k)} alerts")
    run_mr(SSH, o, 3, 4, extra=CX + ["--task-mb", "4"], log_dir=t); check("Loghub: 3 nodes == sequential", rd(o) == rd(a))
    run_stream(SSH, o, 3, rate=0, extra=CX, log_dir=t); check("Loghub: stream == batch", ref.report_keys(o) == k)

def spark():
    t = tmp("spark"); o, b = os.path.join(t, "s.txt"), os.path.join(t, "b.txt"); f = os.path.join(D, "auth_1M.log")
    import glob
    env = dict(os.environ, JAVA_HOME=os.path.abspath(glob.glob("../tools/jdk/jdk-17*")[0]))
    subprocess.run([os.path.abspath("../tools/pyenv/Scripts/python.exe"), "spark/spark_logguard.py", "--data", f, "--out", o], env=env, check=True, capture_output=True)
    subprocess.run([os.path.join(BIN, "lg_seq" + EXE), "--data", f, "--out", b], check=True, capture_output=True); check("Spark == lg_seq on 1M lines", rd(o) == rd(b))

if __name__ == "__main__":
    for g in sys.argv[1:] or ["rules", "mapreduce", "stream", "failover", "slownet", "dashboard", "panel", "gpu", "real"]: print("--", g); globals()[g]()
    print(f"{sum(res)}/{len(res)} passed"); sys.exit(0 if all(res) else 1)
