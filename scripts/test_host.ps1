[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$CoreDir  = Join-Path $RepoRoot 'firmware\main\core'
$TestsDir = Join-Path $RepoRoot 'tests'
$BuildDir = Join-Path $TestsDir 'build'

New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null

$ExePath = Join-Path $BuildDir 'test_core.exe'

# Prefer MSVC Build Tools (cl.exe) via vswhere on Windows
$VsWhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$VsPath  = $null
if (Test-Path $VsWhere) {
    $VsPath = & $VsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}

if ($VsPath) {
    $VcVars = Join-Path $VsPath 'VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path $VcVars)) {
        Write-Error "vcvars64.bat not found at '$VcVars'."
        exit 1
    }

    $Sources = @(
        "`"$TestsDir\test_core.cpp`"",
        "`"$CoreDir\ahrs_filter.cpp`"",
        "`"$CoreDir\level_monitor.cpp`""
    ) -join ' '

    $Cmd = "`"$VcVars`" >nul && cl /nologo /std:c++20 /W4 /WX /EHsc /I`"$CoreDir`" /Fo`"$BuildDir\\`" /Fe`"$ExePath`" $Sources"
    Write-Host "=== Compiling host unit tests (MSVC C++20) ===" -ForegroundColor Cyan
    & cmd.exe /c $Cmd
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Host unit test compilation failed (exit $LASTEXITCODE)."
        exit $LASTEXITCODE
    }
}
elseif (Get-Command g++ -ErrorAction SilentlyContinue) {
    Write-Host "=== Compiling host unit tests (g++ C++20) ===" -ForegroundColor Cyan
    & g++ -std=c++20 -Wall -Wextra -Werror "-I$CoreDir" `
        "$TestsDir\test_core.cpp" "$CoreDir\ahrs_filter.cpp" "$CoreDir\level_monitor.cpp" `
        -o $ExePath
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Host unit test compilation failed (exit $LASTEXITCODE)."
        exit $LASTEXITCODE
    }
}
else {
    Write-Error "No supported host C++20 compiler found (MSVC Build Tools or g++)."
    exit 1
}

Write-Host "=== Running host unit tests ===" -ForegroundColor Cyan
& $ExePath
exit $LASTEXITCODE
