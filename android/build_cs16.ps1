#!/usr/bin/env pwsh
# Build the Counter-Strike 1.6 client (FWGS cs16-client) and server
# (ReGameDLL_CS) modules for Android arm64 and stage them into the APK libs.
param(
    [string] $Ndk = "C:\Users\erdem\android-tools\android-sdk\ndk\27.2.12479018",
    [string] $LibStage = (Join-Path $PSScriptRoot "app\libs\arm64-v8a"),
    [ValidateSet('Release', 'Debug')]
    [string] $Config = 'Release'
)

$ErrorActionPreference = 'Continue'
$repo = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$source = Join-Path $repo "external\cs16-client"
$regamedll = Join-Path $source "3rdparty\ReGameDLL_CS\regamedll"

if (-not (Test-Path -LiteralPath (Join-Path $Ndk "ndk-build.cmd"))) {
    throw "Android NDK not found at '$Ndk'."
}
if (-not (Test-Path -LiteralPath (Join-Path $source "CMakeLists.txt"))) {
    throw "cs16-client source not found at '$source'."
}
if (-not (Test-Path -LiteralPath (Join-Path $regamedll "CMakeLists.txt"))) {
    throw "ReGameDLL_CS source not found at '$regamedll'."
}

New-Item -ItemType Directory -Force -Path $LibStage | Out-Null

$toolchain = Join-Path $repo "android-toolchain.cmake"
$ndkPath = $Ndk.Replace('\', '/')
$ninja = (Get-Command ninja.exe -ErrorAction SilentlyContinue).Source
$ninjaArg = if ($ninja) { "-DCMAKE_MAKE_PROGRAM=$($ninja.Replace('\', '/'))" } else { $null }

# ReGameDLL_CS expects a generated version header (normally produced by a bash
# script that needs git). Provide a static one when missing.
$appversion = Join-Path $regamedll "version\appversion.h"
if (-not (Test-Path -LiteralPath $appversion)) {
    @'
#ifndef __APPVERSION_H__
#define __APPVERSION_H__
#define APP_VERSION "1.0.0.0"
#define APP_VERSION_C 1,0,0,0
#define APP_VERSION_STRD "1.0.0.0"
#define APP_VERSION_FLAGS 0x0L
#define APP_COMMIT_DATE "Dec 28 2026"
#define APP_COMMIT_TIME "00:00:00"
#define APP_COMMIT_SHA "regoldsrc"
#define APP_COMMIT_URL "https://github.com/sprayd3v/regoldsrc"
#endif // __APPVERSION_H__
'@ | Set-Content -LiteralPath $appversion -Encoding ASCII
}

$env:ANDROID_NDK_HOME = $ndkPath

function Build-CSModule {
    param([string]$Name, [string]$Src, [string]$BuildDir, [string[]]$ExtraArgs, [string]$OutputPath, [string]$StageName)
    $build = Join-Path $repo $BuildDir
    Write-Host "==> Configuring $Name ($Config, Android arm64)"
    $cmakeArgs = @(
        '-S', $Src, '-B', $build, '-G', 'Ninja',
        "-DCMAKE_TOOLCHAIN_FILE=$($toolchain.Replace('\', '/'))",
        "-DCMAKE_ANDROID_NDK=$ndkPath",
        "-DCMAKE_BUILD_TYPE=$Config"
    )
    if ($ninjaArg) { $cmakeArgs += $ninjaArg }
    $cmakeArgs += $ExtraArgs
    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) { throw "$Name configure failed." }

    Write-Host "==> Building $Name"
    & cmake --build $build --parallel
    if ($LASTEXITCODE -ne 0) { throw "$Name build failed." }

    $built = Join-Path $build $OutputPath
    if (-not (Test-Path -LiteralPath $built -PathType Leaf)) {
        throw "Expected $Name output was not produced: $built"
    }
    $dest = Join-Path $LibStage $StageName
    Copy-Item -LiteralPath $built -Destination $dest -Force
    Write-Host ("    {0}  ({1:N0} KB)" -f $StageName, ((Get-Item -LiteralPath $dest).Length / 1KB))
}

Build-CSModule -Name 'cs16-client' `
    -Src $source `
    -BuildDir 'build-cs16client-android' `
    -ExtraArgs @('-DBUILD_CLIENT=ON', '-DBUILD_SERVER=OFF', '-DBUILD_MAINUI=OFF', '-DBUILD_EXTRAS=OFF') `
    -OutputPath 'cl_dll\libclient_android_arm64.so' `
    -StageName 'libcsclient.so'

Build-CSModule -Name 'ReGameDLL_CS' `
    -Src $regamedll `
    -BuildDir 'build-cs16server-android' `
    -ExtraArgs @('-DXASH_COMPAT=ON', '-DX64BITS=ON') `
    -OutputPath 'libcs_android_arm64.so' `
    -StageName 'libcs.so'

Write-Host "==> Counter-Strike modules ready."
