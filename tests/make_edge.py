"""Small log with a hand-computed answer for every rule and parser corner case."""
import sys
def iso(d, h, m, s=0): return f"2026-11-{d:02d}T{h:02d}:{m:02d}:{s:02d}Z"
L, W, want = [], [], []
f = lambda t, u, ip, inv="": f"{t} srv01 sshd[1]: Failed password for {inv}{u} from {ip} port 5 ssh2"
L.append(f(iso(1, 0, 0), "root", "9.9.9.9"))                                   # sets the first hour
# 20 failures in 10 minutes: alert in the 20th; 19 failures: none
L += [f(iso(1, 5, i // 2, i % 2), "root", "1.1.1.1") for i in range(20)]; want.append("BRUTE_SSH|1.1.1.1|2026-11-01T05:09")
L += [f(iso(1, 5, i // 2, i % 2), "root", "1.1.1.2") for i in range(19)]
# 20 failures spread over 11 minutes: none
L += [f(iso(1, 6, i % 11, i), "root", "1.1.1.3") for i in range(20)][:20] and [f(iso(1, 6, 0, i), "root", "1.1.1.3") for i in range(10)] + [f(iso(1, 6, 10, i), "root", "1.1.1.3") for i in range(10)]
# success after the attack / before the attack
L.append(f"{iso(1, 7, 0)} srv01 sshd[1]: Accepted password for root from 1.1.1.1 port 5 ssh2"); want.append("LOGIN_AFTER|1.1.1.1|2026-11-01T07:00")
# slow: 5 per hour for 8 hours = 40
L += [f(iso(2, h, 10 + i), "admin", "2.2.2.2") for h in range(8) for i in range(5)]; want.append("SLOW_SSH|2.2.2.2|2026-11-02T07:14")
L += [f(iso(2, h, 10 + i), "admin", "2.2.2.3") for h in range(7) for i in range(6)]   # 42 failures but only 7 hours
# botnet: 30 addresses in one hour against one name; 29 against another
L += [f(iso(3, 4, i), "ceo", f"3.3.3.{i}") for i in range(30)]; want.append("BOTNET|ceo|2026-11-03T04:00")
L += [f(iso(3, 4, i), "cfo", f"3.3.4.{i}") for i in range(29)]
# repeated messages: 1 + 19 = 20; a name with spaces and " from " in it
L.append(f(iso(4, 1, 0), "root", "4.4.4.4")); L.append(f"{iso(4, 1, 1)} srv01 sshd[1]: message repeated 19 times: [ Failed password for root from 4.4.4.4 port 5 ssh2]")
want.append("BRUTE_SSH|4.4.4.4|2026-11-04T01:01")
L += [f(iso(4, 2, 0, i), "x from 8.8.8.8 port 1", "4.4.4.5", "invalid user ") for i in range(20)]; want.append("BRUTE_SSH|4.4.4.5|2026-11-04T02:00")
w = lambda t, ip, req, st: f'{ip} - - [{t}] "{req} HTTP/1.1" {st} 10 "-" "x"'
W += [w(f"05/Nov/2026:03:{i // 3:02d}:00 +0000", "5.5.5.5", "POST /login", 401) for i in range(20)]; want.append("WEB_LOGIN|5.5.5.5|2026-11-05T03:06")
W += [w(f"05/Nov/2026:04:{i // 10:02d}:00 +0000", "5.5.5.6", f"GET /a{i}", 404) for i in range(60)]; want.append("WEB_SCAN|5.5.5.6|2026-11-05T04:05")
W += [w(f"05/Nov/2026:05:0{i}:00 +0000", "1.1.1.1", q, 200) for i, q in enumerate(["GET /?a=1%27+OR+1=1", "GET /../../etc/passwd", "GET /?q=%3Cscript%3E", "GET /ok"])]
want += ["WEB_INJECT|1.1.1.1|2026-11-05T05:02", "MULTI_VECTOR|1.1.1.1|2026-11-05T05:02"]
L += ["", "garbage", "2026-13-01T00:00:00Z srv01 sshd[1]: Failed password for root from 1.1.1.9 port 1 ssh2", f"{iso(6, 1, 1)} srv01 sshd[1]: Failed password for root from 1.1.1.999 port 1 ssh2"]
def write(d):
    import os
    a, b = os.path.join(d, "edge_ssh.log"), os.path.join(d, "edge_web.log")
    open(a, "w", newline="\r\n").write("\n".join(L) + "\n"); open(b, "w", newline="\n").write("\n".join(W))   # CRLF; no final newline
    return a + "," + b, sorted(want)
