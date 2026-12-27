# LogGuard live demonstration (5 to 7 minutes) - runs on ONE PC (three local workers).
# For the 3-PC version use run_coordinator.ps1 / run_worker.ps1 and close one worker window mid-run.
#   powershell -ExecutionPolicy Bypass -File scripts\demo.ps1 -Data D:\Abdulmoueed\PDC_PROJECT\data\auth_48M.log
param(
  [string]$Data = (Join-Path (Split-Path (Split-Path $PSScriptRoot)) "data\auth_48M.log"),
  [int]$Threads = 8,
  [switch]$NoPause
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot
$bin = Join-Path $root "bin"
$out = Join-Path $root "results\demo"
New-Item -ItemType Directory -Force $out | Out-Null
function Step($t) { Write-Host ""; Write-Host ("=" * 78) -ForegroundColor Cyan; Write-Host "  $t" -ForegroundColor Cyan; Write-Host ("=" * 78) -ForegroundColor Cyan }
function Wait-Key { if (-not $NoPause) { Read-Host "  [Enter] to continue" | Out-Null } }
function Hash($f) { (Get-FileHash $f -Algorithm SHA256).Hash.Substring(0, 16) }
function Show-Json($line) { $j = $line | ConvertFrom-Json; Write-Host ("  total time: {0:N2} s   lines: {1:N0}" -f $j.t_total, $j.lines) -ForegroundColor Yellow }

Step "1. The data: $([math]::Round((Get-Item $Data).Length/1GB,2)) GB of SSH authentication logs (synthetic, deterministic generator)"
Get-Content $Data -TotalCount 5 | ForEach-Object { Write-Host "  $_" }
Wait-Key

Step "2. Sequential baseline (lg_seq) - the reference answer"
$j = & "$bin\lg_seq.exe" --data $Data --out "$out\seq.txt"; Show-Json $j
$hs = Hash "$out\seq.txt"; Write-Host "  report SHA-256: $hs" -ForegroundColor Green
Get-Content "$out\seq.txt" -TotalCount 9 | ForEach-Object { Write-Host "  $_" }
Wait-Key

Step "3. Shared memory (lg_par, OpenMP, $Threads threads, dynamic schedule, thread-local maps, sharded merge)"
$j = & "$bin\lg_par.exe" --data $Data --out "$out\par.txt" --threads $Threads --agg sharded; Show-Json $j
$hp = Hash "$out\par.txt"; Write-Host "  report SHA-256: $hp   identical to sequential: $($hp -eq $hs)" -ForegroundColor Green
Wait-Key

Step "4. Distributed: coordinator + 3 workers. Worker w2 will be KILLED after 1.5 s"
$port = 5600 + (Get-Random -Maximum 300)
$coord = Start-Process -FilePath "$bin\lg_coord.exe" -ArgumentList @("--data", $Data, "--out", "$out\dist.txt", "--bind", "127.0.0.1", "--port", $port, "--expect", "3", "--json", "$out\dist.json") -NoNewWindow -PassThru -RedirectStandardError "$out\coord.log" -RedirectStandardOutput "$out\coord.out"
$w = @()
foreach ($i in 1..3) {
  $w += Start-Process -FilePath "$bin\lg_worker.exe" -ArgumentList @("--coord", "127.0.0.1:$port", "--data", $Data, "--threads", $Threads, "--name", "w$i") -NoNewWindow -PassThru -RedirectStandardError "$out\worker$i.log"
}
Start-Sleep -Milliseconds 1500
Write-Host "  >>> killing worker w2 (pid $($w[1].Id)) - simulated node crash" -ForegroundColor Red
Stop-Process -Id $w[1].Id -Force
$coord.WaitForExit()
Get-Content "$out\coord.log" | ForEach-Object { if ($_ -match "FAILURE|recovery|joined|done") { Write-Host "  $_" -ForegroundColor Magenta } }
$hd = Hash "$out\dist.txt"; Write-Host "  report SHA-256: $hd   identical to sequential: $($hd -eq $hs)" -ForegroundColor Green
Wait-Key

Step "5. Coordinator crash and restart from checkpoint"
$ck = "$out\ck.bin"; if (Test-Path $ck) { Remove-Item $ck }
$port = $port + 1
$coord = Start-Process -FilePath "$bin\lg_coord.exe" -ArgumentList @("--data", $Data, "--out", "$out\ck.txt", "--bind", "127.0.0.1", "--port", $port, "--expect", "3", "--checkpoint", $ck, "--checkpoint-every", "5") -NoNewWindow -PassThru -RedirectStandardError "$out\coord_ck1.log" -RedirectStandardOutput "$out\coord_ck1.out"
$w = @(); foreach ($i in 1..3) { $w += Start-Process -FilePath "$bin\lg_worker.exe" -ArgumentList @("--coord", "127.0.0.1:$port", "--data", $Data, "--threads", $Threads, "--name", "w$i", "--slow", "3", "--reconnect-sec", "20") -NoNewWindow -PassThru -RedirectStandardError "$out\ckworker$i.log" }
Start-Sleep -Seconds 3
Write-Host "  >>> killing the COORDINATOR (pid $($coord.Id))" -ForegroundColor Red
Stop-Process -Id $coord.Id -Force
Get-Content "$out\coord_ck1.log" | Select-String "checkpoint" | Select-Object -Last 1 | ForEach-Object { Write-Host "  last: $_" -ForegroundColor Magenta }
Write-Host "  restarting coordinator with --resume; workers reconnect by themselves" -ForegroundColor Yellow
$coord = Start-Process -FilePath "$bin\lg_coord.exe" -ArgumentList @("--data", $Data, "--out", "$out\ck.txt", "--bind", "127.0.0.1", "--port", $port, "--expect", "3", "--checkpoint", $ck, "--checkpoint-every", "5", "--resume") -NoNewWindow -PassThru -RedirectStandardError "$out\coord_ck2.log" -RedirectStandardOutput "$out\coord_ck2.out"
$coord.WaitForExit()
foreach ($p in $w) { try { $p.WaitForExit(5000) | Out-Null; if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force } } catch {} }
Get-Content "$out\coord_ck2.log" | ForEach-Object { if ($_ -match "resumed|done") { Write-Host "  $_" -ForegroundColor Magenta } }
$hc = Hash "$out\ck.txt"; Write-Host "  report SHA-256: $hc   identical to sequential: $($hc -eq $hs)" -ForegroundColor Green

Step "Summary: sequential, OpenMP, distributed with a crashed worker, and a restarted coordinator all give the same report"
