"""lg_stream agent + N detectors on this PC. Used by the tests and benchmarks."""
import json, os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cluster import BIN, EXE, free_port

ST = os.path.join(BIN, "lg_stream" + EXE)


def run_stream(data, out, detectors=3, threads=4, rate=200000, extra=(), det_extra=None, kill=None, kill_after=1.0, freeze=None, log_dir="results/tmp", timeout=90):
    ports = [free_port() for _ in range(detectors)]
    ds = [subprocess.Popen([ST, "detector", "--bind", "127.0.0.1", "--port", str(p), "--threads", str(threads), *((det_extra or {}).get(i, []))],
                           stderr=open(os.path.join(log_dir, f"st_d{i+1}.log"), "w")) for i, p in enumerate(ports)]
    log = os.path.join(log_dir, "st_agent.log")
    ag = subprocess.Popen([ST, "agent", "--detectors", ",".join(f"127.0.0.1:{p}" for p in ports), "--data", data, "--rate", str(rate), "--out", out, *extra],
                          stdout=subprocess.PIPE, stderr=open(log, "w"), text=True)
    try:
        if kill is not None or freeze is not None:
            while "streaming to" not in open(log).read(): time.sleep(0.01)
            time.sleep(kill_after)
            if kill is not None: ds[kill].kill()
            else:
                from ha_cluster import suspend
                suspend(ds[freeze])
        o, _ = ag.communicate(timeout=timeout)
        return json.loads(o)
    finally:
        for p in ds + [ag]:
            if p.poll() is None: p.kill()
