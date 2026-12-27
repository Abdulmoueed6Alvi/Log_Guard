"""Summarise the runs on physical PCs (results/lan/lan_*.csv from lan_experiment.ps1)
into results/lan/lan_summary.csv, which the final report reads.

  python scripts/lan_summary.py
"""
import csv
import glob
import json
import os
import re
import statistics

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LAN = os.environ.get("LG_LAN_DIR", os.path.join(ROOT, "results", "lan"))


def main():
    seq = None
    sj = os.path.join(LAN, "seq.json")
    if os.path.exists(sj):
        txt = open(sj, encoding="utf-8-sig").read().strip().splitlines()
        seq = json.loads(txt[-1])["t_total"]
    rows = []
    for path in sorted(glob.glob(os.path.join(LAN, "lan_*nodes*.csv"))):
        m = re.search(r"lan_(\d+)nodes(_kill)?\.csv$", path)
        if not m:
            continue
        rs = list(csv.DictReader(open(path, encoding="utf-8-sig")))
        if not rs:
            continue
        t = [float(r["t_total"]) for r in rs]
        n = int(m.group(1))
        # threads of each worker, from the per-run JSON written by the coordinator
        threads = ""
        js = os.path.join(LAN, f"run_{n}nodes_1.json")
        if os.path.exists(js):
            pw = json.loads(open(js, encoding="utf-8-sig").read()).get("per_worker", [])
            threads = "/".join(str(w["threads"]) for w in pw)
        rows.append({
            "config": f"{n} node{'s' if n > 1 else ''}" + (", one worker closed mid-run" if m.group(2) else ""),
            "nodes": n, "kill": bool(m.group(2)), "runs": len(t), "threads": threads,
            "t_total_median": round(statistics.median(t), 4), "t_total_min": round(min(t), 4), "t_total_max": round(max(t), 4),
            "failures": max(int(r["failures"]) for r in rs),
            "correct": all(r["correct"].strip().lower() == "true" for r in rs),
            "seq": seq or "",
        })
    one = next((r for r in rows if r["nodes"] == 1 and not r["kill"]), None)
    for r in rows:
        r["speedup"] = round(seq / r["t_total_median"], 3) if seq else ""
        r["speedup_vs_1node"] = round(one["t_total_median"] / r["t_total_median"], 3) if one else ""
    rows.sort(key=lambda r: (r["kill"], r["nodes"]))
    out = os.path.join(LAN, "lan_summary.csv")
    with open(out, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader()
        w.writerows(rows)
    for r in rows:
        print(r)
    print("->", out)


if __name__ == "__main__":
    main()
