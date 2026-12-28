"""The failed-login analysis in Apache Spark (DataFrame API, no Python UDFs).

Writes the same report as lg_seq, byte for byte, so that the run times compare
equal work.  Only built-in column functions are used: they run as generated
Java code inside the JVM, which is the fast way to use Spark from Python.

  python spark/spark_logguard.py --data ../data/auth_12M.log --out spark.txt --cores 24 [--repeat 3]
JAVA_HOME must point to a JDK 17.
"""
import argparse, json, os, sys, time

ap = argparse.ArgumentParser()
ap.add_argument("--data", required=True); ap.add_argument("--out", required=True)
ap.add_argument("--cores", type=int, default=os.cpu_count()); ap.add_argument("--memory", default="12g")
ap.add_argument("--partitions", type=int, default=0, help="shuffle partitions, default = cores")
ap.add_argument("--no-cache", action="store_true"); ap.add_argument("--profile", action="store_true"); ap.add_argument("--repeat", type=int, default=1)
a = ap.parse_args()
os.environ["PYSPARK_PYTHON"] = sys.executable
T0 = time.time()
from pyspark.sql import SparkSession, functions as F, Window
from pyspark import StorageLevel

tmp = os.path.abspath(os.path.join(os.path.dirname(a.out) or ".", "spark_tmp"))
spark = (SparkSession.builder.master(f"local[{a.cores}]").appName("logguard").config("spark.driver.memory", a.memory)
         .config("spark.sql.shuffle.partitions", a.partitions or a.cores).config("spark.ui.enabled", "false").config("spark.local.dir", tmp)
         .config("spark.sql.session.timeZone", "UTC").config("spark.driver.bindAddress", "127.0.0.1").config("spark.driver.host", "127.0.0.1").getOrCreate())
spark.sparkContext.setLogLevel("ERROR")
t_start = time.time() - T0
WINDOW, THRESHOLD, SPRAY, TOP = 10, 20, 200, None


def report(step=lambda n: None):
    # words: time host sshd[pid]: Failed password for [invalid user] NAME from IP port N ssh2
    # Each line is split once; the address becomes a number at once (cheaper to cache, group and sort).
    lines = spark.read.text(a.data).filter(F.length("value") > 0)
    w = lambda i: F.get("w", F.lit(i))
    x = lines.select(F.col("value").rlike(r"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ [^\]]*\]: ").alias("hdr"),
                     F.expr("try_cast(substring(value, 1, 16) as timestamp)").alias("ts"), F.split("value", " ").alias("w"))
    x = x.select("hdr", "ts", w(3).alias("a"), w(4).alias("b"), w(6).alias("w6"), w(7).alias("w7"), w(8).alias("w8"), w(10).alias("w10"))
    inv = (F.col("a") == "Failed") & (F.col("w6") == "invalid") & (F.col("w7") == "user")
    x = x.select(F.when(~F.col("hdr"), 0).when(F.col("b").isin("password", "publickey") & F.col("a").isin("Failed", "Accepted"),
                        F.when(F.col("a") == "Accepted", 4).when(inv, 3).otherwise(2)).otherwise(1).alias("kind"),
                 F.expr("cast(unix_seconds(ts) div 60 as int)").alias("minute"), F.when(inv, F.col("w8")).otherwise(F.col("w6")).alias("user"),
                 F.split(F.when(inv, F.col("w10")).otherwise(F.col("w8")), r"\.").alias("o"))
    o = lambda i: F.expr(f"try_cast(get(o, {i}) as bigint)")
    keep = F.col("kind") >= 2
    ev = x.select("kind", "minute", F.when(keep, F.col("user")).alias("user"), F.when(keep, o(0) * 16777216 + o(1) * 65536 + o(2) * 256 + o(3)).alias("ip"))
    if not a.no_cache: ev = ev.persist(StorageLevel.MEMORY_AND_DISK)
    kinds = {r["kind"]: r["n"] for r in ev.groupBy("kind").agg(F.count("*").alias("n")).collect()}
    step('parse+cache')
    e = ev.filter("kind >= 2").withColumn("f", (F.col("kind") < 4).cast("int")).withColumn("s", (F.col("kind") == 4).cast("int"))
    # Two aggregations over the events; every table of the report is derived from these two small ones.
    g1 = e.groupBy("ip", "user").agg(F.sum("f").alias("f"), F.sum((F.col("kind") == 3).cast("int")).alias("i"), F.sum("s").alias("s"),
                                     F.min("minute").alias("mn"), F.max(F.when(F.col("s") == 1, F.col("minute"))).alias("mx")).persist()
    g2 = e.groupBy("ip", "minute").agg(F.sum("f").alias("f"), F.sum("s").alias("s")).persist()
    ips = g1.groupBy("ip").agg(F.sum("f").alias("fails"), F.sum("i").alias("inv"), F.sum("s").alias("ok"), F.min("mn").alias("first"),
                               F.max("mx").alias("last_ok"), F.count("*").alias("users")).persist()
    pm = g2.filter("f > 0").select("ip", "minute", F.col("f").alias("c"))
    win = Window.partitionBy("ip").orderBy("minute").rangeBetween(-(WINDOW - 1), 0)
    al = pm.withColumn("x", F.sum("c").over(win)).groupBy("ip").agg(F.max("x").alias("peak"), F.min(F.when(F.col("x") >= THRESHOLD, F.col("minute"))).alias("alert")).filter("alert is not null")
    flags = ips.join(al, "ip").orderBy(F.desc("fails"), "ip").collect()
    step('ips+alerts')
    top = ips.orderBy(F.desc("fails"), "ip").limit(TOP).collect()
    tot = ips.agg(F.count("*").alias("a"), F.sum("users").alias("p")).collect()[0]
    step('top+tot')
    us = g1.groupBy("user").agg(F.sum("f").alias("f"), F.sum("s").alias("s")).persist()
    nus = us.count(); topu = us.orderBy(F.desc("f"), "user").limit(TOP).collect()
    step('users')
    hrs = g2.groupBy(F.floor(F.col("minute") / 60).alias("h")).agg(F.sum("f").alias("f"), F.sum("s").alias("s")).orderBy("h").collect()
    step('hours')
    iso = lambda m: time.strftime("%Y-%m-%dT%H:%M", time.gmtime(m * 60))
    ips4 = lambda n: f"{n >> 24}.{n >> 16 & 255}.{n >> 8 & 255}.{n & 255}"
    crit = lambda r: r["last_ok"] is not None and r["last_ok"] >= r["alert"]
    g = lambda k: kinds.get(k, 0)
    o = ["LOGGUARD-REPORT v1", f"window_minutes={WINDOW} threshold={THRESHOLD} spray_users={SPRAY}",
         f"lines={sum(kinds.values())} parsed={g(2)+g(3)+g(4)} ignored={g(1)} malformed={g(0)}", f"failed={g(2)+g(3)} failed_invalid_user={g(3)} accepted={g(4)}",
         f"distinct_ips={tot['a']} distinct_usernames={nus} ip_user_pairs={tot['p']}", f"flagged_ips={len(flags)} critical={sum(map(crit, flags))}",
         "[FLAGGED] ip|failed|invalid_user|accepted|distinct_users|first_seen|first_alert|peak_window|severity|tags"]
    o += [f"{ips4(r['ip'])}|{r['fails']}|{r['inv']}|{r['ok']}|{r['users']}|{iso(r['first'])}|{iso(r['alert'])}|{r['peak']}|{'CRITICAL' if crit(r) else 'HIGH'}|{'SPRAY' if r['users'] >= SPRAY else '-'}" for r in flags]
    o += ["[TOP_IPS_BY_FAILURES] rank|ip|failed|accepted|distinct_users"] + [f"{i+1}|{ips4(r['ip'])}|{r['fails']}|{r['ok']}|{r['users']}" for i, r in enumerate(top)]
    o += ["[TOP_TARGETED_USERNAMES] rank|username|failed|accepted"] + [f"{i+1}|{r['user']}|{r['f']}|{r['s']}" for i, r in enumerate(topu)]
    o += ["[HOURLY] hour|failed|accepted"] + [f"{iso(r['h'] * 60)[:13]}|{r['f']}|{r['s']}" for r in hrs]
    for d in (ev, g1, g2, ips, us): d.unpersist(True)
    step('text')
    return "\n".join(o) + "\n", sum(kinds.values())


import re
TOP = int(re.search(r"TOP_K\s*=\s*(\d+)", open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "common.hpp"), encoding="utf-8").read()).group(1))
runs = []
for _ in range(a.repeat):
    t = time.time(); marks = [t]
    def step(n):
        marks.append(time.time())
        if a.profile: print(f"{n}: {marks[-1] - marks[-2]:.2f} s", file=sys.stderr)
    rep, n = report(step); runs.append(round(time.time() - t, 4))
open(a.out, "w", encoding="utf-8", newline="\n").write(rep)
print(json.dumps({"prog": "spark", "version": spark.version, "cores": a.cores, "lines": n, "t_session": round(t_start, 3), "t_runs": runs, "t_first_with_startup": round(t_start + runs[0], 3)}))
spark.stop()
