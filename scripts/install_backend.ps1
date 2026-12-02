param(
    [string]$EnvironmentPath = (Join-Path $env:LOCALAPPDATA 'qFuzzyRESF\.venv'),
    [string]$PythonExecutable = ''
)
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Requirements = Join-Path $Root 'backend\requirements.txt'
$Runner = Join-Path $Root 'backend\run_pipeline.py'
$LogDirectory = Join-Path $env:LOCALAPPDATA 'qFuzzyRESF\logs'
New-Item -ItemType Directory -Force -Path $LogDirectory | Out-Null
$Log = Join-Path $LogDirectory ('setup-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.log')
$TranscriptStarted = $false

function Test-Python312([string]$Candidate) {
    if (-not $Candidate -or -not (Test-Path -LiteralPath $Candidate -PathType Leaf)) { return $false }
    if ($Candidate -like '*\Microsoft\WindowsApps\*') { return $false }
    try {
        & $Candidate -c "import struct,sys;sys.exit(0 if sys.version_info[:2]==(3,12) and struct.calcsize('P')==8 else 1)" *> $null
        return $LASTEXITCODE -eq 0
    } catch { return $false }
}

try {
    Start-Transcript -Path $Log | Out-Null
    $TranscriptStarted = $true
    Write-Host 'qFuzzyRESF 0.8.0 - Python environment setup'
    Write-Host "Package folder: $Root"
    if (-not (Test-Path -LiteralPath $Requirements) -or -not (Test-Path -LiteralPath $Runner)) {
        throw 'Extract the complete ZIP. The backend folder must remain beside the installer and CloudCompare.exe.'
    }
    $Python = Join-Path $EnvironmentPath 'Scripts\python.exe'
    if (-not (Test-Python312 $Python)) {
        $Candidates = [System.Collections.Generic.List[string]]::new()
        if ($PythonExecutable) { $Candidates.Add($PythonExecutable) }
        $Launcher = Get-Command py.exe -ErrorAction SilentlyContinue
        if ($Launcher) {
            try {
                $ResolvedPython = & $Launcher.Source -3.12 -c 'import sys;print(sys.executable)' 2>$null
                if ($LASTEXITCODE -eq 0 -and $ResolvedPython) { $Candidates.Add(($ResolvedPython | Select-Object -Last 1).Trim()) }
            } catch { Write-Host 'Python launcher has no usable 3.12; checking other installations.' }
        }
        foreach ($Name in @('python.exe', 'python3.exe')) {
            $Command = Get-Command $Name -ErrorAction SilentlyContinue
            if ($Command) { $Candidates.Add($Command.Source) }
        }
        foreach ($RegistryRoot in @('HKCU:\Software\Python\PythonCore', 'HKLM:\Software\Python\PythonCore', 'HKLM:\Software\WOW6432Node\Python\PythonCore')) {
            foreach ($Version in (Get-ChildItem $RegistryRoot -ErrorAction SilentlyContinue | Where-Object { $_.PSChildName -like '3.12*' })) {
                $InstallKey = Get-Item ($Version.PSPath + '\InstallPath') -ErrorAction SilentlyContinue
                if ($InstallKey) {
                    $Installed = $InstallKey.GetValue('ExecutablePath')
                    if ($Installed) { $Candidates.Add($Installed) }
                    $Directory = $InstallKey.GetValue('')
                    if ($Directory) { $Candidates.Add((Join-Path $Directory 'python.exe')) }
                }
            }
        }
        $Candidates.Add((Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe'))
        if ($env:ProgramFiles) { $Candidates.Add((Join-Path $env:ProgramFiles 'Python312\python.exe')) }
        $BasePython = $Candidates | Select-Object -Unique | Where-Object { Test-Python312 $_ } | Select-Object -First 1
        if (-not $BasePython) {
            throw 'Python 3.12 x64 was not found. Install it with the Python launcher, or run scripts\install_backend.ps1 -PythonExecutable "C:\full\path\python.exe".'
        }
        if (Test-Path -LiteralPath $EnvironmentPath) {
            $Backup = $EnvironmentPath + '-backup-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
            Move-Item -LiteralPath $EnvironmentPath -Destination $Backup
            Write-Host "Previous incompatible environment retained at: $Backup"
        }
        Write-Host "Creating environment with: $BasePython"
        & $BasePython -m venv $EnvironmentPath
        if ($LASTEXITCODE -ne 0) { throw 'Virtual environment creation failed.' }
    } else {
        Write-Host "Reusing Python 3.12 x64 environment: $Python"
    }
    & $Python -m pip install --upgrade pip
    if ($LASTEXITCODE -ne 0) { throw 'pip installation or update failed.' }
    $VerifiedRequirements = Join-Path $Root 'backend\requirements-verified-windows.txt'
    if (Test-Path -LiteralPath $VerifiedRequirements) { $Requirements = $VerifiedRequirements }
    & $Python -m pip install -r $Requirements
    if ($LASTEXITCODE -ne 0) { throw 'Dependency installation failed. Keep the complete error and setup log.' }
    & $Python $Runner --check
    if ($LASTEXITCODE -ne 0) { throw 'The backend dependency check failed.' }
    Write-Host ''
    Write-Host 'INSTALLATION COMPLETE. Select this interpreter in qFuzzyRESF:'
    Write-Host ((Resolve-Path -LiteralPath $Python).Path)
    Write-Host "Log: $Log"
} catch {
    Write-Host ''
    Write-Host ('SETUP FAILED: ' + $_.Exception.Message) -ForegroundColor Red
    Write-Host "Log: $Log"
    exit 1
} finally {
    if ($TranscriptStarted) { Stop-Transcript | Out-Null }
}
