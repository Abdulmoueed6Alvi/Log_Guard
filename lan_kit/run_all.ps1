# Runs on PC1 after 2_JOIN.bat is open on all PCs. Makes every LAN measurement of the report.
param([int]$Reps = 5, [string]$Second = "", [int]$StreamSec = 20, [switch]$WiFi)   # -WiFi: the full-speed stream stops after 3M lines
$here = $PSScriptRoot; $bin = "$here\bin"; $res = "$here\results_lan"; $auth = "$here\data\auth.log"; $siem = "$here\data\siem_ssh.log,$here\data\siem_web.log"
New-Item -ItemType Directory -Force $res | Out-Null
if (-not $Second) { $Second = @(Get-Content "$here\my_pc.txt")[2] }
$rows = New-Object System.Collections.ArrayList
function Add-Row($exp, $nodes, $rep, $j, $ok) {
  [void]$rows.Add([pscustomobject]@{ experiment = $exp; nodes = $nodes; rep = $rep; t_total = $j.t_total; correct = $ok; detail = ($j | ConvertTo-Json -Compress -Depth 5) })
  $rows | Export-Csv "$res\lan_runs.csv" -NoTypeInformation -Encoding UTF8
  Write-Host ("  {0,-14} {1} PC, run {2}: {3:N3} s  correct={4}" -f $exp, $nodes, $rep, $j.t_total, $ok)
}
function Invoke-Prog($exe, $argList) { $o = & "$bin\$exe.exe" @argList 2>> "$res\log.txt"; ($o | Select-Object -Last 1) | ConvertFrom-Json }
function Get-Sha($f) { (Get-FileHash $f -Algorithm SHA256).Hash }
Get-CimInstance Win32_Processor | Select-Object Name, NumberOfCores, NumberOfLogicalProcessors | Export-Csv "$res\pc1_cpu.csv" -NoTypeInformation
Get-NetAdapter -Physical | Where-Object Status -eq "Up" | Select-Object Name, InterfaceDescription, LinkSpeed | Export-Csv "$res\pc1_network.csv" -NoTypeInformation
$sets = @("PC1", "PC1,PC2", "PC1,PC2,PC3")

Write-Host "1/6 Aik PC, aik thread (baseline)" -ForegroundColor Cyan
for ($r = 1; $r -le 3; $r++) { $j = Invoke-Prog "lg_seq" @("--data", $auth, "--out", "$res\ref.txt"); Add-Row "seq" 1 $r $j $true }
$ref = Get-Sha "$res\ref.txt"
for ($r = 1; $r -le 3; $r++) { $j = Invoke-Prog "lg_par" @("--data", $auth, "--out", "$res\x.txt", "--threads", [Environment]::ProcessorCount, "--agg", "sharded"); Add-Row "openmp" 1 $r $j ((Get-Sha "$res\x.txt") -eq $ref) }
for ($r = 1; $r -le 3; $r++) { $j = Invoke-Prog "lg_mr" @("local", "--data", $siem, "--out", "$res\mref.txt"); Add-Row "siem-seq" 1 $r $j $true }
$mref = Get-Sha "$res\mref.txt"

Write-Host "2/6 1, 2 aur 3 PCs (failed-login job)" -ForegroundColor Cyan
$ips = @{}
for ($n = 1; $n -le 3; $n++) { for ($r = 1; $r -le $Reps; $r++) {
  $j = Invoke-Prog "lg_coord" @("--data", $auth, "--expect", $n, "--allow", $sets[$n - 1], "--port", 5555, "--out", "$res\x.txt")
  foreach ($w in $j.per_worker) { $ips[$w.name] = $w.ip }
  Add-Row "cluster" $n $r $j ((Get-Sha "$res\x.txt") -eq $ref) } }

Write-Host "3/6 PC3 ka program beech mein crash" -ForegroundColor Cyan
for ($r = 1; $r -le 3; $r++) { $j = Invoke-Prog "lg_coord" @("--data", $auth, "--expect", 3, "--port", 5555, "--out", "$res\x.txt", "--crash-worker", "PC3", "--crash-after-results", 8); Add-Row "cluster-crash" 3 $r $j ((Get-Sha "$res\x.txt") -eq $ref); Start-Sleep 2 }

Write-Host "4/6 MapReduce with shuffle, 1, 2 aur 3 PCs" -ForegroundColor Cyan
for ($n = 1; $n -le 3; $n++) { for ($r = 1; $r -le $Reps; $r++) { $j = Invoke-Prog "lg_mr" @("coord", "--data", $siem, "--expect", $n, "--allow", $sets[$n - 1], "--port", 5600, "--out", "$res\m.txt"); Add-Row "shuffle" $n $r $j ((Get-Sha "$res\m.txt") -eq $mref) } }
for ($r = 1; $r -le 3; $r++) { $j = Invoke-Prog "lg_mr" @("coord", "--data", $siem, "--expect", 3, "--port", 5600, "--out", "$res\m.txt", "--crash-node", "PC3", "--crash-after-maps", 8); Add-Row "shuffle-crash" 3 $r $j ((Get-Sha "$res\m.txt") -eq $mref); Start-Sleep 2 }

Write-Host "5/6 Real-time stream (dashboard: http://localhost:8090/)" -ForegroundColor Cyan
$det = (1..3 | ForEach-Object { "$($ips["PC$_"]):$(5800 + $_)" }) -join ","
$keys = { param($f) ((Get-Content $f | Where-Object { $_ -match "^[A-Z_]+\|[^|]+\|\d" } | ForEach-Object { ($_ -split "\|")[0..2] -join "|" } | Sort-Object) -join "`n") }
$j = Invoke-Prog "lg_stream" (@("agent", "--detectors", $det, "--data", $siem, "--rate", 0, "--ack-timeout", 5, "--out", "$res\s.txt") + $(if ($WiFi) { "--max-lines", 3000000 })); Add-Row "stream-max" 3 1 $j $(if ($WiFi) { "n/a" } else { (& $keys "$res\s.txt") -eq (& $keys "$res\mref.txt") })
$j = Invoke-Prog "lg_stream" @("agent", "--detectors", $det, "--data", $siem, "--rate", 200000, "--ack-timeout", 5, "--max-lines", (200000 * $StreamSec), "--out", "$res\s.txt", "--http", 8090); Add-Row "stream-200k" 3 1 $j "n/a"

Write-Host "6/6 Coordinator (PC1) crash, PC2 control leta hai" -ForegroundColor Cyan
$rh = (Invoke-Prog "lg_coord" @("--data", $auth, "--expect", 3, "--port", 5555, "--out", "$res\x.txt")).report_hash
for ($r = 1; $r -le 3; $r++) {
  $p = Start-Process "$bin\lg_coord.exe" -ArgumentList "--data `"$auth`" --expect 3 --port 5565 --ha --wait-standby --die-after-results 8 --out `"$res\ha_primary.txt`"" -WindowStyle Hidden -PassThru -RedirectStandardError "$res\ha.log" -RedirectStandardOutput "$res\ha.out"
  [void]$p.WaitForExit(70000)
  $s = $null; $t = Get-Date
  while (((Get-Date) - $t).TotalSeconds -lt 40) { try { $s = Invoke-RestMethod "http://${Second}:8091/api/status" -TimeoutSec 2; if ($s.phase -eq "done" -and $s.report_hash) { break } } catch {}; Start-Sleep -Milliseconds 200 }
  Add-Row "failover" 3 $r ([pscustomobject]@{ t_total = $s.elapsed; t_takeover = $s.t_takeover; replicated = $s.replicated }) ($s.report_hash -eq $rh)
  Start-Sleep 9
}
Compress-Archive -Force -Path "$res\*.csv", "$res\log.txt" -DestinationPath "$here\LAN_RESULTS.zip"
$bad = @($rows | Where-Object { "$($_.correct)" -eq "False" }).Count
Write-Host "Mukammal. Ghalat jawab: $bad. File: LAN_RESULTS.zip" -ForegroundColor Green
