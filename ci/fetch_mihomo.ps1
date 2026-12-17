# Download, verify SHA-256, and extract pinned mihomo.exe and wintun.dll from ci/mihomo-release.json.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$OutDir,

    [string]$CacheDir = "",

    [string]$Manifest = ""
)

$ErrorActionPreference = "Stop"

Add-Type -AssemblyName System.IO.Compression.FileSystem

$ManifestPath = if ([string]::IsNullOrWhiteSpace($Manifest)) {
    Join-Path $PSScriptRoot "mihomo-release.json"
} else {
    $Manifest
}
if (-not (Test-Path -LiteralPath $ManifestPath -PathType Leaf)) {
    throw "Manifest not found: $ManifestPath"
}

$Release = Get-Content -LiteralPath $ManifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
if (-not $Release.mihomo -or -not $Release.wintun) {
    throw "Invalid mihomo-release.json: missing 'mihomo' or 'wintun' section"
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDirResolved = (Resolve-Path -LiteralPath $OutDir).Path

if ([string]::IsNullOrWhiteSpace($CacheDir)) {
    $CacheDir = Join-Path $OutDirResolved ".cache"
}
New-Item -ItemType Directory -Force -Path $CacheDir | Out-Null
$CacheDirResolved = (Resolve-Path -LiteralPath $CacheDir).Path

function Get-FileSha256Lower {
    param([Parameter(Mandatory = $true)][string]$Path)
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Ensure-VerifiedArchive {
    param(
        [Parameter(Mandatory = $true)][string]$Label,
        [Parameter(Mandatory = $true)][string]$Url,
        [Parameter(Mandatory = $true)][string]$ExpectedSha256,
        [Parameter(Mandatory = $true)][string]$TargetPath
    )

    $expected = $ExpectedSha256.Trim().ToLowerInvariant()
    if ([string]::IsNullOrWhiteSpace($expected)) {
        throw "Empty expected SHA-256 for $Label"
    }

    if (Test-Path -LiteralPath $TargetPath -PathType Leaf) {
        $actual = Get-FileSha256Lower -Path $TargetPath
        if ($actual -eq $expected) {
            Write-Host "[fetch-mihomo] Cache hit ($Label): $TargetPath"
            return
        }
        Write-Warning "[fetch-mihomo] Cache SHA-256 mismatch for $Label ($actual != $expected); re-downloading"
        Remove-Item -LiteralPath $TargetPath -Force
    }

    $partPath = "$TargetPath.part"
    $lastErr = $null
    for ($attempt = 1; $attempt -le 3; $attempt++) {
        try {
            Write-Host "[fetch-mihomo] Downloading $Label (attempt $attempt/3): $Url"
            if (Test-Path -LiteralPath $partPath) {
                Remove-Item -LiteralPath $partPath -Force
            }
            Invoke-WebRequest -Uri $Url -OutFile $partPath -UseBasicParsing -TimeoutSec 120
            $actual = Get-FileSha256Lower -Path $partPath
            if ($actual -ne $expected) {
                Remove-Item -LiteralPath $partPath -Force -ErrorAction SilentlyContinue
                throw "SHA-256 mismatch for ${Label}: expected $expected, got $actual"
            }
            Move-Item -LiteralPath $partPath -Destination $TargetPath -Force
            Write-Host "[fetch-mihomo] Verified ${Label}: $actual"
            return
        }
        catch {
            $lastErr = $_
            Remove-Item -LiteralPath $partPath -Force -ErrorAction SilentlyContinue
            if ($attempt -lt 3) {
                Start-Sleep -Seconds (2 * $attempt)
            }
        }
    }
    throw "Failed to download $Label after 3 attempts: $lastErr"
}

function Assert-SafeZipEntry {
    param([Parameter(Mandatory = $true)][string]$FullName)
    if ([string]::IsNullOrWhiteSpace($FullName) -or $FullName.Contains("`0")) {
        throw "Unsafe zip entry name: '$FullName'"
    }
    if ($FullName.StartsWith("/") -or $FullName.StartsWith("\") -or $FullName -match "^[A-Za-z]:") {
        throw "Absolute path in zip entry is forbidden: '$FullName'"
    }
    $norm = $FullName.Replace("\", "/")
    if ($norm.Split("/") -contains "..") {
        throw "Path traversal detected in zip entry: '$FullName'"
    }
}

function Extract-ZipEntryToFile {
    param(
        [Parameter(Mandatory = $true)][string]$ZipPath,
        [Parameter(Mandatory = $true)][scriptblock]$Predicate,
        [Parameter(Mandatory = $true)][string]$DestPath,
        [Parameter(Mandatory = $true)][string]$Description
    )

    $archive = [System.IO.Compression.ZipFile]::OpenRead($ZipPath)
    try {
        foreach ($entry in $archive.Entries) {
            Assert-SafeZipEntry -FullName $entry.FullName
        }
        $matches = @($archive.Entries | Where-Object $Predicate)
        if ($matches.Count -ne 1) {
            throw "Expected exactly 1 $Description entry in '$ZipPath', found $($matches.Count)"
        }
        $targetEntry = $matches[0]
        $tmpDest = "$DestPath.tmp"
        if (Test-Path -LiteralPath $tmpDest) {
            Remove-Item -LiteralPath $tmpDest -Force
        }
        [System.IO.Compression.ZipFileExtensions]::ExtractToFile($targetEntry, $tmpDest, $true)
        Move-Item -LiteralPath $tmpDest -Destination $DestPath -Force
        if (-not (Test-Path -LiteralPath $DestPath -PathType Leaf) -or ((Get-Item -LiteralPath $DestPath).Length -le 0)) {
            throw "Extracted file missing or empty: $DestPath"
        }
        Write-Host "[fetch-mihomo] Extracted $($targetEntry.FullName) -> $DestPath"
    }
    finally {
        $archive.Dispose()
    }
}

$MihomoUrl = [string]$Release.mihomo.url
$MihomoFile = [System.IO.Path]::GetFileName(([System.Uri]$MihomoUrl).AbsolutePath)
if ([string]::IsNullOrWhiteSpace($MihomoFile)) { $MihomoFile = "mihomo.zip" }
$MihomoZip = Join-Path $CacheDirResolved $MihomoFile
Ensure-VerifiedArchive -Label "mihomo $($Release.mihomo.version)" -Url $MihomoUrl -ExpectedSha256 ([string]$Release.mihomo.sha256) -TargetPath $MihomoZip

$WintunUrl = [string]$Release.wintun.url
$WintunFile = [System.IO.Path]::GetFileName(([System.Uri]$WintunUrl).AbsolutePath)
if ([string]::IsNullOrWhiteSpace($WintunFile)) { $WintunFile = "wintun.zip" }
$WintunZip = Join-Path $CacheDirResolved $WintunFile
Ensure-VerifiedArchive -Label "wintun $($Release.wintun.version)" -Url $WintunUrl -ExpectedSha256 ([string]$Release.wintun.sha256) -TargetPath $WintunZip

$OutMihomo = Join-Path $OutDirResolved "mihomo.exe"
$OutWintun = Join-Path $OutDirResolved "wintun.dll"

Extract-ZipEntryToFile `
    -ZipPath $MihomoZip `
    -Predicate { $_.Name -like "mihomo-*.exe" -and -not $_.FullName.EndsWith("/") } `
    -DestPath $OutMihomo `
    -Description "mihomo-*.exe"

Extract-ZipEntryToFile `
    -ZipPath $WintunZip `
    -Predicate { $_.FullName.Replace("\", "/").ToLowerInvariant() -eq "wintun/bin/amd64/wintun.dll" } `
    -DestPath $OutWintun `
    -Description "wintun/bin/amd64/wintun.dll"

$CacheMihomo = Join-Path $CacheDirResolved "mihomo.exe"
$CacheWintun = Join-Path $CacheDirResolved "wintun.dll"
if ($OutMihomo -ne $CacheMihomo) {
    Copy-Item -LiteralPath $OutMihomo -Destination $CacheMihomo -Force
}
if ($OutWintun -ne $CacheWintun) {
    Copy-Item -LiteralPath $OutWintun -Destination $CacheWintun -Force
}

Write-Host "[fetch-mihomo] Ready: $OutMihomo, $OutWintun (cached in $CacheDirResolved)"
