# One preset's layers at frame F in both builds (NATIVE.md): the emulated build's resolves read back
# (--readback_resolve=full) and native's layer_<id>.bmp, then Tools\same_layers.py pairs them by resolve order.
param([int]$Preset, [int]$Frame = 200, [string]$Out = "")
$root = Split-Path $PSScriptRoot
$bin = Join-Path $root "out\build\win-amd64-release"
if (-not $Out) { $Out = "logs\layers_$Preset" }
New-Item -ItemType Directory -Force (Join-Path $root $Out) | Out-Null
$outDir = (Resolve-Path (Join-Path $root $Out)).Path
$common = "--fullscreen=false --neon_audio=fake --neon_fixed_step=true --neon_preset=$Preset --neon_pad=0 --neon_exit_after=60 --resolution_scale=1 --neon_dump_frame=$Frame"
Start-Process -Wait -WorkingDirectory $outDir -FilePath (Join-Path $bin "neon.exe") -ArgumentList `
  "$common --readback_resolve=full --d3d12_readback_resolve=true --log_file=emu.log --neon_shot=$($Frame + 3):$outDir\emu.bmp"
Start-Process -Wait -WorkingDirectory $outDir -FilePath (Join-Path $bin "neon_native.exe") -ArgumentList `
  "$common --log_file=nat.log --neon_shot=$($Frame + 3):$outDir\nat.bmp"
Get-ChildItem (Join-Path $bin "logs\layer_*.bmp") | Copy-Item -Destination $outDir
python (Join-Path $PSScriptRoot "same_layers.py") $outDir
