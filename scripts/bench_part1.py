"""Part 1 evidence: machine description, sequential prototype timings
(5 repetitions, median) on several dataset sizes, and the stage profile.

  python scripts/bench_part1.py --data-dir ../data --out results/part1
"""
import argparse
import csv
import json
import os
import platform
import statistics
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = ".exe" if os.name == "nt" else ""


def sysinfo():
    info = {"platform": platform.platform(), "python": platform.python_version()}
    try:
        import psutil
        info["physical_cores"] = psutil.cpu_count(logical=False)
        info["logical_cpus"] = psutil.cpu_count(logical=True)
        info["ram_gb"] = round(psutil.virtual_memory().total / 2**30, 1)
    except ImportError:
        pass
    if os.name == "nt":
        out = subprocess.run(["powershell", "-NoProfile", "-Command",
                              "(Get-CimInstance Win32_Processor).Name"], capture_output=True, text=True)
        info["cpu"] = out.stdout.strip()
    else:
        info["cpu"] = platform.processor()
    return info


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data-dir", default=os.path.join(ROOT, "..", "data"))
    ap.add_argument("--out", default=os.path.join(ROOT, "results", "part1"))
    ap.add_argument("--reps", type=int, default=5)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    info = sysinfo()
    with open(os.path.join(a.out, "system.json"), "w") as f:
        json.dump(info, f, indent=1)
    print(info)
    rows = []
    for name in ["auth_1M.log", "auth_12M.log", "auth_48M.log"]:
        path = os.path.join(a.data_dir, name)
        if not os.path.exists(path):
            continue
        for r in range(a.reps):
            out = subprocess.run([os.path.join(ROOT, "bin", "lg_seq" + EXE), "--data", path, "--out",
                                  os.path.join(a.out, "report_" + name.replace(".log", ".txt"))],
                                 capture_output=True, text=True, check=True)
            j = json.loads(out.stdout.strip().splitlines()[-1])
            j["dataset"] = name
            j["bytes"] = os.path.getsize(path)
            j["rep"] = r + 1
            rows.append(j)
            print(name, r + 1, j["t_total"])
    keys = ["dataset", "bytes", "rep", "lines", "t_read", "t_parse_agg", "t_sort", "t_detect", "t_format",
            "t_finalize", "t_write", "t_total", "ip", "ipmin", "pairs", "users"]
    with open(os.path.join(a.out, "seq_baseline_raw.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)
    summ = []
    for name in sorted(set(r["dataset"] for r in rows), key=lambda n: [r["bytes"] for r in rows if r["dataset"] == n][0]):
        rs = [r for r in rows if r["dataset"] == name]
        med = {k: statistics.median(r[k] for r in rs) for k in ["t_read", "t_parse_agg", "t_finalize", "t_total"]}
        med.update(dataset=name, bytes=rs[0]["bytes"], lines=rs[0]["lines"],
                   serial_fraction=med["t_finalize"] / med["t_total"])
        summ.append(med)
    with open(os.path.join(a.out, "seq_baseline_summary.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(summ[0].keys()))
        w.writeheader()
        w.writerows(summ)
    for s in summ:
        print(s)
    prof = os.path.join(ROOT, "bin", "lg_prof" + EXE)
    for name in ["auth_1M.log", "auth_12M.log"]:
        path = os.path.join(a.data_dir, name)
        if os.path.exists(prof) and os.path.exists(path):
            out = subprocess.run([prof, "--data", path, "--reps", str(a.reps)], capture_output=True, text=True, check=True)
            with open(os.path.join(a.out, "profile_stages_" + name.replace("auth_", "").replace(".log", "") + ".csv"), "w") as f:
                f.write(out.stdout)


if __name__ == "__main__":
    main()
