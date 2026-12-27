"""Figures for the Part 2 progress report (reads results/part2/summary_*.csv)."""
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "results", "part2")
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 9})
COL = {"static": "#d64545", "dynamic": "#2a6fdb", "guided": "#3a9d5d"}
F = 0.0886  # serial fraction from Part 1


def scaling():
    s = pd.read_csv(os.path.join(D, "summary_scaling.csv"))
    par = s[s.variant == "par"]
    fig, axs = plt.subplots(1, 3, figsize=(11, 3.3))
    ax = axs[0]
    th = sorted(par.threads.unique())
    ax.plot(th, th, "--", color="#888", label="ideal")
    ax.plot(th, [1 / (F + (1 - F) / p) for p in th], ":", color="black", label=f"Amdahl f={F:.3f}")
    for sch in ["static", "dynamic", "guided"]:
        d = par[(par.dataset == "auth_12M.log") & (par.schedule == sch)].sort_values("threads")
        ax.plot(d.threads, d.speedup, "o-", color=COL[sch], label=f"12M {sch}")
    d = par[(par.dataset == "auth_48M.log") & (par.schedule == "dynamic")].sort_values("threads")
    ax.plot(d.threads, d.speedup, "s--", color="#8f5bd6", label="48M dynamic")
    ax.set_xticks(th); ax.set_xlabel("threads"); ax.set_ylabel("speedup vs lg_seq (median of 5)")
    ax.set_ylim(0, 12); ax.grid(alpha=0.3); ax.legend(fontsize=7); ax.set_title("(a) Speedup")
    ax = axs[1]
    for sch in ["static", "dynamic", "guided"]:
        d = par[(par.dataset == "auth_12M.log") & (par.schedule == sch)].sort_values("threads")
        ax.plot(d.threads, d.efficiency, "o-", color=COL[sch], label=f"12M {sch}")
    d = par[(par.dataset == "auth_48M.log") & (par.schedule == "dynamic")].sort_values("threads")
    ax.plot(d.threads, d.efficiency, "s--", color="#8f5bd6", label="48M dynamic")
    ax.set_xticks(th); ax.set_xlabel("threads"); ax.set_ylabel("efficiency = S / p"); ax.set_ylim(0, 1.1)
    ax.grid(alpha=0.3); ax.legend(fontsize=7); ax.set_title("(b) Efficiency")
    ax = axs[2]
    d = par[(par.dataset == "auth_12M.log") & (par.schedule == "dynamic")].sort_values("threads")
    x = range(len(d))
    b1 = d.t_scan_median.values; b2 = d.t_merge_median.values; b3 = d.t_finalize_median.values
    rest = d.t_total_median.values - b1 - b2 - b3
    ax.bar(x, b1, color="#2a6fdb", label="parallel scan (parse+aggregate)")
    ax.bar(x, b2, bottom=b1, color="#f28e2b", label="tree merge")
    ax.bar(x, b3, bottom=b1 + b2, color="#d64545", label="finalize (sort+window)")
    ax.bar(x, rest, bottom=b1 + b2 + b3, color="#999", label="other")
    ax.set_xticks(list(x)); ax.set_xticklabels(d.threads); ax.set_xlabel("threads (12M, dynamic)")
    ax.set_ylabel("seconds"); ax.legend(fontsize=7); ax.set_title("(c) Where the time goes")
    fig.tight_layout()
    fig.savefig(os.path.join(D, "fig_scaling.png"), dpi=200)
    plt.close(fig)


def problems():
    fig, axs = plt.subplots(1, 4, figsize=(11, 3.0))
    c = pd.read_csv(os.path.join(D, "summary_contention.csv"))
    ax = axs[0]
    for agg, col, lab in [("shared", "#d64545", "before: shared map + lock"), ("local", "#2a6fdb", "after: thread-local + tree merge")]:
        d = c[c["agg"] == agg].sort_values("threads")
        ax.plot(d.threads, d.t_total_median, "o-", color=col, label=lab)
    ax.set_yscale("log"); ax.set_xticks(sorted(c.threads.unique())); ax.set_xlabel("threads"); ax.set_ylabel("run time (s, log)")
    ax.grid(alpha=0.3, which="both"); ax.legend(fontsize=6.5); ax.set_title("(a) Lock contention")
    m = pd.read_csv(os.path.join(D, "summary_merge_fix.csv"))
    ax = axs[1]
    for fx, col, lab in [("before_fix", "#d64545", "before: no reserve"), ("after_fix", "#2a6fdb", "after: reserve()")]:
        d = m[m["merge"] == fx].sort_values("threads")
        ax.plot(d.threads, d.t_merge_median, "o-", color=col, label=lab)
    ax.set_yscale("log"); ax.set_xticks(sorted(m.threads.unique())); ax.set_xlabel("threads"); ax.set_ylabel("merge time (s, log)")
    ax.grid(alpha=0.3, which="both"); ax.legend(fontsize=6.5); ax.set_title("(b) Hash-merge clustering")
    f = pd.read_csv(os.path.join(D, "summary_false_sharing.csv"))
    ax = axs[2]
    for lay, col, lab in [("packed", "#d64545", "packed counters"), ("padded", "#2a6fdb", "64-byte padded")]:
        d = f[f.layout == lay].sort_values("threads")
        ax.plot(d.threads, d.t_total_median, "o-", color=col, label=lab)
    ax.set_xticks(sorted(f.threads.unique())); ax.set_xlabel("threads"); ax.set_ylabel("seconds")
    ax.grid(alpha=0.3); ax.legend(fontsize=6.5); ax.set_title("(c) False sharing")
    b = pd.read_csv(os.path.join(D, "summary_block_size.csv"))
    ax = axs[3]
    for sch in ["static", "dynamic"]:
        d = b[b.schedule == sch].sort_values("block_kb")
        ax.plot(d.block_kb, d.t_total_median, "o-", color=COL[sch], label=sch)
    ax.set_xscale("log", base=2); ax.set_xlabel("block size (KB), 24 threads"); ax.set_ylabel("seconds")
    ax.grid(alpha=0.3); ax.legend(fontsize=6.5); ax.set_title("(d) Granularity")
    fig.tight_layout()
    fig.savefig(os.path.join(D, "fig_problems.png"), dpi=200)
    plt.close(fig)


if __name__ == "__main__":
    scaling()
    problems()
    print("figures written to", D)
