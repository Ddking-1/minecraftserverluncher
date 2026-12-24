# SPDX-License-Identifier: GPL-3.0-only
# Stages the Qt 6.6.3 MinGW launcher build from build\ and builds the Unicode
# NSIS installer at packaging\out\BareLauncher-<version>-setup.exe.
param(
    [string]$Version = "0.2.12"
)

$ErrorActionPreference = "Stop"

$packagingDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $packagingDir
$buildDir = Join-Path $repoRoot "build"
$nsisDir = Join-Path $packagingDir "nsis"
$stageDir = Join-Path $nsisDir "stage"
$outDir = Join-Path $packagingDir "out"
$nsiFile = Join-Path $nsisDir "BareLauncher.nsi"

$requiredFiles = @(
    "BareLauncher.exe",
    "Qt6Core.dll",
    "Qt6Gui.dll",
    "Qt6Network.dll",
    "Qt6Widgets.dll",
    "libgcc_s_seh-1.dll",
    "libstdc++-6.dll",
    "libwinpthread-1.dll",
    "libcrypto-3-x64.dll",
    "libssl-3-x64.dll",
    "platforms\qwindows.dll",
    "tls\qschannelbackend.dll"
)

foreach ($rel in $requiredFiles) {
    $src = Join-Path $buildDir $rel
    if (-not (Test-Path -LiteralPath $src -PathType Leaf)) {
        throw "Missing build artifact: $src"
    }
}

if (Test-Path -LiteralPath $stageDir) {
    Remove-Item -LiteralPath $stageDir -Recurse -Force
}
New-Item -ItemType Directory -Path $stageDir | Out-Null
New-Item -ItemType Directory -Path (Join-Path $stageDir "platforms") | Out-Null
New-Item -ItemType Directory -Path (Join-Path $stageDir "tls") | Out-Null
New-Item -ItemType Directory -Path $outDir -Force | Out-Null

foreach ($rel in $requiredFiles) {
    $src = Join-Path $buildDir $rel
    $dst = Join-Path $stageDir $rel
    Copy-Item -LiteralPath $src -Destination $dst -Force
}

$nsisCacheDir = Join-Path $env:TEMP "nsis-3.10"

function Find-Makensis {
    $cmd = Get-Command makensis.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $candidates = @(
        (Join-Path ${env:ProgramFiles(x86)} "NSIS\makensis.exe"),
        (Join-Path $env:ProgramFiles "NSIS\makensis.exe"),
        (Join-Path $env:LOCALAPPDATA "Programs\NSIS\makensis.exe"),
        (Join-Path $nsisCacheDir "makensis.exe")
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path -LiteralPath $c -PathType Leaf)) { return $c }
    }
    if (Test-Path -LiteralPath $nsisCacheDir -PathType Container) {
        $cached = Get-ChildItem -LiteralPath $nsisCacheDir -Recurse -Filter "makensis.exe" -File |
            Select-Object -First 1
        if ($cached) { return $cached.FullName }
    }
    return $null
}

function Expand-NsisZipIfValid([string]$zipPath, [string]$destDir) {
    if (-not (Test-Path -LiteralPath $zipPath -PathType Leaf)) { return $false }
    $bytes = [IO.File]::ReadAllBytes($zipPath)
    if ($bytes.Length -lt 4 -or $bytes[0] -ne 0x50 -or $bytes[1] -ne 0x4B) { return $false }
    try {
        if (Test-Path -LiteralPath $destDir) {
            Remove-Item -LiteralPath $destDir -Recurse -Force
        }
        Expand-Archive -LiteralPath $zipPath -DestinationPath $destDir -Force
        return $true
    } catch {
        return $false
    }
}

$makensis = Find-Makensis
if (-not $makensis) {
    $zipPath = Join-Path $env:TEMP "nsis-3.10.zip"
    $extractDir = $nsisCacheDir

    # Primary source: the official SourceForge download.
    $sources = @(
        @{ Url = "https://downloads.sourceforge.net/project/nsis/NSIS%203/3.10/nsis-3.10.zip"; Sha256 = "" },
        # Fallback copy of the same official zip (SourceForge answers automated
        # requests with a Cloudflare challenge page).
        @{ Url = "https://github.com/brbbruno/pcboost-releases/releases/download/ferramentas-nsis-3.10/nsis-3.10.zip"; Sha256 = "fcdce3229717a2a148e7cda0ab5bdb667f39d8fb33ede1da8dabc336bd5ad110" }
    )

    $extracted = $false
    foreach ($src in $sources) {
        Write-Host "makensis.exe not found; downloading portable NSIS 3.10 from $($src.Url)"
        try {
            if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
            [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
            Invoke-WebRequest -Uri $src.Url -OutFile $zipPath -UseBasicParsing
        } catch {
            Write-Warning "Download failed: $($_.Exception.Message)"
            continue
        }
        if ($src.Sha256) {
            $actual = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($actual -ne $src.Sha256) {
                Write-Warning "SHA-256 mismatch for $($src.Url) (got $actual)"
                continue
            }
        }
        if (Expand-NsisZipIfValid -zipPath $zipPath -destDir $extractDir) {
            $extracted = $true
            break
        }
        Write-Warning "Downloaded file is not a valid zip: $($src.Url)"
    }
    if (-not $extracted) {
        throw "Could not download portable NSIS 3.10 from any source"
    }

    $found = Get-ChildItem -LiteralPath $extractDir -Recurse -Filter "makensis.exe" -File |
        Select-Object -First 1
    if (-not $found) {
        throw "makensis.exe was not found after extracting $zipPath"
    }
    $makensis = $found.FullName
}

$outFile = Join-Path $outDir ("BareLauncher-" + $Version + "-setup.exe")
Write-Host "Using makensis: $makensis"
Write-Host "Building: $outFile"

& $makensis "/DVERSION=$Version" "/DOUTFILE=$outFile" $nsiFile
if ($LASTEXITCODE -ne 0) {
    throw "makensis failed with exit code $LASTEXITCODE"
}
if (-not (Test-Path -LiteralPath $outFile -PathType Leaf)) {
    throw "Installer was not created: $outFile"
}

$item = Get-Item -LiteralPath $outFile
Write-Host ("Created {0} ({1} bytes)" -f $item.FullName, $item.Length)
