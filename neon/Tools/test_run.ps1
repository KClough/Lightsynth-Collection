# One self-limiting test run: neon.exe quits itself after -Seconds (--neon_exit_after), one PrintWindow capture
# per -Shots time (each limited to 8 s), and neon.exe is stopped if it is somehow still running at the end.
# Usage: test_run.ps1 -Name run8 [-Seconds 12] [-Shots 7] [-Extra "--neon_test=1"]
param([string]$Name = "run", [int]$Seconds = 12, [int[]]$Shots = @(7), [string]$Extra = "")
$exe = Join-Path $PSScriptRoot "..\out\build\win-amd64-release\neon.exe"; $log = Join-Path $PSScriptRoot "..\logs"
New-Item -ItemType Directory -Force $log | Out-Null
$neonArgs = @("--log_file=$log\$Name.log", "--fullscreen=false", "--resolution_scale=1", "--neon_exit_after=$Seconds")
if ($Extra) { $neonArgs += $Extra.Split(" ") }
$p = Start-Process $exe -ArgumentList $neonArgs -PassThru
try {
  $t = 0
  foreach ($s in $Shots) {
    Start-Sleep ($s - $t); $t = $s
    if ($p.HasExited) { "exited early, code $($p.ExitCode)"; break }
    $c = Start-Process powershell -ArgumentList "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
      "$PSScriptRoot\capture_window.ps1", "-ProcessName", "neon", "-Out", "$log\$Name-$s.png" -PassThru -WindowStyle Hidden
    if (-not $c.WaitForExit(8000)) { Stop-Process $c -Force; "capture at $s s timed out" }
  }
  if (-not $p.WaitForExit(($Seconds + 5) * 1000)) { "neon did not quit by itself" }
} finally {
  if (-not $p.HasExited) { Stop-Process $p -Force }
}
"exit code $($p.ExitCode)"
