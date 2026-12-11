@echo off
rem Neon Rev: Gridrunner Revolution's light-synth engine alone (neonrev\build\d3d9.dll, see src\d3d9_proxy.cpp).
rem Keeps the game folder's own d3d9.dll (another helper, or none) as d3d9.dll.before-neonrev, puts ours there,
rem starts the game through Steam, waits for it to close, then puts the old one back - so a normal start of
rem Revolution is the game as usual. Another Revolution folder: set GRREV_DIR first.
setlocal
if "%GRREV_DIR%"=="" set "GRREV_DIR=C:\Program Files (x86)\Steam\steamapps\common\GridRunner Revolution"
set "OURS=%~dp0build\d3d9.dll"
set "LIVE=%GRREV_DIR%\d3d9.dll"
set "KEPT=%GRREV_DIR%\d3d9.dll.before-neonrev"
set "NONE=%GRREV_DIR%\d3d9.dll.before-neonrev-none"
if not exist "%GRREV_DIR%\GridRunnerRev_PC.exe" (
  echo Gridrunner Revolution not found in "%GRREV_DIR%" - set GRREV_DIR to its folder.
  pause
  exit /b 1
)
if not exist "%OURS%" (
  echo Neon Rev isn't built yet: run neonrev\build.bat
  pause
  exit /b 1
)
tasklist /fi "imagename eq GridRunnerRev_PC.exe" | find /i "GridRunnerRev_PC.exe" >nul && (
  echo Gridrunner Revolution is already running - close it first.
  pause
  exit /b 1
)
rem keep the old one (unless an earlier run that didn't finish kept it already)
if not exist "%KEPT%" if not exist "%NONE%" (
  if exist "%LIVE%" (
    copy /y "%LIVE%" "%KEPT%" >nul || goto cant_write
  ) else (
    type nul > "%NONE%" || goto cant_write
  )
)
copy /y "%OURS%" "%LIVE%" >nul || goto cant_write
rem (this run is ours to put back: without the file our DLL takes a run with these markers for a leftover)
type nul > "%GRREV_DIR%\neonrev_bat.txt"
start "" "steam://rungameid/27810"
echo Neon Rev is starting. Keep this window open: it puts the game back as it was when you close Neon Rev.
set /a tries=0
:wait_start
timeout /t 2 /nobreak >nul
tasklist /fi "imagename eq GridRunnerRev_PC.exe" | find /i "GridRunnerRev_PC.exe" >nul && goto wait_end
set /a tries+=1
if %tries% lss 60 goto wait_start
echo The game didn't start.
goto put_back
:wait_end
timeout /t 2 /nobreak >nul
tasklist /fi "imagename eq GridRunnerRev_PC.exe" | find /i "GridRunnerRev_PC.exe" >nul && goto wait_end
:put_back
del "%GRREV_DIR%\neonrev_bat.txt" 2>nul
del "%GRREV_DIR%\d3d9.dll.neonrev-old" "%GRREV_DIR%\d3d9.dll.neonrev-chain" 2>nul
if exist "%KEPT%" (
  copy /y "%KEPT%" "%LIVE%" >nul && del "%KEPT%"
) else if exist "%NONE%" (
  del "%LIVE%" && del "%NONE%"
)
echo Revolution is back as it was.
endlocal
exit /b 0
:cant_write
echo Could not write to the game folder "%GRREV_DIR%".
pause
exit /b 1
