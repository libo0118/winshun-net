# Build or copy EasyTier v2.7.1 C-ABI FFI DLL and Windows driver dependencies.
[CmdletBinding()]
param(
    [string]$Tag = "v2.7.1",

    [Parameter(Mandatory = $true)]
    [string]$OutDir,

    [string]$PrebuiltDir = "",

    [string]$ReleaseManifest = "",

    [string]$WorkDir = "",

    [switch]$ForceBuild
)

$ErrorActionPreference = "Stop"

$RequiredFiles = @(
    "easytier_ffi.dll",
    "wintun.dll",
    "Packet.dll",
    "WinDivert64.sys"
)

function Test-AllFilesPresent {
    param([string]$DirPath)
    if ([string]::IsNullOrWhiteSpace($DirPath) -or -not (Test-Path -LiteralPath $DirPath -PathType Container)) {
        return $false
    }
    foreach ($name in $RequiredFiles) {
        $p = Join-Path $DirPath $name
        if (-not (Test-Path -LiteralPath $p -PathType Leaf) -or ((Get-Item -LiteralPath $p).Length -le 0)) {
            return $false
        }
    }
    return $true
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDirResolved = (Resolve-Path -LiteralPath $OutDir).Path

if (-not $ForceBuild -and (Test-AllFilesPresent -DirPath $PrebuiltDir)) {
    $PrebuiltResolved = (Resolve-Path -LiteralPath $PrebuiltDir).Path
    Write-Host "[easytier-ffi] Prebuilt cache hit in $PrebuiltResolved"
    foreach ($name in $RequiredFiles) {
        Copy-Item -LiteralPath (Join-Path $PrebuiltResolved $name) -Destination (Join-Path $OutDirResolved $name) -Force
    }
    Write-Host "[easytier-ffi] Copied all 4 prebuilt files to $OutDirResolved"
    exit 0
}

if (-not $ForceBuild -and -not [string]::IsNullOrWhiteSpace($ReleaseManifest) -and (Test-Path -LiteralPath $ReleaseManifest -PathType Leaf)) {
    $manifest = Get-Content -LiteralPath $ReleaseManifest -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($manifest.tag -eq $Tag -and -not [string]::IsNullOrWhiteSpace($manifest.url) -and -not [string]::IsNullOrWhiteSpace($manifest.sha256)) {
        $expectedSha = $manifest.sha256.Trim().ToLowerInvariant()
        $tempRoot = if (-not [string]::IsNullOrWhiteSpace($env:RUNNER_TEMP)) { $env:RUNNER_TEMP } else { [System.IO.Path]::GetTempPath() }
        $zipPath = Join-Path $tempRoot "easytier-ffi-$Tag-prebuilt.zip"
        $extractDir = Join-Path $tempRoot "easytier-ffi-$Tag-extract"
        if (Test-Path -LiteralPath $extractDir) {
            Remove-Item -LiteralPath $extractDir -Recurse -Force
        }
        New-Item -ItemType Directory -Force -Path $extractDir | Out-Null

        Write-Host "[easytier-ffi] Downloading prebuilt release asset: $($manifest.url)"
        $downloaded = $false
        for ($attempt = 1; $attempt -le 3; $attempt++) {
            try {
                if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
                $curl = Get-Command curl.exe -ErrorAction SilentlyContinue
                if ($curl) {
                    & $curl.Source -fsSL --retry 2 --connect-timeout 15 --max-time 120 -o $zipPath $manifest.url
                    if ($LASTEXITCODE -ne 0) { throw "curl.exe failed with exit code $LASTEXITCODE" }
                } else {
                    Invoke-WebRequest -Uri $manifest.url -OutFile $zipPath -UseBasicParsing -TimeoutSec 120
                }
                $downloaded = $true
                break
            } catch {
                Write-Host "[easytier-ffi] Download attempt $attempt failed: $($_.Exception.Message)"
                if ($attempt -eq 3) { throw }
                Start-Sleep -Seconds 2
            }
        }
        if (-not $downloaded -or -not (Test-Path -LiteralPath $zipPath -PathType Leaf)) {
            throw "Prebuilt FFI archive missing after download: $zipPath"
        }
        $actualSha = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actualSha -ne $expectedSha) {
            throw "SHA-256 mismatch for prebuilt FFI ($actualSha != $expectedSha)"
        }
        Write-Host "[easytier-ffi] Verified prebuilt archive SHA-256: $actualSha"
        Expand-Archive -LiteralPath $zipPath -DestinationPath $extractDir -Force
        if (-not (Test-AllFilesPresent -DirPath $extractDir)) {
            throw "Prebuilt FFI archive missing required files in $extractDir"
        }
        foreach ($name in $RequiredFiles) {
            Copy-Item -LiteralPath (Join-Path $extractDir $name) -Destination (Join-Path $OutDirResolved $name) -Force
        }
        if (-not [string]::IsNullOrWhiteSpace($PrebuiltDir)) {
            New-Item -ItemType Directory -Force -Path $PrebuiltDir | Out-Null
            $PrebuiltResolved = (Resolve-Path -LiteralPath $PrebuiltDir).Path
            foreach ($name in $RequiredFiles) {
                Copy-Item -LiteralPath (Join-Path $extractDir $name) -Destination (Join-Path $PrebuiltResolved $name) -Force
            }
            Write-Host "[easytier-ffi] Cached 4 release files in $PrebuiltResolved"
        }
        Write-Host "[easytier-ffi] Ready from prebuilt GitHub Release (skipped Rust build)"
        exit 0
    }
}

$CloneBase = if (-not [string]::IsNullOrWhiteSpace($WorkDir)) {
    $WorkDir
} elseif (-not [string]::IsNullOrWhiteSpace($env:RUNNER_TEMP)) {
    Join-Path $env:RUNNER_TEMP "easytier-build-$Tag"
} else {
    Join-Path ([System.IO.Path]::GetTempPath()) "easytier-build-$Tag"
}

if (Test-Path -LiteralPath $CloneBase) {
    Remove-Item -LiteralPath $CloneBase -Recurse -Force
}
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $CloneBase) | Out-Null

Write-Host "[easytier-ffi] Cloning EasyTier/EasyTier ($Tag) into $CloneBase"
& git clone --depth 1 --branch $Tag "https://github.com/EasyTier/EasyTier.git" $CloneBase
if ($LASTEXITCODE -ne 0) {
    throw "git clone EasyTier ($Tag) failed with exit code $LASTEXITCODE"
}

Push-Location $CloneBase
try {
    Write-Host "[easytier-ffi] Building easytier-ffi (c-abi, release)"
    & cargo build --package easytier-ffi --no-default-features --features c-abi --release
    if ($LASTEXITCODE -ne 0) {
        throw "cargo build easytier-ffi failed with exit code $LASTEXITCODE"
    }
}
finally {
    Pop-Location
}

$ArtifactSources = @{
    "easytier_ffi.dll" = (Join-Path $CloneBase "target\release\easytier_ffi.dll")
    "wintun.dll"       = (Join-Path $CloneBase "easytier\third_party\x86_64\wintun.dll")
    "Packet.dll"       = (Join-Path $CloneBase "easytier\third_party\x86_64\Packet.dll")
    "WinDivert64.sys"  = (Join-Path $CloneBase "easytier\third_party\x86_64\WinDivert64.sys")
}

foreach ($entry in $ArtifactSources.GetEnumerator()) {
    $srcPath = $entry.Value
    if (-not (Test-Path -LiteralPath $srcPath -PathType Leaf) -or ((Get-Item -LiteralPath $srcPath).Length -le 0)) {
        throw "Expected EasyTier artifact missing or empty: $srcPath"
    }
    Copy-Item -LiteralPath $srcPath -Destination (Join-Path $OutDirResolved $entry.Key) -Force
    Write-Host "[easytier-ffi] Copied $($entry.Key) -> $OutDirResolved"
}

if (-not [string]::IsNullOrWhiteSpace($PrebuiltDir)) {
    New-Item -ItemType Directory -Force -Path $PrebuiltDir | Out-Null
    $PrebuiltResolved = (Resolve-Path -LiteralPath $PrebuiltDir).Path
    foreach ($entry in $ArtifactSources.GetEnumerator()) {
        Copy-Item -LiteralPath $entry.Value -Destination (Join-Path $PrebuiltResolved $entry.Key) -Force
    }
    Write-Host "[easytier-ffi] Cached 4 files in $PrebuiltResolved"
}
