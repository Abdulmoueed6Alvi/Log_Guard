"""Independent Python re-implementation of the LogGuard analysis (test oracle).

It shares NO code with the C++ programs.  For a given log file it must produce
a report that is byte-identical to lg_seq's.  Pure Python, so use it on small
files (up to a few million lines).

  python -I tests/reference.py <log> <report_out>
"""
import sys
from datetime import datetime, timedelta, timezone

WINDOW, THRESHOLD, SPRAY, TOPK = 10, 20, 200, 20
EPOCH = datetime(1970, 1, 1, tzinfo=timezone.utc)
DIG = (0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 17, 18)
PREFIXES = [("Failed password for invalid user ", "fail_inv"), ("Failed password for ", "fail"),
            ("Accepted password for ", "ok"), ("Accepted publickey for ", "ok")]


def parse_ip(s):
    """Return (ip_int, rest) or None.  Octets of 1-3 digits, <= 255, followed by space/end."""
    val, i = 0, 0
    for k in range(4):
        j = i
        while j < len(s) and s[j].isdigit() and j - i < 4:
            j += 1
        n = j - i
        if n == 0 or n > 3:
            return None
        v = int(s[i:j])
        if v > 255:
            return None
        val = val * 256 + v
        i = j
        if k < 3:
            if i >= len(s) or s[i] != ".":
                return None
            i += 1
    if i < len(s) and s[i] != " ":
        return None
    return val


def parse(line):
    """-> ('malformed'|'ignored', ) or (kind, minute, user, ip)"""
    if len(line) < 24:
        return ("malformed",)
    if (line[4], line[7], line[10], line[13], line[16], line[19]) != ("-", "-", "T", ":", ":", "Z"):
        return ("malformed",)
    if not all("0" <= line[i] <= "9" for i in DIG):
        return ("malformed",)
    y, mo, d, h, mi = int(line[0:4]), int(line[5:7]), int(line[8:10]), int(line[11:13]), int(line[14:16])
    if not (1 <= mo <= 12 and 1 <= d <= 31 and h <= 23 and mi <= 59):
        return ("malformed",)
    # days_from_civil allows e.g. 31 Feb (rolls over); mimic with ordinal arithmetic
    days = (datetime(y, mo, 1, tzinfo=timezone.utc) - EPOCH).days + (d - 1)
    minute = days * 1440 + h * 60 + mi
    q = line.find("]", 20)
    if q < 0 or len(line) - q < 3 or line[q + 1] != ":" or line[q + 2] != " ":
        return ("malformed",)
    msg = line[q + 3:]
    for pre, kind in PREFIXES:
        if msg.startswith(pre):
            rest = msg[len(pre):]
            sp = rest.find(" ")
            user = rest if sp < 0 else rest[:sp]
            if not user or not rest[len(user):].startswith(" from "):
                return ("malformed",)
            ip = parse_ip(rest[len(user) + 6:])
            if ip is None:
                return ("malformed",)
            return (kind, minute, user, ip)
    return ("ignored",)


def iso(minute):
    t = EPOCH + timedelta(minutes=minute)
    return t.strftime("%Y-%m-%dT%H:%M")


def ipstr(v):
    return f"{v >> 24}.{(v >> 16) & 255}.{(v >> 8) & 255}.{v & 255}"


def analyse(path):
    c = dict(lines=0, parsed=0, ignored=0, malformed=0, failed=0, invalid=0, accepted=0)
    ips, ipmin, pairs, users, hours = {}, {}, set(), {}, {}
    with open(path, "rb") as f:
        data = f.read().decode("latin-1")
    for raw in data.split("\n"):
        line = raw[:-1] if raw.endswith("\r") else raw
        if not line:
            continue
        c["lines"] += 1
        ev = parse(line)
        if ev[0] in ("malformed", "ignored"):
            c[ev[0]] += 1
            continue
        kind, minute, user, ip = ev
        c["parsed"] += 1
        st = ips.setdefault(ip, dict(fails=0, invalid=0, ok=0, first=minute, last=minute, last_ok=0))
        st["first"] = min(st["first"], minute)
        st["last"] = max(st["last"], minute)
        hs = hours.setdefault(minute // 60, [0, 0])
        us = users.setdefault(user, [0, 0])
        pairs.add((user, ip))
        if kind == "ok":
            c["accepted"] += 1; st["ok"] += 1; hs[1] += 1; us[1] += 1
            st["last_ok"] = max(st["last_ok"], minute + 1)
        else:
            c["failed"] += 1; st["fails"] += 1; hs[0] += 1; us[0] += 1
            if kind == "fail_inv":
                c["invalid"] += 1; st["invalid"] += 1
            ipmin[(ip, minute)] = ipmin.get((ip, minute), 0) + 1
    return c, ips, ipmin, pairs, users, hours


def report(path):
    c, ips, ipmin, pairs, users, hours = analyse(path)
    upi = {}
    for _, ip in pairs:
        upi[ip] = upi.get(ip, 0) + 1
    per_ip = {}
    for (ip, m), v in sorted(ipmin.items()):
        per_ip.setdefault(ip, []).append((m, v))
    flags = []
    for ip, seq in per_ip.items():
        s, lo, alert, peak = 0, 0, None, 0
        for k, (m, v) in enumerate(seq):
            s += v
            while seq[lo][0] + WINDOW <= m:
                s -= seq[lo][1]; lo += 1
            if s >= THRESHOLD and alert is None:
                alert = m
            peak = max(peak, s)
        if alert is not None:
            flags.append((ip, alert, peak))
    flags.sort(key=lambda f: (-ips[f[0]]["fails"], f[0]))
    crit = lambda f: ips[f[0]]["last_ok"] and ips[f[0]]["last_ok"] - 1 >= f[1]
    o = ["LOGGUARD-REPORT v1",
         f"window_minutes={WINDOW} threshold={THRESHOLD} spray_users={SPRAY}",
         f"lines={c['lines']} parsed={c['parsed']} ignored={c['ignored']} malformed={c['malformed']}",
         f"failed={c['failed']} failed_invalid_user={c['invalid']} accepted={c['accepted']}",
         f"distinct_ips={len(ips)} distinct_usernames={len(users)} ip_user_pairs={len(pairs)}",
         f"flagged_ips={len(flags)} critical={sum(1 for f in flags if crit(f))}",
         "[FLAGGED] ip|failed|invalid_user|accepted|distinct_users|first_seen|first_alert|peak_window|severity|tags"]
    for f in flags:
        st, nu = ips[f[0]], upi.get(f[0], 0)
        o.append(f"{ipstr(f[0])}|{st['fails']}|{st['invalid']}|{st['ok']}|{nu}|{iso(st['first'])}|{iso(f[1])}|{f[2]}|"
                 f"{'CRITICAL' if crit(f) else 'HIGH'}|{'SPRAY' if nu >= SPRAY else '-'}")
    o.append("[TOP_IPS_BY_FAILURES] rank|ip|failed|accepted|distinct_users")
    for r, ip in enumerate(sorted(ips, key=lambda i: (-ips[i]["fails"], i))[:TOPK]):
        o.append(f"{r + 1}|{ipstr(ip)}|{ips[ip]['fails']}|{ips[ip]['ok']}|{upi.get(ip, 0)}")
    o.append("[TOP_TARGETED_USERNAMES] rank|username|failed|accepted")
    for r, u in enumerate(sorted(users, key=lambda u: (-users[u][0], u.encode('latin-1')))[:TOPK]):
        o.append(f"{r + 1}|{u}|{users[u][0]}|{users[u][1]}")
    o.append("[HOURLY] hour|failed|accepted")
    for h in sorted(hours):
        o.append(f"{iso(h * 60)[:13]}|{hours[h][0]}|{hours[h][1]}")
    return "\n".join(o) + "\n"


if __name__ == "__main__":
    rep = report(sys.argv[1])
    with open(sys.argv[2], "wb") as f:
        f.write(rep.encode("latin-1"))
