"""Independent reference for the multi-source rules, written from the rule
descriptions with regular expressions and plain dictionaries.  Shares no code
with the C++ programs.  Slow on purpose: whole windows are recounted.

  python tests/siem_reference.py out.txt log [log ...] [--syslog-year 2016 --syslog-first-month 12]
Prints one "rule|subject|first_alert" line per alert (sorted).
"""
import re, sys
from collections import defaultdict
from datetime import datetime, timedelta
from urllib.parse import unquote_plus

MON = {m: i + 1 for i, m in enumerate("Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split())}
ISO = re.compile(r"^(\d{4})-(\d\d)-(\d\d)T(\d\d):(\d\d):\d\d")
SYS = re.compile(r"^([A-Z][a-z]{2}) ([ \d]\d) (\d\d):(\d\d):\d\d ")
WEB = re.compile(r'^(\S+) \S+ \S+ \[(\d\d)/(\w{3})/(\d{4}):(\d\d):(\d\d):\d\d [^\]]*\] "(.*?)" (\d{3}) ')
MSG = re.compile(r"^(?:message repeated (\d+) times: \[ )?(Failed password|Accepted password|Accepted publickey) for (invalid user )?(.*) from (\d+\.\d+\.\d+\.\d+) port ")
BAD = re.compile(r"\.\./|/etc/passwd|union\s+select|'\s*or\s|<script|sleep\(|information_schema", re.I)
EPOCH = datetime(1970, 1, 1)


def minute(y, mo, d, h, mi):
    return int((datetime(y, mo, d, h, mi) - EPOCH).total_seconds()) // 60


def iso(m):
    return (EPOCH + timedelta(minutes=m)).strftime("%Y-%m-%dT%H:%M")


def alerts(files, year=2026, first_month=1):
    ssh = defaultdict(lambda: defaultdict(int)); ok = defaultdict(set)
    auth = defaultdict(lambda: defaultdict(int)); nf = defaultdict(lambda: defaultdict(int)); inj = defaultdict(lambda: defaultdict(int))
    users = defaultdict(lambda: defaultdict(set)); h0 = None
    for f in files:
        for line in open(f, encoding="latin-1"):
            m = ISO.match(line)
            s = None if m else SYS.match(line)
            if m or s:
                if m:
                    try:
                        t = minute(*map(int, m.groups()))
                    except ValueError:   # impossible date: malformed line
                        continue
                else:
                    mo = MON[s[1]]; t = minute(year + (mo < first_month), mo, int(s[2]), int(s[3]), int(s[4]))
                h0 = t // 60 if h0 is None else min(h0, t // 60)
                p = line.find("]: ")
                x = MSG.match(line[p + 3:]) if p >= 0 else None
                if not x:
                    continue
                n = int(x[1] or 1)
                if x[2] == "Failed password":
                    ssh[x[5]][t] += n; users[x[4]][t // 60].add(x[5])
                else:
                    ok[x[5]].add(t)
                continue
            w = WEB.match(line)
            if not w:
                continue
            t = minute(int(w[4]), MON[w[3]], int(w[2]), int(w[5]), int(w[6]))
            h0 = t // 60 if h0 is None else min(h0, t // 60)
            st = int(w[8])
            if BAD.search(unquote_plus(w[7])):
                inj[w[1]][t] += 1
            elif st in (401, 403):
                auth[w[1]][t] += 1
            elif st == 404:
                nf[w[1]][t] += 1
    out = set(); s_first = {}; w_first = {}

    def window(d, limit):
        for t in sorted(d):
            if sum(d.get(t - k, 0) for k in range(10)) >= limit:
                return t
    for ip, d in ssh.items():
        brute = window(d, 20)
        slow = None
        if sum(d.values()) >= 40:
            for t in sorted(d):
                h = t // 60
                w = [(x, n) for x, n in d.items() if h - 24 < x // 60 <= h and x <= t]
                if sum(n for _, n in w) >= 40 and len({x // 60 for x, _ in w}) >= 8:
                    slow = t
                    break
        if slow is not None and brute is not None and brute < slow:
            slow = None
        if brute is not None: out.add(("BRUTE_SSH", ip, brute))
        if slow is not None: out.add(("SLOW_SSH", ip, slow))
        first = min((x for x in (brute, slow) if x is not None), default=None)
        if first is not None:
            s_first[ip] = first
            after = [t for t in ok.get(ip, ()) if t >= first]
            if after: out.add(("LOGIN_AFTER", ip, min(after)))
    for d, rule, lim in ((auth, "WEB_LOGIN", 20), (nf, "WEB_SCAN", 60)):
        for ip, x in d.items():
            t = window(x, lim)
            if t is not None:
                out.add((rule, ip, t)); w_first[ip] = min(t, w_first.get(ip, t))
    for ip, x in inj.items():
        c = 0
        for t in sorted(x):
            c += x[t]
            if c >= 3:
                out.add(("WEB_INJECT", ip, t)); w_first[ip] = min(t, w_first.get(ip, t)); break
    for ip in s_first.keys() & w_first.keys():
        out.add(("MULTI_VECTOR", ip, max(s_first[ip], w_first[ip])))
    for u, hours in users.items():
        last = None
        for h in sorted(hours):
            d = len(hours[h])
            if d < 30 or h <= h0 or (last is not None and h < last + 24):
                continue
            hist = min(24, h - h0)
            if d * hist > 3 * sum(len(hours.get(h - k, ())) for k in range(1, 25)):
                last = h; out.add(("BOTNET", u, h * 60))
    return sorted(f"{r}|{s}|{iso(t)}" for r, s, t in out)


def report_keys(path):
    """alert keys of a report written by lg_mr or lg_stream"""
    t = open(path, encoding="latin-1", newline="\n").read().split("[ALERTS]")[1].split("\n")[1:]
    return sorted(x.rsplit("|", 2)[0] for x in t if x)


if __name__ == "__main__":
    a = sys.argv[1:]; y, fm = 2026, 1
    if "--syslog-year" in a: i = a.index("--syslog-year"); y = int(a[i + 1]); del a[i:i + 2]
    if "--syslog-first-month" in a: i = a.index("--syslog-first-month"); fm = int(a[i + 1]); del a[i:i + 2]
    r = alerts(a[1:], y, fm)
    open(a[0], "w", encoding="latin-1", newline="\n").write("\n".join(r) + "\n")
    print(len(r), "alerts")
