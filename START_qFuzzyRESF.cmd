@echo off
setlocal
set "QF_ROOT=%~dp0"
set "QF_PYTHON=%LOCALAPPDATA%\qFuzzyRESF\.venv\Scripts\python.exe"
if not exist "%QF_ROOT%CloudCompare.exe" (
    echo Use this launcher inside the complete compiled Windows package.
    echo It must be beside the matching CloudCompare.exe.
    pause
    exit /b 1
)
if not exist "%QF_PYTHON%" (
    call "%QF_ROOT%INSTALL_qFuzzyRESF.cmd"
    if errorlevel 1 exit /b 1
)
"%QF_PYTHON%" "%QF_ROOT%backend\run_pipeline.py" --check
if errorlevel 1 (
    echo Run INSTALL_qFuzzyRESF.cmd to repair the Python environment.
    pause
    exit /b 1
)
set "QFUZZYRESF_PYTHON=%QF_PYTHON%"
start "" /D "%QF_ROOT%" "%QF_ROOT%CloudCompare.exe"
