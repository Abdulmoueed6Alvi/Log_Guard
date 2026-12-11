"""Figures for the Part 3 final report (reads results/part3/summary_*.csv)."""
import json
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "results", "part3")
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 9})
C = {"local": "#2a6fdb", "1gbe raw": "#d64545", "1gbe compact": "#3a9d5d"}


def strong():
    s = pd.read_csv(os.path.join(D, "summary_strong.csv"))
    fig, axs = plt.subplots(1, 3, figsize=(11, 3.3))
    for (net, enc), lab in [(("local", "compact"), "local"), (("1gbe", "raw"), "1gbe raw"), (("1gbe", "compact"), "1gbe compact")]:
        d = s[(s["net"] == net) & (s["encoding"] == enc)].sort_values("nodes")
        name = {"local": "no link limit (local)", "1gbe raw": "1 GbE emulated, raw results", "1gbe compact": "1 GbE emulated, compact results"}[lab]
        axs[0].errorbar(d.nodes, d.t_total_median, yerr=[d.t_total_median - d.t_total_min, d.t_total_max - d.t_total_median],
                        fmt="o-", color=C[lab], label=name, capsize=3)
        axs[1].plot(d.nodes, d.speedup_vs_seq, "o-", color=C[lab], label=name)
        axs[2].plot(d.nodes, d.efficiency_nodes, "o-", color=C[lab], label=name)
    seq = s.seq_median.iloc[0]
    axs[0].axhline(seq, ls="--", color="#888", label=f"lg_seq {seq:.2f} s")
    axs[0].set_ylabel("run time (s), median, min-max"); axs[0].set_title("(a) Strong scaling, 48M lines")
    axs[1].set_ylabel("speedup vs lg_seq"); axs[1].set_title("(b) Speedup")
    axs[2].set_ylabel("efficiency vs 1 node"); axs[2].set_ylim(0, 1.15); axs[2].set_title("(c) Parallel efficiency")
    for ax in axs:
        ax.set_xticks([1, 2, 3]); ax.set_xlabel("nodes (workers x 8 threads)"); ax.grid(alpha=0.3)
    axs[0].legend(fontsize=6.5)
    fig.tight_layout(); fig.savefig(os.path.join(D, "fig_strong.png"), dpi=200); plt.close(fig)


def weak_and_comm():
    w = pd.read_csv(os.path.join(D, "summary_weak.csv"))
    s = pd.read_csv(os.path.join(D, "summary_strong.csv"))
    fig, axs = plt.subplots(1, 3, figsize=(11, 3.2))
    for net, col, lab in [("local", C["local"], "no link limit"), ("1gbe", C["1gbe compact"], "1 GbE emulated (compact)")]:
        d = w[w["net"] == net].sort_values("nodes")
        axs[0].plot(d.nodes, d.weak_efficiency, "o-", color=col, label=lab)
    axs[0].axhline(0.75, ls=":", color="black", label="target T4 = 0.75")
    axs[0].set_ylim(0, 1.1); axs[0].set_xticks([1, 2, 3]); axs[0].set_xlabel("nodes (16M lines per node)")
    axs[0].set_ylabel("weak-scaling efficiency T1/TN"); axs[0].grid(alpha=0.3); axs[0].legend(fontsize=7); axs[0].set_title("(a) Weak scaling")
    # computation vs communication (strong scaling, per configuration)
    ax = axs[1]
    labels, comp, comm, other = [], [], [], []
    for (net, enc), lab in [(("local", "compact"), "local"), (("1gbe", "raw"), "1GbE raw"), (("1gbe", "compact"), "1GbE cmp")]:
        for n in (1, 3):
            r = s[(s["net"] == net) & (s["encoding"] == enc) & (s["nodes"] == n)].iloc[0]
            labels.append(f"{lab}\n{n} node{'s' if n > 1 else ''}")
            cpt = r.worker_compute_sum_median / n          # mean per-worker computation
            cm = r.t_coord_recv_median                        # coordinator time receiving results
            comp.append(cpt); comm.append(cm); other.append(max(0, r.t_total_median - cpt - cm))
    x = range(len(labels))
    ax.bar(x, comp, color="#2a6fdb", label="computation (mean per worker)")
    ax.bar(x, comm, bottom=comp, color="#f28e2b", label="communication (coordinator receive)")
    ax.bar(x, other, bottom=[a + b for a, b in zip(comp, comm)], color="#bbbbbb", label="merge tail, finalize, idle")
    ax.set_xticks(list(x)); ax.set_xticklabels(labels, fontsize=7); ax.set_ylabel("seconds"); ax.legend(fontsize=6.5)
    ax.set_title("(b) Computation vs communication")
    # bytes
    ax = axs[2]
    c = pd.read_csv(os.path.join(D, "summary_comm.csv"))
    t = c[c["label"].str.startswith("task")].copy()
    t["mb"] = t["label"].str.replace("task", "").astype(int)
    t = t.sort_values("mb")
    ax.plot(t.mb, t.t_total_median, "o-", color="#8f5bd6", label="run time (s)")
    ax.set_xscale("log", base=2); ax.set_xlabel("task size (MB), 3 nodes"); ax.set_ylabel("seconds")
    ax2 = ax.twinx()
    ax2.plot(t.mb, t.bytes_from_workers_median / 1e6, "s--", color="#f28e2b", label="result bytes (MB)")
    ax2.set_ylabel("MB returned to coordinator")
    ax.grid(alpha=0.3); ax.set_title("(c) Task granularity")
    h1, l1 = ax.get_legend_handles_labels(); h2, l2 = ax2.get_legend_handles_labels(); ax.legend(h1 + h2, l1 + l2, fontsize=7)
    fig.tight_layout(); fig.savefig(os.path.join(D, "fig_weak_comm.png"), dpi=200); plt.close(fig)


def fault():
    f = pd.read_csv(os.path.join(D, "summary_fault.csv"))
    order = ["no failure", "crash at 50%", "freeze at 50%", "no failure, 1 GbE", "crash at 50%, 1 GbE",
             "checkpoint every 10 tasks", "checkpoint every 5 tasks", "straggler (w1 3x slower)", "straggler + speculation"]
    f = f.set_index("scenario").loc[[o for o in order if o in set(f.scenario)]].reset_index()
    col = ["#2a6fdb", "#d64545", "#d64545", "#2a6fdb", "#d64545", "#f28e2b", "#f28e2b", "#8f5bd6", "#3a9d5d"]
    fig, ax = plt.subplots(figsize=(11, 3.0))
    y = range(len(f))
    ax.barh(list(y), f.t_total_median, color=col[:len(f)],
            xerr=[f.t_total_median - f.t_total_min, f.t_total_max - f.t_total_median], capsize=3)
    for i, r in f.iterrows():
        txt = f"{r.t_total_median:.2f} s"
        if not pd.isna(r.get("t_detect_median")):
            txt += f"  (detected {r.t_detect_median:.2f} s, recovered {r.t_recovered_median:.2f} s after start)"
        ax.text(r.t_total_max + 0.05, i, txt, va="center", fontsize=7.5)
    ax.set_yticks(list(y)); ax.set_yticklabels(f.scenario); ax.invert_yaxis()
    ax.set_xlabel("run time, 48M lines, 3 nodes x 8 threads (median of 5, min-max)")
    ax.set_xlim(0, f.t_total_max.max() * 1.9); ax.grid(alpha=0.3, axis="x")
    fig.tight_layout(); fig.savefig(os.path.join(D, "fig_fault.png"), dpi=200); plt.close(fig)


if __name__ == "__main__":
    strong(); weak_and_comm(); fault()
    print("figures written to", D)
