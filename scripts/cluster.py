"""Launch a LogGuard coordinator + N workers on this machine (127.0.0.1).

Used by the test-suite and the benchmark scripts.  On a real LAN cluster use
scripts/run_coordinator.ps1 and scripts/run_worker.ps1 on each PC instead.

Example:
  python scripts/cluster.py --data ../data/auth_12M.log --workers 3 --threads 8 \
         --kill-worker 1 --kill-after 1.0
"""
import argparse
import json
import os
import socket
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = ".exe" if os.name == "nt" else ""
BIN = os.path.join(ROOT, "bin")


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def run_cluster(data, out, workers=3, threads=8, task_mb=64, inflight=2, ship=False, speculate=False,
                hb_timeout=3.0, worker_extra=None, coord_extra=None, kill_worker=None, kill_after=None,
                log_dir=None, json_path=None, timeout=600, restart_worker_after=None):
    """Run one distributed job. worker_extra: dict {index: [extra args]}.
    kill_worker/kill_after: terminate worker process i (hard kill) after N seconds.
    Returns (stats_dict, coordinator_stderr_text)."""
    port = free_port()
    log_dir = log_dir or os.path.dirname(os.path.abspath(out))
    os.makedirs(log_dir, exist_ok=True)
    coord_cmd = [os.path.join(BIN, "lg_coord" + EXE), "--data", data, "--out", out, "--bind", "127.0.0.1",
                 "--port", str(port), "--expect", str(workers), "--task-mb", str(task_mb),
                 "--inflight", str(inflight), "--hb-timeout", str(hb_timeout)]
    if ship:
        coord_cmd.append("--ship")
    if speculate:
        coord_cmd.append("--speculate")
    if json_path:
        coord_cmd += ["--json", json_path]
    coord_cmd += coord_extra or []
    clog = open(os.path.join(log_dir, "coord.log"), "w")
    coord = subprocess.Popen(coord_cmd, stdout=subprocess.PIPE, stderr=clog, text=True)
    procs, wlogs = [], []

    def start_worker(i, extra_ok=True):
        cmd = [os.path.join(BIN, "lg_worker" + EXE), "--coord", f"127.0.0.1:{port}", "--threads", str(threads),
               "--name", f"w{i + 1}"]
        if not ship:
            cmd += ["--data", data]
        if extra_ok:
            cmd += (worker_extra or {}).get(i, [])
        wl = open(os.path.join(log_dir, f"worker{i + 1}.log"), "a")
        wlogs.append(wl)
        return subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=wl)

    for i in range(workers):
        procs.append(start_worker(i))
    t0 = time.time()
    killed = False
    restarted = False
    try:
        while coord.poll() is None:
            el = time.time() - t0
            if kill_worker is not None and not killed and el >= kill_after:
                procs[kill_worker].kill()  # hard kill = crash-stop failure
                killed = True
            if restart_worker_after is not None and killed and not restarted and el >= kill_after + restart_worker_after:
                procs.append(start_worker(kill_worker, extra_ok=False))
                restarted = True
            if el > timeout:
                coord.kill()
                raise RuntimeError("coordinator timeout")
            time.sleep(0.02)
        stdout = coord.stdout.read()
    finally:
        for p in procs:
            try:
                p.wait(timeout=5)
            except subprocess.TimeoutExpired:
                p.kill()
        for w in wlogs:
            w.close()
        clog.close()
    if coord.returncode != 0:
        raise RuntimeError(f"coordinator failed rc={coord.returncode}")
    stats = json.loads(stdout.strip().splitlines()[-1])
    with open(os.path.join(log_dir, "coord.log")) as f:
        return stats, f.read()


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", required=True)
    ap.add_argument("--out", default="report_dist.txt")
    ap.add_argument("--workers", type=int, default=3)
    ap.add_argument("--threads", type=int, default=8)
    ap.add_argument("--task-mb", type=int, default=64)
    ap.add_argument("--ship", action="store_true")
    ap.add_argument("--speculate", action="store_true")
    ap.add_argument("--kill-worker", type=int)
    ap.add_argument("--kill-after", type=float, default=1.0)
    a = ap.parse_args()
    st, log = run_cluster(a.data, a.out, a.workers, a.threads, a.task_mb, ship=a.ship, speculate=a.speculate,
                          kill_worker=a.kill_worker, kill_after=a.kill_after)
    print(log)
    print(json.dumps(st, indent=1))
