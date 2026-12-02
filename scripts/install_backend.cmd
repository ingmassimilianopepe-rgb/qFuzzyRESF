@echo off
setlocal
title qFuzzyRESF 0.8.0 installation
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install_backend.ps1" %*
set "QF_RESULT=%ERRORLEVEL%"
if not "%QF_RESULT%"=="0" echo INSTALLATION FAILED. Read the preceding message and the setup log.
pause
exit /b %QF_RESULT%
