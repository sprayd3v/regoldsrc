[CmdletBinding()]
param(
    [string]$SdkPath = $(
        if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT }
        elseif ($env:ANDROID_HOME) { $env:ANDROID_HOME }
        else { 'C:\Users\uuup\Tools\android-sdk' }
    ),
    [string]$JdkPath = $(
        if ($env:JAVA_HOME) { $env:JAVA_HOME }
        else { 'C:\Program Files\Eclipse Adoptium\jdk-25.0.4.101-hotspot' }
    ),
    [string]$Abi = 'arm64-v8a'
)

# Plain-Java (no Gradle) APK build for REGoldSrc.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Fail([string]$Message) {
    Write-Host ""
    Write-Host "BUILD FAILED: $Message" -ForegroundColor Red
    exit 1
}

function Invoke-Tool {
    param(
        [Parameter(Mandatory = $true)][string]$Executable,
        [Parameter(Mandatory = $true)][string[]]$ToolArgs,
        [Parameter(Mandatory = $true)][string]$Description
    )
    Write-Host ""
    Write-Host "==> $Description"
    # Native stderr (javac notes, keytool chatter) must not become terminating
    # NativeCommandError records; failures are detected via $LASTEXITCODE.
    $ErrorActionPreference = 'Continue'
    & $Executable @ToolArgs 2>&1
    $code = $LASTEXITCODE
    if ($null -eq $code) { $code = 0 }
    if ($code -ne 0) {
        Fail "$Description failed with exit code $code (tool: $Executable)"
    }
}

# ---------------------------------------------------------------------------
# Validate environment BEFORE doing any work.
# ---------------------------------------------------------------------------
$root = $PSScriptRoot
$appDir = Join-Path $root 'app'
$manifest = Join-Path $appDir 'src\main\AndroidManifest.xml'
$resDir = Join-Path $appDir 'src\main\res'
$javaDir = Join-Path $appDir 'src\main\java'
$assetsDir = Join-Path $appDir 'src\main\assets'
$libRoot = Join-Path $appDir 'libs'
$soPath = Join-Path $libRoot "$Abi\libregoldsrc.so"

$buildTools = Join-Path $SdkPath 'build-tools\34.0.0'
$platform = Join-Path $SdkPath 'platforms\android-34'
$aapt2 = Join-Path $buildTools 'aapt2.exe'
$androidJar = Join-Path $platform 'android.jar'
$d8 = Join-Path $buildTools 'd8.bat'
$zipalign = Join-Path $buildTools 'zipalign.exe'
$apksigner = Join-Path $buildTools 'apksigner.bat'

$jdkBin = Join-Path $JdkPath 'bin'
$javac = Join-Path $jdkBin 'javac.exe'
$keytool = Join-Path $jdkBin 'keytool.exe'
$jarTool = Join-Path $jdkBin 'jar.exe'

if (-not (Test-Path -LiteralPath $SdkPath -PathType Container)) {
    Fail "Android SDK not found at '$SdkPath'. Pass -SdkPath or set ANDROID_SDK_ROOT / ANDROID_HOME."
}
if (-not (Test-Path -LiteralPath $JdkPath -PathType Container)) {
    Fail "JDK not found at '$JdkPath'. Pass -JdkPath or set JAVA_HOME."
}
foreach ($required in @($aapt2, $androidJar, $d8, $zipalign, $apksigner, $javac, $keytool, $jarTool)) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        Fail "Required build tool is missing: '$required'. Check the SDK/JDK paths and that build-tools 34.0.0 plus platforms/android-34 are installed."
    }
}
if (-not (Test-Path -LiteralPath $manifest -PathType Leaf)) {
    Fail "AndroidManifest.xml is missing: '$manifest'."
}
if (-not (Test-Path -LiteralPath $resDir -PathType Container)) {
    Fail "Resource directory is missing: '$resDir'."
}
if (-not (Test-Path -LiteralPath $javaDir -PathType Container)) {
    Fail "Java source directory is missing: '$javaDir'."
}
if (-not (Test-Path -LiteralPath $assetsDir -PathType Container)) {
    Fail "Assets directory is missing: '$assetsDir'."
}
foreach ($fontName in @('DejaVuSans.ttf', 'DejaVuSans-Bold.ttf')) {
    if (-not (Test-Path -LiteralPath (Join-Path $assetsDir $fontName) -PathType Leaf)) {
        Fail "Bundled font is missing: $(Join-Path $assetsDir $fontName)."
    }
}
if (-not (Test-Path -LiteralPath $soPath -PathType Leaf)) {
    Fail "Native library is missing: '$soPath'. Build libregoldsrc.so for $Abi and copy it there before running this script."
}

# d8.bat / apksigner.bat need java.exe on PATH.
$env:PATH = "$jdkBin;$env:PATH"

$work = Join-Path $root 'build'
$compiledDir = Join-Path $work 'res'
$genDir = Join-Path $work 'gen'
$classesDir = Join-Path $work 'classes'
$dexDir = Join-Path $work 'dex'
$nativeStage = Join-Path $work 'native-libs'
foreach ($dir in @($work, $compiledDir, $genDir, $classesDir, $dexDir, $nativeStage)) {
    if (Test-Path -LiteralPath $dir) {
        Remove-Item -LiteralPath $dir -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
}

$flat = Join-Path $compiledDir 'res.flata'
$unsignedApk = Join-Path $work 'regoldsrc-unsigned.apk'
$alignedApk = Join-Path $work 'regoldsrc-aligned.apk'
$finalApk = Join-Path $root 'regoldsrc.apk'
$keystore = Join-Path $root 'debug.keystore'

# ---------------------------------------------------------------------------
# 1. Resources
# ---------------------------------------------------------------------------
Invoke-Tool -Executable $aapt2 -Description 'aapt2 compile resources' -ToolArgs @(
    'compile', '--dir', $resDir, '-o', $flat
)

Invoke-Tool -Executable $aapt2 -Description 'aapt2 link (generates R.java)' -ToolArgs @(
    'link',
    '--manifest', $manifest,
    '-I', $androidJar,
    '-R', $flat,
    '--java', $genDir,
    '--auto-add-overlay',
    '--min-sdk-version', '24',
    '--target-sdk-version', '34',
    '--version-code', '49',
    '--version-name', '6.16',
    '-o', $unsignedApk
)

# ---------------------------------------------------------------------------
# 2. Java -> .class -> classes.dex
# ---------------------------------------------------------------------------
$javaFiles = @(Get-ChildItem -LiteralPath $javaDir -Recurse -Filter '*.java' -File | ForEach-Object { $_.FullName })
$generatedFiles = @(Get-ChildItem -LiteralPath $genDir -Recurse -Filter '*.java' -File | ForEach-Object { $_.FullName })
if ($javaFiles.Count -eq 0) {
    Fail "No Java sources found under '$javaDir'."
}
if ($generatedFiles.Count -eq 0) {
    Fail "aapt2 did not generate R.java under '$genDir'."
}
$allJava = @($javaFiles) + @($generatedFiles)

$javacArgs = @(
    '--release', '11',
    '-encoding', 'UTF-8',
    '-proc:none',
    '-parameters',
    '-Xlint:-deprecation',
    '-classpath', $androidJar,
    '-d', $classesDir
) + $allJava
Invoke-Tool -Executable $javac -Description 'javac compile app + SDL Java sources' -ToolArgs $javacArgs

$classFiles = @(Get-ChildItem -LiteralPath $classesDir -Recurse -Filter '*.class' -File | ForEach-Object { $_.FullName })
if ($classFiles.Count -eq 0) {
    Fail "javac produced no .class files in '$classesDir'."
}

$d8Args = @(
    '--lib', $androidJar,
    '--min-api', '24',
    '--output', $dexDir
) + $classFiles
Invoke-Tool -Executable $d8 -Description 'd8 dexing' -ToolArgs $d8Args

# ---------------------------------------------------------------------------
# 3. Put classes.dex and every bundled .so into the APK
# ---------------------------------------------------------------------------
$dexFiles = @(Get-ChildItem -LiteralPath $dexDir -Filter 'classes*.dex' -File | Sort-Object Name)
if ($dexFiles.Count -eq 0) {
    Fail "d8 produced no classes*.dex in '$dexDir'."
}
$jarArgs = @('uf', $unsignedApk)
foreach ($dexFile in $dexFiles) {
    $jarArgs += @('-C', $dexDir, $dexFile.Name)
}
$soFiles = @(Get-ChildItem -LiteralPath $libRoot -Recurse -Filter '*.so' -File)
if ($soFiles.Count -eq 0) {
    Fail "No .so files found under '$libRoot'."
}
foreach ($soFile in $soFiles) {
    # APK convention: lib/<abi>/<name>.so, so stage under a 'lib' folder.
    $relative = $soFile.FullName.Substring($libRoot.Length).TrimStart('\', '/').Replace('\', '/')
    $staged = Join-Path $nativeStage ('lib\' + $relative.Replace('/', '\'))
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $staged) | Out-Null
    Copy-Item -LiteralPath $soFile.FullName -Destination $staged -Force
    $jarArgs += @('-C', $nativeStage, ('lib/' + $relative))
}
# AssetManager only sees files below assets/, so stage them under that prefix.
$assetsStage = Join-Path $work 'assets-stage'
if (Test-Path -LiteralPath $assetsStage) {
    Remove-Item -LiteralPath $assetsStage -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $assetsStage | Out-Null
$assetFiles = @(Get-ChildItem -LiteralPath $assetsDir -Recurse -File)
foreach ($assetFile in $assetFiles) {
    $relative = $assetFile.FullName.Substring($assetsDir.Length).TrimStart('\', '/').Replace('\', '/')
    $staged = Join-Path $assetsStage ('assets\' + $relative.Replace('/', '\'))
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $staged) | Out-Null
    Copy-Item -LiteralPath $assetFile.FullName -Destination $staged -Force
    $jarArgs += @('-C', $assetsStage, ('assets/' + $relative))
}
Invoke-Tool -Executable $jarTool -Description 'jar add classes.dex, native libraries and assets' -ToolArgs $jarArgs

# ---------------------------------------------------------------------------
# 4. Align and sign with a generated debug keystore
# ---------------------------------------------------------------------------
if (-not (Test-Path -LiteralPath $keystore -PathType Leaf)) {
    Invoke-Tool -Executable $keytool -Description 'keytool generate debug.keystore' -ToolArgs @(
        '-genkeypair',
        '-v',
        '-storetype', 'PKCS12',
        '-keystore', $keystore,
        '-storepass', 'android',
        '-keypass', 'android',
        '-alias', 'androiddebugkey',
        '-keyalg', 'RSA',
        '-keysize', '2048',
        '-validity', '10000',
        '-dname', 'CN=Android Debug,O=Android,C=US'
    )
}

Invoke-Tool -Executable $zipalign -Description 'zipalign APK (4-byte, .so page-aligned)' -ToolArgs @(
    '-f', '-p', '4', $unsignedApk, $alignedApk
)

if (Test-Path -LiteralPath $finalApk -PathType Leaf) {
    Remove-Item -LiteralPath $finalApk -Force
}
Invoke-Tool -Executable $apksigner -Description 'apksigner sign APK' -ToolArgs @(
    'sign',
    '--ks', $keystore,
    '--ks-key-alias', 'androiddebugkey',
    '--ks-pass', 'pass:android',
    '--key-pass', 'pass:android',
    '--out', $finalApk,
    $alignedApk
)

Invoke-Tool -Executable $apksigner -Description 'apksigner verify APK' -ToolArgs @(
    'verify', $finalApk
)

$size = (Get-Item -LiteralPath $finalApk).Length
Write-Host ""
Write-Host "BUILD OK: $finalApk ($size bytes)"
