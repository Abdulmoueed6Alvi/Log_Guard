// Part 1 design report.  node part1.js <out.docx>
const L = require("../reports_build/lib");
const { P, H1, H2, bullet, figure, table, tableCaption, coverPage, makeDoc, save, AlignmentType: A } = L;
const R = "../logguard/results/part1/";
const C = A.CENTER;
const out = process.argv[2] || "Part1_Design_Report.docx";

const members = [["Abdul Moueed", "233536"], ["Alwaz", "233590"], ["Muneeb", "233560"]];
const body = [
  ...coverPage({
    title: "LogGuard",
    subtitle: "Scalable and Fault-Tolerant Detection of SSH Brute-Force Attacks on a Commodity Cluster",
    part: "Part 1: Problem Analysis and Design Report (Extended Edition)",
    members,
    extra: ["Domain C: Server log security", "Instructor: Sir Kashif", "Revised edition: 28 December 2026"],
  }),

  H1("1. Problem definition"),
  P("An organisation collects SSH authentication logs from 16 servers. Its single-computer script scans the logs sequentially, so alerts arrive too late, and a crash means starting again. **LogGuard** finds brute-force and password-spraying sources in these logs. It must give the same answer as the sequential program, use ordinary multi-core lab PCs on a LAN, and survive the loss of a worker during a run. This is domain C of the brief: **skewed keys versus balanced load**. A few attacking IP addresses produce most of the failed logins."),
  P("**Input.** OpenSSH syslog-style lines with an ISO-8601 UTC timestamp, for example `2026-11-01T00:00:01Z srv13 sshd[7735]: Failed password for root from 213.217.122.177 port 9263 ssh2`. Failed (valid or invalid user) and accepted (password or public key) events are analysed. Other sshd lines are counted as *ignored* and unparseable lines as *malformed*."),
  P("**Output.** A canonical text report: totals; every *flagged* IP with failures, accepted logins, distinct usernames, first alert time and peak window count; the top 20 IPs and usernames; and an hourly time series. An IP is flagged **HIGH** when it has at least 20 failures inside any 10-minute sliding window. It is **CRITICAL** when it also logs in successfully at or after the alert (a likely compromise), and it is tagged **SPRAY** when it tried at least 200 usernames. Window-based counting of failed logins per source is the standard first-line detector that Javed and Paxson [6] extend to distributed attacks."),
  P("**Dataset.** Real authentication logs contain personal data, so we submit a deterministic generator (`lg_gen`), which the brief allows. It writes 4.6 lines per simulated second from 1 November 2026. There are 5,000 attacker IPs with Zipf(1.1) activity and on/off campaigns, 20,000 benign IPs used by 5,000 employees, 12 % noise lines and 0.01 % malformed lines. Every 65,536-line chunk has its own random stream, so the output is byte-identical for any thread count, and a smaller file is a prefix of a larger one. Each node can therefore create its replica locally instead of copying gigabytes over the LAN. The standard dataset has **12 million records (1.28 GB)**, and a **48 million-record (5.12 GB)** file is used for scaling. Both meet the 1 GB / 10 million-record constraint."),
  P("**Assumptions.** Timestamps are UTC and lines are at most 4 KB. The file is identical on every node; the size is checked when a worker joins. Workers fail by crashing or freezing (no Byzantine behaviour). The coordinator may crash but is restarted from a checkpoint."),

  H1("2. Measurable performance targets"),
  tableCaption("Table 1. Targets set in Part 1 and assessed in Part 3"),
  table([
    ["ID", "Target", "How it is measured"],
    ["T1", "Report byte-identical to the sequential baseline in 100 % of runs, including runs with an injected failure", "SHA-256 of report files"],
    ["T2", "One node: speedup >= 4.0 with 8 threads and >= 6.0 with 24 threads (12M lines)", "median of 5 runs, T_seq / T_par"],
    ["T3", "Strong scaling, 48M lines: 3 nodes x 8 threads >= 2.0x faster than 1 node and >= 5x faster than sequential", "median of 5 runs"],
    ["T4", "Weak scaling (16M lines per node, 1 to 3 nodes): efficiency >= 75 %", "T_1 / T_N"],
    ["T5", "Crash detected in < 1 s, frozen node in <= 3 s; job finishes correctly; run time grows by <= 40 % when 1 of 3 workers is killed mid-run", "coordinator event log, timings"],
    ["T6", "Coordinator checkpointing costs <= 10 % of failure-free run time", "run with vs. without checkpoints"],
  ], [600, 5626, 2800], { size: 19 }),

  H1("3. Sequential prototype and profiling"),
  P("A sequential prototype (`lg_seq`) streams the file in 32 MB chunks, parses each line and updates five hash maps: per-IP statistics, (IP, minute) failure counts, distinct (username, IP) pairs, per-username counts and hourly counts. It then sorts the (IP, minute) entries and slides a 10-minute window over each IP. Measurements were taken on an Intel Core i9-13980HX (24 cores: 8 performance + 16 efficient), 31.7 GB RAM, Windows 11 and GCC 16.2 with -O2, with the file in the page cache. Each value is the median of 5 runs (raw CSV files are in the submission)."),
  tableCaption("Table 2. Sequential baseline (median of 5 runs)"),
  table([
    ["Dataset", "Size", "Read", "Parse + aggregate", "Finalize (serial)", "Total", "Throughput"],
    ["1M lines", "107 MB", "0.021 s", "0.115 s", "0.017 s", "0.159 s", "670 MB/s"],
    ["12M lines", "1.28 GB", "0.212 s", "1.488 s", "0.168 s", "1.873 s", "683 MB/s"],
    ["48M lines", "5.12 GB", "0.931 s", "6.394 s", "0.711 s", "8.032 s", "637 MB/s"],
  ], [1300, 1000, 1000, 1700, 1626, 1200, 1200], { size: 19, align: [0, C, C, C, C, C, C] }),
  P("gprof produced an empty profile with MinGW on Windows 11, so we used **stage-wise (subtractive) profiling** (`lg_prof`). It runs the pipeline with stages switched on one at a time; the difference between consecutive stages is the cost of the stage that was added (Figure 1).", { before: 100 }),
  ...figure(R + "fig_profile.png", "Figure 1. Stage-wise profile of the sequential prototype (12M lines)", 6.27),
  P("**Hotspots.** Field parsing (33 %) and the hash-map updates (37 % together) dominate. Both work on single lines, so they are data-parallel. Reading and splitting take 20 % and are limited by memory bandwidth. The only part that depends on all the data is *finalize* (sort plus sliding window), at 8.9 % of the time. This gives a serial fraction **f = 0.089** at 12M lines and 0.088 at 48M lines. Two further observations shaped the design. First, the (IP, minute) map holds 8.7 million entries for 48M lines, so the partial results are large. Second, the busiest attacker produces **16 % of all failed logins** (633,310 of 3,961,373), so partitioning by key would be badly unbalanced."),

  H1("4. Design of the parallel and distributed solution"),
  H2("4.1 Decomposition and mapping"),
  P("We use a **two-level data decomposition** (Figure 2). Level 1 cuts the file into 64 MB byte-range *tasks* and hands them to nodes. Level 2 cuts each task into 4 MB *blocks*, which an OpenMP team processes with a dynamic schedule. A line belongs to the range that contains its first byte: a reader skips the partial line at the start of its range and reads past its end to finish the last line, so no line is lost or counted twice. Every aggregate field is merged by a commutative and associative operation (sum, min, max or set union). Partial results can therefore be merged in any order and grouping and still equal the sequential result **exactly**, so no numerical tolerance is needed. Each thread fills private hash maps, the maps are combined by a parallel tree reduction in log2(T) rounds, and the node sends one serialised *partial aggregate* per task. The coordinator merges these and runs the detection once over the complete (IP, minute) map, sorting it in parallel. Detection is therefore never split at a window boundary."),
  ...figure(R + "fig_decomposition.png", "Figure 2. Two-level decomposition: tasks across nodes, blocks across threads", 6.27),
  H2("4.2 Architecture, communication and synchronisation"),
  ...figure(R + "fig_architecture.png", "Figure 3. LogGuard architecture: one coordinator and three worker nodes (node 1 also runs a worker)", 6.0),
  P("The coordinator (`lg_coord`) runs a single-threaded network loop based on `select()` and a separate **merge thread**, so merging overlaps with communication. Each worker (`lg_worker`) runs a receiver thread that queues tasks, a heartbeat thread and a compute thread that starts an OpenMP team for each task. Messages are length-prefixed binary frames over TCP: HELLO (name, threads, replica size), TASK (id, begin, end), RESULT (id, timings, partial aggregate), HEARTBEAT and SHUTDOWN. The input never travels over the network; only small TASK messages (about 50 bytes) and the partial aggregates do. **Synchronisation:** the hot loop has no locks because aggregates are thread-private. A blocking queue with a condition variable connects the network loop and the merge thread, and a mutex serialises sends on a worker socket. **Load balancing:** both levels are dynamic and pull-based. Each worker keeps two tasks in flight to hide the round trip, so a slower node (or a node with more efficient cores) simply takes fewer tasks. Because we partition by data range and not by IP, the 16 % attacker is spread over all tasks. When the queue is empty, a task that has run for more than 2.5 times the median task time gets a **speculative backup copy** on an idle worker, and the first result wins."),
  H2("4.3 Failure model, detection and recovery"),
  P("**Failure model:** crash-stop or frozen workers, a broken network link, and a coordinator crash. **Detection:** a crash closes the TCP connection, which the coordinator sees immediately. A frozen node or a broken link is found when no message arrives for 3 s; heartbeats are sent every 0.5 s. **Recovery:** the in-flight tasks of a dead worker are put back in the queue and re-run by survivors (Figure 4). Workers may also join while a job is running. Every result is tagged with its task id and **merged exactly once**; late or duplicate results are discarded. This is the guarantee we need, because the results are counts. A standard MPI job would abort when a process fails [11], so we use TCP sockets. Because the input is replicated and every task is deterministic, any task can be re-computed anywhere, similar to lineage-based recovery in Spark [5] and re-execution in MapReduce [4]. The coordinator can save a **checkpoint** (merged aggregate plus the list of merged task ids) every K tasks and restart from it with `--resume`."),
  ...figure(R + "fig_failure.png", "Figure 4. Crash of worker w2: detection, re-queue and exactly-once merge", 6.27),

  H1("5. Candidate designs and justification"),
  tableCaption("Table 3. Comparison of candidate designs (evidence from the prototype)"),
  table([
    ["Criterion", "D1: MPI static blocks + MPI_Reduce, checkpoint/restart", "D2: key-partitioned (hash of IP) shuffle, MapReduce style", "D3 (chosen): coordinator/worker, dynamic tasks, local combine"],
    ["Load balance", "Fixed 1/P share; P- and E-cores and stragglers leave nodes idle", "The busiest IP is 16 % of failures, so one partition caps speedup near 6", "Dynamic pull plus speculation; range partitioning hides key skew"],
    ["Communication", "One reduce of partial aggregates (small)", "All failure events shuffled: about 3.96M records for 12M lines", "TASK about 50 B, results 313 MB per 48M lines (6.1 % of input)"],
    ["Fault tolerance", "Job aborts on failure [11]; restart from checkpoint; redo since last checkpoint", "Needs reliable shuffle storage", "Live re-execution of lost tasks; exactly-once merge"],
    ["Complexity", "Low (standard MPI)", "High (two phases, spill files)", "Medium (sockets, threads)"],
  ], [1500, 2509, 2509, 2508], { size: 18 }),
  P("D1 is the simplest, but it cannot meet target T5 without a restart, and static blocks cannot adapt to heterogeneous nodes. D2 suits key-level analytics but turns the skew into load imbalance and moves far more data. D3 meets every requirement at moderate complexity, so we selected it. We also considered shipping input bytes to workers instead of replicating the dataset on every node. That would send the whole 5.12 GB over the LAN (about 44 s on 1 GbE), so we chose replication through the deterministic generator.", { before: 100 }),

  H1("6. Performance prediction"),
  P("**Amdahl [7]:** S(p) = 1 / (f + (1 - f)/p). With f = 0.089 this predicts 1.84, 3.16, 4.94 and 7.90 for 2, 4, 8 and 24 threads. **Gustafson [8]** (problem grows with p): S(p) = p - f(p - 1), which gives 7.38 at 8 threads and 21.96 at 24. This is the bound for our weak-scaling runs. **Communication (Hockney [10]):** t(m) = alpha + m/beta, with alpha = 0.2 ms and beta = 117 MB/s for 1 GbE. The cluster time is modelled as T(N) = max(T_comp, T_comm) + T_fin + cN. Here T_comp = (T_seq - T_fin) / (N x 5.6), where 5.6 means 8 threads at 70 % efficiency, T_comm = 2 x 77 x alpha + R/beta, T_fin is about 0.25 s with a parallel sort, and c = 0.05 s. With the measured R = 313 MB the model predicts that 3 nodes on 1 GbE reach only **about 2.6x**, because the coordinator's network link is the bottleneck. If partial results are made compact (about 100 MB, through delta and variable-length encoding of the sorted (IP, minute) keys), the prediction rises to **about 6.2x**, and with no network cost to about 9.6x (Figure 5). We therefore plan the compact encoding as a Part 3 optimisation and will report computation and communication time separately."),
  ...figure(R + "fig_prediction.png", "Figure 5. Predicted speedup: node level (left) and 3-node cluster, 48M lines (right)", 6.27),

  H1("7. Test plan and experiment plan"),
  tableCaption("Table 4. Correctness test plan"),
  table([
    ["Test", "Method / pass criterion"],
    ["Known-answer log", "Hand-made 40-line log covering a window edge (exactly 10 min), 19 vs. 20 failures, a success after an alert, CRLF, a missing final newline, malformed and ignored lines; expected counts asserted"],
    ["Independent oracle", "A Python re-implementation on the 1M-line file must produce the same report bytes as lg_seq"],
    ["Boundary stress", "lg_par with 997-byte and 64 KB blocks, 1 to 24 threads, static, dynamic and guided schedules: identical SHA-256"],
    ["Distributed", "1 to 3 workers, task sizes 1, 16 and 64 MB, replicated and shipped input: identical SHA-256"],
    ["Fault injection", "Worker killed at a random time or after K tasks, frozen worker, slow worker with speculation, coordinator killed then --resume: job completes and the report is identical"],
  ], [2000, 7026], { size: 19 }),
  P("**Experiments.** Part 2: 1, 2, 4, 8, 16 and 24 threads; static, dynamic and guided schedules; shared-lock versus thread-local aggregation (lock contention, before and after); packed versus padded counters (false sharing). Part 3: strong scaling (48M lines) and weak scaling (16M lines per node) on 1, 2 and 3 nodes; computation and communication time measured separately; recovery overhead; checkpoint overhead; Karp-Flatt metric e = (1/S - 1/p) / (1 - 1/p) [9]. Every configuration runs 5 times and we report the median and spread. Raw CSV files and plotting scripts are committed so that all results can be reproduced.", { before: 100 }),

  H1("8. Work plan and member roles"),
  tableCaption("Table 5. Division of work (every member must be able to explain the whole system)"),
  table([
    ["Member", "Main responsibility", "Support"],
    ["Abdul Moueed (233536), team lead", "Architecture; coordinator and worker protocol; fault tolerance and checkpointing; integration", "Distributed experiments, final report"],
    ["Alwaz (233590)", "Sequential baseline; OpenMP engine; scheduling comparison; contention and false-sharing analysis", "Part 2 report, profiling"],
    ["Muneeb (233560)", "Data generator; test suite and oracle; benchmark and plotting scripts; LAN deployment scripts", "Part 3 experiments, demo"],
  ], [2600, 4126, 2300], { size: 19 }),
  tableCaption("Table 6. Timeline"),
  table([
    ["Week", "Dates", "Milestones"],
    ["1", "30 Nov to 7 Dec", "Domain, generator, sequential prototype, profiling, design, this report"],
    ["2", "8 to 14 Dec", "Baseline tests, OpenMP engine, schedule and contention study, Part 2 report"],
    ["3", "15 to 21 Dec", "3-node deployment, fault-tolerance and scaling experiments, final report, demo, viva"],
  ], [900, 2000, 6126], { size: 19 }),
  P("**Tools and acknowledgements.** C++17, OpenMP (GCC libgomp), Winsock2/POSIX sockets, Python (matplotlib, pandas) for plotting and Git for version control. The dataset is synthetic. Claude (Anthropic), an AI assistant, helped draft code and text. The team reviewed, tested and is able to explain all submitted work.", { before: 100 }),

  H1("9. Addendum: design of the extension"),
  P("Sections 1 to 8 are the original design. This section was added in December 2026, after the first version of the system had been finished and measured. It records the design of the additions and the alternatives we rejected. The results are in the final report."),
  tableCaption("Table 7. Design decisions for the extension"),
  table([["Addition", "Decision", "Rejected alternative and reason"],
    ["Eight rules on SSH and web logs", "MapReduce with counts per key and minute made in the map task, 48 hash partitions, and direct fetches between nodes", "Sending every event to a reducer: the busiest address would overload one node (the reason against D2 in Section 5). Merging everything at the coordinator: its link would become the bottleneck."],
    ["Standby coordinator", "Asynchronous copy of each accepted result; takeover needs a majority of the workers; epoch numbers [13]", "Takeover after silence alone: a broken link could leave two active coordinators. Waiting for the standby before each merge: slower, and not needed because lost results can be computed again."],
    ["Real-time detection", "State divided by key; snapshots returned to the agent; replay of later events after a failure, as in Flink [14]", "Repeating the batch job every minute: long delay and repeated work."],
    ["GPU version", "Whole pipeline on the card, with only the final report on the CPU", "Parsing on the GPU and counting on the CPU: all events would have to be copied back."],
    ["Dashboard", "HTTP server inside the coordinator; page asks for JSON status", "Separate web server and database: more to install on laboratory PCs and one more part that can fail."]], [1700, 3463, 3863], { size: 18 }),
  P("**Failure assumptions of the extension.** Nodes stop or freeze; they do not send false data. With one standby, the job survives the loss of the primary coordinator, also together with one of three workers. It does not survive the loss of both coordinators at once; if the write-ahead log was switched on, the job can then be restarted by hand.", { before: 100 }),
  H1("References"),
  ...[
    "[1] P. Pacheco and M. Malensek, An Introduction to Parallel Programming, 2nd ed. Morgan Kaufmann, 2021.",
    "[2] A. Grama, A. Gupta, G. Karypis and V. Kumar, Introduction to Parallel Computing, 2nd ed. Addison-Wesley, 2003.",
    "[3] M. van Steen and A. S. Tanenbaum, Distributed Systems, 4th ed., 2023.",
    "[4] J. Dean and S. Ghemawat, \"MapReduce: Simplified data processing on large clusters,\" in Proc. OSDI, 2004, pp. 137-150.",
    "[5] M. Zaharia et al., \"Resilient distributed datasets: A fault-tolerant abstraction for in-memory cluster computing,\" in Proc. USENIX NSDI, 2012, pp. 15-28.",
    "[6] M. Javed and V. Paxson, \"Detecting stealthy, distributed SSH brute-forcing,\" in Proc. ACM CCS, 2013, pp. 85-96, doi: 10.1145/2508859.2516719.",
    "[7] G. M. Amdahl, \"Validity of the single processor approach to achieving large scale computing capabilities,\" in Proc. AFIPS Spring Joint Computer Conf., 1967, pp. 483-485.",
    "[8] J. L. Gustafson, \"Reevaluating Amdahl's law,\" Commun. ACM, vol. 31, no. 5, pp. 532-533, 1988.",
    "[9] A. H. Karp and H. P. Flatt, \"Measuring parallel processor performance,\" Commun. ACM, vol. 33, no. 5, pp. 539-543, 1990, doi: 10.1145/78607.78614.",
    "[10] R. W. Hockney, \"The communication challenge for MPP: Intel Paragon and Meiko CS-2,\" Parallel Computing, vol. 20, no. 3, pp. 389-398, 1994.",
    "[11] W. Bland, A. Bouteiller, T. Herault, G. Bosilca and J. Dongarra, \"Post-failure recovery of MPI communication capability: Design and rationale,\" Int. J. High Perform. Comput. Appl., vol. 27, no. 3, pp. 244-254, 2013.",
    "[12] MPI Forum, MPI: A Message-Passing Interface Standard, Version 5.0, 2025; OpenMP ARB, OpenMP API Specification.",
    "[13] D. Ongaro and J. Ousterhout, \"In search of an understandable consensus algorithm,\" in Proc. USENIX ATC, 2014, pp. 305-319.",
    "[14] P. Carbone et al., \"State management in Apache Flink: Consistent stateful distributed stream processing,\" Proc. VLDB Endow., vol. 10, no. 12, pp. 1718-1729, 2017.",
  ].map((r) => P(r, { align: A.LEFT, after: 40, run: { size: 20 } })),
];

save(makeDoc("CCP Part 1 - LogGuard Design Report", body), out);
