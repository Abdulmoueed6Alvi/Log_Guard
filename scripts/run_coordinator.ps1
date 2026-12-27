# Start the LogGuard coordinator on this PC for a LAN run.
#   powershell -ExecutionPolicy Bypass -File scripts\run_coordinator.ps1 -Data D:\data\auth_48M.log -Expect 3
param(
  [Parameter(Mandatory = $true)][string]$Data,
  [int]$Expect = 3,
  [int]$Port = 5555,
  [int]$TaskMB = 64,
  [string]$Out = "report_dist.txt",
  [string]$Json = "stats_dist.json",
  [string]$Extra = ""      # e.g. "--speculate --checkpoint ck.bin --checkpoint-every 8"
)
$bin = Join-Path (Split-Path $PSScriptRoot) "bin"
$ips = (Get-NetIPAddress -AddressFamily IPv4 | Where-Object { $_.IPAddress -notlike "127.*" -and $_.IPAddress -notlike "169.254*" }).IPAddress -join ", "
Write-Host "Coordinator listening on port $Port. Workers should use --coord <one of: $ips>:$Port"
$argList = @("--data", $Data, "--expect", $Expect, "--port", $Port, "--bind", "0.0.0.0", "--task-mb", $TaskMB, "--out", $Out, "--json", $Json)
if ($Extra) { $argList += $Extra.Split(" ") }
& "$bin\lg_coord.exe" @argList
if (Test-Path $Out) { Write-Host "Report SHA-256:" (Get-FileHash $Out -Algorithm SHA256).Hash }
