"""Figures for the Part 3 final report (reads results/part3/summary_*.csv)."""
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, "results", "part3")
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 9})
CFG = [  # (net, encoding, colour, legend)
    ("local", "sharded", "#2a6fdb", "no link limit, sharded results (final)"),
    ("local", "compact", "#9bb8e8", "no link limit, unsharded results (before)"),
    ("1gbe", "raw", "#d64545", "1 GbE emulated, raw results"),
    ("1gbe", "sharded", "#3a9d5d", "1 GbE emulated, sharded results"),
]
CEIL = "#555555"


def architecture():
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from figures_part1 import box, arrow, FancyBboxPatch, BLUE, ORANGE, GREEN, GREY
    fig, ax = plt.subplots(figsize=(10, 5.7))
    ax.set_xlim(0, 10); ax.set_ylim(0, 5.7); ax.axis("off")
    ax.add_patch(FancyBboxPatch((2.2, 3.5), 5.6, 2.0, boxstyle="round,pad=0.02,rounding_size=0.1", fc="#eaf1fd", ec=BLUE, lw=1.6))
    ax.text(5.0, 5.3, "Coordinator (lg_coord)", ha="center", fontsize=10, fontweight="bold", color=BLUE)
    box(ax, 2.35, 4.3, 1.25, 0.75, "Task queue\n(64 MB byte\nranges)", "white", fs=7.3)
    box(ax, 3.7, 4.3, 1.55, 0.75, "Scheduler + failure\ndetector: suspect 1 s,\ndead 3 s / TCP close", "white", fs=7.0)
    box(ax, 5.35, 4.3, 1.2, 0.75, "Exactly-once\naccept by\ntask id", "white", fs=7.3)
    box(ax, 6.65, 4.3, 1.0, 0.75, "WAL thread\n(checkpoint)", "#fff4e5", fs=7.0)
    box(ax, 2.35, 3.6, 2.9, 0.55, "Finalize per shard, in parallel: distinct users,\nsort (IP, minute), sliding window, top-K", "white", fs=6.8)
    box(ax, 5.35, 3.6, 2.3, 0.55, "4 merge threads, each owns\n4 of the 16 result shards", "white", fs=6.8)
    arrow(ax, 5.95, 4.3, 5.95, 4.15, lw=1); arrow(ax, 6.55, 4.67, 6.65, 4.67, lw=1)
    xs = [0.2, 3.5, 6.8]
    for i, x in enumerate(xs):
        ax.add_patch(FancyBboxPatch((x, 0.25), 3.0, 2.45, boxstyle="round,pad=0.02,rounding_size=0.1", fc="#eef8f1", ec=GREEN, lw=1.4))
        ax.text(x + 1.5, 2.5, f"Node {i + 1} - Worker w{i + 1} (lg_worker)", ha="center", fontsize=9, fontweight="bold", color=GREEN)
        for t in range(4):
            box(ax, x + 0.15 + t * 0.7, 1.6, 0.6, 0.55, f"T{t}" if t < 3 else "...", "white", fs=8)
        ax.text(x + 1.5, 1.45, "8 OpenMP threads, 4 MB blocks; thread-local\nmaps kept between tasks; result split into\n16 shards and encoded in parallel",
                ha="center", va="top", fontsize=6.8)
        box(ax, x + 0.15, 0.35, 1.3, 0.45, "Local replica\nauth.log (5.1 GB)", "#fff4e5", fs=6.8)
        box(ax, x + 1.55, 0.35, 1.3, 0.45, "Heartbeat thread\n(every 0.25 s)", "white", fs=6.8)
        cx = x + 1.5
        arrow(ax, 2.6 + i * 0.3, 3.5, cx - 0.25, 2.72, color=BLUE, lw=1.2)
        arrow(ax, cx + 0.25, 2.72, 6.3 + i * 0.3, 3.5, color=ORANGE, lw=1.2)
    ax.text(0.25, 3.2, "TASK(id, begin, end)", fontsize=8, color=BLUE)
    ax.text(7.95, 3.2, "RESULT(id, 16 shard\nsections) + HEARTBEAT", fontsize=8, color=ORANGE)
    ax.text(5.0, 0.02, "TCP over the LAN  |  dataset replicated on every node (deterministic generator, size verified at HELLO)",
            ha="center", fontsize=7.8, color=GREY)
    fig.savefig(os.path.join(D, "fig_architecture_final.png"), dpi=200, bbox_inches="tight")
    plt.close(fig)


def node():
    s = pd.read_csv(os.path.join(D, "summary_node.csv"))
    fig, axs = plt.subplots(1, 2, figsize=(11, 3.0))
    for ax, ds, tgt in [(axs[0], "auth_12M.log", True), (axs[1], "auth_48M.log", False)]:
        for agg, col, lab in [("local", "#9bb8e8", "tree merge + serial report (Part 2)"),
                              ("sharded", "#2a6fdb", "sharded merge + parallel report (Part 3)")]:
            d = s[(s["dataset"] == ds) & (s["agg"] == agg)].sort_values("threads")
            ax.plot(d.threads, d.speedup, "o-", color=col, label=lab)
        if tgt:
            ax.plot([8, 24], [4, 6], "k*", ms=9, label="targets T2 (4x at 8, 6x at 24)")
        ax.plot([1, 24], [1, 24], ":", color="#aaa", label="ideal")
        ax.set_ylim(0, 10); ax.set_xticks([1, 2, 4, 8, 16, 24]); ax.grid(alpha=0.3)
        ax.set_xlabel("OpenMP threads (one process)"); ax.set_ylabel("speedup vs lg_seq")
        ax.set_title(f"({'a' if tgt else 'b'}) lg_par, {ds.replace('auth_', '').replace('.log', '')} lines")
        ax.legend(fontsize=7, loc="upper left")
    fig.tight_layout(); fig.savefig(os.path.join(D, "fig_node.png"), dpi=200); plt.close(fig)


def strong():
    s = pd.read_csv(os.path.join(D, "summary_strong.csv"))
    fig, axs = plt.subplots(1, 3, figsize=(11, 3.4))
    for net, enc, col, name in CFG:
        d = s[(s["net"] == net) & (s["encoding"] == enc)].sort_values("nodes")
        if d.empty:
            continue
        axs[0].errorbar(d.nodes, d.t_total_median, yerr=[d.t_total_median - d.t_total_min, d.t_total_max - d.t_total_median],
                        fmt="o-", color=col, label=name, capsize=3)
        axs[1].plot(d.nodes, d.speedup_vs_seq, "o-", color=col, label=name)
        axs[2].plot(d.nodes, d.speedup_vs_1node, "o-", color=col, label=name)
    seq = s.seq_median.iloc[0]
    axs[0].axhline(seq, ls="--", color="#888", label=f"lg_seq {seq:.2f} s")
    axs[0].set_yscale("log"); axs[0].set_yticks([1, 2, 4, 8]); axs[0].set_yticklabels(["1", "2", "4", "8"])
    axs[0].yaxis.set_minor_formatter(matplotlib.ticker.NullFormatter())
    axs[0].set_ylabel("run time (s), median, min-max"); axs[0].set_title("(a) Strong scaling, 48M lines")
    axs[1].axhline(5, ls=":", color="black", label="target T3: 5x vs seq")
    axs[1].set_ylabel("speedup vs lg_seq"); axs[1].set_title("(b) Speedup over the sequential baseline")
    if "ceiling_vs_1node" in s:
        c = s[(s["net"] == "local") & (s["encoding"] == "sharded")].sort_values("nodes")
        axs[2].plot(c.nodes, c.ceiling_vs_1node, "s--", color=CEIL, label="one-PC ceiling: lg_par 8n vs 8 threads")
    axs[2].plot([1, 3], [1, 3], ":", color="#aaa", label="ideal (separate PCs)")
    axs[2].set_ylabel("speedup vs 1 node"); axs[2].set_title("(c) Speedup over one node")
    for ax in axs:
        ax.set_xticks([1, 2, 3]); ax.set_xlabel("nodes (workers x 8 threads)"); ax.grid(alpha=0.3)
    axs[0].legend(fontsize=6.2); axs[1].legend(fontsize=6.2); axs[2].legend(fontsize=6.2)
    fig.tight_layout(); fig.savefig(os.path.join(D, "fig_strong.png"), dpi=200); plt.close(fig)


def weak_and_comm():
    w = pd.read_csv(os.path.join(D, "summary_weak.csv"))
    s = pd.read_csv(os.path.join(D, "summary_strong.csv"))
    fig, axs = plt.subplots(1, 3, figsize=(11, 3.3))
    for net, col, lab, sty in [("local", "#2a6fdb", "LogGuard, no link limit", "o-"), ("1gbe", "#3a9d5d", "LogGuard, 1 GbE emulated", "o-"),
                               ("lg_par ceiling", CEIL, "one-PC ceiling: lg_par, 8n threads", "s--")]:
        d = w[w["net"] == net].sort_values("nodes")
        if not d.empty:
            axs[0].plot(d.nodes, d.weak_efficiency, sty, color=col, label=lab)
    axs[0].axhline(0.75, ls=":", color="black", label="target T4 = 0.75")
    axs[0].set_ylim(0, 1.1); axs[0].set_xticks([1, 2, 3]); axs[0].set_xlabel("nodes (16M lines per node)")
    axs[0].set_ylabel("weak-scaling efficiency T1/TN"); axs[0].grid(alpha=0.3); axs[0].legend(fontsize=6.5); axs[0].set_title("(a) Weak scaling")
    # side-by-side bars: computation and communication overlap in time, so they are not stacked
    ax = axs[1]
    labels, tot, comp, comm = [], [], [], []
    for (net, enc), lab in [(("local", "sharded"), "shard\nlocal"), (("local", "compact"), "unshard\nlocal"),
                            (("1gbe", "raw"), "raw\n1GbE"), (("1gbe", "sharded"), "shard\n1GbE")]:
        for n in (1, 3):
            r = s[(s["net"] == net) & (s["encoding"] == enc) & (s["nodes"] == n)]
            if r.empty:
                continue
            r = r.iloc[0]
            labels.append(f"{lab}\n{n} node{'s' if n > 1 else ''}")
            tot.append(r.t_total_median); comp.append(r.worker_compute_sum_median / n); comm.append(r.t_coord_recv_median)
    import numpy as np
    x = np.arange(len(labels)); bw = 0.27
    ax.bar(x - bw, tot, bw, color="#bbbbbb", label="total run time")
    ax.bar(x, comp, bw, color="#2a6fdb", label="computation (mean per worker)")
    ax.bar(x + bw, comm, bw, color="#f28e2b", label="communication (coordinator receive)")
    ax.set_xticks(list(x)); ax.set_xticklabels(labels, fontsize=5.8); ax.set_ylabel("seconds"); ax.legend(fontsize=6.3)
    ax.set_ylim(0, max(tot) * 1.35); ax.grid(alpha=0.3, axis="y")
    ax.set_title("(b) Computation vs communication")
    ax = axs[2]
    c = pd.read_csv(os.path.join(D, "summary_comm.csv"))
    t = c[c["label"].str.startswith("task")].copy()
    t["mb"] = t["label"].str.replace("task", "").astype(int)
    t = t.sort_values("mb")
    ax.plot(t.mb, t.t_total_median, "o-", color="#8f5bd6", label="run time (s)")
    ax.set_xscale("log", base=2); ax.set_xlabel("task size (MB), 3 nodes"); ax.set_ylabel("seconds")
    ax.set_ylim(0, max(t.t_total_median) * 1.3)
    ax2 = ax.twinx()
    ax2.plot(t.mb, t.bytes_from_workers_median / 1e6, "s--", color="#f28e2b", label="result bytes (MB)")
    ax2.set_ylabel("MB returned to coordinator"); ax2.set_ylim(0, max(t.bytes_from_workers_median / 1e6) * 1.3)
    ax.grid(alpha=0.3); ax.set_title("(c) Task granularity")
    h1, l1 = ax.get_legend_handles_labels(); h2, l2 = ax2.get_legend_handles_labels(); ax.legend(h1 + h2, l1 + l2, fontsize=7, loc="lower left")
    fig.tight_layout(); fig.savefig(os.path.join(D, "fig_weak_comm.png"), dpi=200); plt.close(fig)


def fault():
    f = pd.read_csv(os.path.join(D, "summary_fault.csv"))
    order = [("no failure", "#2a6fdb"), ("crash at 50%", "#d64545"), ("freeze at 50%", "#d64545"),
             ("freeze at 50%, suspicion off", "#e8a0a0"), ("no failure, 1 GbE", "#2a6fdb"), ("crash at 50%, 1 GbE", "#d64545"),
             ("WAL, fsync every 10 tasks", "#f28e2b"), ("WAL, fsync every 5 tasks", "#f28e2b"), ("WAL, fsync every 1 tasks", "#f28e2b"),
             ("snapshot every 10 tasks", "#f6c08a"), ("snapshot every 5 tasks", "#f6c08a"),
             ("straggler (w1 3x slower)", "#8f5bd6"), ("straggler + speculation", "#3a9d5d")]
    order = [o for o in order if o[0] in set(f.scenario)]
    f = f.set_index("scenario").loc[[o[0] for o in order]].reset_index()
    fig, ax = plt.subplots(figsize=(11, 3.9))
    y = range(len(f))
    ax.barh(list(y), f.t_total_median, color=[o[1] for o in order],
            xerr=[f.t_total_median - f.t_total_min, f.t_total_max - f.t_total_median], capsize=3)
    for i, r in f.iterrows():
        txt = f"{r.t_total_median:.2f} s"
        if "t_suspect_median" in r and not pd.isna(r.get("t_suspect_median")) and r.t_suspect_median >= 0:
            txt += f"  (suspected {r.t_suspect_median:.2f} s)"
        if not pd.isna(r.get("t_detect_median")):
            txt += f"  (detected {r.t_detect_median:.2f} s, recovered {r.t_recovered_median:.2f} s)"
        ax.text(r.t_total_max + 0.05, i, txt, va="center", fontsize=7.2)
    ax.set_yticks(list(y)); ax.set_yticklabels(f.scenario.str.replace("every 1 tasks", "every task"), fontsize=8); ax.invert_yaxis()
    ax.set_xlabel("run time, 48M lines, 3 nodes x 8 threads (median of 5, min-max); times in brackets from job start")
    ax.set_xlim(0, f.t_total_max.max() * 1.75); ax.grid(alpha=0.3, axis="x")
    fig.tight_layout(); fig.savefig(os.path.join(D, "fig_fault.png"), dpi=200); plt.close(fig)


if __name__ == "__main__":
    architecture()
    if os.path.exists(os.path.join(D, "summary_node.csv")):
        node()
    strong(); weak_and_comm(); fault()
    print("figures written to", D)
