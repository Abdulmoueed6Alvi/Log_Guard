"""Part 2 node-level experiments.  Every configuration is run REPS times
(default 5); raw rows go to results/part2/raw_*.csv and medians to
results/part2/summary_*.csv.

  python scripts/bench_part2.py [--data-dir ../data] [--reps 5]
"""
import argparse
import csv
import json
import os
import statistics
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = ".exe" if os.name == "nt" else ""
BIN = os.path.join(ROOT, "bin")
OUT = os.path.join(ROOT, "results", "part2")
TMP = os.path.join(ROOT, "results", "tmp")


def run(cmd, env=None):
    e = dict(os.environ)
    e.update(env or {})
    r = subprocess.run(cmd, capture_output=True, text=True, env=e)
    if r.returncode != 0:
        raise RuntimeError(r.stderr)
    return json.loads(r.stdout.strip().splitlines()[-1])


def seq(data):
    return run([os.path.join(BIN, "lg_seq" + EXE), "--data", data, "--out", os.path.join(TMP, "b_seq.txt")])


def par(data, threads, sched="dynamic", agg="local", block_kb=4096, env=None):
    return run([os.path.join(BIN, "lg_par" + EXE), "--data", data, "--out", os.path.join(TMP, "b_par.txt"),
                "--threads", str(threads), "--schedule", sched, "--agg", agg, "--block-kb", str(block_kb)], env)


def fsb(data, threads, layout):
    return run([os.path.join(BIN, "lg_fsbench" + EXE), "--data", data, "--threads", str(threads), "--layout", layout])


def write(name, rows):
    if not rows:
        return
    keys = []
    for r in rows:
        for k in r:
            if k not in keys and not isinstance(r[k], list):
                keys.append(k)
    with open(os.path.join(OUT, name), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)


def summarise(rows, group_keys, metrics=("t_total",)):
    groups = {}
    for r in rows:
        groups.setdefault(tuple(r[k] for k in group_keys), []).append(r)
    out = []
    for key, rs in groups.items():
        s = dict(zip(group_keys, key))
        s["runs"] = len(rs)
        for m in metrics:
            v = [float(r[m]) for r in rs if r.get(m) not in (None, "")]
            if not v:
                continue
            s[m + "_median"] = round(statistics.median(v), 4)
            s[m + "_min"] = round(min(v), 4)
            s[m + "_max"] = round(max(v), 4)
        out.append(s)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data-dir", default=os.path.join(ROOT, "..", "data"))
    ap.add_argument("--reps", type=int, default=5)
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(TMP, exist_ok=True)
    R = a.reps
    threads = [1, 2, 4, 8, 16, 24]
    want = lambda x: not a.only or x in a.only.split(",")

    if want("scaling") or want("rescale"):
        rows = []
        if want("rescale"):  # rebuild the summary from an existing raw file
            with open(os.path.join(OUT, "raw_scaling.csv")) as f:
                rows = [{k: (int(v) if k in ("threads", "rep") else v) for k, v in r.items()} for r in csv.DictReader(f)]
    if want("scaling"):
        for ds in ["auth_12M.log", "auth_48M.log"]:
            data = os.path.join(a.data_dir, ds)
            for r in range(R):
                j = seq(data); j.update(dataset=ds, rep=r + 1, schedule="-", threads=1, variant="seq"); rows.append(j)
            scheds = ["static", "dynamic", "guided"] if ds == "auth_12M.log" else ["static", "dynamic"]
            for sch in scheds:
                for t in threads:
                    for r in range(R):
                        j = par(data, t, sch); j.update(dataset=ds, rep=r + 1, variant="par"); rows.append(j)
                    print(ds, sch, t, "done", flush=True)
        write("raw_scaling.csv", rows)
    if want("scaling") or want("rescale"):
        summ = summarise(rows, ["dataset", "variant", "schedule", "threads"], ("t_total", "t_scan", "t_merge", "t_finalize", "imbalance") )
        base = {s["dataset"]: s["t_total_median"] for s in summ if s["variant"] == "seq"}
        for s in summ:
            s["speedup"] = round(base[s["dataset"]] / s["t_total_median"], 3)
            s["efficiency"] = round(s["speedup"] / s["threads"], 3)
            p = s["threads"]
            s["karp_flatt"] = round((1 / s["speedup"] - 1 / p) / (1 - 1 / p), 4) if p > 1 else ""
        write("summary_scaling.csv", summ)

    data12 = os.path.join(a.data_dir, "auth_12M.log")
    if want("contention"):
        rows = []
        for agg in ["shared", "local"]:
            for t in [1, 2, 4, 8, 16]:
                for r in range(R):
                    j = par(data12, t, "dynamic", agg); j.update(rep=r + 1); rows.append(j)
                print("contention", agg, t, flush=True)
        write("raw_contention.csv", rows)
        write("summary_contention.csv", summarise(rows, ["agg", "threads"], ("t_total", "t_scan", "t_merge")))

    if want("merge"):
        rows = []
        for fix in ["before_fix", "after_fix"]:
            env = {"LG_MERGE_NO_RESERVE": "1" if fix == "before_fix" else "0"}
            for t in [2, 4, 8, 16, 24]:
                for r in range(R):
                    j = par(data12, t, "dynamic", env=env); j.update(rep=r + 1, merge=fix); rows.append(j)
                print("merge", fix, t, flush=True)
        write("raw_merge_fix.csv", rows)
        write("summary_merge_fix.csv", summarise(rows, ["merge", "threads"], ("t_total", "t_merge")))

    if want("falseshare"):
        rows = []
        for layout in ["packed", "padded"]:
            for t in threads:
                for r in range(R):
                    j = fsb(data12, t, layout); j.update(rep=r + 1); rows.append(j)
                print("falseshare", layout, t, flush=True)
        write("raw_false_sharing.csv", rows)
        write("summary_false_sharing.csv", summarise(rows, ["layout", "threads"]))

    if want("block"):
        rows = []
        for kb in [64, 256, 1024, 4096, 16384, 65536]:
            for sch in ["static", "dynamic"]:
                for r in range(R):
                    j = par(data12, 24, sch, block_kb=kb); j.update(rep=r + 1, block_kb=kb); rows.append(j)
            print("block", kb, flush=True)
        write("raw_block_size.csv", rows)
        write("summary_block_size.csv", summarise(rows, ["block_kb", "schedule"], ("t_total", "t_scan", "t_merge", "imbalance")))


if __name__ == "__main__":
    main()
