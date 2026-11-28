@echo off
rem The trimmed build (Tools\trim.py first): only the recompiled functions Neon needs -> out\build\trimmed\neon.exe.
rem Same compiler, flags and SDK as build.bat.
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
set "PATH=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Tools\Llvm\x64\bin;%PATH%"
cd /d "%~dp0"
if not exist out\build\trimmed\build.ninja cmake -S . -B out\build\trimmed -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DNEON_TRIMMED=ON "-DCMAKE_PREFIX_PATH=%~dp0third_party/rexglue-sdk/win-amd64" "-DCMAKE_CXX_FLAGS_RELEASE=-O3 -DNDEBUG -gline-tables-only -gcodeview" "-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG -gline-tables-only -gcodeview" "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=-Wl,-debug -Wl,-opt:ref -Wl,-opt:icf"
cmake --build out\build\trimmed
