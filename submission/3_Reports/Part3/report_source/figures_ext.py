"""Figures of the extended report. Every measured value is read from logguard_siem/results/ext/*.json.
python figures_ext.py   (needs matplotlib)"""
import json, os, statistics as st, sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch
os.chdir(os.path.dirname(os.path.abspath(__file__)))
R = "../logguard_siem/results/ext/"; os.makedirs("fig", exist_ok=True)
B, O, G, INK, MUT, GRID = "#257de0", "#f47230", "#00b894", "#1c1c1a", "#6b6a66", "#e4e3df"
plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 8.5, "text.color": INK, "axes.labelcolor": INK, "axes.edgecolor": "#b8b7b2", "xtick.color": MUT,
                     "ytick.color": INK, "axes.spines.top": False, "axes.spines.right": False, "axes.titlesize": 9, "axes.titleweight": "bold", "axes.titlelocation": "left"})
load = lambda n: json.load(open(R + n + ".json"))
def med(rows, key, name, f="t", **kw):
    v = [r[f] for r in rows if r[key] == name and all(r[k] == x for k, x in kw.items())]; return st.median(v), min(v), max(v)
def save(n): plt.savefig(f"fig/{n}.png", dpi=220, bbox_inches="tight", facecolor="white"); plt.close()
def hbar(ax, names, vals, cols, fmt="{:.2f} s", pad=.015):
    y = range(len(names))[::-1]; m = max(v[0] for v in vals)
    ax.barh(list(y), [v[0] for v in vals], height=.62, color=cols)
    for yy, v in zip(y, vals):
        ax.plot([v[1], v[2]], [yy, yy], color=INK, lw=1); ax.text(max(v[0], v[2]) + m * pad, yy, fmt.format(v[0]), va="center")
    ax.set_yticks(list(y), names); ax.tick_params(length=0); ax.set_xlim(0, m * 1.17); ax.xaxis.grid(True, color=GRID, lw=.7); ax.set_axisbelow(True); ax.spines["left"].set_visible(False)

def arch():
    fig, ax = plt.subplots(figsize=(7.4, 3.9)); ax.set_xlim(0, 100); ax.set_ylim(0, 54); ax.axis("off")
    def box(x, y, w, h, t, c="white", e=INK, s=7, b=False): ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0,rounding_size=1", fc=c, ec=e, lw=1.1)); ax.text(x + w / 2, y + h / 2, t, ha="center", va="center", fontsize=s, fontweight="bold" if b else None, linespacing=1.35)
    def arr(a, b, c=INK, st="-|>", ls="-", r=0): ax.annotate("", b, a, arrowprops=dict(arrowstyle=st, color=c, lw=1.3, ls=ls, shrinkA=0, shrinkB=0, connectionstyle=f"arc3,rad={r}"))
    box(2, 41, 17, 9, "Browser\n(live dashboard)", "#f4f4f2"); box(31, 40, 28, 11, "Primary coordinator\ntask queue, exactly-once merge,\nfailure detection, HTTP", "#dcebfb", B)
    box(72, 40, 27, 11, "Standby coordinator\nmerges the same results,\ntakes over with a majority", "#fdeadd", O)
    arr((31, 45.5), (19, 45.5), MUT, "<|-|>"); ax.text(25, 46.6, "HTTP", ha="center", fontsize=7, color=MUT)
    arr((59, 45.5), (72, 45.5), O); ax.text(65.5, 46.6, "every accepted\nresult", ha="center", fontsize=7, color=MUT)
    xs = (1, 36.5, 72)
    for i, x in enumerate(xs):
        box(x, 13, 27, 14, f"Node {i+1}\nmap: parse, count (OpenMP)\nreduce: rules for its partitions\nstream: detector state", "#def6f0", G)
        box(x + 5, 1.5, 16, 6.5, "local log replica", "#f4f4f2"); arr((x + 13, 8), (x + 13, 13), MUT)
        arr((45, 40), (x + 13, 27), B, "<|-|>")
        arr((86, 40), (x + 15, 27), O, "-|>", (0, (4, 3)))
    ax.text(17, 34.5, "tasks, results,\nheartbeats (TCP)", fontsize=7, color=MUT, ha="center"); ax.text(93.5, 33, "after takeover", fontsize=7, color=MUT, ha="center")
    arr((28, 18), (36.5, 18), G, "<|-|>"); arr((63.5, 18), (72, 18), G, "<|-|>"); ax.text(32.2, 19, "shuffle", ha="center", fontsize=7, color=MUT); ax.text(67.7, 19, "shuffle", ha="center", fontsize=7, color=MUT)
    save("arch")

def engines():
    e = load("engines"); D = {"12M": "12M lines (1.28 GB)", "48M": "48M lines (5.12 GB)"}
    names = ["sequential", "OpenMP, 8 threads", "OpenMP, 24 threads", "3 nodes x 8 threads", "GPU", "Spark, warm", "Spark, first run with start-up"]
    lab = ["Sequential C++", "OpenMP, 8 threads", "OpenMP, 24 threads", "Distributed, 3 x 8 threads", "GPU (CUDA)", "Spark, 24 cores, warm", "Spark, first run + start-up"]
    fig, ax = plt.subplots(1, 2, figsize=(7.4, 2.35), sharey=True)
    for a, d in zip(ax, D): hbar(a, lab, [med(e, "engine", n, data=d) for n in names], [B] * 5 + [O] * 2); a.set_title(D[d]); a.set_xlabel("Time (s), median, line = min to max")
    plt.tight_layout(w_pad=1.5); save("engines")

def mapreduce():
    m = load("mapreduce"); a3 = load("ablation"); fig, ax = plt.subplots(1, 3, figsize=(7.4, 2.5), gridspec_kw={"width_ratios": [1.05, 1, 1.05]})
    n = ["1 node", "2 nodes", "3 nodes"]; mp = [med(m, "config", k, "t_map")[0] for k in n]; rd = [med(m, "config", k, "t_reduce")[0] for k in n]
    ax[0].bar(n, mp, .6, color=B, label="map"); ax[0].bar(n, rd, .6, bottom=[x + .008 for x in mp], color=O, label="shuffle + reduce")
    for i, (x, y) in enumerate(zip(mp, rd)): ax[0].text(i, x + y + .03, f"{med(m, 'config', n[i])[0]:.2f}", ha="center")
    ax[0].set_ylabel("Time (s)"); ax[0].legend(frameon=False, fontsize=7.5, loc="upper right"); ax[0].set_ylim(0, 1.5); ax[0].set_title("(a) Scaling")
    f = ["3 nodes", "3 nodes, crash in map", "3 nodes, crash in reduce", "3 nodes, one freezes"]; v = [med(m, "config", k) for k in f]
    ax[1].bar(["none", "crash,\nmap", "crash,\nreduce", "freeze"], [x[0] for x in v], .6, color=B); ax[1].set_title("(b) One node fails"); ax[1].set_ylim(0, 3)
    for i, x in enumerate(v): ax[1].plot([i, i], x[1:], color=INK, lw=1); ax[1].text(i, max(x[0], x[2]) + .05, f"{x[0]:.2f}", ha="center")
    rules = [("SLOW_SSH", "slow attack", O), ("BOTNET", "botnet", G), ("LOGIN_AFTER", "login after attack", B)]
    for r, l, c in rules:
        y = [100 * next(x["without"] / x["with_shuffle"] for x in a3 if x["sites"] == k and x["rule"] == r) for k in (3, 8, 16)]
        ax[2].plot([3, 8, 16], y, "-o", color=c, lw=2, ms=5); print("ablation", r, y)
        ax[2].text(16.5, y[-1] + {"BOTNET": -5, "LOGIN_AFTER": 3}.get(r, 2), l, va="center", fontsize=7.5)
    ax[2].set_xticks([3, 8, 16]); ax[2].set_xlim(2, 25); ax[2].set_ylim(-5, 106); ax[2].set_xlabel("Sites analysed separately"); ax[2].set_ylabel("Alerts still found (%)"); ax[2].set_title("(c) Without a shuffle")
    for a in ax: a.yaxis.grid(True, color=GRID, lw=.7); a.set_axisbelow(True); a.tick_params(length=0)
    plt.tight_layout(w_pad=1.2); save("mapreduce")

def stream():
    s = load("stream"); fig, ax = plt.subplots(1, 2, figsize=(7.4, 2.3), gridspec_kw={"width_ratios": [1.15, 1.3]})
    k = [f"max, {i} detector" + "s" * (i > 1) for i in (1, 2, 3)]; v = [tuple(x / 1e6 for x in med(s, "config", q, "lines_per_s")) for q in k]
    v += [tuple(x / 1e6 for x in med(load("stream_affinity"), "agent_on", c, "lines_per_s")) for c in ("P-cores", "E-cores")]; print(v)
    ax[0].bar(range(5), [x[0] for x in v], .6, color=[B] * 3 + [O] * 2); ax[0].set_xticks(range(5), ["1", "2", "3", "3, fast\ncore", "3, slow\ncore"]); ax[0].set_xlabel("Detectors (orange: agent fixed to a core type)")
    ax[0].set_ylabel("Million lines per second"); ax[0].set_title("(a) Highest rate")
    for i, x in enumerate(v): ax[0].plot([i, i], x[1:], color=INK, lw=1); ax[0].text(i, max(x[0], x[2]) + .08, f"{x[0]:.1f}", ha="center")
    ax[0].set_ylim(0, 5.3)
    q = [100_000, 500_000, 1_000_000, 2_000_000, 3_000_000]
    for f, l, c in (("lat_p50_ms", "median", B), ("lat_p99_ms", "99th percentile", O)):
        y = [med(s, "config", f"rate {r}", f)[0] for r in q]; ax[1].plot([r / 1e6 for r in q], y, "-o", color=c, lw=2, ms=5); ax[1].text(3.08, y[-1], l, va="center", fontsize=7.5); print(f, y)
    ax[1].set_xlim(0, 3.75); ax[1].set_ylim(0); ax[1].set_xlabel("Input rate (million lines per second), 3 detectors"); ax[1].set_ylabel("Delay per batch (ms)"); ax[1].set_title("(b) Delay from reading a line to its result")
    for a in ax: a.yaxis.grid(True, color=GRID, lw=.7); a.set_axisbelow(True); a.tick_params(length=0)
    plt.tight_layout(w_pad=1.5); save("stream")

for f in (sys.argv[1:] or ["arch", "engines", "mapreduce", "stream"]): globals()[f]()
