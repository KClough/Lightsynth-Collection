@echo off
rem Builds the Nuance libretro core for the VLM-2 work -> build_nuance\nuance_libretro.dll (Release, clang, Ninja) in
rem the VS x64 environment. Source: third_party\NuanceResurrection (not in git), a copy of the Tempest Collection's
rem vendored Nuance (C:\Tempest2k\third_party\NuanceResurrection, its commit 179bc1d) plus the pixel-store
rem Y-saturation fix (src\ExecuteMEM.cpp, YLookup: a negative Y stores $00). Used by vlm2rec (tools\vlm2rec.cpp).
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set "PATH=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Tools\Llvm\x64\bin;%PATH%"
set "SRC=%~dp0..\third_party\NuanceResurrection"
set "OUT=%~dp0..\build_nuance"
if not exist "%SRC%\CMakeLists.txt" (
  echo third_party\NuanceResurrection is missing: copy it from the Tempest Collection, then apply the Y fix.
  exit /b 1
)
if not exist "%OUT%\build.ninja" cmake -S "%SRC%" -B "%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DBUILD_LIBRETRO=ON "-DCMAKE_CXX_FLAGS=-flto=thin" "-DCMAKE_C_FLAGS=-flto=thin" "-DCMAKE_SHARED_LINKER_FLAGS=-flto=thin" -DCMAKE_LINKER_TYPE=LLD || exit /b 1
cmake --build "%OUT%"
