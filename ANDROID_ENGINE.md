# ICEWIRE Cast Android engine diagnostic

This is an Android build of the OBS engine in the ICEWIRE Cast desktop fork. The separate **ICEWIRE Cast Engine Test** app initializes libobs, its EGL renderer, its audio mixer, and two OBS scenes. It switches the Program scene, checks the rendered center pixel after each switch, and confirms that Android Camera2, AAudio and screen capture OBS modules register. It has no network, camera, microphone, or file-picker permission requests. It is a diagnostic build. The production editor, permission host, actual capture, output plugins, ICEWIRE sign-in, and collaboration are separate work.

## Provenance

- ICEWIRE Cast source base: [trevor996/icewire-cast](https://github.com/trevor996/icewire-cast/tree/d708c6729f7a257d4126d9794e44d0ad49870a74) (desktop fork based on OBS 32.1.2).
- Android platform changes: [cunminF/OBS_for_Android](https://github.com/cunminF/OBS_for_Android/tree/307d9d2f5f49c1b91c2ebf3e6bf99b949ba3f917), using its declared comparison base [OBS 57bfcf10a](https://github.com/obsproject/obs-studio/commit/57bfcf10ac731b9577e6ec42b3d7913f3e9ef168). The changes were merged file by file to preserve ICEWIRE fork edits. See upstream authors in [AUTHORS](AUTHORS) and the GNU GPL text in [COPYING](COPYING).
- Android FFmpeg used here: [yearsyan/ffmpeg-android-build v7.1.5-r2](https://github.com/yearsyan/ffmpeg-android-build/tree/a9f8a458b7cca9100bffb0210c1a00b213bfc98b). This standalone diagnostic dynamically links the Android ARM64 library and does not configure a streaming encoder or output.

## Build on Windows

Use PowerShell 7, Git, CMake 3.28 or later, and a JDK with `javac` and `keytool`. Android SDK Manager needs Platform 36, Build Tools 36.0.0, NDK 27.1.12297006, and CMake 3.22.1 for the bundled Ninja executable. Android 10 (API 29), ARM64, and OpenGL ES 3.1+ are the runtime target. The APK is debug-signed with a local key generated in the build directory. It has a separate app ID and can coexist with the current ICEWIRE Cast tablet controller.

Prepare the native dependency prefix from these pinned sources:

| Dependency | Source | Commit |
| --- | --- | --- |
| SIMDe 0.8.2 | https://github.com/simd-everywhere/simde | `71fd833d9666141edcd1d3c109a80e228303d8d7` |
| uthash 2.3.0 | https://github.com/troydhanson/uthash | `e493aa90a2833b4655927598f169c31cfcdf7861` |
| Jansson 2.14 | https://github.com/akheron/jansson | `684e18c927e89615c2d501737e90018f4930d6c5` |
| FFmpeg mini 7.1.5-r2 | [AAR](https://repo.maven.apache.org/maven2/io/github/yearsyan/ffmpeg-mini/7.1.5-r2/ffmpeg-mini-7.1.5-r2.aar) | AAR SHA-256 `E4E525A662E3BE0CCA43060EF212DF601245DEFB77B426D7BD84772322A1A287` |

Collect sources in a private build directory, with child directories named `simde`, `uthash`, and `jansson`. Check out the commits above. Then run from the extracted ICEWIRE source root. Substitute local working and JDK paths as needed.

```powershell
$work = 'C:/build/iwc-native'
$sdk = "$env:LOCALAPPDATA/Android/Sdk"
$ndk = "$sdk/ndk/27.1.12297006"
$prefix = "$work/deps"
New-Item -ItemType Directory -Force "$prefix/include" | Out-Null
Copy-Item "$work/simde/simde" "$prefix/include/simde" -Recurse
Copy-Item "$work/uthash/src/*.h" "$prefix/include"
cmake -S "$work/jansson" -B "$work/jansson-build" -G Ninja "-DCMAKE_MAKE_PROGRAM=$sdk/cmake/3.22.1/bin/ninja.exe" "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake" '-DANDROID_ABI=arm64-v8a' '-DANDROID_PLATFORM=android-29' '-DCMAKE_BUILD_TYPE=Release' "-DCMAKE_INSTALL_PREFIX=$prefix" '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_POSITION_INDEPENDENT_CODE=ON' '-DJANSSON_EXAMPLES=OFF' '-DJANSSON_WITHOUT_TESTS=ON' '-DJANSSON_BUILD_DOCS=OFF'
cmake --build "$work/jansson-build" --target install
Invoke-WebRequest 'https://repo.maven.apache.org/maven2/io/github/yearsyan/ffmpeg-mini/7.1.5-r2/ffmpeg-mini-7.1.5-r2.aar' -OutFile "$work/ffmpeg-mini.aar"
./build-aux/android-engine-smoke/Build-EngineSmoke.ps1 -DependencyPrefix $prefix -FfmpegAar "$work/ffmpeg-mini.aar" -BuildDirectory "$work/build" -OutputApk "$work/ICEWIRE-Cast-Native-Engine-Test-arm64.apk" -JavaHome 'C:/Program Files/Android/Android Studio/jbr'
```

The build creates `liblibobs.so`, `libobs-opengl.so`, and `libiwc-android-smoke.so`; packages those libraries, three Android capture modules, FFmpeg, the OBS effect data and the Java Activity; signs the APK; and checks APK alignment. The output libraries were additionally checked as AArch64 ELF with 16 KiB LOAD segments.

## Check on a Galaxy Tab

Install the test APK and launch **ICEWIRE Cast Engine Test**. Version `0.2-engine` can update the previous published diagnostic in place when signed with the same key. The expected result is `PASS: native OBS, EGL, audio mixer, two Program scenes and pixel readback. Camera, microphone and screen source modules registered.` Use **Copy result** to share the delivered frame count, source draw count, center pixel, graphics adapter and first engine error. To capture detailed logs, run `adb logcat -s IWC-NativeEngine`.

Android staging reads 8-bit BGRA-family textures through OpenGL ES `GL_RGBA` and `GL_UNSIGNED_BYTE`. It swaps red and blue in a CPU buffer to preserve OBS's BGRA output format. This avoids relying on the optional `GL_EXT_read_format_bgra` driver extension. Local checks verified the ARM64 build, manifest, signing and APK alignment. A host OpenGL ES test verified the framebuffer read and byte order. No Samsung or compatible Android emulator was connected for an app runtime test.

## Continue toward the production app

1. Verify the diagnostic on a representative Samsung model. Then merge the Android Qt application host and surface lifecycle into the actual ICEWIRE frontend. Preserve the sign-in, event selection, scorebug, comments and media integrations already in the fork.
2. Connect the compiled Camera2, AAudio and MediaProjection source modules to a native permission and lifecycle host. Add the USB host capture modules. Validate built-in, wireless, and external sources on the target device instead of assuming that desktop device modules are portable.
3. Add Android capture/stream foreground lifecycle, hardware encoding, plugin resource packaging, status/recovery and persisted scene collections. Test ICEWIRE and YouTube delivery, recording/replay and monitoring under sustained capture.
4. Audit existing OBS and Qt ports, native library versions, shipping licenses and matching sources before distributing a production package. The diagnostic excludes those production features.
