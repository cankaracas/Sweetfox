@echo off
setlocal enabledelayedexpansion
set "ROOT=%~dp0"
set "QUIET=0"
set "PSARGS="
:parse_args
if "%~1"=="" goto run_ps
if /I "%~1"=="--quiet" (
    set "QUIET=1"
) else (
    set "PSARGS=!PSARGS! %1"
)
shift
goto parse_args
:run_ps
powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%install.ps1"%PSARGS%
set "EC=%ERRORLEVEL%"

if "%EC%"=="0" (
    echo [Sweetfox] Installed and activated successfully!
) else (
    echo [Sweetfox] Install exited with code %EC%.
)

if "%QUIET%"=="0" pause
exit /b %EC%
