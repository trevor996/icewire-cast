[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$DependencyPrefix,
    [Parameter(Mandatory)][string]$FfmpegAar,
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$OutputApk,
    [string]$SdkRoot = "$env:LOCALAPPDATA/Android/Sdk",
    [string]$JavaHome = $env:JAVA_HOME,
    [string]$NdkVersion = '27.1.12297006'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$source = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$dependencies = (Resolve-Path -LiteralPath $DependencyPrefix).Path
$ffmpegAarPath = (Resolve-Path -LiteralPath $FfmpegAar).Path
$expectedFfmpegHash = 'E4E525A662E3BE0CCA43060EF212DF601245DEFB77B426D7BD84772322A1A287'
if ((Get-FileHash -LiteralPath $ffmpegAarPath -Algorithm SHA256).Hash -ne $expectedFfmpegHash) {
    throw 'The supplied AAR does not match the pinned ARM64 FFmpeg mini 7.1.5-r2 artifact.'
}

$env:JAVA_HOME = (Resolve-Path -LiteralPath $JavaHome).Path
$javaBin = Join-Path $env:JAVA_HOME 'bin'
$env:Path = "$javaBin;$env:Path"
$ndk = Join-Path $SdkRoot "ndk/$NdkVersion"
$ninja = Join-Path $SdkRoot 'cmake/3.22.1/bin/ninja.exe'
$androidJar = Join-Path $SdkRoot 'platforms/android-36/android.jar'
$tools = Join-Path $SdkRoot 'build-tools/36.0.0'
$build = [System.IO.Path]::GetFullPath($BuildDirectory)
$output = [System.IO.Path]::GetFullPath($OutputApk)
$nativeBuild = Join-Path $build 'native'
$package = Join-Path $build 'package'
$classes = Join-Path $package 'classes'
$dex = Join-Path $package 'dex'

foreach ($directory in @($nativeBuild, $package, $classes, $dex, (Split-Path $output -Parent))) {
    New-Item -ItemType Directory -Path $directory -Force | Out-Null
}
$ffmpegRoot = Join-Path $build 'ffmpeg'
if (!(Test-Path -LiteralPath $ffmpegRoot)) {
    [System.IO.Compression.ZipFile]::ExtractToDirectory($ffmpegAarPath, $ffmpegRoot)
}
$ffmpeg = Join-Path $ffmpegRoot 'prefab/modules/ffmpeg/libs/android.arm64-v8a'
$ffmpegLibrary = Join-Path $ffmpeg 'libffmpeg.so'
$ffmpegInclude = Join-Path $ffmpeg 'include'
$ffmpegInputs = @()
foreach ($component in @('avcodec','avformat','avutil','swresample','swscale')) {
    $ffmpegInputs += "-DFFmpeg_${component}_LIBRARY=$ffmpegLibrary"
    $ffmpegInputs += "-DFFmpeg_${component}_INCLUDE_DIR=$ffmpegInclude"
}
cmake -S $source -B $nativeBuild -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" `
    "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake" `
    '-DANDROID_ABI=arm64-v8a' '-DANDROID_PLATFORM=android-29' '-DANDROID_STL=c++_shared' `
    '-DOBS_VERSION_OVERRIDE=1.2.0-android-dev' '-DCMAKE_BUILD_TYPE=Release' `
    '-DENABLE_UI=OFF' '-DENABLE_SCRIPTING=OFF' "-DCMAKE_PREFIX_PATH=$dependencies" @ffmpegInputs
cmake --build $nativeBuild --target iwc-android-smoke --parallel 8

& (Join-Path $javaBin 'javac.exe') --release 8 -cp $androidJar -d $classes (Join-Path $PSScriptRoot 'EngineActivity.java')
$activity = Join-Path $classes 'com/turnkeydsn/icewirecast/diagnostics/EngineActivity.class'
& (Join-Path $tools 'd8.bat') --min-api 29 --lib $androidJar --output $dex $activity

$unsigned = Join-Path $package 'unsigned.apk'
$aligned = Join-Path $package 'aligned.apk'
& (Join-Path $tools 'aapt2.exe') link -o $unsigned -I $androidJar --manifest (Join-Path $PSScriptRoot 'AndroidManifest.xml')

$payload = @{
    'classes.dex' = (Join-Path $dex 'classes.dex')
    'lib/arm64-v8a/libffmpeg.so' = $ffmpegLibrary
    'lib/arm64-v8a/liblibobs.so' = (Join-Path $nativeBuild 'libobs/liblibobs.so')
    'lib/arm64-v8a/libobs-opengl.so' = (Join-Path $nativeBuild 'libobs-opengl/libobs-opengl.so')
    'lib/arm64-v8a/libandroid-camera.so' = (Join-Path $nativeBuild 'plugins/android-camera/android-camera.so')
    'lib/arm64-v8a/libandroid-audio.so' = (Join-Path $nativeBuild 'plugins/android-audio/android-audio.so')
    'lib/arm64-v8a/libandroid-screen.so' = (Join-Path $nativeBuild 'plugins/android-screen/android-screen.so')
    'lib/arm64-v8a/libiwc-android-smoke.so' = (Join-Path $nativeBuild 'build-aux/android-engine-smoke/libiwc-android-smoke.so')
}
$assets = Join-Path $nativeBuild 'rundir/Release/share/obs/libobs'
foreach ($file in (Get-ChildItem -LiteralPath $assets -File -Recurse)) {
    $relative = [System.IO.Path]::GetRelativePath($assets, $file.FullName).Replace('\', '/')
    $payload["assets/libobs/$relative"] = $file.FullName
}
$archive = [System.IO.Compression.ZipFile]::Open($unsigned, [System.IO.Compression.ZipArchiveMode]::Update)
try {
    foreach ($entry in $payload.GetEnumerator()) {
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, $entry.Value, $entry.Key, [System.IO.Compression.CompressionLevel]::NoCompression
        ) | Out-Null
    }
} finally {
    $archive.Dispose()
}

& (Join-Path $tools 'zipalign.exe') -f -P 16 4 $unsigned $aligned
$key = Join-Path $package 'engine-smoke-debug.p12'
if (!(Test-Path -LiteralPath $key)) {
    & (Join-Path $javaBin 'keytool.exe') -genkeypair -keystore $key -storetype PKCS12 -alias iwc-engine-smoke `
        -storepass android -keypass android -keyalg RSA -keysize 2048 -validity 10000 `
        -dname 'CN=ICEWIRE Cast Engine Diagnostics (local debug)'
}
& (Join-Path $tools 'apksigner.bat') sign --ks $key --ks-key-alias iwc-engine-smoke `
    --ks-pass pass:android --key-pass pass:android --v4-signing-enabled false --out $output $aligned
& (Join-Path $tools 'apksigner.bat') verify --print-certs $output
& (Join-Path $tools 'zipalign.exe') -c -P 16 4 $output
Get-FileHash -LiteralPath $output -Algorithm SHA256
