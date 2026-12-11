# One scripted Neon Rev run (it starts the game on the user's screen: ask first). Puts build\d3d9.dll in the game
# folder (the old one kept and put back), extra settings in neonrev.txt for the run (removed after), screenshots
# (1280x720) only while the game is the window in front, then closes the game. Shots go to -Out as <Tag>_<s>.png
# (seconds since Steam was asked to start it; the game's first frame is ~9 s in). Example:
#   & neonrev\tools\run_test.ps1 -Tag fly -Settings @("dump_image = 10") -Shots @(23,28,33) -Out logs\neonrev
param([string]$Tag = "t", [string[]]$Settings = @(), [int[]]$Shots = @(21, 29, 37), [string]$Out = "$PSScriptRoot\..\..\logs\neonrev",
      [string]$GameDir = "C:\Program Files (x86)\Steam\steamapps\common\GridRunner Revolution")
$d = $GameDir
if (Get-Process GridRunnerRev_PC -ErrorAction SilentlyContinue) { "the game is running - close it first"; return }
New-Item -ItemType Directory -Force $Out | Out-Null
$live = "$d\d3d9.dll"; $kept = "$d\d3d9.dll.before-neonrev"; $none = "$d\d3d9.dll.before-neonrev-none"
if (-not (Test-Path $kept) -and -not (Test-Path $none)) {
  if (Test-Path $live) { Copy-Item $live $kept } else { New-Item -ItemType File $none | Out-Null }
}
Copy-Item "$PSScriptRoot\..\build\d3d9.dll" $live -Force -ErrorAction Stop
$txt = "$d\neonrev.txt"
$before = if (Test-Path $txt) { @(Get-Content $txt) } else { $null }
if ($Settings.Count) { Add-Content $txt $Settings -Encoding ascii }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
if (-not ("FGW2" -as [type])) {
  Add-Type 'using System; using System.Runtime.InteropServices; public class FGW2 { [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow(); [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p); [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }'
}
[void][FGW2]::SetProcessDPIAware()   # (else, with display scaling, the screen's bounds are scaled and a shot is only its top-left part)
Remove-Item "$Out\${Tag}_*.png" -ErrorAction SilentlyContinue
try {
  Start-Process "steam://rungameid/27810"
  $t0 = Get-Date
  foreach ($at in $Shots) {
    while (((Get-Date) - $t0).TotalSeconds -lt $at) { Start-Sleep -Milliseconds 300 }
    $p = 0
    [void][FGW2]::GetWindowThreadProcessId([FGW2]::GetForegroundWindow(), [ref]$p)
    $gp = Get-Process GridRunnerRev_PC -ErrorAction SilentlyContinue
    if (-not $gp -or $gp.Id -ne $p) { "at $at not in front: no shot"; continue }
    $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $full = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($full)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $bmp = New-Object System.Drawing.Bitmap 1280, 720
    $g2 = [System.Drawing.Graphics]::FromImage($bmp)
    $g2.DrawImage($full, 0, 0, 1280, 720)
    $bmp.Save("$Out\${Tag}_$at.png")
    $g.Dispose(); $g2.Dispose(); $full.Dispose(); $bmp.Dispose()
  }
} finally {
  Get-Process GridRunnerRev_PC -ErrorAction SilentlyContinue | Stop-Process -Force
  Start-Sleep 2
  if ($null -eq $before) { Remove-Item $txt -ErrorAction SilentlyContinue } else { Set-Content $txt $before -Encoding ascii }
  if (Test-Path $kept) { Copy-Item $kept $live -Force; Remove-Item $kept }
  elseif (Test-Path $none) { Remove-Item $live; Remove-Item $none }
  Copy-Item "$d\neonrev.log" "$Out\$Tag.log" -ErrorAction SilentlyContinue
}
