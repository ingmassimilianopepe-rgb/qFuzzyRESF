@echo off
setlocal
set "QF_PYTHON=%LOCALAPPDATA%\qFuzzyRESF\.venv\Scripts\python.exe"
if not exist "%QF_PYTHON%" (
    echo Python environment missing. Run INSTALL_qFuzzyRESF.cmd first.
    pause
    exit /b 1
)
"%QF_PYTHON%" "%~dp0backend\run_pipeline.py" --check
set "QF_RESULT=%ERRORLEVEL%"
echo.
echo Python interpreter: %QF_PYTHON%
pause
exit /b %QF_RESULT%
