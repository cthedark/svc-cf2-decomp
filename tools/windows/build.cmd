@echo off
rem Native Windows build with MSYS2 UCRT64. Double-click, or run from cmd.
rem Set MSYS2_ROOT if MSYS2 is not in C:\msys64.
setlocal
if not defined MSYS2_ROOT set "MSYS2_ROOT=C:\msys64"
if not exist "%MSYS2_ROOT%\usr\bin\bash.exe" (
  echo MSYS2 not found at %MSYS2_ROOT%
  pause
  exit /b 1
)
cd /d "%~dp0..\.."
set MSYSTEM=UCRT64
set CHERE_INVOKING=1
"%MSYS2_ROOT%\usr\bin\bash.exe" -lc "tools/windows/build-msys2.sh"
set rc=%errorlevel%
pause
exit /b %rc%
