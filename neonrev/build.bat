@echo off
rem Builds Neon Rev (neonrev\src\d3d9_proxy.cpp): 32-bit, as neonrev\build\d3d9.dll - it goes next to the user's
rem GridRunnerRev_PC.exe (Gridrunner Revolution, Steam 27810) only while Neon Rev runs (start_neonrev.bat).
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
if exist "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" (
  call "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
) else (
  call "%ProgramFiles(x86)%\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
)
set "SRC=%~dp0src"
set "OUT=%~dp0build"
if not exist "%OUT%" mkdir "%OUT%"
rem the icon and version information (res\neonrev.rc)
rc /nologo /fo "%OUT%\neonrev.res" "%~dp0res\neonrev.rc" || exit /b 1
cl /nologo /O2 /MT /LD /EHsc /std:c++17 /utf-8 /D_CRT_SECURE_NO_WARNINGS "%SRC%\d3d9_proxy.cpp" "%SRC%\lsmenu.cpp" ^
   "%SRC%\nr_pixfont.cpp" "%SRC%\nr_settings.cpp" "%~dp0..\src\show_pad.cpp" "%OUT%\neonrev.res" ^
   /Fo"%OUT%\\" /Fe"%OUT%\d3d9.dll" ^
   /link /DEF:"%SRC%\d3d9_proxy.def" user32.lib winmm.lib ole32.lib || exit /b 1
