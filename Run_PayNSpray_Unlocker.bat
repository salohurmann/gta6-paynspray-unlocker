@echo off
setlocal
cd /d "%~dp0"

echo ============================================================
echo   GTA 6 - Pay 'n' Spray Unlocker (Exclusive Vehicles)
echo ============================================================
echo.

powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0inject.ps1" -WaitSeconds 300
echo.
if exist "%~dp0pns_unlocker.log" (
    echo --- Ultimas linhas do log ---
    powershell.exe -NoProfile -Command "Get-Content '%~dp0pns_unlocker.log' -Tail 5"
)
echo.
pause
