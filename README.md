# regoldsrc

A GoldSrc-compatible engine with a bunch of fixes and performance work on top,
plus an in-progress Android arm64 port that builds a signed, zipaligned APK.

## Build (Windows / MSVC)

You need:

- Visual Studio (MSVC, x86 / Win32)
- CMake
- vsyasm (drop `yasm.exe` next to the MSVC toolchain)

```
cmake -S . -B build -A Win32
cmake --build build --config Release
cmake --install build --config Release
```

Install drops the binaries (`hw.dll`, `sw.dll`, `GameUI.dll`, ...) into `game/`.
`game/` and build directories are not tracked.

## What's in here

Fixes:

- options menu / VGUI crash
- save/load crash (also the single-player death -> respawn reload crash)
- MP accessory (cape/hat) flicker
- fullscreen zoom/crop + menu click offset at 125% Windows scaling
- DPI awareness and real GL drawable size handling
- bounds / overflow hardening on several server-input paths
- bundled SDL2 bumped 2.0.0 -> 2.32.10
- 64-bit `string_t`, pointer-sized engine function tables and 64-bit-safe
  sprite/model allocation for arm64

Performance:

- studio model renderer rewritten to VBO batching (one `glDrawElements` per pose,
  cvar `gl_mdl_vbo`)
- attached / follow models (hats, capes, weapons) no longer re-evaluate the
  player skeleton for every sibling
- `r_studiomergebones` uses a hash pre-filter instead of O(bones^2) `strcasecmp`

## Android port (arm64-v8a)

The Android port now builds end to end and packages a signed APK. It is still
being debugged at runtime: startup, GameUI, model precache and map loading are
reached, but map spawn can still fail with `NUM_FOR_EDICT: bad pointer` or a
`CreateNamedEntity` / `Sys_GetProcAddress` fault (see **Known issues**).

### What works / is implemented

- One `libregoldsrc.so` containing the engine, VGUI, GameUI and SDL glue.
  `libclient.so` and `libhl.so` (FWGS HLSDK) are built from bundled sources and
  shipped inside the APK, because external storage is mounted `noexec`.
- SDL2 2.28.5, FreeType and DejaVu fonts are vendored and cross-compiled for
  arm64. SDL2 Java support classes are vendored under `android/app/src/main/java`.
- GLES1 fixed-function renderer (no GLES2 context, FBOs disabled on Android).
- SDL audio backend and native touch input: left half = move, right half = look,
  menu touches are translated to synthetic SDL mouse events. There is
  deliberately **no** on-screen button overlay.
- Launcher (`RegsActivity`) is separate from the SDL/native host
  (`EngineActivity`). It has SAF folder picking, all-files access, and a
  **STARTUP COMMANDS** card (one command per line, saved across launches;
  default is `map crossfire`).
- Console is open directly at startup; the old five-tap gesture is gone.
- Native crash handler plus launcher log viewer/export. Native logs go to the
  app-internal `files/regoldsrc.log` and are exported to
  `Downloads/regoldsrc_crash.log`, so no adb connection is required.
- Steam is fully stubbed out on Android (`SteamGameServer()` returns `nullptr`,
  all call sites are null-guarded, local connections bypass certificate checks).
- `gfx.wad` / `fonts.wad` startup loading has an Android-only absolute-path
  fallback from the configured game folder when the engine search paths miss,
  with `WAD_DIRECT_*` / `STAGE 04 ASSET` probes in the crash log.

### Build

Prerequisites:

- Android SDK build-tools 34.0.0 and platform android-34
- JDK 17+ (`javac`, `keytool`, `jar`)
- CMake + Ninja, NDK 27.2.12479018
- PowerShell

From the repository root:

```powershell
.\android\build_engine.ps1
.\android\build_apk.ps1
```

`build_engine.ps1` builds HLSDK modules, configures `build-android`, links
`libregoldsrc.so` and stages all `.so` files into
`android/app/libs/arm64-v8a`. `build_apk.ps1` compiles resources, Java and
DEX, zipaligns and signs the APK. Output: `android\regoldsrc.apk`
(currently v42 / 6.9).

Install with `adb install -r android\regoldsrc.apk`, or copy the APK to the
device. Select `/storage/emulated/0/Half-Life` (the folder that contains
`valve/liblist.gam`), **not** `valve/` itself.

### Layout

```
android/
  build_engine.ps1 / build_hlsdk.ps1 / build_apk.ps1
  CMakeLists.txt, jni_bridge.cpp, steam_stubs.cpp, vgui1_stubs.cpp
  app/src/main/...              # launcher, SDL Java classes, manifest, resources
  app/libs/arm64-v8a/           # staged .so files (generated)
external/sdl2-src/              # vendored SDL2 source
external/hlsdk-portable/        # vendored client.dll / hl.dll sources
external/freetype-src/          # vendored FreeType
external/fonts/                 # DejaVu fonts
common/android_support.*        # JNI globals, log file, crash handler
```

See `android/README.md` for launcher/JNI details and tool path overrides.

### Known issues

- Some maps still crash during/after spawn. Current backtraces point at
  `Sys_GetProcAddress` <- `GetEntityInit` <- `CreateNamedEntity`, i.e. a bad
  `string_t` offset handed to entity creation, and at
  `NUM_FOR_EDICT: bad pointer` on the first frames after a large map loads.
- Runtime verification of GameUI background, audio and touch is still pending.
- `Sys_LoadModule: dlopen('/voice_speex.dll') failed` is non-fatal; voice is
  disabled with `-novoice`.

Everything in the Android section is experimental. Expect breakage and please
attach `Downloads/regoldsrc_crash.log` when reporting a failure.
