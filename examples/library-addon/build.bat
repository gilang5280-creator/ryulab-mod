@echo off
rem Builds Wallet.asi (a library addon) and Bounties.asi (an addon that needs it). Copy both next to Kerosene.asi in the
rem mods folder. It needs only include\kerosene_addon.h and wallet.h.
setlocal
cd /d "%~dp0"
echo %CMDCMDLINE% | findstr /I /C:"/c " >nul && set "PAUSE_AT_END=1"
rem The compiler: from an x64 Native Tools prompt, or found with vswhere like Kerosene's own build.bat.
where cl >nul 2>&1 && goto have_cl
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vswhere
rem Delayed expansion (!VSWHERE!) keeps the "Program Files (x86)" path from breaking the command line.
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%I in (`""!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
endlocal & set "VCVARS=%VCVARS%"
:no_vswhere
if not defined VCVARS (echo Visual Studio's C++ compiler was not found: install "Desktop development with C++", or run this from an x64 Native Tools prompt. & goto fail)
call "%VCVARS%" >nul
where cl >nul 2>&1 || (echo cl.exe is still not available. & goto fail)
:have_cl

cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /I..\..\include wallet_addon.cpp /Fe:Wallet.asi /link /NOLOGO
if errorlevel 1 goto fail
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /I..\..\include bounties_addon.cpp /Fe:Bounties.asi /link /NOLOGO
if errorlevel 1 goto fail
del wallet_addon.obj bounties_addon.obj Wallet.exp Wallet.lib Bounties.exp Bounties.lib 2>nul
echo Built Wallet.asi and Bounties.asi: copy both next to Kerosene.asi
goto done
:fail
echo Build stopped.
set "FAILED=1"
:done
if defined PAUSE_AT_END pause
if defined FAILED exit /b 1
exit /b 0
