"""TCP relay that imitates a slow or a dying network link between one worker and the coordinator."""
import socket, threading, time

class SlowLink:
    def __init__(s, target, bytes_per_s=2e6, stall_after=None):
        s.target, s.rate, s.stall = target, bytes_per_s, stall_after
        s.ls = socket.create_server(("127.0.0.1", 0)); s.port = s.ls.getsockname()[1]
        threading.Thread(target=s._accept, daemon=True).start()
    def _accept(s):
        while True:
            try: a, _ = s.ls.accept()
            except OSError: return
            try: b = socket.create_connection(("127.0.0.1", s.target), 1)
            except OSError: a.close(); continue
            b.settimeout(None)
            threading.Thread(target=s._pump, args=(a, b, True), daemon=True).start()
            threading.Thread(target=s._pump, args=(b, a, False), daemon=True).start()
    def _pump(s, x, y, up):
        n = 0
        try:
            while True:
                d = x.recv(16384)
                if not d: break
                n += len(d)
                if up and s.stall is not None and n > s.stall: time.sleep(3600)   # the cable is out, no FIN is sent
                y.sendall(d)
                if up: time.sleep(len(d) / s.rate)
        except OSError: pass
        for q in (x, y):
            try: q.close()
            except OSError: pass
    def close(s): s.ls.close()
