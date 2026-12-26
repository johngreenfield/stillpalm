[CmdletBinding()]
param(
    [string]$Version = 'v0.0',

    [ValidateSet('sticks3', 'stickc', 'all')]
    [string]$Target = 'all',

    [string]$OutDir = '',

    [string]$IdfProfile = 'C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1'
)

$ErrorActionPreference = 'Stop'

$RepoRoot    = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$FirmwareDir = Join-Path $RepoRoot 'firmware'

if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path (Join-Path $RepoRoot 'releases') $Version
}

if (-not (Get-Command idf.py -ErrorAction SilentlyContinue)) {
    if (-not (Test-Path $IdfProfile)) {
        Write-Error "ESP-IDF PowerShell profile not found at '$IdfProfile'."
        exit 1
    }
    . $IdfProfile
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path

$TargetConfigs = @{
    sticks3 = @{
        IdfTarget    = 'esp32s3'
        BuildDirName = 'build_sticks3'
    }
    stickc = @{
        IdfTarget    = 'esp32'
        BuildDirName = 'build_stickc'
    }
}

$TargetsToPackage = if ($Target -eq 'all') { @('sticks3', 'stickc') } else { @($Target) }

$PackagedFiles = @()

Push-Location $FirmwareDir
try {
    foreach ($t in $TargetsToPackage) {
        $cfg      = $TargetConfigs[$t]
        $buildDir = Join-Path $FirmwareDir $cfg.BuildDirName
        $appSrc   = Join-Path $buildDir 'stillpalm.bin'

        if (-not (Test-Path $appSrc)) {
            Write-Error "App binary not found at '$appSrc'. Run scripts/build.ps1 -Target $t first."
            exit 1
        }

        # Verify ESP-IDF image magic byte (0xE9) required by M5Launcher
        $magic = [System.IO.File]::ReadAllBytes($appSrc)[0]
        if ($magic -ne 0xE9) {
            Write-Error "App binary '$appSrc' does not start with 0xE9 magic byte (got 0x$($magic.ToString('X2')))."
            exit 1
        }

        $appDstName    = "stillpalm-$Version-$t-app.bin"
        $mergedDstName = "stillpalm-$Version-$t-merged.bin"
        $appDst        = Join-Path $OutDir $appDstName
        $mergedDst     = Join-Path $OutDir $mergedDstName

        Copy-Item -Force $appSrc $appDst

        Write-Host "[$t] Generating merged binary: $mergedDstName ..." -ForegroundColor Cyan
        & idf.py -B $cfg.BuildDirName merge-bin -o $mergedDst
        if ($LASTEXITCODE -ne 0) {
            Write-Error "idf.py merge-bin failed for target '$t' with exit code $LASTEXITCODE."
            exit $LASTEXITCODE
        }

        $PackagedFiles += $appDst
        $PackagedFiles += $mergedDst
    }
}
finally {
    Pop-Location
}

$ShaFile = Join-Path $OutDir 'SHA256SUMS.txt'
$ShaLines = @()
foreach ($file in $PackagedFiles) {
    $hash = (Get-FileHash -Path $file -Algorithm SHA256).Hash.ToLowerInvariant()
    $name = Split-Path -Leaf $file
    $ShaLines += "$hash  $name"
}
[System.IO.File]::WriteAllLines($ShaFile, $ShaLines, (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
Write-Host "=== Release Artifacts ($OutDir) ===" -ForegroundColor Green
foreach ($file in $PackagedFiles) {
    $item = Get-Item $file
    $kib  = [math]::Round($item.Length / 1KB, 2)
    Write-Host ("  {0,-40} {1,10} bytes ({2,8} KiB)" -f $item.Name, $item.Length, $kib)
}
Write-Host "  SHA256SUMS.txt written."
exit 0
