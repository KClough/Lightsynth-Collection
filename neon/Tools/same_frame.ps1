# Same-frame comparison of the emulated neon.exe and neon_native.exe (NATIVE.md): both on the fake audio with
# --neon_fixed_step, so frame F is the same moment in both. -Alpha also runs native with NEON_ALPHA=0 (alpha kept at 1).
# Writes <Out>\<kind>_<preset>_<frame>.bmp; then Tools\same_sheet.py makes the sheet.
param([int[]]$Presets = @(2), [int[]]$Frames = @(240), [string]$Out = "logs\same", [switch]$Alpha, [switch]$NoEmu)
$root = Split-Path $PSScriptRoot
$bin = Join-Path $root "out\build\win-amd64-release"
New-Item -ItemType Directory -Force (Join-Path $root $Out) | Out-Null
$outDir = (Resolve-Path (Join-Path $root $Out)).Path
$kinds = @()
if (-not $NoEmu) { $kinds += ,@("emu", "neon.exe", "") }
$kinds += ,@("nat", "neon_native.exe", "")
if ($Alpha) { $kinds += ,@("alpha", "neon_native.exe", "0") }
foreach ($p in $Presets) {
  foreach ($k in $kinds) {
    $shots = ($Frames | ForEach-Object { "${_}:" + (Join-Path $outDir "$($k[0])_${p}_$_.bmp") }) -join ","
    $env:NEON_ALPHA = $k[2]
    Start-Process -Wait -WorkingDirectory $outDir -FilePath (Join-Path $bin $k[1]) -ArgumentList `
      "--fullscreen=false --neon_audio=fake --neon_fixed_step=true --neon_preset=$p --neon_pad=0 --resolution_scale=1 --neon_exit_after=90 --log_file=$($k[0])_$p.log --neon_shot=$shots"
  }
}
$env:NEON_ALPHA = ""
