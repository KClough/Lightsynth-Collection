@echo off
rem Builds a profiling copy of the collection (Release + PDBs) in build_prof\, and tools\sampler.exe -> build_prof\.
rem   tools\build_prof.bat [targets]   then: build_prof\sampler.exe 20 prof.txt build_prof\vlm.exe --headless ...
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set "PATH=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Tools\Llvm\x64\bin;%PATH%"
set "R=%~dp0.."
if not exist "%R%\build_prof\build.ninja" cmake -S "%R%" -B "%R%\build_prof" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ "-DCMAKE_C_FLAGS=-gcodeview" "-DCMAKE_CXX_FLAGS=-gcodeview" "-DCMAKE_EXE_LINKER_FLAGS=-Wl,/DEBUG" || exit /b 1
cmake --build "%R%\build_prof" %* || exit /b 1
clang++ -std=c++20 -O2 "%R%\tools\sampler.cpp" -o "%R%\build_prof\sampler.exe" -ldbghelp -lwinmm || exit /b 1
