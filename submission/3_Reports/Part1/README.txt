CCP Part 1 - LogGuard (Domain C: server log security)
Group: Abdul Moueed (233536), Alwaz (233590), Muneeb (233560)

Contents
  CCP_Part1_Design_Report.pdf   design report (submitted document)
  CCP_Part1_Design_Report.docx  editable source of the report
  evidence/                     profiling evidence behind the report
     seq_baseline_raw.csv       5 runs of the sequential prototype per dataset
     seq_baseline_summary.csv   medians and serial fraction
     profile_stages_1M.csv      stage-wise profile, 1M lines (5 runs)
     profile_stages_12M.csv     stage-wise profile, 12M lines (5 runs)
     system.json                machine used for the measurements
     figures/                   all figures used in the report
  prototype/                    sequential prototype used for profiling
     src/gen.cpp                deterministic dataset generator
     src/seq.cpp, common.hpp    sequential prototype (baseline)
     src/prof.cpp               stage-wise profiler
     bench_part1.py             reproduces the CSV files
     figures_part1.py           reproduces the figures

Reproduce (Windows, MSYS2 UCRT64 g++ with OpenMP; Linux: same flags)
  g++ -std=c++17 -O2 -fopenmp -Isrc src/gen.cpp  -o lg_gen
  g++ -std=c++17 -O2          -Isrc src/seq.cpp  -o lg_seq
  g++ -std=c++17 -O2          -Isrc src/prof.cpp -o lg_prof
  lg_gen --lines 12000000 --out auth_12M.log      (1.28 GB, seed 42)
  lg_seq --data auth_12M.log --out report.txt
  lg_prof --data auth_12M.log --reps 5
