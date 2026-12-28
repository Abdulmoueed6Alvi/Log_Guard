# Runs on EVERY PC and keeps the LogGuard nodes of this PC alive. Close the window to "switch the PC off".
param([int]$Number = 0, [string]$Boss = "", [string]$Second = "", [int]$Threads = [Environment]::ProcessorCount)
$here = $PSScriptRoot; $bin = "$here\bin"; $data = "$here\data"; $cfg = "$here\my_pc.txt"
if (-not $Number) {
  $old = @("", "", ""); if (Test-Path $cfg) { $old = @(Get-Content $cfg) + @("", "", "") }
  $x = Read-Host "Is PC ka number (1, 2 ya 3) [$($old[0])]"; if (-not $x) { $x = $old[0] }; $Number = [int]$x
  $x = Read-Host "PC1 ka IP address [$($old[1])]"; if (-not $x) { $x = $old[1] }; $Boss = $x
  $x = Read-Host "PC2 ka IP address [$($old[2])]"; if (-not $x) { $x = $old[2] }; $Second = $x
  Set-Content $cfg @($Number, $Boss, $Second)
}
$host.UI.RawUI.WindowTitle = "LogGuard PC$Number"
New-Item -ItemType Directory -Force "$here\logs" | Out-Null
$auth = "$data\auth.log"; $siem = "$data\siem_ssh.log,$data\siem_web.log"
foreach ($f in @($auth) + $siem.Split(",")) { if (-not (Test-Path $f)) { Write-Host "Data nahi mila: pehle 1_PREPARE.bat chalayein ($f)" -ForegroundColor Red; exit 1 } }
$jobs = @(
  @{ n = "worker";   exe = "lg_worker"; a = "--coord ${Boss}:5555 --data `"$auth`" --threads $Threads --name PC$Number --serve --allow-test-crash" },
  @{ n = "ha";       exe = "lg_worker"; a = "--coord ${Boss}:5565,${Second}:5566 --data `"$auth`" --threads $Threads --name PC$Number --serve" },
  @{ n = "mr";       exe = "lg_mr";     a = "node --coord ${Boss}:5600 --data `"$siem`" --threads $Threads --name PC$Number --allow-test-crash" },
  @{ n = "detector"; exe = "lg_stream"; a = "detector --port $(5800 + $Number) --threads 4 --serve" })
if ($Number -eq 2) { $jobs += @{ n = "standby"; exe = "lg_coord"; a = "--data `"$auth`" --port 5566 --expect 3 --standby-of ${Boss}:5565 --out `"$here\logs\standby_report.txt`" --http 8091 --http-bind 0.0.0.0 --http-linger 6" } }
# Windows ends every program in this job object as soon as this window is gone, however it was closed.
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class NodeJob {
  [DllImport("kernel32.dll")] static extern IntPtr CreateJobObject(IntPtr a, IntPtr n);
  [DllImport("kernel32.dll")] static extern bool SetInformationJobObject(IntPtr j, int c, IntPtr i, int l);
  [DllImport("kernel32.dll")] static extern bool AssignProcessToJobObject(IntPtr j, IntPtr p);
  [DllImport("kernel32.dll")] static extern IntPtr GetCurrentProcess();
  public static bool Start() {
    int n = IntPtr.Size == 8 ? 144 : 112; IntPtr m = Marshal.AllocHGlobal(n);
    for (int i = 0; i < n; i++) Marshal.WriteByte(m, i, 0);
    Marshal.WriteInt32(m, 16, 0x2000);
    IntPtr j = CreateJobObject(IntPtr.Zero, IntPtr.Zero);
    return SetInformationJobObject(j, 9, m, n) && AssignProcessToJobObject(j, GetCurrentProcess());
  }
}
"@
if (-not [NodeJob]::Start()) { Write-Host "Dhyan dein: is window ko X se nahi, Ctrl+C se band karein." -ForegroundColor Yellow }
$run = @{}
Write-Host "PC$Number tayyar hai ($Threads threads). Is window ko khula rakhein." -ForegroundColor Green
try {
  while ($true) {
    foreach ($j in $jobs) {
      $p = $run[$j.n]
      if (-not $p -or $p.HasExited) {
        $run[$j.n] = Start-Process "$bin\$($j.exe).exe" -ArgumentList $j.a -WindowStyle Hidden -PassThru -RedirectStandardError "$here\logs\pc$Number`_$($j.n).log" -RedirectStandardOutput "$here\logs\pc$Number`_$($j.n).out"
      }
    }
    Start-Sleep -Milliseconds 400
  }
} finally { foreach ($p in $run.Values) { if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -Confirm:$false } } }
