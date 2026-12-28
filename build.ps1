# Build all LogGuard programs on Windows with MSYS2 UCRT64 g++ (OpenMP).
# Binaries are statically linked so they can be copied to other lab PCs
# that do not have MSYS2 installed.
#   powershell -ExecutionPolicy Bypass -File build.ps1
param([string]$Gxx = "C:\msys64\ucrt64\bin\g++.exe", [string]$Only = "")
$ErrorActionPreference = "Stop"
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
$root = $PSScriptRoot
New-Item -ItemType Directory -Force "$root\bin" | Out-Null
$common = @("-std=c++17", "-O2", "-march=x86-64-v2", "-Wall", "-Wextra", "-static-libgcc", "-static-libstdc++", "-I$root\src")
# runtime DLLs that cannot be linked statically (OpenMP runtime, winpthreads)
foreach ($dll in @("libgomp-1.dll", "libwinpthread-1.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll")) {
  $p = Join-Path (Split-Path $Gxx) $dll
  if (Test-Path $p) { Copy-Item $p "$root\bin\" -Force }
}
$targets = @(
  @{ out = "lg_gen";   src = "gen.cpp";         flags = @("-fopenmp") },
  @{ out = "lg_seq";   src = "seq.cpp";         flags = @() },
  @{ out = "lg_par";   src = "par.cpp";         flags = @("-fopenmp", "-DLG_PARALLEL_SORT") },
  @{ out = "lg_fsbench"; src = "fs_bench.cpp";  flags = @("-fopenmp") },
  @{ out = "lg_coord"; src = "coordinator.cpp"; flags = @("-fopenmp", "-DLG_PARALLEL_SORT", "-lws2_32", "-lwinmm") },
  @{ out = "lg_worker"; src = "worker.cpp";     flags = @("-fopenmp", "-lws2_32") },
  @{ out = "lg_prof";  src = "prof.cpp";        flags = @("-fopenmp") },
  @{ out = "lg_gensiem"; src = "gen_siem.cpp";  flags = @("-fopenmp") },
  @{ out = "lg_mr";    src = "mr.cpp";          flags = @("-fopenmp", "-lws2_32") },
  @{ out = "lg_stream"; src = "stream.cpp";     flags = @("-fopenmp", "-lws2_32", "-lwinmm") },
  @{ out = "lg_ui";    src = "ui.cpp";          flags = @("-lws2_32", "-liphlpapi", "-lshell32") },
  @{ out = "lg_gpu";   src = "gpu.cpp";         flags = @("-fopenmp", "-DLG_PARALLEL_SORT") }
)
if (Get-Command python -ErrorAction SilentlyContinue) { python "$root\scripts\embed_dashboard.py" | Out-Null }
foreach ($t in $targets) {
  if ($Only -and ($Only.Split(",") -notcontains $t.out)) { continue }
  $src = "$root\src\$($t.src)"
  if (-not (Test-Path $src)) { Write-Host "skip $($t.out) (no source yet)"; continue }
  $cargs = $common + @($src, "-o", "$root\bin\$($t.out).exe") + $t.flags
  & $Gxx @cargs
  if ($LASTEXITCODE -ne 0) { throw "build failed: $($t.out)" }
  Write-Host "built bin\$($t.out).exe"
}
