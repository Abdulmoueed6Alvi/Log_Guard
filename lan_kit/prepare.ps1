# Makes the same log files on this PC (about 5 GB, nothing is copied over the network).
param([long]$AuthLines = 24000000, [long]$SiemLines = 12000000)
$here = $PSScriptRoot; New-Item -ItemType Directory -Force "$here\data" | Out-Null
$free = (Get-PSDrive ((Get-Item $here).PSDrive.Name)).Free / 1GB
if ($free -lt 7) { Write-Host ("Sirf {0:N1} GB jagah hai, 7 GB chahiye." -f $free) -ForegroundColor Red; exit 1 }
Write-Host "Data ban raha hai..."
& "$here\bin\lg_gen.exe" --lines $AuthLines --out "$here\data\auth.log"
& "$here\bin\lg_gensiem.exe" --ssh-lines $SiemLines --web-lines $SiemLines --out-ssh "$here\data\siem_ssh.log" --out-web "$here\data\siem_web.log" --truth "$here\data\truth.tsv"
Write-Host "`nIs PC ka IP address:" -ForegroundColor Green
$ip = @(Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway -and $_.NetAdapter.Status -eq "Up" })   # only adapters that lead to a router
if (-not $ip) { $ip = @(Get-NetIPConfiguration | Where-Object { $_.NetAdapter.Status -eq "Up" -and $_.InterfaceDescription -notmatch "VMware|VirtualBox|Hyper-V|WSL" }) }
$ip | ForEach-Object { Write-Host ("  {0}   ({1})" -f ($_.IPv4Address.IPAddress -join ", "), $_.InterfaceAlias) -ForegroundColor Yellow }
