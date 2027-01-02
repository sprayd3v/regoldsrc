#!/usr/bin/env pwsh
# Build the native Android libraries and stage them for APK packaging.
param(
    [string] $Ndk = "C:\Users\uuup\Tools\android-sdk\ndk\27.2.12479018",
    [string] $BuildDir = (Join-Path $PSScriptRoot "..\build-android"),
    [ValidateSet('Release', 'Debug')]
    [string] $Config = 'Release'
)

# CMake/Ninja print deprecation warnings on stderr; those are not failures.
# Native exit codes are checked explicitly below.
$ErrorActionPreference = 'Continue'
$repo = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$build = if ([System.IO.Path]::IsPathRooted($BuildDir)) {
    [System.IO.Path]::GetFullPath($BuildDir)
} else {
    [System.IO.Path]::GetFullPath((Join-Path $repo $BuildDir))
}
$libStage = Join-Path $PSScriptRoot "app\libs\arm64-v8a"

if (-not (Test-Path (Join-Path $Ndk "ndk-build.cmd"))) {
    throw "Android NDK not found at '$Ndk'. Install ndk;27.2.12479018 or pass -Ndk."
}

New-Item -ItemType Directory -Force -Path $libStage | Out-Null

Write-Host "==> Building bundled HLSDK client and Half-Life game module"
& (Join-Path $PSScriptRoot "build_hlsdk.ps1") -Ndk $Ndk -LibStage $libStage -Config $Config
if ($LASTEXITCODE -ne 0) { throw "HLSDK module build failed." }

Write-Host "==> Building Counter-Strike 1.6 client and server modules"
& (Join-Path $PSScriptRoot "build_cs16.ps1") -Ndk $Ndk -LibStage $libStage -Config $Config
if ($LASTEXITCODE -ne 0) { throw "Counter-Strike module build failed." }

Write-Host "==> Configuring Android arm64 build ($Config)"
$toolchain = Join-Path $repo "android-toolchain.cmake"
$ninja = (Get-Command ninja.exe -ErrorAction SilentlyContinue).Source
$ninjaArg = if ($ninja) { "-DCMAKE_MAKE_PROGRAM=$($ninja.Replace('\', '/'))" } else { $null }
$cmakeArgs = @(
    '-S', $repo,
    '-B', $build,
    '-G', 'Ninja',
    "-DCMAKE_TOOLCHAIN_FILE=$($toolchain.Replace('\', '/'))",
    "-DCMAKE_ANDROID_NDK=$($Ndk.Replace('\', '/'))",
    "-DCMAKE_BUILD_TYPE=$Config"
)
if ($ninjaArg) { $cmakeArgs += $ninjaArg }
& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

Write-Host "==> Building native libraries"
& cmake --build $build --parallel
if ($LASTEXITCODE -ne 0) { throw "Native build failed." }

$wanted = @(
    'libregoldsrc.so',
    'libSDL2.so'
)

Write-Host "==> Staging libraries into $libStage"
foreach ($name in $wanted) {
    $stale = Join-Path $libStage $name
    if (Test-Path -LiteralPath $stale) { Remove-Item -LiteralPath $stale -Force }
    $found = Get-ChildItem -Path $build -Filter $name -File -Recurse | Select-Object -First 1
    if (-not $found) {
        throw "Expected native library '$name' was not produced."
    }
    Copy-Item -Path $found.FullName -Destination (Join-Path $libStage $name) -Force
    Write-Host ("    {0}  ({1:N0} KB)" -f $name, ($found.Length / 1KB))
}

Write-Host "==> Done. Run .\build_apk.ps1 to package the APK."
