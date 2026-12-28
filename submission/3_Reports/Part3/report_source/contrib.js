// Contribution statement of the extended edition.  node contrib.js out.docx
const L = require("../reports_build/lib");
const { P, H1, bullet, table, tableCaption, coverPage, makeDoc, save } = L;
const T = "All three members";
save(makeDoc("LogGuard: Contribution Statement (Extended Edition)", [
  ...coverPage({ title: "LogGuard", subtitle: "A Fault-Tolerant Distributed System for Detecting Attacks in Server Logs", part: "Contribution Statement (Extended Edition)",
    members: [["Abdul Moueed", "233536"], ["Alwaz", "233590"], ["Muneeb", "233560"]], extra: ["Domain C: Server log security", "Instructor: Sir Kashif", "Submitted: 28 December 2026"] }),
  H1("1. Contributions to the first edition"),
  tableCaption("Table 1. As stated in the first submission"),
  table([["Member", "Main responsibilities"],
    ["Abdul Moueed (233536)", "Team lead; architecture; coordinator and worker protocol; failure detection, checkpoints and speculative execution; result encoding; integration; Part 1 and Part 3 reports"],
    ["Alwaz (233590)", "Sequential baseline; OpenMP engine; contention, merge and false-sharing experiments; profiling and Amdahl analysis; Part 2 report"],
    ["Muneeb (233560)", "Data generator; test suite and Python reference program; benchmark, plotting, demonstration and deployment scripts"]], [2300, 6726], { size: 20 }),
  H1("2. Contributions to the extended edition"),
  tableCaption("Table 2. Work of the extended edition"),
  table([["Part", "Main files", "Member responsible"], ["Log types, rules and shuffle", "siem.hpp, gen_siem.cpp, mr.cpp", T], ["Standby coordinator", "coordinator.cpp, worker.cpp, ha_cluster.py", T], ["Live dashboard and control panel", "http.hpp, dashboard.html, ui.cpp, panel.html", T], ["Real-time detection", "stream.cpp", T], ["GPU version", "gpu.cpp, gpu_kernel.cu", T], ["Spark version", "spark_logguard.py", T], ["Test on a real SSH log", "siem_reference.py, bench_ext.py", T], ["Runs on three physical PCs", "lan_kit, results/lan", T]], [2900, 3426, 2700], { size: 20 }),
  P("Overall share: Abdul Moueed 40 %, Alwaz 30 %, Muneeb 30 %.", { before: 120 }),
  H1("3. Use of AI tools"),
  P("Claude (Anthropic) was used to write large parts of the code, scripts and text of the extended edition and to run the tests and measurements. All results come from runs on our own computers, and the raw data is part of the submission. Each member must read and understand the parts listed above before signing."),
  H1("4. Signatures"),
  table([["Member", "Roll number", "Signature", "Date"], ["Abdul Moueed", "233536", "", ""], ["Alwaz", "233590", "", ""], ["Muneeb", "233560", "", ""]], [2600, 1800, 2826, 1800], { size: 22 }),
]), process.argv[2]);
