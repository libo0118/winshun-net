# Build NetPlugin.exe, EasyTierWorker.exe, and net_tests.exe with MSVC x64 + Ninja (Release) and run unit tests.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$QtRoot,

    [string]$VsRoot = "",

    [string]$Output = "build",

    [string]$MihomoDir = "",

    [string]$FfiDir = "",

    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"

$MihomoFiles = @(
    "mihomo.exe"
)

$FfiFiles = @(
    "easytier_ffi.dll",
    "wintun.dll",
    "Packet.dll",
    "WinDivert64.sys"
)

function Resolve-VsInstallation {
    param([string]$ExplicitPath)
    if (-not [string]::IsNullOrWhiteSpace($ExplicitPath)) {
        if (-not (Test-Path -LiteralPath $ExplicitPath)) {
            throw "Specified VsRoot does not exist: $ExplicitPath"
        }
        return (Resolve-Path -LiteralPath $ExplicitPath).Path
    }

    $vswhereCandidates = @(
        (Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"),
        (Join-Path $env:ProgramFiles "Microsoft Visual Studio\Installer\vswhere.exe")
    )
    $vswhere = $vswhereCandidates | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
    if (-not $vswhere) {
        $cmd = Get-Command vswhere.exe -ErrorAction SilentlyContinue
        if ($cmd) { $vswhere = $cmd.Source }
    }
    if (-not $vswhere) {
        throw "vswhere.exe not found. Pass -VsRoot explicitly or install Visual Studio Build Tools."
    }

    $found = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $found) {
        $found = & $vswhere -latest -products * -property installationPath
    }
    if (-not $found) {
        throw "No Visual Studio installation with MSVC x64 tools found via vswhere.exe."
    }
    return ($found | Select-Object -First 1).Trim()
}

$QtRootResolved = (Resolve-Path -LiteralPath $QtRoot).Path
$QtConfig = Join-Path $QtRootResolved "lib\cmake\Qt6\Qt6Config.cmake"
if (-not (Test-Path -LiteralPath $QtConfig)) {
    throw "Invalid -QtRoot '$QtRootResolved': missing $QtConfig"
}

$VsPath = Resolve-VsInstallation -ExplicitPath $VsRoot
$DevShellDll = Join-Path $VsPath "Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
if (-not (Test-Path -LiteralPath $DevShellDll)) {
    throw "Microsoft.VisualStudio.DevShell.dll not found at: $DevShellDll"
}

Import-Module $DevShellDll
Enter-VsDevShell -VsInstallPath $VsPath -SkipAutomaticLocation -DevCmdArguments "-arch=x64 -host_arch=x64" | Out-Null

$NinjaDir = Join-Path $VsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
if (-not (Get-Command ninja -ErrorAction SilentlyContinue) -and (Test-Path -LiteralPath $NinjaDir)) {
    $env:PATH = "$NinjaDir;$env:PATH"
}
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw "cmake.exe not found in PATH after Enter-VsDevShell."
}
if (-not (Get-Command ninja -ErrorAction SilentlyContinue)) {
    throw "ninja.exe not found in PATH after Enter-VsDevShell."
}

$RepoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$BuildDir = if ([System.IO.Path]::IsPathRooted($Output)) { $Output } else { Join-Path $RepoRoot $Output }
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path

Write-Host "[build] RepoRoot=$RepoRoot"
Write-Host "[build] QtRoot=$QtRootResolved"
Write-Host "[build] BuildDir=$BuildDir"

& cmake -S $RepoRoot -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtRootResolved" -DBUILD_TESTS=ON
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE" }

& cmake --build $BuildDir --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw "CMake build failed with exit code $LASTEXITCODE" }

foreach ($binName in @("NetPlugin.exe", "EasyTierWorker.exe", "net_tests.exe")) {
    $binPath = Join-Path $BuildDir $binName
    if (-not (Test-Path -LiteralPath $binPath) -or ((Get-Item -LiteralPath $binPath).Length -le 0)) {
        throw "Expected build artifact missing or empty: $binPath"
    }
    Write-Host "[build] Verified: $binPath"
}

if (-not [string]::IsNullOrWhiteSpace($MihomoDir)) {
    $MihomoDirResolved = (Resolve-Path -LiteralPath $MihomoDir).Path
    foreach ($name in $MihomoFiles) {
        $src = Join-Path $MihomoDirResolved $name
        if (-not (Test-Path -LiteralPath $src -PathType Leaf) -or ((Get-Item -LiteralPath $src).Length -le 0)) {
            throw "Expected Mihomo file missing or empty: $src"
        }
        Copy-Item -LiteralPath $src -Destination (Join-Path $BuildDir $name) -Force
    }
    Write-Host "[build] Copied Mihomo binary from $MihomoDirResolved to $BuildDir"
}

if (-not [string]::IsNullOrWhiteSpace($FfiDir)) {
    $FfiDirResolved = (Resolve-Path -LiteralPath $FfiDir).Path
    foreach ($ffiName in $FfiFiles) {
        $srcFfi = Join-Path $FfiDirResolved $ffiName
        if (-not (Test-Path -LiteralPath $srcFfi -PathType Leaf) -or ((Get-Item -LiteralPath $srcFfi).Length -le 0)) {
            throw "Expected EasyTier FFI/driver file missing or empty: $srcFfi"
        }
        Copy-Item -LiteralPath $srcFfi -Destination (Join-Path $BuildDir $ffiName) -Force
    }
    Write-Host "[build] Copied 4 EasyTier FFI/driver files from $FfiDirResolved to $BuildDir"
}

if (-not $SkipTests) {
    $TestsExe = Join-Path $BuildDir "net_tests.exe"
    $prevPath = $env:PATH
    $prevPluginPath = $env:QT_PLUGIN_PATH
    $prevPlatform = $env:QT_QPA_PLATFORM
    $prevFfiDir = $env:EASYTIER_FFI_DLL_DIR
    try {
        $env:PATH = "$BuildDir;$QtRootResolved\bin;$prevPath"
        $env:QT_PLUGIN_PATH = "$QtRootResolved\plugins"
        $env:QT_QPA_PLATFORM = "offscreen"
        if (-not [string]::IsNullOrWhiteSpace($FfiDir)) {
            $env:EASYTIER_FFI_DLL_DIR = $BuildDir
        }
        Write-Host "[test] Running $TestsExe"
        & $TestsExe
        if ($LASTEXITCODE -ne 0) {
            throw "Unit tests failed with exit code $LASTEXITCODE"
        }
        Write-Host "[test] Unit tests passed"
    }
    finally {
        $env:PATH = $prevPath
        $env:QT_PLUGIN_PATH = $prevPluginPath
        $env:QT_QPA_PLATFORM = $prevPlatform
        $env:EASYTIER_FFI_DLL_DIR = $prevFfiDir
    }
}
