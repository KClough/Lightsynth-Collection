@echo off
rem Configure (first time) and build the release preset inside the VS x64 environment.
rem Line-table debug info and a PDB (same -O3 code), for crash dumps and the profiler's symbols.
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
set "PATH=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Tools\Llvm\x64\bin;%PATH%"
cd /d "%~dp0"
if not exist out\build\win-amd64-release\build.ninja cmake --preset win-amd64-release "-DCMAKE_PREFIX_PATH=%~dp0third_party/rexglue-sdk/win-amd64" "-DCMAKE_CXX_FLAGS_RELEASE=-O3 -DNDEBUG -gline-tables-only -gcodeview" "-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG -gline-tables-only -gcodeview" "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=-Wl,-debug -Wl,-opt:ref -Wl,-opt:icf"
cmake --build --preset win-amd64-release
