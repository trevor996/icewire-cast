# Native Android ICEWIRE Cast frontend

The `codex/native-android-frontend` branch ports the existing ICEWIRE Cast Qt Widgets/OBS frontend to ARM64 Android. It extends the cross-compiled engine in [ANDROID_ENGINE.md](ANDROID_ENGINE.md). The branch keeps the desktop fork’s IWC sign-in, cloud event selection, and studio widgets. The Android WebView is scoped to the existing ICEWIRE account security page. The studio itself is Qt Widgets using libobs and Android EGL surfaces.

The native Qt studio successfully cross-compiled and linked as `frontend/libiwc-cast_arm64-v8a.so`. The linked file is AArch64, uses 16 KB ELF load alignment, and depends on the fork’s real libobs and Qt Widgets. Java security and session classes compiled against Android 36. The private packaging check passed with an Android debug signature, a separate application ID, and a 16 KB aligned APK. No physical Android device was connected for runtime tests. This development APK stays private because the live output modules remain incomplete.

## Windows cross-build

1. Use the Android SDK and dependencies from [ANDROID_ENGINE.md](ANDROID_ENGINE.md). The frontend needs the SDK Platform 36, Build Tools 36, NDK `27.1.12297006`, and JDK 17 for the Qt Gradle wrapper. It uses Qt 6.9.3 `android_arm64_v8a` and its matching Windows `msvc2022_64` host kit.
2. Install `nlohmann_json 3.11.3` into the same Android dependency prefix. This header-only package supplies the existing OBS plugin manager and output settings. Cross-compile `qrcodegencpp 1.8.0` with `-fPIC`, and place `libqrcodegencpp.a` and `qrcodegen.hpp` in the prefix. Unpack curl and its pinned OpenSSL runtime. Install `lief==0.17.1` in the Python environment selected by CMake. On Windows, use `py -m pip install lief==0.17.1`.
3. Configure with the Android NDK toolchain. With paths adjusted for the local checkout, the frontend was configured with the following commands.

```powershell
$sdk = Join-Path $env:LOCALAPPDATA 'Android/Sdk'
$ndk = Join-Path $sdk 'ndk/27.1.12297006'
$qtAndroid = 'C:/tmp/iwc-qt-kits/6.9.3/android_arm64_v8a'
$qtHost = 'C:/tmp/iwc-qt-kits/6.9.3/msvc2022_64'
$deps = 'C:/tmp/iwc-android-deps'
$ffmpeg = 'C:/tmp/iwc-android-package-verified/ffmpeg/prefab/modules/ffmpeg/libs/android.arm64-v8a'
$curl = 'C:/tmp/iwc-curl-android/prefab/modules/curl'
$openssl = 'C:/tmp/iwc-openssl-android/prefab/modules'
$curlLib = "$curl/libs/android.arm64-v8a/libcurl.so"
$sslLib = "$openssl/ssl/libs/android.arm64-v8a/libssl.so"
$cryptoLib = "$openssl/crypto/libs/android.arm64-v8a/libcrypto.so"
$env:ANDROID_SDK_ROOT = $sdk
$env:ANDROID_NDK_ROOT = $ndk
$env:JAVA_HOME = 'C:/Program Files/Microsoft/jdk-17.0.20.8-hotspot'
$ffmpegInputs = foreach ($component in @('avcodec', 'avformat', 'avutil', 'swresample', 'swscale')) {
  "-DFFmpeg_${component}_LIBRARY=$ffmpeg/libffmpeg.so"
  "-DFFmpeg_${component}_INCLUDE_DIR=$ffmpeg/include"
}
cmake -S . -B C:/tmp/iwc-android-frontend-build -G Ninja `
  "-DCMAKE_MAKE_PROGRAM=$sdk/cmake/3.22.1/bin/ninja.exe" `
  "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake" `
  '-DANDROID_ABI=arm64-v8a' '-DANDROID_PLATFORM=android-29' '-DANDROID_STL=c++_shared' `
  '-DOBS_VERSION_OVERRIDE=1.2.0-android-dev' '-DCMAKE_BUILD_TYPE=RelWithDebInfo' `
  '-DENABLE_UI=ON' '-DENABLE_SCRIPTING=OFF' '-DENABLE_BROWSER=OFF' `
  "-DCMAKE_PREFIX_PATH=$qtAndroid;$deps" "-DQt6_DIR=$qtAndroid/lib/cmake/Qt6" "-DQT_HOST_PATH=$qtHost" `
  "-DANDROID_SDK_ROOT=$sdk" "-DANDROID_NDK_ROOT=$ndk" `
  "-DCURL_LIBRARY=$curlLib" "-DCURL_INCLUDE_DIR=$curl/include" '-DCURL_NO_CURL_CMAKE=ON' `
  "-Dqrcodegencpp_LIBRARY=$deps/lib/libqrcodegencpp.a" "-Dqrcodegencpp_IMPLIB=$deps/lib/libqrcodegencpp.a" `
  "-DIWC_ANDROID_PACKAGE_LIBRARIES=$ffmpeg/libffmpeg.so;$curlLib;$sslLib;$cryptoLib" @ffmpegInputs
cmake --build C:/tmp/iwc-android-frontend-build --target obs-studio --parallel 10
```

On Windows, use a short Qt deployment directory to keep Gradle’s generated class paths within its path limit. With the paths above, the developer packaging check used the following commands.

```powershell
$build = 'C:/tmp/iwc-android-frontend-build'
$apkDir = 'C:/tmp/iwca'
New-Item -Force -ItemType Directory "$apkDir/libs/arm64-v8a" | Out-Null
Copy-Item -LiteralPath "$build/frontend/libiwc-cast_arm64-v8a.so" -Destination "$apkDir/libs/arm64-v8a"
& "$qtHost/bin/androiddeployqt.exe" --input "$build/frontend/android-obs-studio-deployment-settings.json" `
  --output $apkDir --android-platform android-36 --jdk $env:JAVA_HOME --gradle
& "$sdk/build-tools/36.0.0/zipalign.exe" -c -P 16 4 "$apkDir/build/outputs/apk/debug/iwca-debug.apk"
```

The package configuration uses `com.turnkeydsn.icewirecast.nativebeta`. Android backs the remembered session with its Keystore. The existing ICEWIRE/Supabase CAPTCHA and broadcaster authorization checks still apply. Android packages the OBS `rtmp-services` module and its preset data so the studio can initialize its service when opening an event. Sending a stream also requires an RTMP output module.

The Android build stages OpenSSL 3 as `libssl_3.so` and `libcrypto_3.so` for Qt. The packaging step updates the bundled curl and FFmpeg dependencies and their symbol-version references to match. CMake keeps the original input libraries for linking and uses the staged copies for deployment. See [Qt 6.9 OpenSSL packaging](https://doc.qt.io/archives/qt-6.9/android-openssl-support.html).

## Tablet preview validation

The native engine diagnostic 0.2 passed on a Samsung SM-X930 running Android 16 with a Mali-G925-Immortalis MC12 GPU. It read the green and red Program scenes as `#00FF00FF` and `#FF0000FF` and registered the camera, microphone, and screen source modules. To test the studio, sign in, select an existing test event, add the built-in Camera2 source, and verify that Cut brings Preview into Program. The Android preview does not provision broadcast delivery, report Windows installation telemetry, or enable streaming, recording, or replay.

Studio 0.1.2 gives Preview and Program independent Android SurfaceViews. Test both monitors again after closing the source picker and after returning to the app from the Android home screen. Wireless IWC Camera sources require an Android playback source. The tablet preview supports testing with its built-in Camera2 source.

## Optional H.264 MediaCodec module

To build the Android H.264 OBS encoder, add `-DENABLE_ANDROID_MEDIACODEC=ON` and use the `ffmpeg_android_aarch64_ssl` build of FFmpeg 7.1.5-r2 for all FFmpeg headers and link libraries. Bundle its shared `libffmpeg.so` with the compatible Android OpenSSL libraries already used for curl. The Mini FFmpeg package carries H.264 decoding and AAC encoding but has no H.264 encoder. The MediaCodec module checks for the H.264 encoder and its header and crop filters before it registers.

```powershell
cmake --build C:/tmp/iwc-android-frontend-build --target android-mediacodec
```

The NDK cross-build links the real OBS video encoder wrapper and uses the Android NDK MediaCodec implementation via FFmpeg. It tries NV12 and I420 for SDR input and requires H.264 stream headers from the codec. The profile and video pipeline remain untested on Samsung hardware. The verified package above was built before this optional module.

## Remaining work for the full tablet program

- Connect the Android H.264 and AAC encoders to the managed studio profiles, wire RTMP/RTMPS and direct MP4 outputs, then test the ICEWIRE and YouTube destinations. Android-specific OBS AAC registration uses the existing FFmpeg build. The H.264 module requires an explicit opt-in and a different FFmpeg build.
- Configure in-process replay muxing. The desktop FFmpeg helper is a separate program and the reference Android port cannot launch it from the APK using the desktop path.
- Implement Android-rendered browser and peer-camera inputs, the native scorebug text dependency and production media codecs. Test record/mux behavior, output reconnect, lifecycle permissions and sustained recording/streaming on the target Samsung hardware.
- Validate sign-in, session restoration, permissions and native event/workspace behavior with a real account on the target hardware. Verify 16 KB ELF alignment for all packaged dependencies before signing a public build.

## Dependency references

- [Qt for Android](https://doc.qt.io/qt-6/android.html)
- [Cloudflare Turnstile integration for native apps](https://developers.cloudflare.com/turnstile/get-started/mobile-implementation/)
- [Android Keystore encryption configuration](https://developer.android.com/reference/android/security/keystore/KeyGenParameterSpec)
- [cunminF Android platform reference at 307d9d2](https://github.com/cunminF/OBS_for_Android/tree/307d9d2f5f49c1b91c2ebf3e6bf99b949ba3f917)
- [nlohmann JSON v3.11.3](https://github.com/nlohmann/json/tree/v3.11.3), archive SHA-256 `0D8EF5AF7F9794E3263480193C491549B2BA6CC74BB018906202ADA498A79406`
- [QR-Code-generator v1.8.0](https://github.com/nayuki/QR-Code-generator/tree/720f62bddb7226106071d4728c292cb1df519ceb)
- [curl 8.18.0 for Android](https://github.com/wellenvogel/curl-android-aar), AAR SHA-256 `2276DC85EA9E8BBD967A974CDF7E6CDB91202852FF33780D19AF3F604A128F2A`
- [OpenSSL 3.5.5 for Android](https://github.com/wellenvogel/openssl-android-aar), AAR SHA-256 `4D95CB3669200C706334F71F20B5A561D09C34659E3D20661AECD8006D22D0B3`
