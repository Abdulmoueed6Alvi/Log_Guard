CCP Part 2 - LogGuard: sequential and shared-memory implementation
Group: Abdul Moueed (233536), Alwaz (233590), Muneeb (233560)

CCP_Part2_Progress_Report.pdf   progress report (4 pages)
code/                           complete source tree (git snapshot), see code/README.md
   build.ps1 / Makefile         build scripts (Windows MSYS2 g++ / Linux)
   src/seq.cpp                  sequential baseline
   src/par.cpp, src/engine.hpp  OpenMP implementation
   src/fs_bench.cpp             false-sharing micro-benchmark
   tests/run_tests.py           correctness suite (use --part2 for the Part 2 tests)
   tests/reference.py           independent Python oracle
   tests/make_known.py          known-answer log and expected values
   scripts/bench_part2.py       experiments that produced results/
   scripts/figures_part2.py     plots
results/
   raw_*.csv                    every run (5 repetitions per configuration)
   summary_*.csv                medians, min/max, speedup, efficiency, Karp-Flatt
   fig_scaling.png, fig_problems.png
   test_results_part2.txt       37/37 tests passed

Reproduce:
   powershell -ExecutionPolicy Bypass -File code\build.ps1
   code\bin\lg_gen --lines 12000000 --out data\auth_12M.log
   code\bin\lg_gen --lines 48000000 --out data\auth_48M.log
   code\bin\lg_gen --lines 1000000  --out data\auth_1M.log
   python code\tests\run_tests.py --part2 --data-dir data
   python code\scripts\bench_part2.py --data-dir data
Machine used: Intel Core i9-13980HX, 24 physical cores (8P + 16E), 31.7 GB RAM, Windows 11, GCC 16.2.
