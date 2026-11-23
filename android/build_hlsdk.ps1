#!/usr/bin/env pwsh
# Build the modern FWGS HLSDK client and Half-Life game DLL for Android arm64.
# The resulting libraries are staged with the engine libs and embedded in the APK.
param(
    [string] $Ndk = "C:\Users\uuup\Tools\android-sdk\ndk\27.2.12479018",
    [string] $BuildDir = (Join-Path $PSScriptRoot "..\build-hlsdk"),
    [string] $LibStage = (Join-Path $PSScriptRoot "app\libs\arm64-v8a"),
    [ValidateSet('Release', 'Debug')]
    [string] $Config = 'Release'
)

$ErrorActionPreference = 'Continue'
$repo = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$source = Join-Path $repo "external\hlsdk-portable"
$build = if ([System.IO.Path]::IsPathRooted($BuildDir)) {
    [System.IO.Path]::GetFullPath($BuildDir)
} else {
    [System.IO.Path]::GetFullPath((Join-Path $repo $BuildDir))
}

if (-not (Test-Path -LiteralPath (Join-Path $Ndk "ndk-build.cmd"))) {
    throw "Android NDK not found at '$Ndk'."
}
if (-not (Test-Path -LiteralPath (Join-Path $source "CMakeLists.txt"))) {
    throw "HLSDK source not found at '$source'."
}

New-Item -ItemType Directory -Force -Path $LibStage | Out-Null

Write-Host "==> Configuring FWGS HLSDK ($Config, GOLDSOURCE_SUPPORT)"
$toolchain = Join-Path $repo "android-toolchain.cmake"
$ninja = (Get-Command ninja.exe -ErrorAction SilentlyContinue).Source
$ninjaArg = if ($ninja) { "-DCMAKE_MAKE_PROGRAM=$($ninja.Replace('\', '/'))" } else { $null }
$cmakeArgs = @(
    '-S', $source,
    '-B', $build,
    '-G', 'Ninja',
    "-DCMAKE_TOOLCHAIN_FILE=$($toolchain.Replace('\', '/'))",
    "-DCMAKE_ANDROID_NDK=$($Ndk.Replace('\', '/'))",
    "-DCMAKE_BUILD_TYPE=$Config",
    '-DGOLDSOURCE_SUPPORT=ON',
    '-DUSE_STATIC_FREEVGUI=ON',
    '-DANDROID_APK=ON',
    '-DBUILD_CLIENT=ON',
    '-DBUILD_SERVER=ON'
)
if ($ninjaArg) { $cmakeArgs += $ninjaArg }
& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { throw "HLSDK CMake configure failed." }

Write-Host "==> Building client.dll and Half-Life game DLL"
& cmake --build $build --parallel --target client server
if ($LASTEXITCODE -ne 0) { throw "HLSDK native build failed." }

$modules = @(
    @{ Name = 'libclient.so'; Path = Join-Path $build 'cl_dll\libclient_android_arm64.so' },
    @{ Name = 'libhl.so'; Path = Join-Path $build 'dlls\libhl_android_arm64.so' }
)

Write-Host "==> Staging HLSDK modules into $LibStage"
foreach ($module in $modules) {
    if (-not (Test-Path -LiteralPath $module.Path -PathType Leaf)) {
        throw "Expected HLSDK module was not produced: $($module.Path)"
    }
    Copy-Item -LiteralPath $module.Path -Destination (Join-Path $LibStage $module.Name) -Force
    $length = (Get-Item -LiteralPath $module.Path).Length
    Write-Host ("    {0}  ({1:N0} KB)" -f $module.Name, ($length / 1KB))
}

Write-Host "==> HLSDK modules ready."
