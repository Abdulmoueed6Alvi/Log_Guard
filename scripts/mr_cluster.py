"""lg_mr coordinator + N nodes on this PC. Used by the tests and benchmarks."""
import json, os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cluster import BIN, EXE, free_port

MR = os.path.join(BIN, "lg_mr" + EXE)


def local(data, out, threads=1, extra=()):
    r = subprocess.run([MR, "local", "--data", data, "--out", out, "--threads", str(threads), *extra], capture_output=True, text=True, check=True)
    return json.loads(r.stdout)


def run_mr(data, out, nodes=3, threads=8, extra=(), node_extra=None, kill=None, kill_after=0.5, log_dir="results/tmp", timeout=60):
    port = free_port()
    clog = open(os.path.join(log_dir, "mr_coord.log"), "w")
    c = subprocess.Popen([MR, "coord", "--data", data, "--expect", str(nodes), "--port", str(port), "--bind", "127.0.0.1", "--out", out, *extra],
                         stdout=subprocess.PIPE, stderr=clog, text=True)
    ps = []
    ctx = [x for x in extra if x.startswith("--syslog") or x.isdigit() and False]
    for i in range(nodes):
        ps.append(subprocess.Popen([MR, "node", "--coord", f"127.0.0.1:{port}", "--data", data, "--threads", str(threads), "--name", f"node{i+1}", *extra,
                                    *((node_extra or {}).get(i, []))], stderr=open(os.path.join(log_dir, f"mr_n{i+1}.log"), "w"), stdout=subprocess.DEVNULL))
    try:
        if kill is not None:
            while "job started" not in open(os.path.join(log_dir, "mr_coord.log")).read(): time.sleep(0.01)
            time.sleep(kill_after); ps[kill].kill()
        o, _ = c.communicate(timeout=timeout)
        return json.loads(o)
    finally:
        for p in ps + [c]:
            try: p.wait(1)
            except subprocess.TimeoutExpired: p.kill()
