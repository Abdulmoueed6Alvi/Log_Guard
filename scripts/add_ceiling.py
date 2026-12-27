"""Add the one-PC ceiling columns to summary_strong.csv from summary_node.csv
(used when the strong section was run without the node section)."""
import os
import pandas as pd
D = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "results", "part3")
s = pd.read_csv(os.path.join(D, "summary_strong.csv"))
n = pd.read_csv(os.path.join(D, "summary_node.csv"))
p = n[(n["dataset"] == "auth_48M.log") & (n["agg"] == "sharded")].set_index("threads").t_total_median
s["ceiling_vs_1node"] = [round(p[8] / p[8 * k], 3) for k in s.nodes]
s["lg_par_time"] = [p[8 * k] for k in s.nodes]
s.to_csv(os.path.join(D, "summary_strong.csv"), index=False)
print(s[["net", "encoding", "nodes", "t_total_median", "speedup_vs_1node", "ceiling_vs_1node"]])
