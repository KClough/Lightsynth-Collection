# All presets in one run per build (NATIVE.md): --neon_preset=0 --neon_preset_seconds=4 on the fixed step, a shot
# of each preset 200 frames in (<kind>_<preset>_<frame>.bmp); both builds run in parallel. -Bin out\build\trimmed
# -Kind trim -NoEmu: the trimmed native build, named trim_*; -Exe neon_lite.exe: native on our own runtime. Tools\same_sheet.py after.
param([string]$Out = "logs\sweep_same", [int]$Count = 100, [switch]$NoEmu, [string]$Bin = "out\build\win-amd64-release", [string]$Kind = "nat", [string]$Exe = "neon_native.exe")
$root = Split-Path $PSScriptRoot
$bin = Join-Path $root $Bin
New-Item -ItemType Directory -Force (Join-Path $root $Out) | Out-Null
$outDir = (Resolve-Path (Join-Path $root $Out)).Path
$kinds = @(,@($Kind, $Exe))
if (-not $NoEmu) { $kinds += ,@("emu", "neon.exe") }
$procs = foreach ($k in $kinds) {
  $shots = (0..($Count - 1) | ForEach-Object { "$($_ * 240 + 200):" + (Join-Path $outDir "$($k[0])_${_}_$($_ * 240 + 200).bmp") }) -join ","
  Start-Process -PassThru -WorkingDirectory $outDir -FilePath (Join-Path $bin $k[1]) -ArgumentList `
    "--fullscreen=false --neon_audio=fake --neon_fixed_step=true --neon_preset=0 --neon_preset_seconds=4 --neon_pad=0 --resolution_scale=1 --neon_exit_after=$($Count * 4 + 60) --log_file=$($k[0])_sweep.log --neon_shot=$shots"
}
$procs | Wait-Process
