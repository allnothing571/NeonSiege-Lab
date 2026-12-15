@echo off
rem Neon Siege public test build: starts roguelite content version 2.
rem The executable itself still defaults to content version 1.
setlocal
cd /d "%~dp0"
"%~dp0NeonSiege.exe" --roguelite-content-version=2
set "NEON_EXIT=%ERRORLEVEL%"
if not "%NEON_EXIT%"=="0" (
    echo.
    echo Neon Siege exited with code %NEON_EXIT%. See README.txt.
    pause
)
exit /b %NEON_EXIT%
