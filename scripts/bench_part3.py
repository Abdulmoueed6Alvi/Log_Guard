"""Part 3 distributed experiments (coordinator + N workers).

By default all processes run on this machine (127.0.0.1); "nodes" are worker
processes with 8 OpenMP threads each.  --ingress-mbps emulates the shared
1 GbE link into the coordinator.  Raw rows -> results/part3/raw_*.csv,
medians -> results/part3/summary_*.csv.

  python scripts/bench_part3.py [--data-dir ../data] [--reps 5] [--only node,strong,weak,fault,comm]

Sections: node (lg_par local vs sharded, thread scaling), strong, weak,
fault (crash, freeze with/without suspicion, WAL vs snapshot checkpoints,
stragglers), comm (replicated vs shipped input, task size, merge threads).
"""
import argparse
import csv
import json
import os
import statistics
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from cluster import run_cluster  # noqa: E402

EXE = ".exe" if os.name == "nt" else ""
OUT = os.path.join(ROOT, "results", "part3")
TMP = os.path.join(ROOT, "results", "tmp")
LOGS = os.path.join(TMP, "logs3")
GBE = 117.0  # MB/s, usable 1 GbE payload bandwidth
THREADS = 8
import hashlib  # noqa: E402


def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest()


def flat(st):
    row = {k: v for k, v in st.items() if not isinstance(v, (list, dict))}
    pw = st.get("per_worker", [])
    row["worker_compute_sum"] = round(sum(w["compute"] for w in pw), 4)
    row["worker_send_sum"] = round(sum(w["send"] for w in pw), 4)
    row["worker_idle_sum"] = round(sum(w["idle"] for w in pw), 4)
    row["tasks_per_worker"] = "/".join(str(w["tasks"]) for w in pw)
    fe = st.get("failure_events", [])
    if fe:
        row["t_detect"] = fe[0]["t_detect"]
        row["t_recovered"] = fe[0]["t_recovered"]
        row["t_suspect"] = fe[0].get("t_suspect", -1)
        row["fail_reason"] = fe[0]["reason"]
    if st.get("t_first_suspect", -1) >= 0:
        row["t_suspect"] = st["t_first_suspect"]
    return row


def write(name, rows):
    keys = []
    for r in rows:
        for k in r:
            if k not in keys:
                keys.append(k)
    with open(os.path.join(OUT, name), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys)
        w.writeheader()
        w.writerows(rows)


def summarise(rows, keys, metrics):
    g = {}
    for r in rows:
        g.setdefault(tuple(r[k] for k in keys), []).append(r)
    out = []
    for k, rs in g.items():
        s = dict(zip(keys, k))
        s["runs"] = len(rs)
        for m in metrics:
            v = [float(r[m]) for r in rs if r.get(m) not in (None, "")]
            if v:
                s[m + "_median"] = round(statistics.median(v), 4)
                s[m + "_min"] = round(min(v), 4)
                s[m + "_max"] = round(max(v), 4)
        out.append(s)
    return out


def seq_time(data, reps):
    ts = []
    for _ in range(reps):
        r = subprocess.run([os.path.join(ROOT, "bin", "lg_seq" + EXE), "--data", data, "--out", os.path.join(TMP, "s3.txt")],
                           capture_output=True, text=True, check=True)
        ts.append(json.loads(r.stdout.strip().splitlines()[-1])["t_total"])
    return statistics.median(ts), sha(os.path.join(TMP, "s3.txt"))


def job(data, workers, net, enc="sharded", reps=5, ref=None, label="", **kw):
    rows = []
    extra = kw.pop("coord_extra", [])
    if net == "1gbe":
        extra = extra + ["--ingress-mbps", str(GBE)]
    wextra = kw.pop("worker_extra", {})
    if enc != "sharded":
        wextra = {i: wextra.get(i, []) + ["--encoding", enc] for i in range(workers)}
    for r in range(reps):
        out = os.path.join(TMP, "d3.txt")
        st, _ = run_cluster(data, out, workers, THREADS, coord_extra=extra, worker_extra=wextra, log_dir=LOGS, **kw)
        row = flat(st)
        row.update(dataset=os.path.basename(data), nodes=workers, net=net, encoding=enc,
                   rep=r + 1, label=label, correct=(sha(out) == ref) if ref else "")
        rows.append(row)
    print(label, os.path.basename(data), workers, net, enc,
          "median", statistics.median(x["t_total"] for x in rows), "correct", all(x["correct"] for x in rows), flush=True)
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data-dir", default=os.path.join(ROOT, "..", "data"))
    ap.add_argument("--reps", type=int, default=5)
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(LOGS, exist_ok=True)
    R = a.reps
    want = lambda x: not a.only or x in a.only.split(",")
    d48 = os.path.join(a.data_dir, "auth_48M.log")
    T48, H48 = seq_time(d48, R)
    print("seq 48M median", T48, flush=True)
    base = {"auth_48M.log": T48}
    par48 = {}  # lg_par sharded, 48M, threads -> median time (one-PC hardware ceiling)

    if want("node"):
        d12 = os.path.join(a.data_dir, "auth_12M.log")
        T12, H12 = seq_time(d12, R)
        rows = []
        for d, ts, h in ((d12, T12, H12), (d48, T48, H48)):
            for agg in ("local", "sharded"):
                for t in (1, 2, 4, 8, 16, 24):
                    for r in range(R):
                        out = os.path.join(TMP, "p3.txt")
                        p = subprocess.run([os.path.join(ROOT, "bin", "lg_par" + EXE), "--data", d, "--threads", str(t),
                                            "--agg", agg, "--out", out], capture_output=True, text=True, check=True)
                        j = json.loads(p.stdout.strip().splitlines()[-1])
                        rows.append({k: v for k, v in j.items() if not isinstance(v, list)} |
                                    {"dataset": os.path.basename(d), "rep": r + 1, "seq_median": ts, "correct": sha(out) == h})
                    print("node", os.path.basename(d), agg, t, flush=True)
        write("raw_node.csv", rows)
        s = summarise(rows, ["dataset", "agg", "threads"], ["t_total", "t_scan", "t_merge", "t_finalize", "seq_median"])
        for x in s:
            x["speedup"] = round(x["seq_median_median"] / x["t_total_median"], 3)
            x["efficiency"] = round(x["speedup"] / x["threads"], 3)
        write("summary_node.csv", s)
        for x in s:
            if x["dataset"] == "auth_48M.log" and x["agg"] == "sharded":
                par48[x["threads"]] = x["t_total_median"]

    if want("strong"):
        if not par48 and os.path.exists(os.path.join(OUT, "summary_node.csv")):  # --only strong: reuse node results
            for x in csv.DictReader(open(os.path.join(OUT, "summary_node.csv"))):
                if x["dataset"] == "auth_48M.log" and x["agg"] == "sharded":
                    par48[int(x["threads"])] = float(x["t_total_median"])
        rows = []
        for net, enc in [("local", "sharded"), ("local", "compact"), ("1gbe", "raw"), ("1gbe", "sharded")]:
            for n in (1, 2, 3):
                rows += job(d48, n, net, enc, R, H48, "strong")
        write("raw_strong.csv", rows)
        s = summarise(rows, ["net", "encoding", "nodes"], ["t_total", "t_dist", "t_finalize", "t_coord_recv", "t_merge_busy",
                                                            "worker_compute_sum", "worker_idle_sum", "bytes_from_workers"])
        for x in s:
            one = [y for y in s if y["net"] == x["net"] and y["encoding"] == x["encoding"] and y["nodes"] == 1][0]
            p = x["nodes"]
            x["speedup_vs_seq"] = round(T48 / x["t_total_median"], 3)
            x["speedup_vs_1node"] = round(one["t_total_median"] / x["t_total_median"], 3)
            x["efficiency_nodes"] = round(x["speedup_vs_1node"] / p, 3)
            x["karp_flatt_nodes"] = round((1 / x["speedup_vs_1node"] - 1 / p) / (1 - 1 / p), 4) if p > 1 else ""
            pt = p * THREADS
            x["efficiency_vs_seq_cores"] = round(x["speedup_vs_seq"] / pt, 3)
            x["karp_flatt_vs_seq_cores"] = round((1 / x["speedup_vs_seq"] - 1 / pt) / (1 - 1 / pt), 4)
            x["seq_median"] = T48
            if THREADS in par48 and THREADS * p in par48:  # same cores, no network/coordinator
                x["ceiling_vs_1node"] = round(par48[THREADS] / par48[THREADS * p], 3)
                x["lg_par_time"] = par48[THREADS * p]
        write("summary_strong.csv", s)

    if want("weak"):
        rows = []
        for n, ds in [(1, "auth_16M.log"), (2, "auth_32M.log"), (3, "auth_48M.log")]:
            d = os.path.join(a.data_dir, ds)
            ts, h = seq_time(d, 3)
            base[ds] = ts
            for net in ("local", "1gbe"):
                rr = job(d, n, net, "sharded", R, h, "weak")
                for r in rr:
                    r["seq_median"] = ts
                rows += rr
            # one-PC hardware ceiling: lg_par (no network, no coordinator) with 8n threads on the same data
            for r in range(R):
                out = os.path.join(TMP, "pw.txt")
                p = subprocess.run([os.path.join(ROOT, "bin", "lg_par" + EXE), "--data", d, "--threads", str(THREADS * n),
                                    "--agg", "sharded", "--out", out], capture_output=True, text=True, check=True)
                j = json.loads(p.stdout.strip().splitlines()[-1])
                rows.append({"t_total": j["t_total"], "dataset": ds, "nodes": n, "net": "lg_par ceiling", "rep": r + 1,
                             "seq_median": ts, "correct": sha(out) == h, "label": "weak"})
        write("raw_weak.csv", rows)
        s = summarise(rows, ["net", "nodes", "dataset"], ["t_total", "seq_median", "bytes_from_workers"])
        for x in s:
            one = [y for y in s if y["net"] == x["net"] and y["nodes"] == 1][0]
            x["weak_efficiency"] = round(one["t_total_median"] / x["t_total_median"], 3)
            x["scaled_speedup_vs_seq"] = round(x["seq_median_median"] / x["t_total_median"], 3)
        write("summary_weak.csv", s)

    if want("fault"):
        rows = []
        ck = os.path.join(TMP, "ck3.bin")
        base_rows = job(d48, 3, "local", "sharded", R, H48, "ft_baseline")
        t0 = statistics.median(r["t_total"] for r in base_rows)
        half = f"{0.5 * t0:.2f}"
        rows += [dict(r, scenario="no failure") for r in base_rows]
        rows += [dict(r, scenario="crash at 50%") for r in job(d48, 3, "local", "sharded", R, H48, "ft_crash", kill_worker=1, kill_after=0.5 * t0)]
        rows += [dict(r, scenario="freeze at 50%") for r in job(d48, 3, "local", "sharded", R, H48, "ft_freeze",
                                                                worker_extra={1: ["--hang-after-sec", half]})]
        rows += [dict(r, scenario="freeze at 50%, suspicion off") for r in job(
            d48, 3, "local", "sharded", R, H48, "ft_freeze_nosus", worker_extra={1: ["--hang-after-sec", half]},
            coord_extra=["--suspect-after", "0"])]
        rows += [dict(r, scenario="no failure, 1 GbE") for r in job(d48, 3, "1gbe", "sharded", R, H48, "ft_base_gbe")]
        rows += [dict(r, scenario="crash at 50%, 1 GbE") for r in job(d48, 3, "1gbe", "sharded", R, H48, "ft_crash_gbe", kill_worker=1, kill_after=0.5 * t0)]
        for k in (10, 5, 1):
            rows += [dict(r, scenario=f"WAL, fsync every {k} tasks") for r in job(
                d48, 3, "local", "sharded", R, H48, "wal", coord_extra=["--checkpoint", ck, "--checkpoint-every", str(k)])]
        for k in (10, 5):
            rows += [dict(r, scenario=f"snapshot every {k} tasks") for r in job(
                d48, 3, "local", "sharded", R, H48, "snap", coord_extra=["--checkpoint", ck, "--checkpoint-mode", "snapshot", "--checkpoint-every", str(k)])]
        rows += [dict(r, scenario="straggler (w1 3x slower)") for r in job(d48, 3, "local", "sharded", R, H48, "strag", worker_extra={0: ["--slow", "3"]})]
        rows += [dict(r, scenario="straggler + speculation") for r in job(d48, 3, "local", "sharded", R, H48, "spec", worker_extra={0: ["--slow", "3"]}, speculate=True)]
        write("raw_fault.csv", rows)
        write("summary_fault.csv", summarise(rows, ["scenario"], ["t_total", "t_detect", "t_suspect", "t_recovered", "reassigned",
                                                                   "orphan_reissued", "t_checkpoint", "checkpoints", "wal_bytes",
                                                                   "wal_syncs", "spec_launched", "dup_results"]))

    if want("comm"):
        rows = []
        for mode in ("replicated", "ship"):
            for net in ("local", "1gbe"):
                rows += [dict(r, input=mode) for r in job(d48, 3, net, "sharded", 3, H48, "comm", ship=(mode == "ship"))]
        for tm in (16, 32, 64, 128, 256):
            rows += [dict(r, input="replicated", task_mb_cfg=tm) for r in job(d48, 3, "local", "sharded", 3, H48, f"task{tm}", task_mb=tm)]
        for mt in (1, 2, 4, 8):
            rows += [dict(r, input="replicated") for r in job(d48, 3, "local", "sharded", 3, H48, f"merge{mt}",
                                                              coord_extra=["--merge-threads", str(mt)])]
        write("raw_comm.csv", rows)
        write("summary_comm.csv", summarise(rows, ["label", "input", "net"], ["t_total", "bytes_to_workers", "bytes_from_workers",
                                                                             "t_coord_recv", "t_coord_send", "worker_idle_sum", "tasks",
                                                                             "t_merge_busy", "t_merge_tail"]))
    ref = os.path.join(OUT, "seq_reference.json")
    if a.only and os.path.exists(ref):  # partial run: keep the other sections' references
        base = {**json.load(open(ref)), **base}
    with open(ref, "w") as f:
        json.dump(base, f)


if __name__ == "__main__":
    main()
