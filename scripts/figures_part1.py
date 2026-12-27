"""Figures for the Part 1 design report (architecture, decomposition, failure
handling, profile, performance prediction).

  python scripts/figures_part1.py
"""
import csv
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyArrowPatch, FancyBboxPatch

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "results", "part1")
os.makedirs(OUT, exist_ok=True)
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 10})

BLUE, ORANGE, GREEN, RED, PURPLE, GREY = "#2a6fdb", "#f28e2b", "#3a9d5d", "#d64545", "#8f5bd6", "#6b6b6b"


def box(ax, x, y, w, h, text, fc, ec="#222222", fs=9, bold=False, tc="black"):
    ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.02,rounding_size=0.08", fc=fc, ec=ec, lw=1.2))
    ax.text(x + w / 2, y + h / 2, text, ha="center", va="center", fontsize=fs, color=tc,
            fontweight="bold" if bold else "normal", wrap=True)


def arrow(ax, x1, y1, x2, y2, color="#222222", style="-|>", lw=1.3, ls="-", text=None, tpos=0.5, toff=(0, 0.12), fs=8):
    ax.add_patch(FancyArrowPatch((x1, y1), (x2, y2), arrowstyle=style, mutation_scale=12, color=color, lw=lw, linestyle=ls))
    if text:
        ax.text(x1 + (x2 - x1) * tpos + toff[0], y1 + (y2 - y1) * tpos + toff[1], text, fontsize=fs, color=color,
                ha="center", va="center")


def fig_architecture():
    fig, ax = plt.subplots(figsize=(10, 5.6))
    ax.set_xlim(0, 10); ax.set_ylim(0, 5.6); ax.axis("off")
    # coordinator
    ax.add_patch(FancyBboxPatch((3.0, 3.55), 4.0, 1.85, boxstyle="round,pad=0.02,rounding_size=0.1", fc="#eaf1fd", ec=BLUE, lw=1.6))
    ax.text(5.0, 5.2, "Node 1 - Coordinator (lg_coord)", ha="center", fontsize=10, fontweight="bold", color=BLUE)
    box(ax, 3.15, 4.3, 1.2, 0.65, "Task queue\n(64 MB byte\nranges)", "white", fs=7.5)
    box(ax, 4.45, 4.3, 1.2, 0.65, "Scheduler +\nfailure detector\n(heartbeats)", "white", fs=7.5)
    box(ax, 5.75, 4.3, 1.15, 0.65, "Merge thread\n(exactly-once\nby task id)", "white", fs=7.5)
    box(ax, 3.15, 3.65, 2.5, 0.5, "Finalize: parallel sort (IP,minute),\nsliding window, report", "white", fs=7.2)
    box(ax, 5.75, 3.65, 1.15, 0.5, "Checkpoint\n(optional)", "#fff4e5", fs=7.2)
    arrow(ax, 6.32, 4.3, 6.32, 4.15, lw=1)
    # workers
    xs = [0.2, 3.5, 6.8]
    for i, x in enumerate(xs):
        ax.add_patch(FancyBboxPatch((x, 0.25), 3.0, 2.45, boxstyle="round,pad=0.02,rounding_size=0.1", fc="#eef8f1", ec=GREEN, lw=1.4))
        ax.text(x + 1.5, 2.5, f"Node {i + 1} - Worker w{i + 1} (lg_worker)", ha="center", fontsize=9, fontweight="bold", color=GREEN)
        for t in range(4):
            box(ax, x + 0.15 + t * 0.7, 1.55, 0.6, 0.6, f"T{t}" if t < 3 else "...", "white", fs=8)
        ax.text(x + 1.5, 1.35, "OpenMP team: 4 MB blocks, dynamic schedule,\nthread-local aggregates, tree merge", ha="center",
                va="top", fontsize=7.2)
        box(ax, x + 0.15, 0.35, 1.3, 0.5, "Local replica\nauth.log (5.1 GB)", "#fff4e5", fs=7)
        box(ax, x + 1.55, 0.35, 1.3, 0.5, "Heartbeat thread\n(every 0.5 s)", "white", fs=7)
        cx = x + 1.5
        arrow(ax, 3.35 + i * 0.3, 3.55, cx - 0.25, 2.72, color=BLUE, lw=1.2)
        arrow(ax, cx + 0.25, 2.72, 6.0 + i * 0.3, 3.55, color=ORANGE, lw=1.2)
    ax.text(1.35, 3.35, "TASK(id, begin, end)", fontsize=8, color=BLUE)
    ax.text(7.2, 3.35, "RESULT(id, partial aggregate)\n+ HEARTBEAT", fontsize=8, color=ORANGE)
    ax.text(5.0, 0.02, "TCP over 1 GbE LAN  |  dataset replicated on every node (deterministic generator, size verified at HELLO)",
            ha="center", fontsize=7.8, color=GREY)
    fig.savefig(os.path.join(OUT, "fig_architecture.png"), dpi=200, bbox_inches="tight")
    plt.close(fig)


def fig_decomposition():
    fig, ax = plt.subplots(figsize=(10, 3.6))
    ax.set_xlim(0, 10); ax.set_ylim(0, 3.6); ax.axis("off")
    # file
    ax.text(0.1, 3.35, "Input file (time-ordered log lines)", fontsize=9, fontweight="bold")
    cols = [BLUE, GREEN, PURPLE, BLUE, GREEN, PURPLE, BLUE, GREEN]
    for k in range(8):
        box(ax, 0.1 + k * 1.2, 2.55, 1.15, 0.55, f"task {k}\n64 MB", cols[k] + "33", ec=cols[k], fs=8)
    ax.text(9.75, 2.82, "...", fontsize=14)
    ax.text(0.1, 2.25, "Level 1 (distributed): tasks pulled by workers  -  colour = worker that ran it (dynamic, not fixed)", fontsize=8.2, color=GREY)
    # zoom into a task
    ax.add_patch(FancyBboxPatch((0.1, 0.15), 5.6, 1.85, boxstyle="round,pad=0.02", fc="white", ec=GREY, lw=1, ls="--"))
    ax.text(0.2, 1.8, "Level 2 (shared memory) inside one task", fontsize=8.5, fontweight="bold")
    for b in range(8):
        box(ax, 0.25 + b * 0.66, 1.1, 0.6, 0.45, f"4MB\nT{b % 4}", "#f5f5f5", fs=7)
    for t in range(4):
        box(ax, 0.35 + t * 1.3, 0.3, 1.1, 0.45, f"Agg T{t}", "#eef8f1", ec=GREEN, fs=7.5)
    ax.text(5.0, 0.95, "boundary rule: a line belongs to the\nrange that contains its FIRST byte", fontsize=7, ha="center", color=RED)
    # merge path
    box(ax, 6.1, 1.15, 1.6, 0.6, "tree merge\nlog2(T) rounds", "#eef8f1", ec=GREEN, fs=8)
    box(ax, 6.1, 0.25, 1.6, 0.6, "serialise partial\naggregate (blob)", "white", fs=8)
    box(ax, 8.1, 1.15, 1.75, 0.6, "coordinator merge\n(+, min, max, union)", "#eaf1fd", ec=BLUE, fs=8)
    box(ax, 8.1, 0.25, 1.75, 0.6, "detect: window\n10 min >= 20 fails", "#fde8e8", ec=RED, fs=8)
    arrow(ax, 5.7, 0.55, 6.1, 1.4)
    arrow(ax, 6.9, 1.15, 6.9, 0.85)
    arrow(ax, 7.7, 0.55, 8.1, 1.4)
    arrow(ax, 8.97, 1.15, 8.97, 0.85)
    fig.savefig(os.path.join(OUT, "fig_decomposition.png"), dpi=200, bbox_inches="tight")
    plt.close(fig)


def fig_failure():
    fig, ax = plt.subplots(figsize=(10, 3.4))
    ax.set_xlim(0, 10); ax.set_ylim(0, 3.4); ax.axis("off")
    lanes = [("Coordinator", 2.9, BLUE), ("w1", 2.15, GREEN), ("w2", 1.4, RED), ("w3", 0.65, GREEN)]
    for name, y, c in lanes:
        ax.text(0.05, y, name, fontsize=9, fontweight="bold", color=c, va="center")
        ax.plot([1.1, 9.9], [y, y], color="#cccccc", lw=1)
    # tasks
    def task(x0, x1, y, label, c):
        box(ax, x0, y - 0.17, x1 - x0, 0.34, label, c + "40", ec=c, fs=7)
    task(1.2, 2.6, 2.15, "t0", GREEN); task(2.65, 4.1, 2.15, "t3", GREEN); task(4.15, 5.6, 2.15, "t5", GREEN); task(5.65, 7.1, 2.15, "t7", GREEN)
    task(1.2, 2.6, 1.4, "t1", RED); task(2.65, 3.6, 1.4, "t4 lost", RED)
    task(1.2, 2.6, 0.65, "t2", GREEN); task(2.65, 4.1, 0.65, "t6", GREEN); task(4.15, 5.6, 0.65, "t4 (re-run)", ORANGE); task(5.65, 7.1, 0.65, "t8", GREEN)
    ax.plot(3.6, 1.4, marker="X", ms=14, color=RED)
    ax.text(3.6, 1.0, "crash", color=RED, fontsize=8, ha="center")
    arrow(ax, 3.62, 1.55, 3.75, 2.78, color=RED)
    ax.text(3.45, 1.78, "TCP reset (immediate)", color=RED, fontsize=7.8, ha="right", va="center")
    ax.text(3.8, 2.95, "detect -> mark dead -> re-queue t4", fontsize=7.8, color=BLUE)
    arrow(ax, 4.15, 2.85, 4.6, 0.85, color=ORANGE, text="TASK t4", tpos=0.72, toff=(0.5, 0))
    ax.text(7.3, 2.95, "merge t4 once (task id);\nduplicate results discarded", fontsize=7.8, color=BLUE)
    ax.text(1.2, 0.12, "Frozen node: no heartbeat for 3 s -> same path.  Coordinator crash: restart with --resume from the last checkpoint.",
            fontsize=7.8, color=GREY)
    fig.savefig(os.path.join(OUT, "fig_failure.png"), dpi=200, bbox_inches="tight")
    plt.close(fig)


def fig_profile():
    rows = list(csv.DictReader(open(os.path.join(OUT, "profile_stages_12M.csv"))))
    t = [float(r["median_s"]) for r in rows]
    parts = [("Read (fread)", t[0]), ("Split lines", t[1] - t[0]), ("Parse fields", t[2] - t[1]),
             ("IP/hour/user maps", t[3] - t[2]), ("(user,IP) pair set", t[4] - t[3]),
             ("(IP,minute) map", t[5] - t[4]), ("Other aggregate", t[6] - t[5]), ("Finalize (serial)", t[7])]
    total = sum(p[1] for p in parts)
    colors = [GREY, "#9aa5b1", BLUE, GREEN, "#7cc49a", PURPLE, "#c9b6ef", RED]
    fig, ax = plt.subplots(figsize=(10, 2.6))
    left = 0
    for (name, v), c in zip(parts, colors):
        ax.barh([0], [v], left=left, color=c, edgecolor="white")
        if v / total > 0.04:
            ax.text(left + v / 2, 0, f"{name}\n{v:.2f} s ({100 * v / total:.0f}%)", ha="center", va="center", fontsize=7.4,
                    color="white" if c in (BLUE, PURPLE, RED, GREY, GREEN) else "black")
        left += v
    ax.set_yticks([]); ax.set_xlim(0, total * 1.001)
    ax.set_xlabel("seconds (median of 5 runs, 12M lines / 1.28 GB, i9-13980HX, warm page cache)")
    ax.set_title("Sequential prototype: stage-wise profile", fontsize=10)
    for s in ["top", "right", "left"]:
        ax.spines[s].set_visible(False)
    fig.savefig(os.path.join(OUT, "fig_profile.png"), dpi=200, bbox_inches="tight")
    plt.close(fig)
    return parts, total


def fig_prediction(f):
    import numpy as np
    p = np.array([1, 2, 4, 8, 16, 24])
    amdahl = 1 / (f + (1 - f) / p)
    gust = p - f * (p - 1)
    fig, axs = plt.subplots(1, 2, figsize=(10, 3.4))
    ax = axs[0]
    ax.plot(p, p, "--", color=GREY, label="ideal")
    ax.plot(p, amdahl, "o-", color=BLUE, label=f"Amdahl, f = {f:.3f}")
    ax.plot(p, gust, "s-", color=GREEN, label="Gustafson (scaled)")
    ax.set_xlabel("processing elements p (threads)"); ax.set_ylabel("predicted speedup")
    ax.set_xticks(p); ax.grid(alpha=0.3); ax.legend(fontsize=8)
    ax.set_title("Node level", fontsize=10)
    # cluster model
    ax = axs[1]
    T_seq, T_fin = 8.03, 0.71
    T_par = T_seq - T_fin
    nodes = np.array([1, 2, 3, 4])
    s_node = 1 / (0.0 + 1 / 8 / 0.7)  # 8 threads at 70 % efficiency (memory-bandwidth bound)
    # measured on the prototype: 313 MB of partial aggregates for 48M lines (6.1 % of input)
    for beta, R, c, lab in [(None, 0, BLUE, "no network cost (upper bound)"),
                            (117e6, 313e6, ORANGE, "1 GbE, raw results (313 MB)"),
                            (117e6, 100e6, GREEN, "1 GbE, compact results (~100 MB, planned)")]:
        comp = T_par / (nodes * s_node)
        comm = 0 if beta is None else 77 * 2 * 0.0002 + R / beta
        T = np.maximum(comp, comm) + 0.25 + 0.05 * nodes
        ax.plot(nodes, T_seq / T, "o-", color=c, label=lab)
    ax.set_xlabel("nodes (8 threads each), 48M lines"); ax.set_ylabel("predicted speedup vs sequential")
    ax.set_xticks(nodes); ax.grid(alpha=0.3); ax.legend(fontsize=7.5)
    ax.set_title("Cluster level (Hockney comm. model)", fontsize=10)
    fig.tight_layout()
    fig.savefig(os.path.join(OUT, "fig_prediction.png"), dpi=200, bbox_inches="tight")
    plt.close(fig)
    return amdahl, gust


if __name__ == "__main__":
    fig_architecture(); fig_decomposition(); fig_failure()
    parts, total = fig_profile()
    f = parts[-1][1] / total
    a, g = fig_prediction(f)
    print("serial fraction", f, "amdahl", [round(x, 2) for x in a], "gustafson", [round(x, 2) for x in g])
