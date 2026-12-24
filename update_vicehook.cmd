@echo off
rem =================================================================================================
rem  Kerosene: take ViceHook from its official release (github.com/0x000NULL/vicehook/releases)
rem
rem  Double-click it. It downloads the newest ViceHook release and its loader, checks them against the
rem  release's SHA-256, and puts them where Kerosene builds and ships from: build\ViceHook.dll,
rem  build\xinput1_4.dll (old ones in build\backup) and sdk\vicehook (headers, ViceHook.def, VERSION).
rem  Details: update_vicehook.ps1.
rem
rem    update_vicehook.cmd              the newest release
rem    update_vicehook.cmd tag v0.14.0  that release
rem    update_vicehook.cmd source       built from your checkout in ..\vicehook-darner instead
rem    update_vicehook.cmd test         then test_build.cmd, to try it in game
rem    update_vicehook.cmd nopause      don't wait at the end
rem =================================================================================================
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0update_vicehook.ps1" %*
set "RC=%ERRORLEVEL%"
echo.
echo %* | find /i "nopause" >nul || pause
exit /b %RC%
