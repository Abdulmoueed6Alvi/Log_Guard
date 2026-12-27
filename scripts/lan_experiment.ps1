# LAN experiments on real PCs (Part 3).  Run on the COORDINATOR PC.
#
# 1. On every worker PC (including this one) start a long-lived worker:
#      powershell -ExecutionPolicy Bypass -File scripts\run_worker.ps1 -Coord <this-PC-IP> -Data D:\data\auth_48M.log -Threads 8 -Extra "--serve"
#    (--serve: after each job the worker reconnects and waits for the next one)
# 2. Start this script with the number of workers that are running, e.g. 3:
#      powershell -ExecutionPolicy Bypass -File scripts\lan_experiment.ps1 -Data D:\data\auth_48M.log -Nodes 3 -Reps 5
#    Repeat with 1 and 2 workers running for strong scaling (stop the other workers first).
#    Add -KillTest to be reminded to close one worker window during each run.
# Output: results\lan\lan_<nodes>nodes.csv (+ one JSON per run) and the report SHA-256 per run.
param(
  [Parameter(Mandatory = $true)][string]$Data,
  [int]$Nodes = 3,
  [int]$Reps = 5,
  [int]$Port = 5555,
  [string]$Extra = "",
  [switch]$KillTest
)
$root = Split-Path $PSScriptRoot
$bin = Join-Path $root "bin"
$out = Join-Path $root "results\lan"
New-Item -ItemType Directory -Force $out | Out-Null
$seqRef = Join-Path $out "report_seq.txt"
if (-not (Test-Path $seqRef)) {
  Write-Host "Computing the sequential reference report once..."
  & "$bin\lg_seq.exe" --data $Data --out $seqRef | Set-Content (Join-Path $out "seq.json")
}
$ref = (Get-FileHash $seqRef -Algorithm SHA256).Hash
$rows = @()
for ($r = 1; $r -le $Reps; $r++) {
  if ($KillTest) { Write-Host "Run $r : close ONE worker window about 2 seconds after the job starts." -ForegroundColor Yellow }
  $json = Join-Path $out ("run_{0}nodes_{1}.json" -f $Nodes, $r)
  $rep = Join-Path $out "report_dist.txt"
  $argList = @("--data", $Data, "--expect", $Nodes, "--port", $Port, "--bind", "0.0.0.0", "--out", $rep, "--json", $json)
  if ($Extra) { $argList += $Extra.Split(" ") }
  & "$bin\lg_coord.exe" @argList | Out-Null
  $j = Get-Content $json | ConvertFrom-Json
  $ok = ((Get-FileHash $rep -Algorithm SHA256).Hash -eq $ref)
  Write-Host ("run {0}: {1:N3} s, failures={2}, correct={3}" -f $r, $j.t_total, $j.failures, $ok)
  $rows += [pscustomobject]@{ nodes = $Nodes; rep = $r; t_total = $j.t_total; t_dist = $j.t_dist; t_finalize = $j.t_finalize;
    t_coord_recv = $j.t_coord_recv; bytes_from_workers = $j.bytes_from_workers; failures = $j.failures; reassigned = $j.reassigned; correct = $ok }
  Start-Sleep -Seconds 2   # give --serve workers time to reconnect
}
$csv = Join-Path $out ("lan_{0}nodes{1}.csv" -f $Nodes, $(if ($KillTest) { "_kill" } else { "" }))
$rows | Export-Csv $csv -NoTypeInformation
$med = ($rows.t_total | Sort-Object)[[int][math]::Floor($rows.Count / 2)]
Write-Host "median t_total = $med s  ->  $csv" -ForegroundColor Green
Write-Host "After the last configuration run:  python scripts\lan_summary.py   (table for the final report)"
