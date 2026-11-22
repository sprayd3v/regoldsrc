# regoldsrc

a goldsrc-compatible engine with a bunch of fixes and perf work on top.

## build

you need:

- visual studio (msvc, x86 / win32)
- cmake
- vsyasm (drop yasm.exe next to the msvc toolchain)

```
cmake -S . -B build -A Win32
cmake --build build --config Release
cmake --install build --config Release
```

install drops the binaries (hw.dll, sw.dll, GameUI.dll, ...) into game/.
game/ and build/ are not tracked here.

## whats in here

fixes:

- options menu / vgui crash
- save/load crash (also the sp death -> respawn reload crash)
- mp accessory (cape/hat) flicker
- fullscreen zoom/crop + menu click offset at 125% windows scaling
- dpi awareness + real gl drawable size handling
- bounds / overflow hardening on a few server-input paths
- bundled sdl2 bumped 2.0.0 -> 2.32.10

perf:

- mdl (studio) model renderer rewritten to vbo batching (one gldrawelements per pose, cvar gl_mdl_vbo)
- attached / follow models (hats, capes, weapons) no longer re-evaluate the player skeleton for every sibling
- r_studiomergebones uses a hash pre-filter instead of o(bones^2) strcasecmp

## android port [w.i.p]

work in progress port of regoldsrc to android (arm64). not done yet - the engine
still needs a bunch of platform work before it builds and runs end to end.

done so far:

- cross-compiled sdl2 2.28.5 for android arm64
- custom cmake toolchain for an alpine/musl aarch64 host: system clang + ndk
  sysroot + ld.lld (the official ndk clang is x86_64 and won't run on the phone)
- compat/windows.h: a win32 compatibility layer that maps the used win32 surface
  onto sdl/posix (threads, events, timing, dlopen, registry stubs, sockets, gdi
  font stubs, msvc runtime helpers, ...)
- engine compiles pretty far: fixed platform.h detection, fasttimer for arm64
  (cntvct_el0), memalloc pointer casts, utl containers for c++17 (std::swap /
  max), pragma pack headers, case sensitive includes, __function__ string
  concat (-fms-extensions), disabled the software renderer so only hw/gl builds,
  wrote a clinuxfont (the linux font files shipped empty), added an sdl_audio
  backend for sound, and a lot of smaller platform fixes
- regs: a small plain-java (no gradle) android app with a material-you style ui.
  it lets the user pick the valve folder via saf, converts it to a real path,
  asks for all-files access, and loads a native jni bridge that will host the
  engine

still missing:

- link the full engine .so into the app
- finish the platform layer: net_ws sockets/errno, filesystem, host_cmd, dinput,
  download, pe loader, steam stubs
- real ui text via freetype/sdl_ttf (the linux font backend in the repo was
  empty, clinuxfont is just a placeholder for now)
- real touch input mapping

layout:

- sdl2 source is cross-compiled from ../sdl2-src
- the android app lives in ../regs (plain java, aapt2 + d8, no gradle)
- build the engine with:
  cmake -S . -B build-android -G Ninja -DCMAKE_TOOLCHAIN_FILE=../android-toolchain.cmake

everything here is experimental and wip. expect breakage.
