"""Slowed-down job for showing the dashboard: 3 workers, one is killed half way.
  python scripts/dash_demo.py ../data/auth_48M.log [batch|mr|stream]     then open http://localhost:8090/"""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cluster import BIN, EXE
data, mode = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else "batch")
linger = sys.argv[3] if len(sys.argv) > 3 else "120"
b = lambda n: os.path.join(BIN, n + EXE)
q = dict(stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
H = ["--http", "8090", "--http-linger", linger]
if mode == "batch":
    c = subprocess.Popen([b("lg_coord"), "--data", data, "--port", "5590", "--bind", "127.0.0.1", "--expect", "3", "--task-mb", "32", "--out", "results/tmp/dd.txt", *H], **q)
    ws = [subprocess.Popen([b("lg_worker"), "--coord", "127.0.0.1:5590", "--data", data, "--threads", "8", "--name", f"PC-{i+1}", "--slow", "18"], **q) for i in range(3)]
elif mode == "mr":
    c = subprocess.Popen([b("lg_mr"), "coord", "--data", data, "--port", "5590", "--bind", "127.0.0.1", "--expect", "3", "--out", "results/tmp/dd.txt", *H], **q)
    ws = [subprocess.Popen([b("lg_mr"), "node", "--coord", "127.0.0.1:5590", "--data", data, "--threads", "2", "--name", f"PC-{i+1}"] + (["--die-after-maps", "6"] if i == 1 else []), **q) for i in range(3)]
else:
    ws = [subprocess.Popen([b("lg_stream"), "detector", "--port", str(5891 + i), "--bind", "127.0.0.1"], **q) for i in range(3)]
    c = subprocess.Popen([b("lg_stream"), "agent", "--detectors", "127.0.0.1:5891,127.0.0.1:5892,127.0.0.1:5893", "--data", data, "--rate", "300000", "--out", "results/tmp/dd.txt", *H], **q)
if mode != "mr": time.sleep(7); ws[1].kill()   # the shuffle job is too short for a timed kill, so PC-2 ends itself after 6 map tasks
c.wait()
for w in ws:
    if w.poll() is None: w.kill()
