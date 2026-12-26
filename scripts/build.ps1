[CmdletBinding()]
param(
    [ValidateSet('sticks3', 'stickc', 'all')]
    [string]$Target = 'all',

    [switch]$Clean,

    [string]$IdfProfile = 'C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1'
)

$ErrorActionPreference = 'Stop'

$RepoRoot    = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$FirmwareDir = Join-Path $RepoRoot 'firmware'

if (-not (Test-Path $FirmwareDir)) {
    Write-Error "Firmware directory not found at '$FirmwareDir'."
    exit 1
}

if (-not (Get-Command idf.py -ErrorAction SilentlyContinue)) {
    if (-not (Test-Path $IdfProfile)) {
        Write-Error "ESP-IDF PowerShell profile not found at '$IdfProfile'."
        exit 1
    }
    . $IdfProfile
}

$TargetConfigs = @{
    sticks3 = @{
        IdfTarget         = 'esp32s3'
        BuildDirName      = 'build_sticks3'
        SdkconfigDefaults = 'sdkconfig.defaults;sdkconfig.defaults.esp32s3'
    }
    stickc = @{
        IdfTarget         = 'esp32'
        BuildDirName      = 'build_stickc'
        SdkconfigDefaults = 'sdkconfig.defaults;sdkconfig.defaults.esp32'
    }
}

$TargetsToBuild = if ($Target -eq 'all') { @('sticks3', 'stickc') } else { @($Target) }

$Results = @()

Push-Location $FirmwareDir
try {
    foreach ($t in $TargetsToBuild) {
        $cfg      = $TargetConfigs[$t]
        $buildDir = Join-Path $FirmwareDir $cfg.BuildDirName
        $sdkPath  = Join-Path $buildDir 'sdkconfig'

        if ($Clean -and (Test-Path $buildDir)) {
            Write-Host "[$t] Cleaning $buildDir ..." -ForegroundColor Yellow
            Remove-Item -Recurse -Force $buildDir
        }

        Write-Host ""
        Write-Host "=== Building target '$t' ($($cfg.IdfTarget)) ===" -ForegroundColor Cyan

        & idf.py `
            -B $cfg.BuildDirName `
            -D "IDF_TARGET=$($cfg.IdfTarget)" `
            -D "SDKCONFIG=$sdkPath" `
            -D "SDKCONFIG_DEFAULTS=$($cfg.SdkconfigDefaults)" `
            build

        if ($LASTEXITCODE -ne 0) {
            Write-Error "Build failed for target '$t' with exit code $LASTEXITCODE."
            exit $LASTEXITCODE
        }

        $appBin = Join-Path $buildDir 'stillpalm.bin'
        if (-not (Test-Path $appBin)) {
            Write-Error "Expected app binary not found at '$appBin'."
            exit 1
        }

        $sizeBytes = (Get-Item $appBin).Length
        $sizeKiB   = [math]::Round($sizeBytes / 1KB, 2)
        $sizeMiB   = [math]::Round($sizeBytes / 1MB, 3)

        $Results += [PSCustomObject]@{
            Target    = $t
            IdfTarget = $cfg.IdfTarget
            AppBin    = $appBin
            Bytes     = $sizeBytes
            KiB       = $sizeKiB
            MiB       = $sizeMiB
        }

        if ($sizeBytes -gt 1572864) {
            Write-Warning "[$t] App binary ($sizeKiB KiB) exceeds the 1.5 MB M5Launcher budget!"
        }
    }
}
finally {
    Pop-Location
}

Write-Host ""
Write-Host "=== Build Summary ===" -ForegroundColor Green
$Results | Format-Table -AutoSize Target, IdfTarget, Bytes, KiB, MiB
exit 0
