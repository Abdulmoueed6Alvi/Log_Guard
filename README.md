# Log_Guard: parallel and distributed SSH brute-force detection

**Watch and try it**

| | |
|---|---|
| Video (22 min, text on screen, live test on two laptops) | [LogGuard_Project_Video.mp4](submission/1_Video/LogGuard_Project_Video.mp4), [chapters](submission/1_Video/Video_Chapters.txt) |
| Slides | [PowerPoint](submission/2_Presentation/LogGuard_Presentation.pptx), [PDF](submission/2_Presentation/LogGuard_Presentation.pdf) |
| Final report | [CCP_Part3_Final_Report.pdf](submission/3_Reports/Part3/CCP_Part3_Final_Report.pdf); Parts 1 and 2 are in [submission/3_Reports](submission/3_Reports) |
| Ready programs for Windows, no install | [submission/4_LAN_KIT](submission/4_LAN_KIT): start `LogGuard.bat` |
| Illustrated project report (21 pages, code and screenshots of the new control panel) | [LogGuard_LinkedIn_Report.pdf](submission/5_Project_Report/LogGuard_LinkedIn_Report.pdf) |

The control panel in the code and in the kit is newer than the one in the video and the Part 3 report.

AI tool used: Claude (Anthropic), for large parts of the code, text, measurements, slides and video.

CCP project for Parallel and Distributed Computing (CS-426), domain C (server log security).
Group: Abdul Moueed (233536), Alwaz (233590), Muneeb (233560).

LogGuard scans large SSH authentication logs and flags IP addresses with at least 20 failed logins
inside any 10-minute window. It marks a flag **CRITICAL** when the same IP later logs in successfully,
and adds a **SPRAY** tag when an IP tried 200 or more usernames. The same analysis exists in three forms,
and all three produce byte-identical reports:

| Program | Model | File |
|---|---|---|
| `lg_seq` | sequential baseline (streaming) | `src/seq.cpp` |
| `lg_par` | shared memory, OpenMP (one node) | `src/par.cpp`, `src/engine.hpp` |
| `lg_coord` + `lg_worker` | distributed (TCP sockets), each worker runs OpenMP, fault tolerant | `src/coordinator.cpp`, `src/worker.cpp`, `src/net.hpp` |

Helper programs: `lg_gen` (deterministic dataset generator), `lg_prof` (stage-wise profiler) and
`lg_fsbench` (false-sharing micro-benchmark).

## Build

Windows (MSYS2 UCRT64 g++ with OpenMP; install it with
`pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-libgomp`):

    powershell -ExecutionPolicy Bypass -File build.ps1

The executables and the runtime DLLs they need go to `bin\`. Copy that folder to the other lab PCs;
those PCs do not need MSYS2.

Linux:

    make -j

## Generate the data

Every node can create an identical replica. The output is byte-identical for any thread count.

    bin\lg_gen --lines 12000000 --out ..\data\auth_12M.log    # 1.28 GB, standard dataset
    bin\lg_gen --lines 48000000 --out ..\data\auth_48M.log    # 5.12 GB, scaling dataset

## Run

    bin\lg_seq --data ..\data\auth_12M.log --out report_seq.txt
    bin\lg_par --data ..\data\auth_12M.log --out report_par.txt --threads 8 --schedule dynamic
    # distributed, on one PC (three local workers):
    python scripts\cluster.py --data ..\data\auth_12M.log --workers 3 --threads 8
    # distributed, on a LAN (see "Running on 3 PCs" below)

Each program prints one JSON line with its timings. The report is a plain text file; compare reports with
`certutil -hashfile report.txt SHA256` (Windows) or `sha256sum` (Linux).

### Options

* `lg_par`: `--threads N`, `--schedule static|dynamic|guided`, `--block-kb 4096`, `--agg local|shared|sharded`
  (`sharded`: thread-local maps folded into 16 key shards in parallel and the report built per shard in
  parallel, the fastest; `local`: tree merge, Part 2; `shared`: one map behind a lock, kept to show lock contention).
  Set `LG_MERGE_NO_RESERVE=1` to reproduce the hash-merge problem from before the fix.
* `lg_coord`: `--expect N` (number of workers to wait for), `--task-mb 64`, `--inflight 2`, `--hb-timeout 3`,
  `--suspect-after 1` (silent worker is suspected and its tasks re-executed; 0 = off), `--merge-threads 4`,
  `--ship` (send input bytes instead of using local replicas), `--speculate`, `--checkpoint FILE`,
  `--checkpoint-every K` (WAL: fsync every K results), `--checkpoint-mode wal|snapshot`, `--resume`,
  `--ingress-mbps 117` (emulate a 1 GbE link), `--json stats.json`, `--bind`, `--port`.
* `lg_worker`: `--coord host:port`, `--data`, `--threads`, `--name`, `--reconnect-sec S`, `--serve`,
  `--encoding sharded|compact|raw` (result format; default sharded), `--hb-ms 250` (heartbeat interval).
  Fault injection: `--die-after-tasks K`, `--die-after-sec S`, `--hang-after-sec S`, `--slow F`.

## Running on 3 PCs (Part 3)

1. Connect the three PCs to the same LAN and note the coordinator PC's IP address (`ipconfig`).
2. Copy the `bin\` folder and the `scripts\` folder to every PC.
3. On every PC, generate the same dataset: `bin\lg_gen --lines 48000000 --out D:\data\auth_48M.log`.
   The coordinator rejects a worker whose file size differs.
4. Coordinator PC: `powershell -File scripts\run_coordinator.ps1 -Data D:\data\auth_48M.log -Expect 3`.
   Allow `lg_coord.exe` through Windows Firewall (private networks) when Windows asks.
5. Every PC, including the coordinator PC:
   `powershell -File scripts\run_worker.ps1 -Coord <coordinator-ip> -Data D:\data\auth_48M.log -Threads <cores>`.
6. To test fault tolerance, close one worker window (or press Ctrl+C) while the job is running.
   The coordinator log shows the failure being detected and the lost tasks being re-queued, and the report
   still matches `lg_seq`.

## Tests and experiments

    python tests\run_tests.py            # correctness suite (known answers, Python oracle, parallel, distributed, faults)
    python tests\run_tests.py --part2    # sequential and shared-memory tests only
    python scripts\bench_part1.py        # baseline and profile           -> results\part1
    python scripts\bench_part2.py        # thread and schedule experiments -> results\part2
    python scripts\bench_part3.py        # distributed experiments        -> results\part3
    python scripts\figures_part2.py / figures_part3.py    # plots

## Extended edition

| Program | Purpose | Files |
|---|---|---|
| `lg_gensiem` | writes SSH and web logs with known attacks | `src/gen_siem.cpp` |
| `lg_mr` | eight rules on SSH and web logs; `local`, or `coord` + `node` with a shuffle between nodes | `src/mr.cpp`, `src/siem.hpp` |
| `lg_stream` | real-time detection: `agent` + `detector` | `src/stream.cpp` |
| `lg_coord --ha` / `--standby-of` | standby coordinator with automatic takeover | `src/coordinator.cpp` |
| dashboard | `--http 8090` on `lg_coord`, `lg_mr coord` or `lg_stream agent`, then open http://localhost:8090/ | `src/http.hpp`, `web/dashboard.html` |
| `lg_ui` | control panel: data, nodes, jobs, live view, results and logs in one page, http://localhost:8070 | `src/ui.cpp`, `web/panel.html` |
| `lg_gpu` | the failed-login job on an NVIDIA GPU | `src/gpu.cpp`, `src/gpu_kernel.cu` |
| `spark_logguard.py` | the same job on Apache Spark | `spark/` |

Input files (about 2.7 GB for the second pair):

    bin\lg_gensiem --ssh-lines 1000000 --web-lines 1000000 --out-ssh ..\data\siem1M_ssh.log --out-web ..\data\siem1M_web.log --truth ..\data\siem1M_truth.tsv
    bin\lg_gensiem --ssh-lines 12000000 --web-lines 12000000 --out-ssh ..\data\siem12M_ssh.log --out-web ..\data\siem12M_web.log --truth ..\data\siem12M_truth.tsv

Examples:

    bin\lg_mr local --data a.log,b.log --out report.txt --threads 8
    python scripts\mr_cluster.py      # helper used by tests: coordinator + N nodes on one PC
    python scripts\dash_demo.py ..\data\auth_48M.log batch     # dashboard demo, one node is killed; also: mr, stream
    bin\lg_stream detector --port 5801
    bin\lg_stream agent --detectors 127.0.0.1:5801 --data /var/log/auth.log --follow --http 8090 --out alerts.txt

Real log: download `SSH.tar.gz` of Loghub (doi 10.5281/zenodo.8196385) and extract it to `..\tools\ssh_dataset\x\SSH.log`.
Old syslog dates have no year: add `--syslog-year 2017 --syslog-first-month 12`. The data set is not included here;
its licence asks users to cite the Loghub paper.

GPU: needs an NVIDIA driver and the NVRTC library (`pip install nvidia-cuda-nvrtc`); set `LG_NVRTC` to the DLL.
Spark: needs Java 17 (`JAVA_HOME`) and `pip install pyspark`.

    python tests\run_tests_ext.py [rules mapreduce stream failover slownet dashboard panel gpu real spark]     # 57 tests
    python scripts\bench_ext.py engines mapreduce ablation stream failover quality real          # -> results\ext

Control panel: `lan_kit\LogGuard.bat` in a kit folder, or `bin\lg_ui` here (it then uses `.\data` and writes to `.\panel`).
It listens on 127.0.0.1 only and refuses commands that do not come from its own page. "Several PCs" mode opens the node
ports to the network, so use it only in a network you trust. The `panel` tests need ports 5555-5803 and 8090-8091 free.

Several physical PCs: see `lan_kit\START_HERE.txt`. Linux: `make` also builds the new CPU programs, but only the
Windows build has been tested.

## Design in one paragraph

The input is cut into 64 MB byte-range tasks, and each task is cut into 4 MB blocks. A line belongs to the
range that contains its first byte. Each OpenMP thread fills private hash maps that live as long as the worker.
At the end of a task the maps are not merged: their entries are split into 16 shards by IP hash, and the
shards are sorted, combined and encoded in parallel. Every aggregate is a commutative monoid (sum, min, max
or set union), so partial results can be merged in any order and still equal the sequential result exactly.
The coordinator hands tasks out dynamically (pull model, two tasks in flight per worker) and accepts every
task result exactly once (by task id). Four merge threads each own four shards of the global result, and the
final report is computed per shard in parallel. Failures are detected by TCP disconnects and heartbeats:
a worker silent for 1 s is suspected and its tasks run elsewhere at once, and after 3 s it is declared dead.
Every accepted result is appended to a write-ahead log, so after a coordinator crash `--resume` replays the
log and only the missing tasks are computed again.

## Acknowledgements

C++17, OpenMP (GCC libgomp), Winsock2/POSIX sockets, Python (matplotlib, pandas), and a synthetic dataset.
Claude (Anthropic), an AI assistant, wrote large parts of the extended edition and helped draft the first one. Extra software: NVIDIA CUDA/NVRTC,
Apache Spark, and the Loghub OpenSSH log.
