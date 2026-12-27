# Start a LogGuard worker on this PC for a LAN run.
#   powershell -ExecutionPolicy Bypass -File scripts\run_worker.ps1 -Coord 192.168.1.10 -Data D:\data\auth_48M.log -Threads 8
param(
  [Parameter(Mandatory = $true)][string]$Coord,
  [Parameter(Mandatory = $true)][string]$Data,
  [int]$Threads = [Environment]::ProcessorCount,
  [int]$Port = 5555,
  [string]$Name = $env:COMPUTERNAME,
  [string]$Extra = ""      # e.g. "--die-after-sec 2" to inject a crash
)
$bin = Join-Path (Split-Path $PSScriptRoot) "bin"
$argList = @("--coord", "${Coord}:$Port", "--data", $Data, "--threads", $Threads, "--name", $Name, "--reconnect-sec", "30")
if ($Extra) { $argList += $Extra.Split(" ") }
& "$bin\lg_worker.exe" @argList
