# ICEWIRE CAST 1.2.1 corresponding source

This archive contains ICEWIRE CAST 1.2.1 source, ICEWIRE modifications to OBS
Studio, build configuration, packaging scripts, and vendored component source.

ICEWIRE CAST is based on OBS Studio 32.1.2 and is distributed under the GNU
General Public License, version 2 or (at your option) any later version. See
`COPYING` and `UPSTREAM.md`.

## Rebuilding on Windows

1. Install Visual Studio 2022 with Desktop development with C++, CMake 3.28 or
   newer, Git, and Inno Setup 6.
2. From an x64 Native Tools command prompt, configure using
   `cmake --preset windows-x64 -B build_iwc_x64 -DIWC_APP_VERSION=1.2.1 -DOBS_VERSION_OVERRIDE=1.2.1`.
3. Run `cmake --build build_iwc_x64 --config RelWithDebInfo`.
4. Run `ISCC.exe /DIwcVersion=1.2.1 installer\IWCCast.iss` with Inno Setup 6.
   The installer reads `build_iwc_x64/rundir/RelWithDebInfo`.

OBS build dependencies are resolved by the included CMake configuration.
Bundled native code, including the ICEWIRE-modified WebSocket server, is
included under `plugins/` and `deps/`. Generated builds and caches are excluded.

## Rebuilding on macOS

1. Install Xcode 16 or newer, CMake 3.28 or newer, Git, and Homebrew.
2. Configure with `cmake --preset macos -DIWC_APP_VERSION=1.2.1` on either an
   Apple Silicon or Intel Mac.
3. Build with `cmake --build build_macos --config RelWithDebInfo`.
4. Package with `.github/scripts/package-macos --target macos-arm64 --config
   RelWithDebInfo --package` (use `macos-x86_64` for Intel).

Public distribution requires an Apple Developer ID Application certificate and
Apple notarization. Development builds can be produced without those secrets,
but macOS will show additional Gatekeeper warnings.

For the upstream project and general build documentation, see:

- https://github.com/obsproject/obs-studio
- https://github.com/obsproject/obs-studio/wiki/Build-Instructions-For-Windows
