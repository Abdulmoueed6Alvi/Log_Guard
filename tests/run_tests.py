"""LogGuard correctness test-suite.

  python tests/run_tests.py [--data-dir ../data] [--quick] [--part2]

Groups:
  1. known-answer log (hand-designed, expected values asserted)
  2. independent Python oracle vs lg_seq (1M lines)
  3. lg_par vs lg_seq: threads x schedules x block sizes (boundary stress), lock mode
  4. distributed: workers x task sizes x shipped/replicated            (skipped with --part2)
  5. fault injection: crash, die-after-tasks, freeze, straggler,
     coordinator crash + resume                                         (skipped with --part2)
Every comparison is on the SHA-256 of the full report file.
"""
import argparse
import hashlib
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import make_known  # noqa: E402

EXE = ".exe" if os.name == "nt" else ""
BIN = os.path.join(ROOT, "bin")
results = []


def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest()


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"{cmd[0]} failed: {r.stderr[-500:]}")
    return r.stdout


def check(name, ok, detail=""):
    results.append((name, ok, detail))
    print(f"[{'PASS' if ok else 'FAIL'}] {name} {detail}", flush=True)


def seq(data, out):
    run([os.path.join(BIN, "lg_seq" + EXE), "--data", data, "--out", out])
    return sha(out)


def par(data, out, threads, sched="dynamic", block=None, agg="local"):
    cmd = [os.path.join(BIN, "lg_par" + EXE), "--data", data, "--out", out, "--threads", str(threads),
           "--schedule", sched, "--agg", agg]
    if block:
        cmd += ["--block-bytes", str(block)]
    run(cmd)
    return sha(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data-dir", default=os.path.join(ROOT, "..", "data"))
    ap.add_argument("--quick", action="store_true", help="smaller matrix")
    ap.add_argument("--part2", action="store_true", help="only sequential + shared-memory tests")
    a = ap.parse_args()
    tmp = os.path.join(ROOT, "results", "tmp")
    os.makedirs(tmp, exist_ok=True)
    t0 = time.time()

    # ---- 1. known answers
    known = make_known.build()
    rs = os.path.join(tmp, "known_seq.txt")
    h_known = seq(known, rs)
    rep = open(rs).read()
    flagged_block = rep.split("[TOP_IPS_BY_FAILURES]")[0]
    missing = [e for e in make_known.EXPECTED if e not in rep]
    check("known-answer: expected values present", not missing, f"missing={missing}" if missing else "")
    check("known-answer: 2.2.2.2 (19 failures) not flagged", not any(n in flagged_block for n in make_known.NOT_EXPECTED))
    for t in (1, 2, 4, 8):
        check(f"known-answer: lg_par {t} threads, 7-byte blocks == lg_seq", par(known, os.path.join(tmp, "k.txt"), t, block=7) == h_known)
    ro = os.path.join(tmp, "known_ref.txt")
    subprocess.run([sys.executable, "-I", os.path.join(HERE, "reference.py"), known, ro], check=True)
    check("known-answer: Python oracle == lg_seq", sha(ro) == h_known)

    # ---- 2. oracle on the 1M-line dataset
    d1 = os.path.join(a.data_dir, "auth_1M.log")
    h1 = seq(d1, os.path.join(tmp, "s1.txt"))
    t1 = time.time()
    subprocess.run([sys.executable, "-I", os.path.join(HERE, "reference.py"), d1, os.path.join(tmp, "r1.txt")], check=True)
    check("oracle: Python reference == lg_seq on 1M lines", sha(os.path.join(tmp, "r1.txt")) == h1, f"({time.time() - t1:.0f} s)")

    # ---- 3. shared memory vs baseline
    d12 = os.path.join(a.data_dir, "auth_12M.log")
    h12 = seq(d12, os.path.join(tmp, "s12.txt"))
    threads = [1, 2, 4, 8, 24] if a.quick else [1, 2, 3, 4, 8, 16, 24]
    for sch in ("static", "dynamic", "guided"):
        for t in threads:
            check(f"lg_par 12M {sch:7s} {t:2d} threads == lg_seq", par(d12, os.path.join(tmp, "p.txt"), t, sch) == h12)
    for blk in (997, 65536, 1 << 20):
        for t in (3, 8):
            check(f"lg_par 1M block={blk} {t} threads == lg_seq", par(d1, os.path.join(tmp, "p.txt"), t, "dynamic", blk) == h1)
    check("lg_par 1M shared-lock mode, 8 threads == lg_seq", par(d1, os.path.join(tmp, "p.txt"), 8, agg="shared") == h1)
    hs = {par(d12, os.path.join(tmp, "p.txt"), 24, "dynamic") for _ in range(5)}
    check("lg_par 12M 24 threads: 5 repeated runs give one identical result", len(hs) == 1 and h12 in hs)

    if not a.part2:
        from cluster import run_cluster
        d48 = os.path.join(a.data_dir, "auth_48M.log")
        h48 = seq(d48, os.path.join(tmp, "s48.txt"))
        out = os.path.join(tmp, "d.txt")
        log_dir = os.path.join(tmp, "logs")
        # ---- 4. distributed
        for w in (1, 2, 3):
            run_cluster(d12, out, w, 8, log_dir=log_dir)
            check(f"dist 12M {w} worker(s), 64 MB tasks == lg_seq", sha(out) == h12)
        for tm in (1, 16):
            run_cluster(d12, out, 3, 4, task_mb=tm, log_dir=log_dir)
            check(f"dist 12M 3 workers, {tm} MB tasks == lg_seq", sha(out) == h12)
        run_cluster(d12, out, 3, 8, ship=True, log_dir=log_dir)
        check("dist 12M shipped input == lg_seq", sha(out) == h12)
        for enc in ("compact", "raw"):
            run_cluster(d12, out, 3, 8, worker_extra={i: ["--encoding", enc] for i in range(3)}, log_dir=log_dir)
            check(f"dist 12M 3 workers, {enc} (unsharded) results == lg_seq", sha(out) == h12)
        for mt in (1, 8):
            run_cluster(d12, out, 3, 8, coord_extra=["--merge-threads", str(mt)], log_dir=log_dir)
            check(f"dist 12M 3 workers, {mt} coordinator merge thread(s) == lg_seq", sha(out) == h12)
        # ---- 5. fault injection (48M so that the job runs long enough)
        for k, after in enumerate((0.3, 0.6, 0.9)):
            st, _ = run_cluster(d48, out, 3, 8, kill_worker=k % 3, kill_after=after, log_dir=log_dir)
            check(f"fault: kill w{k % 3 + 1} at {after}s == lg_seq", sha(out) == h48 and st["failures"] == 1,
                  f"reassigned={st['reassigned']}")
        st, _ = run_cluster(d48, out, 3, 8, worker_extra={1: ["--die-after-tasks", "3"]}, log_dir=log_dir)
        check("fault: w2 crashes on its 4th task == lg_seq", sha(out) == h48 and st["failures"] == 1)
        st, _ = run_cluster(d48, out, 3, 8, worker_extra={2: ["--hang-after-sec", "0.5"]}, log_dir=log_dir)
        check("fault: w3 freezes, suspected and its tasks re-executed == lg_seq",
              sha(out) == h48 and st["suspects"] >= 1 and st["orphan_reissued"] >= 1, f"reissued={st['orphan_reissued']}")
        st, _ = run_cluster(d48, out, 3, 8, worker_extra={2: ["--hang-after-sec", "0.5"]},
                            coord_extra=["--suspect-after", "0"], log_dir=log_dir)
        check("fault: w3 freezes, suspicion off (heartbeat timeout) == lg_seq", sha(out) == h48 and st["failures"] == 1)
        st, _ = run_cluster(d48, out, 3, 8, worker_extra={0: ["--die-after-tasks", "2"], 1: ["--die-after-tasks", "6"]}, log_dir=log_dir)
        check("fault: two of three workers crash == lg_seq", sha(out) == h48 and st["failures"] == 2)
        st, _ = run_cluster(d48, out, 3, 8, worker_extra={0: ["--slow", "3"]}, speculate=True, log_dir=log_dir)
        check("fault: straggler + speculative execution == lg_seq", sha(out) == h48, f"spec={st['spec_launched']} dup={st['dup_results']}")
        st, _ = run_cluster(d48, out, 3, 8, kill_worker=1, kill_after=0.6, restart_worker_after=0.3, log_dir=log_dir)
        check("fault: killed worker restarts and rejoins == lg_seq", sha(out) == h48)
        # coordinator crash + resume (write-ahead log, torn tail, old snapshot method)
        ck = os.path.join(tmp, "ck.bin")

        def crash_coordinator(extra):
            if os.path.exists(ck):
                os.remove(ck)
            try:
                run_cluster(d48, out, 3, 8, worker_extra={i: ["--slow", "4"] for i in range(3)},
                            coord_extra=["--checkpoint", ck] + extra, timeout=2.5, log_dir=log_dir)
                return False
            except RuntimeError:
                return True  # coordinator killed by the timeout = coordinator crash
        crashed = crash_coordinator(["--checkpoint-every", "5"])
        st, _ = run_cluster(d48, out, 3, 8, coord_extra=["--checkpoint", ck, "--checkpoint-every", "5", "--resume"], log_dir=log_dir)
        check("fault: coordinator crash + --resume from WAL == lg_seq", crashed and sha(out) == h48 and st["t_resume"] > 0)
        crashed = crash_coordinator(["--checkpoint-every", "5"])
        size = os.path.getsize(ck)
        with open(ck, "r+b") as f:  # torn last record, as if the crash hit in the middle of a write
            f.truncate(size - 1000)
        st, _ = run_cluster(d48, out, 3, 8, coord_extra=["--checkpoint", ck, "--resume"], log_dir=log_dir)
        check("fault: coordinator crash, torn WAL tail + --resume == lg_seq", crashed and sha(out) == h48)
        crashed = crash_coordinator(["--checkpoint-mode", "snapshot", "--checkpoint-every", "3"])
        st, _ = run_cluster(d48, out, 3, 8, coord_extra=["--checkpoint", ck, "--checkpoint-mode", "snapshot", "--resume"], log_dir=log_dir)
        check("fault: coordinator crash + --resume from snapshot == lg_seq", crashed and sha(out) == h48)

    n_ok = sum(1 for r in results if r[1])
    print(f"\n{n_ok}/{len(results)} tests passed in {time.time() - t0:.0f} s")
    with open(os.path.join(ROOT, "results", "test_results.txt" if not a.part2 else "test_results_part2.txt"), "w") as f:
        for name, ok, det in results:
            f.write(f"{'PASS' if ok else 'FAIL'}  {name} {det}\n")
        f.write(f"\n{n_ok}/{len(results)} tests passed\n")
    sys.exit(0 if n_ok == len(results) else 1)


if __name__ == "__main__":
    main()
