// Part 2 progress report (max 4 pages).  node part2.js <out.docx>
// All numbers are read from ../logguard/results/part2/*.csv.
const fs = require("fs");
const L = require("../reports_build/lib");
const { P, H1, H2, bullet, figure, table, tableCaption, coverPage, makeDoc, save, AlignmentType: A } = L;
const R = "../logguard/results/part2/";
const out = process.argv[2] || "Part2_Progress_Report.docx";

function csv(name) {
  const lines = fs.readFileSync(R + name, "utf8").trim().split(/\r?\n/);
  const head = lines[0].split(",");
  return lines.slice(1).map((l) => { const v = l.split(","); const o = {}; head.forEach((h, i) => (o[h] = isNaN(+v[i]) || v[i] === "" ? v[i] : +v[i])); return o; });
}
const f2 = (x) => (+x).toFixed(2), f3 = (x) => (+x).toFixed(3);
const sc = csv("summary_scaling.csv");
const pick = (ds, sch, t) => sc.find((r) => r.dataset === ds && r.schedule === sch && r.threads === t);
const seq12 = sc.find((r) => r.dataset === "auth_12M.log" && r.variant === "seq");
const seq48 = sc.find((r) => r.dataset === "auth_48M.log" && r.variant === "seq");
const TH = [1, 2, 4, 8, 16, 24];
const con = csv("summary_contention.csv");
const mf = csv("summary_merge_fix.csv");
const fsb = csv("summary_false_sharing.csv");
const blk = csv("summary_block_size.csv");
const tests = fs.readFileSync("../logguard/results/test_results_part2.txt", "utf8");
const nPass = (tests.match(/^PASS/gm) || []).length, nAll = (tests.match(/^(PASS|FAIL)/gm) || []).length;
const g = (arr, f) => arr.find(f);
const d8 = pick("auth_12M.log", "dynamic", 8), d24 = pick("auth_12M.log", "dynamic", 24), s24 = pick("auth_12M.log", "static", 24);
const s8 = pick("auth_12M.log", "static", 8), g24 = pick("auth_12M.log", "guided", 24);
const D48_24 = pick("auth_48M.log", "dynamic", 24), D48_8 = pick("auth_48M.log", "dynamic", 8);
const sh8 = g(con, (r) => r.agg === "shared" && r.threads === 8), lo8 = g(con, (r) => r.agg === "local" && r.threads === 8);
const sh1 = g(con, (r) => r.agg === "shared" && r.threads === 1), sh16 = g(con, (r) => r.agg === "shared" && r.threads === 16), lo16 = g(con, (r) => r.agg === "local" && r.threads === 16);
const mb4 = g(mf, (r) => r.merge === "before_fix" && r.threads === 4), ma4 = g(mf, (r) => r.merge === "after_fix" && r.threads === 4);
const mb24 = g(mf, (r) => r.merge === "before_fix" && r.threads === 24), ma24 = g(mf, (r) => r.merge === "after_fix" && r.threads === 24);
const fp = (lay, t) => g(fsb, (r) => r.layout === lay && r.threads === t);
const bk = (kb, s) => g(blk, (r) => r.block_kb === kb && r.schedule === s);

const members = [["Abdul Moueed", "233536"], ["Alwaz", "233590"], ["Muneeb", "233560"]];
const rows = [["Threads", "static (s)", "dynamic (s)\n(min-max)", "guided (s)", "Speedup (dyn.)", "Efficiency (dyn.)", "Karp-Flatt e", "Amdahl pred."]];
for (const t of TH) {
  const s = pick("auth_12M.log", "static", t), d = pick("auth_12M.log", "dynamic", t), gd = pick("auth_12M.log", "guided", t);
  rows.push([t, f3(s.t_total_median), `${f3(d.t_total_median)}\n(${f2(d.t_total_min)}-${f2(d.t_total_max)})`, f3(gd.t_total_median), f2(d.speedup), f2(d.efficiency),
    t > 1 ? f3(d.karp_flatt) : "-", f2(1 / (0.0886 + 0.9114 / t))]);
}

const body = [
  ...coverPage({
    title: "LogGuard", subtitle: "Scalable and Fault-Tolerant Detection of SSH Brute-Force Attacks on a Commodity Cluster",
    part: "Part 2: Sequential and Shared-Memory Implementation - Progress Report (Revised)", members,
    extra: ["Domain C: Server log security", "Instructor: Sir Kashif", "Revised edition: 28 December 2026"],
  }),
  H1("1. Progress and changes to the design"),
  P(`Part 2 implements the Part 1 design without structural changes. The sequential baseline is \`lg_seq\` and the OpenMP version is \`lg_par\`; the shared engine is in \`engine.hpp\`. Scripts in the ZIP build the programs, run the correctness tests, run the benchmarks and draw the plots. One change, recorded with evidence in Section 4.2: thread-local hash maps are now **reserved before merging**. Measurements used the Part 1 machine: an Intel i9-13980HX with **24 physical cores (8 performance + 16 efficient, 32 hardware threads)**, Windows 11 and GCC 16.2 with -O2. Each configuration ran **5 times; we report the median**, and the raw CSV files contain every run.`),
  H1("2. Sequential baseline and correctness"),
  P(`\`lg_seq\` reads the file as a stream with a carry-over buffer. It does not use the byte-range splitting of the parallel code, so comparing the two also checks the boundary logic. It processes the 1.28 GB / 12M-line dataset in **${f2(seq12.t_total_median)} s** and the 5.12 GB / 48M-line dataset in **${f2(seq48.t_total_median)} s**. These are 5-run medians; Part 1 measured 1.87 s for the 12M-line file, which reflects the run-to-run variation of about 10 % on this laptop. The test suite (\`tests/run_tests.py --part2\`) compares SHA-256 hashes of complete reports. **${nPass} of ${nAll} tests pass**:`),
  bullet("**Known answers:** a hand-made log covering a window edge (exactly 10 min, not flagged), 19 versus 20 failures, a success after an alert (CRITICAL), CRLF, a missing final newline, an invalid IP and malformed lines. All expected values hold, also with 7-byte blocks on 1 to 8 threads."),
  bullet("**Independent oracle:** a separate Python implementation (`tests/reference.py`), which shares no code with the C++ programs, produces the **same report bytes** as `lg_seq` on the 1M-line file."),
  bullet("**Parallel matches sequential:** every combination of schedule (static, dynamic, guided) and thread count (1, 2, 3, 4, 8, 16, 24) on 12M lines, block sizes of 997 B, 64 KB and 1 MB, and the locked mode all give identical reports. Five repeated 24-thread runs also give one identical report."),
  H1("3. Multi-threaded implementation"),
  P("The input range is cut into blocks (4 MB by default). Inside one `#pragma omp parallel` region each thread opens its own file handle and runs `#pragma omp for schedule(runtime) nowait` over the blocks, so the schedule is chosen at run time. Each thread aggregates into its **own** `Agg`, a set of five open-addressing hash maps. Afterwards the T partial aggregates are combined by a **parallel tree reduction**: log2(T) rounds of `omp parallel for`, where each pair is merged by a different thread. Finalize uses `__gnu_parallel::sort` (OpenMP-based) on the (IP, minute) entries. **Race freedom:** the hot loop writes no shared data. Each thread writes only to its own aggregate, block buffer and file handle, and the merge rounds touch disjoint pairs. The only shared mutable state is in the deliberately slow `--agg shared` mode, where a named `omp critical` protects it. ThreadSanitizer is not available for MinGW. We therefore rely on this design argument and on bit-identical output over all test configurations and repeated runs."),
  H1("4. Results and analysis"),
  tableCaption("Table 1. Node-level scaling on 12M lines (median of 5 runs; sequential baseline " + f3(seq12.t_total_median) + " s)"),
  table(rows, [900, 1100, 1150, 1100, 1250, 1250, 1150, 1126], { size: 18, align: [A.CENTER, A.CENTER, A.CENTER, A.CENTER, A.CENTER, A.CENTER, A.CENTER, A.CENTER] }),
  ...figure(R + "fig_scaling.png", "Figure 1. (a) speedup, (b) efficiency, (c) time breakdown for dynamic scheduling", 6.27),
  H2("4.1 Scheduling strategies"),
  P(`We compared static, dynamic and guided scheduling of 4 MB blocks (Table 1). The three are close: at 24 threads static takes ${f3(s24.t_total_median)} s, dynamic ${f3(d24.t_total_median)} s and guided ${f3(g24.t_total_median)} s. Dynamic is clearly better than static at 2 threads (${f3(pick("auth_12M.log", "dynamic", 2).t_total_median)} s against ${f3(pick("auth_12M.log", "static", 2).t_total_median)} s). Guided was fastest at 4 to 24 threads. Static gives each thread an equal contiguous share. Its load imbalance (slowest thread's busy time / mean) therefore grows to ${f2(s24.imbalance_median)} at 24 threads, against ${f2(d24.imbalance_median)} for dynamic, because the 16 efficient cores are slower. Contiguous ranges also give sequential file access, and above 16 threads every schedule hits the memory-bandwidth limit, so the imbalance costs little. **Block size** matters more than the schedule (Figure 2d). Blocks of 256 KB to 4 MB are best (${f3(bk(256, "dynamic").t_total_median)} to ${f3(bk(4096, "dynamic").t_total_median)} s at 24 threads). With 64 MB blocks there are only 20 blocks for 24 threads, so some threads sit idle (${f3(bk(65536, "dynamic").t_total_median)} s). We keep **dynamic scheduling with 4 MB blocks**. Each 64 MB distributed task then gives 16 blocks per node, and dynamic scheduling adapts to the different lab PCs we will use in Part 3.`),  ...figure(R + "fig_problems.png", "Figure 2. Performance problems before and after fixing, and the effect of block size", 6.27),
  H2("4.2 Performance problems found and fixed"),
  P(`**Lock contention (main case).** Our first option updated one shared aggregate under a lock. Each line is parsed outside the lock but then enters \`omp critical\` to update the maps. This takes ${f2(sh1.t_total_median)} s on 1 thread and gets *slower* with more threads (${f2(sh8.t_total_median)} s at 8 threads, ${f2(sh16.t_total_median)} s at 16), because every line waits for the lock and the lock's cache line moves between cores. The fix gives each thread its own aggregate and merges them in a tree: ${f3(lo8.t_total_median)} s at 8 threads and ${f3(lo16.t_total_median)} s at 16, **${(sh8.t_total_median / lo8.t_total_median).toFixed(1)}x faster at 8 threads**. **Hash-merge clustering (found during testing).** Merging thread-local maps took ${f2(g(mf, (r) => r.merge === "before_fix" && r.threads === 2).t_merge_median)} s with 2 threads and ${f2(mb4.t_merge_median)} s with 4, longer than the whole scan. Inserting a large table's slots, in order, into a smaller table with the same hash function builds long linear-probing clusters. The problem depends on the relative table sizes; we saw it at 2 to 16 threads but not at 24 (${f3(mb24.t_merge_median)} s). Reserving the target capacity first (\`FlatMap::reserve\`) removes it in every case. The merge then takes ${f3(g(mf, (r) => r.merge === "after_fix" && r.threads === 2).t_merge_median)} s at 2 threads and ${f3(ma4.t_merge_median)} s at 4 (**${(mb4.t_merge_median / ma4.t_merge_median).toFixed(0)}x faster**). **False sharing (micro-benchmark lg_fsbench).** Per-thread event counters stored next to each other in one array share cache lines. Padding each thread's counters to 64 bytes cut the 8-thread time from ${f3(fp("packed", 8).t_total_median)} s to ${f3(fp("padded", 8).t_total_median)} s (${(100 * (1 - fp("padded", 8).t_total_median / fp("packed", 8).t_total_median)).toFixed(0)} % less) and the 24-thread time from ${f3(fp("packed", 24).t_total_median)} s to ${f3(fp("padded", 24).t_total_median)} s. LogGuard's thread-local \`Agg\` objects are declared \`alignas(64)\` for this reason.`),
  H2("4.3 Speedup, efficiency and where scaling stops"),
  P(`Dynamic scheduling gives **${f2(d8.speedup)}x on 8 threads** (efficiency ${f2(d8.efficiency)}) and ${f2(pick("auth_12M.log", "dynamic", 16).speedup)}x on 16 threads. With 24 threads it gives ${f2(d24.speedup)}x, so **scaling stops at about 16 threads**. On the larger 48M-line file the speedups are ${f2(D48_8.speedup)}x (8 threads) and ${f2(D48_24.speedup)}x (24). Part 1 predicted 4.94x and 7.90x with Amdahl's law (f = 0.089). The measurement is close at 8 threads and well below at 24, so a fixed serial part is not the main limit. Two effects inflate the speedup at low p. \`lg_par\` on 1 thread is already faster than \`lg_seq\` (${f3(pick("auth_12M.log", "dynamic", 1).t_total_median)} s against ${f3(seq12.t_total_median)} s), because its 4 MB buffers stay in cache. Single-thread runs also vary by about 10 % depending on whether Windows places the thread on a performance or an efficient core. For these reasons the **Karp-Flatt** metric is negative at 2 threads. From 4 threads on it rises steadily: ${f3(pick("auth_12M.log", "dynamic", 4).karp_flatt)}, ${f3(d8.karp_flatt)}, ${f3(pick("auth_12M.log", "dynamic", 16).karp_flatt)} and ${f3(d24.karp_flatt)}. A rising e means that **overhead grows with p**. Figure 1c shows where it comes from. (1) The scan becomes **memory-bandwidth bound**: at 24 threads it reads ${(1279.7 / d24.t_scan_median / 1000).toFixed(1)} GB/s and scatters updates into hash maps far larger than the cache. (2) Threads 9 to 24 run on the slower **efficient cores**. (3) The tree **merge** grows with the number of partial maps (${f3(d8.t_merge_median)} s at 8 threads, ${f3(d24.t_merge_median)} s at 24). (4) Finalize stays at about ${f3(d24.t_finalize_median)} s. Adding threads beyond 16 only adds merge and memory traffic. More memory bandwidth requires more nodes, which motivates Part 3. Target T2 from Part 1 is **partly met**: 8 threads reach ${f2(d8.speedup)}x (target 4.0x, met), but 24 threads reach ${f2(d24.speedup)}x (target 6.0x, missed because of the bandwidth limit).`),  H1("5. Next steps (Part 3)"),
  P("Part 3 will: run the coordinator and workers, which are already implemented and pass distributed and fault-injection tests, on three PCs; add the compact result encoding predicted in Part 1 to relieve the coordinator's 1 GbE link; and measure strong and weak scaling, recovery overhead and checkpoint cost. **Contributions:** Alwaz built the OpenMP engine and ran the schedule and contention study. Muneeb built the test suite, the Python oracle and the benchmark scripts. Abdul Moueed led the integration, fixed the merge problem and wrote this report. An AI assistant (Claude) helped draft code and text, and all members reviewed the work."),
];
save(makeDoc("CCP Part 2 - LogGuard Progress Report", body), out);
