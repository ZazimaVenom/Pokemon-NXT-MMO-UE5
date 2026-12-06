@echo off
setlocal DisableDelayedExpansion
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -STA -ExecutionPolicy Bypass -File "%~dp0Tools\RebuildPlugin.ps1" -PackageWindows -NoOpenEditor %*
set "NXT_REBUILD_RESULT=%ERRORLEVEL%"
echo.
if not "%NXT_REBUILD_RESULT%"=="0" echo Windows packaging did not complete. Read the error and build log above.
pause
exit /b %NXT_REBUILD_RESULT%
