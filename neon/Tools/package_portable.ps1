# Builds the trimmed Release (Tools\trim.py + build_trimmed.bat: only the dashboard functions Neon needs) and
# assembles a self-contained folder, dist\Neon\: neon.exe + the SDK runtime DLLs + the Visual C++ runtime DLLs +
# README + licences, and game\neon_core.xex made from Private\Neon\dash.xex (a local package for your own use; -NoGameData
# leaves game\ empty: the public package, where the user drops their dash.xex or zip on the launcher). dist\ is
# git-ignored - never commit it. A dash.xex left in game\ by older packages is removed. Matching symbols go to dist\symbols\ (not part of the folder).
# Adapted from the Galaga Legions DX port's package_portable.ps1.
#
# Usage (from anywhere):
#   powershell -ExecutionPolicy Bypass -File Tools\package_portable.ps1 [-SkipBuild] [-NoGameData]
param(
    [switch]$SkipBuild,
    [switch]$NoGameData
)
$ErrorActionPreference = "Stop"
# The Lightsynth Collection's fork (neon\, 2026-11-23): the project is this folder; the SDK install, its
# PDBs and its third-party licence texts were copied into third_party\ (no SDK source here).
$repo = Split-Path -Parent $PSScriptRoot
$project = $repo
$buildDir = Join-Path $project "out\build\trimmed"
$sdk = Join-Path $repo "third_party\rexglue-sdk\win-amd64"
$sdkPdbs = Join-Path $repo "third_party\rexglue-sdk-pdb"
$thirdparty = Join-Path $repo "third_party\sdk-licenses"
$dist = Join-Path $repo "dist\Neon"
$symbols = Join-Path $repo "dist\symbols"
$vsRoot = "C:\Program Files\Microsoft Visual Studio\18\Community"
if (-not (Test-Path (Join-Path $sdk "bin\rexgpu-xenos.dll"))) { throw "SDK not found at $sdk - see CLAUDE.md" }

if (-not $SkipBuild) {
    # rexglue\build.bat configures (line-table debug info + PDB) and builds the release preset.
    New-Item -ItemType Directory -Force (Join-Path $repo "logs") | Out-Null
    $log = Join-Path $repo "logs\package_build.txt"
    cmd /c "`"$(Join-Path $project 'build.bat')`" > `"$log`" 2>&1"
    if (Select-String -Path $log -Pattern "FAILED|error:" -CaseSensitive -Quiet) {
        Get-Content $log | Select-String -Pattern "FAILED|error:" -CaseSensitive | Select-Object -First 20
        throw "Release build failed; see $log"
    }
    # build.bat made the codegen (generated\default); now the trim and the trimmed build.
    $dashForTrim = Join-Path $repo "..\Private\Neon\dash.xex"
    $traces = Get-ChildItem (Join-Path $project "Tools\trim_traces\*.txt") | ForEach-Object { $_.FullName }
    python -I (Join-Path $project "Tools\trim.py") $dashForTrim @traces | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "trim.py failed" }
    cmd /c "`"$(Join-Path $project 'build_trimmed.bat')`" >> `"$log`" 2>&1"
    if (Select-String -Path $log -Pattern "FAILED|error:" -CaseSensitive -Quiet) {
        Get-Content $log | Select-String -Pattern "FAILED|error:" -CaseSensitive | Select-Object -First 20
        throw "Trimmed build failed; see $log"
    }
    Write-Host "Trimmed release build OK"
}

# Visual C++ runtime DLLs the binaries import, from the newest redistributable folder of this Visual Studio.
$crt = Get-ChildItem (Join-Path $vsRoot "VC\Redist\MSVC") -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+$' } | Sort-Object { [version]$_.Name } -Descending |
    ForEach-Object { Get-ChildItem (Join-Path $_.FullName "x64") -Directory -Filter "Microsoft.VC*.CRT" } |
    Select-Object -First 1
if (-not $crt) { throw "Visual C++ redistributable folder not found under $vsRoot\VC\Redist\MSVC" }
$crtFiles = "msvcp140.dll", "msvcp140_atomic_wait.dll", "vcruntime140.dll", "vcruntime140_1.dll"

# Fresh files, but keep game\, userdata\ and logs\ if they are already there.
New-Item -ItemType Directory -Force $dist | Out-Null
Get-ChildItem $dist -File | Remove-Item -Force
New-Item -ItemType Directory -Force (Join-Path $dist "game"), (Join-Path $dist "licenses") | Out-Null
# The SDK DLLs come straight from the SDK install: the build folder only re-copies them when neon.exe relinks.
Copy-Item (Join-Path $buildDir "neon.exe"), (Join-Path $sdk "bin\rexruntime.dll"), (Join-Path $sdk "bin\rexgpu-xenos.dll") $dist
foreach ($f in $crtFiles) { Copy-Item (Join-Path $crt.FullName $f) $dist }
Copy-Item (Join-Path $project "README-portable.txt") (Join-Path $dist "README.txt")

# Licences: our notices (rexglue\licenses) plus the licence texts of every library linked into the binaries.
# Keep this list in step with rexglue\licenses\THIRD-PARTY-NOTICES.txt.
Get-ChildItem (Join-Path $dist "licenses") -File | Remove-Item -Force
Copy-Item (Join-Path $project "licenses\*") (Join-Path $dist "licenses")
Copy-Item (Join-Path $repo "third_party\miniaudio\LICENSE") (Join-Path $dist "licenses\miniaudio-LICENSE.txt")
# stb_image's licence is the block at the end of stb_image.h.
$stb = Get-Content (Join-Path $repo "third_party\stb\stb_image.h")
$licenceStart = ($stb | Select-String -Pattern "^This software is available under 2 licenses" | Select-Object -First 1).LineNumber
if (-not $licenceStart) { throw "stb_image.h licence block not found" }
$stb[($licenceStart - 1)..($stb.Count - 1)] | Set-Content -Encoding utf8 (Join-Path $dist "licenses\stb-LICENSE.txt")
$licenseFiles = [ordered]@{
    "sdl3\LICENSE.txt"                    = "SDL3-LICENSE.txt"
    "FFmpeg\COPYING.LGPLv2.1"             = "LGPL-2.1.txt"
    "FFmpeg\LICENSE.md"                   = "FFmpeg-LICENSE.md"
    "libmspack\libmspack\COPYING.LIB"     = "libmspack-COPYING.LIB.txt"
    "glslang\LICENSE.txt"                 = "glslang-LICENSE.txt"
    "vulkan-headers\LICENSE.md"           = "Vulkan-Headers-LICENSE.md"
    "vulkan-headers\LICENSES\MIT.txt"     = "Vulkan-Headers-MIT.txt"
    "spirv-headers\LICENSE"               = "SPIRV-Headers-LICENSE.txt"
    "vulkan-memory-allocator\LICENSE.txt" = "VulkanMemoryAllocator-LICENSE.txt"
    "imgui\LICENSE.txt"                   = "imgui-LICENSE.txt"
    "fmt\LICENSE"                         = "fmt-LICENSE.txt"
    "spdlog\LICENSE"                      = "spdlog-LICENSE.txt"
    "tomlplusplus\LICENSE"                = "tomlplusplus-LICENSE.txt"
    "simde\COPYING"                       = "simde-LICENSE.txt"
    "xxHash\LICENSE"                      = "xxHash-LICENSE.txt"
    "utfcpp\LICENSE"                      = "utfcpp-LICENSE.txt"
    "o1heap\LICENSE"                      = "o1heap-LICENSE.txt"
    "aes_128\LICENSE"                     = "aes_128-LICENSE.txt"
}
foreach ($entry in $licenseFiles.GetEnumerator()) {
    $source = Join-Path $thirdparty $entry.Key
    if (-not (Test-Path $source)) { throw "Licence file missing: $source" }
    Copy-Item $source (Join-Path $dist "licenses\$($entry.Value)")
}

# The dashboard: never dash.xex itself; a local package gets the core neon.exe cuts from it (checked at startup).
$oldDash = Join-Path $dist "game\dash.xex"
if (Test-Path $oldDash) { Remove-Item $oldDash -Force; Write-Host "Removed game\dash.xex (the trimmed Neon uses neon_core.xex)" }
$core = Join-Path $dist "game\neon_core.xex"
if ($NoGameData) {
    if (Test-Path $core) { Remove-Item $core -Force }
    Write-Host "game\ left empty: the user drops dash.xex or the dashboard zip on the launcher"
} else {
    $dash = Join-Path $repo "..\Private\Neon\dash.xex"
    if (-not (Test-Path $dash)) { throw "$dash not found" }
    $p = Start-Process (Join-Path $dist "neon.exe") -ArgumentList "`"--neon_install=$dash`"" -PassThru -Wait
    if ($p.ExitCode -ne 0) { throw "neon.exe --neon_install failed ($($p.ExitCode))" }
    Write-Host "game\neon_core.xex made from ..\Private\Neon\dash.xex"
}

# Symbols for exactly these binaries, to read crash dumps and profiles (llvm-symbolizer --obj=<binary> <address>).
if (Test-Path $symbols) { Remove-Item $symbols -Recurse -Force }
New-Item -ItemType Directory -Force $symbols | Out-Null
Copy-Item (Join-Path $dist "neon.exe"), (Join-Path $buildDir "neon.pdb"), (Join-Path $dist "rexruntime.dll"),
    (Join-Path $dist "rexgpu-xenos.dll"), (Join-Path $sdkPdbs "rexruntime.pdb"), (Join-Path $sdkPdbs "rexgpu-xenos.pdb") $symbols

Write-Host "Portable folder: $dist"
Get-ChildItem $dist | Select-Object Name, Length | Format-Table -AutoSize
