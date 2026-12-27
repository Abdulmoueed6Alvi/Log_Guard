"""Write tests/data/known.log: a small hand-designed log whose correct result
is known in advance (see EXPECTED below and the comments)."""
import os

HERE = os.path.dirname(os.path.abspath(__file__))


def L(t, msg, crlf=False):
    return f"2026-11-01T{t}Z srv01 sshd[100]: {msg}" + ("\r\n" if crlf else "\n")


def build():
    out = []
    # A = 1.1.1.1: 2 failures/minute for minutes 00:00..00:09 -> 20 in window, alert at 00:09.
    #   then an accepted login at 00:15 (after the alert)  -> CRITICAL
    for m in range(10):
        for s in (5, 35):
            out.append(L(f"00:{m:02d}:{s:02d}", "Failed password for root from 1.1.1.1 port 4000 ssh2", crlf=(m == 3)))
    out.append(L("00:15:00", "Accepted password for admin from 1.1.1.1 port 4001 ssh2"))
    # B = 2.2.2.2: 19 failures (invalid user) within 10 minutes -> NOT flagged
    for k in range(19):
        out.append(L(f"00:{20 + k // 2:02d}:{(k % 2) * 30:02d}", "Failed password for invalid user test from 2.2.2.2 port 4002 ssh2"))
    # C = 3.3.3.3: 10 at 01:00, 10 at 01:10 (window (m-10,m] excludes 01:00) -> not yet;
    #   10 more at 01:19 -> window 01:10..01:19 has 20 -> alert at 01:19, peak 20
    for minute in ("01:00", "01:10", "01:19"):
        for s in range(10):
            out.append(L(f"{minute}:{s:02d}", "Failed password for invalid user oracle from 3.3.3.3 port 4003 ssh2"))
    # D = 4.4.4.4: accepted login BEFORE the attack, then 4 failures/min 02:01..02:05 -> alert 02:05, HIGH (not critical)
    out.append(L("02:00:00", "Accepted publickey for emp1 from 4.4.4.4 port 4004 ssh2"))
    for m in range(1, 6):
        for s in range(4):
            out.append(L(f"02:{m:02d}:{s * 10:02d}", "Failed password for emp1 from 4.4.4.4 port 4004 ssh2"))
    out.append("2026-11-01T03:00:00Z srv01 sshd[100]: Connection closed by 9.9.9.9 port 1 [preauth]\n")   # ignored
    out.append("2026-11-0 garbage line\n")                                                                 # malformed
    out.append("\n")                                                                                       # empty: skipped
    out.append(L("03:30:00", "Failed password for root from 999.1.1.1 port 1 ssh2"))                      # bad IP: malformed
    txt = "".join(out)
    txt += "2026-11-01T03:40:00Z srv02 sshd[7]: Failed password for guest from 5.5.5.5 port 9 ssh2"       # no final newline
    os.makedirs(os.path.join(HERE, "data"), exist_ok=True)
    p = os.path.join(HERE, "data", "known.log")
    with open(p, "w", newline="") as f:
        f.write(txt)
    return p


# expected header values and flagged rows
EXPECTED = {
    "lines=95 parsed=92 ignored=1 malformed=2",
    "failed=90 failed_invalid_user=49 accepted=2",
    "distinct_ips=5 distinct_usernames=6 ip_user_pairs=6",
    "flagged_ips=3 critical=1",
    "3.3.3.3|30|30|0|1|2026-11-01T01:00|2026-11-01T01:19|20|HIGH|-",
    "1.1.1.1|20|0|1|2|2026-11-01T00:00|2026-11-01T00:09|20|CRITICAL|-",
    "4.4.4.4|20|0|1|1|2026-11-01T02:00|2026-11-01T02:05|20|HIGH|-",
}
NOT_EXPECTED = {"2.2.2.2|19"}  # must not be flagged (it appears in top lists, so check the flagged block only)

if __name__ == "__main__":
    print(build())
