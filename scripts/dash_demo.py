"""Slowed-down job for showing the dashboard: 3 workers, one is lost on the way.
  python scripts/dash_demo.py ../data/auth_48M.log [batch|mr|stream] [linger s]     then open http://localhost:8090/
  python scripts/dash_demo.py ../data all [linger s]     all three at once, side by side on http://localhost:8089/"""
import http.server, os, subprocess, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cluster import BIN, EXE
b = lambda n: os.path.join(BIN, n + EXE)
q = dict(stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)

def run(data, mode, linger, web=8090, port=5590):
    H = ["--http", str(web), "--http-linger", str(linger), "--out", f"results/tmp/dd_{mode}.txt"]; at = f"127.0.0.1:{port}"
    if mode == "batch":
        c = subprocess.Popen([b("lg_coord"), "--data", data, "--port", str(port), "--bind", "127.0.0.1", "--expect", "3", "--task-mb", "32", *H], **q)
        ws = [subprocess.Popen([b("lg_worker"), "--coord", at, "--data", data, "--threads", "8", "--name", f"PC-{i+1}", "--slow", "18"], **q) for i in range(3)]
    elif mode == "mr":
        c = subprocess.Popen([b("lg_mr"), "coord", "--data", data, "--port", str(port), "--bind", "127.0.0.1", "--expect", "3", *H], **q)
        ws = [subprocess.Popen([b("lg_mr"), "node", "--coord", at, "--data", data, "--threads", "2", "--name", f"PC-{i+1}"] + (["--die-after-maps", "6"] if i == 1 else []), **q) for i in range(3)]
    else:
        ws = [subprocess.Popen([b("lg_stream"), "detector", "--port", str(5891 + i), "--bind", "127.0.0.1"], **q) for i in range(3)]
        c = subprocess.Popen([b("lg_stream"), "agent", "--detectors", "127.0.0.1:5891,127.0.0.1:5892,127.0.0.1:5893", "--data", data, "--rate", "300000", *H], **q)
    if mode != "mr": time.sleep(7); ws[1].kill()   # the shuffle job is too short for a timed kill, so PC-2 ends itself after 6 map tasks
    c.wait()
    for w in ws:
        if w.poll() is None: w.kill()

PAGE = """<!DOCTYPE html><html lang="en-GB"><meta charset="utf-8"><title>LogGuard: three modes</title><style>
body{margin:0;background:#111;color:#efefef;font:14px "Segoe UI",sans-serif;display:grid;grid-template-columns:repeat(3,1fr);gap:8px;padding:8px;height:100vh;box-sizing:border-box;overflow:hidden}
div{display:flex;flex-direction:column;min-width:0;border:1px solid #2e2e2e;border-radius:8px;overflow:hidden}h2{font-size:15px;margin:8px 12px}p{flex:1;margin:0;position:relative;overflow:hidden}
iframe{border:0;position:absolute;left:0;top:0;width:200%;height:200%;transform:scale(.5);transform-origin:0 0}</style>
<div><h2>Batch: failed logins, 48M lines</h2><p><iframe src="http://localhost:8090/"></iframe></p></div>
<div><h2>Shuffle: all rules, 24M lines (job repeats)</h2><p><iframe src="http://localhost:8091/"></iframe></p></div>
<div><h2>Stream: real time, 300,000 lines/s</h2><p><iframe src="http://localhost:8092/"></iframe></p></div></html>""".encode()

class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(s): s.send_response(200); s.send_header("Content-Type", "text/html; charset=utf-8"); s.end_headers(); s.wfile.write(PAGE)
    def log_message(s, *a): pass

if __name__ == "__main__":
    data, mode = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else "batch")
    linger = sys.argv[3] if len(sys.argv) > 3 else "120"
    if mode != "all": run(data, mode, linger)
    else:
        f = lambda n: os.path.join(data, n).replace("\\", "/"); siem = f("siem12M_ssh.log") + "," + f("siem12M_web.log")
        srv = http.server.ThreadingHTTPServer(("127.0.0.1", 8089), Page); threading.Thread(target=srv.serve_forever, daemon=True).start()
        def shuffle():   # two seconds long, so it runs four times; the last result stays
            for l in (15, 15, 15, linger): run(siem, "mr", l, 8091, 5591)
        ts = [threading.Thread(target=t, args=a) for t, a in ((run, (f("auth_48M.log"), "batch", linger)), (shuffle, ()), (run, (siem, "stream", linger, 8092)))]
        for t in ts: t.start()
        for t in ts: t.join()
