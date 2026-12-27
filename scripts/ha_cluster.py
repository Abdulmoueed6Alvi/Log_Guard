"""Primary + standby + N workers on this PC; optionally kill or freeze the primary.

  python scripts/ha_cluster.py --data ../data/auth_48M.log --fault kill --after 0.6
"""
import argparse, ctypes, json, os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cluster import BIN, EXE, free_port


def suspend(proc, on=True):
    """Freeze / thaw a process we started (a frozen PC keeps its sockets open)."""
    if os.name == "nt":
        h = ctypes.windll.kernel32.OpenProcess(0x0800, False, proc.pid)
        f = ctypes.windll.ntdll.NtSuspendProcess if on else ctypes.windll.ntdll.NtResumeProcess
        f(ctypes.c_void_p(h)); ctypes.windll.kernel32.CloseHandle(h)
    else:
        import signal
        proc.send_signal(signal.SIGSTOP if on else signal.SIGCONT)


def run_ha(data, out, workers=3, threads=8, fault=None, after=0.6, task_mb=64, standby=True, log_dir=None,
           worker_extra=None, thaw_after=None, kill_worker_too=False, failover_after=1.5, timeout=120):
    log_dir = log_dir or os.path.dirname(os.path.abspath(out))
    os.makedirs(log_dir, exist_ok=True)
    p1, p2 = free_port(), free_port()
    outs = [out + ".primary", out + ".standby"]
    for o in outs:
        if os.path.exists(o):
            os.remove(o)
    logs = [open(os.path.join(log_dir, f"ha_{n}.log"), "w") for n in ("primary", "standby")]
    base = [os.path.join(BIN, "lg_coord" + EXE), "--data", data, "--bind", "127.0.0.1", "--expect", str(workers), "--task-mb", str(task_mb)]
    prim = subprocess.Popen(base + ["--port", str(p1), "--out", outs[0]] + (["--ha", "--wait-standby"] if standby else []),
                            stdout=subprocess.PIPE, stderr=logs[0], text=True)
    procs = [prim]
    sb = None
    if standby:
        sb = subprocess.Popen(base + ["--port", str(p2), "--out", outs[1], "--standby-of", f"127.0.0.1:{p1}",
                                      "--failover-after", str(failover_after)], stdout=subprocess.PIPE, stderr=logs[1], text=True)
        procs.append(sb)
    ws = []
    for i in range(workers):
        wl = open(os.path.join(log_dir, f"ha_w{i+1}.log"), "w")
        addr = f"127.0.0.1:{p1}" + (f",127.0.0.1:{p2}" if standby else "")
        ws.append(subprocess.Popen([os.path.join(BIN, "lg_worker" + EXE), "--coord", addr, "--threads", str(threads), "--name", f"w{i+1}",
                                    "--data", data] + (worker_extra or []), stderr=wl, stdout=subprocess.DEVNULL))
    procs += ws
    plog = os.path.join(log_dir, "ha_primary.log")
    res = {}
    try:
        t0 = time.time()
        while "job started" not in open(plog).read():
            if time.time() - t0 > 60:
                raise RuntimeError("cluster did not start")
            time.sleep(0.01)
        t0 = time.time()
        if fault:
            time.sleep(after)
            prim.kill() if fault == "kill" else suspend(prim)
            if kill_worker_too:
                ws[0].kill()
            if thaw_after is not None:   # the frozen PC wakes up while the standby is leading
                import threading
                threading.Timer(thaw_after, suspend, (prim, False)).start()
            so, _ = sb.communicate(timeout=timeout)
            res = json.loads(so) if so.strip() else {}
            res["survivor"] = "standby"; res["wall"] = time.time() - t0
            if fault == "freeze":
                if thaw_after is None:
                    suspend(prim, False)
                try:
                    res["old_primary_exit"] = prim.wait(8)
                except subprocess.TimeoutExpired:
                    res["old_primary_exit"] = None
            res["old_primary_wrote_report"] = os.path.exists(outs[0])
            res["report"] = outs[1]
        else:
            so, _ = prim.communicate(timeout=timeout)
            res = json.loads(so)
            res["wall"] = time.time() - t0
            res["report"] = outs[0]
            if sb:
                res["standby_exit"] = sb.wait(20)
        return res
    finally:
        for p in procs:
            if p.poll() is None:
                p.kill()


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", required=True); ap.add_argument("--out", default="results/tmp/ha.txt")
    ap.add_argument("--workers", type=int, default=3); ap.add_argument("--threads", type=int, default=8)
    ap.add_argument("--fault", choices=["kill", "freeze"]); ap.add_argument("--after", type=float, default=0.6)
    a = ap.parse_args()
    print(json.dumps(run_ha(a.data, a.out, a.workers, a.threads, a.fault, a.after), indent=1))
