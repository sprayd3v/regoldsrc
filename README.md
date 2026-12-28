# regoldsrc

A GoldSrc-compatible engine fork with a focus on **mobile playability** and
**rendering performance**, plus a complete Android arm64-v8a port.

- **Windows:** builds the classic `hw.dll` (OpenGL renderer) and `GameUI.dll`.
- **Android:** builds a single self-contained, signed, zipaligned APK with the
  engine, HLSDK client/server modules, SDL2 and touch controls bundled inside.

Current Android release: **6.20** (`versionCode 53`).

---

## Highlights

### Rendering & performance

- **Studio (MDL) model renderer rewritten** for the GL path:
  - consecutive meshes that share a skin/texture are merged into one batched
    triangle list and drawn with a **single `glDrawArrays`** call;
  - per-vertex lighting is evaluated once per stream vertex (and skipped
    entirely when there are no dynamic lights);
  - still supports chrome, glow-shell, additive, masked and flipped viewmodel
    passes.
- **Alias models** (pickups, ammo boxes, dropped weapons, ...) use a cached
  CPU-side triangle list on GLES1 (one draw call per `(model, pose)`), with the
  classic VBO path kept for desktop GL (`gl_mdl_vbo`).
- **World renderer batching** for the single-texture path used on Android:
  - base pass is merged per texture chain (one draw per texture instead of per
    surface);
  - lightmap pass is merged per lightmap page;
  - pending geometry is flushed automatically on texture/state changes.
- **GLES1 compatibility layer**:
  - flat preallocated vertex capture buffers instead of per-vertex `std::vector`
    pushes;
  - unused normal arrays removed;
  - color changes inside `glBegin/glEnd` are forwarded once at `glEnd`;
  - cached fixed-function state (`glEnable/Disable`, blend, depth, alpha,
    shade, texenv, `glBindTexture`, `glIsEnabled`) with a per-frame reset;
  - client arrays are kept enabled between draws where safe.
- **Android render target scaling:** the game renders into a power-of-two FBO
  (capped at **1024×512** for wide phones) and blits it to the native
  full-screen surface with a direct client-array triangle blit. Clears are
  scissor-limited to the visible sub-rectangle.
- **No extra frame pacing on Android:** frames are paced only by vsync/GPU; the
  old 1 ms per-frame event wait is gone.
- Desktop `fps_max`/`fps_override` still apply; Android is uncapped.
- 64-bit-safe engine tables, `string_t` and model allocation for arm64.
- `r_studiomergebones` uses hashed bone names instead of O(bones²) string
  compares; attached/follow models reuse the parent skeleton per frame.

### Mobile controls

The Android build draws a customizable on-screen control layer (hidden in
menus/VGUI, visible in gameplay):

| Button | Action |
|--------|--------|
| **MOVE** (large square, bottom-left) | Analog movement pad |
| Drag anywhere else | Touch look |
| **FIRE** | `+attack` (`mouse1`) |
| **ATK2** | `+attack2` (`mouse2`) |
| **JUMP** | `+jump` |
| **CROUCH** | `+duck` |
| **USE** | `+use` |
| **RELOAD** | `+reload` |
| **NEXT** | Next weapon (`invnext`) |
| **SCORE** | Hold to show scoreboard (`+showscores` / `-showscores`) |
| **MENU** | GameUI menu (Esc) |
| **CONSOLE** | VGUI2 developer console + soft keyboard toggle |
| **LAYOUT** | Enter/leave touch layout edit mode |

All buttons are **square, thin outline-only**, each with its own color.

#### Touch layout editor

Press **LAYOUT** while in-game:

- tap/drag any control (including the square **MOVE** pad) to move it;
- tap a control, then use **SIZE- / SIZE+** to resize it (in 10% steps);
- **SAVE** writes the layout to `touchlayout.cfg` in the active mod folder
  (e.g. `<game>/valve/touchlayout.cfg`);
- **CLOSE** discards changes;
- layout loads automatically on every launch. Older layout files keep their
  saved buttons; new controls fall back to their default positions.

#### Gyroscope

Aim with the device gyroscope (SDL sensor API):

```
gyro 1            // enable gyro aiming (default 0)
gyro_sens 0.5     // sensitivity multiplier (default 1.0)
```

Both cvars are archived. `gyro_sens` is independent of mouse `sensitivity`.
Gyro is only applied during active gameplay (not in menus/console/death cam).
Look events (`IN_ClientLookEvent`) are implemented in the GoldSource input
backend, so touch look, the MOVE pad and gyro all work with the bundled HLSDK
client.

### Networking & server browser

- **Find Servers** in the GameUI opens the VGUI2 server browser
  (`xash_serverbrowser`).
- Server list comes from the FWGS server-list HTTP endpoint with a built-in
  `gs` fallback list; only **protocol 48 (`gs`)** servers are shown/queried.
  Xash protocol 49 (`ip`) entries are filtered out because the GoldSrc 48
  engine cannot join them.
- Resource downloads use the classic UDP `dlfile` path. HTTP fast-download is
  disabled on Android/offline (no SteamHTTP callbacks).
- Steam is fully stubbed on Android (local/offline friendly), and the launcher
  does not require Steam.

### Gameplay / HUD fixes

- Kill feed / death notices fixed:
  - works even when `d_skull` or weapon sprites are missing from the loaded
    `hud.txt`;
  - handles the CS 1.6 `DeathMsg` headshot byte;
  - reused notice slots no longer inherit stale flags/colors;
  - positioned below the top mobile button row so it is not covered by the
    touch controls or display cutout.
- Mobile scoreboard button works independently of the `TAB` key binding.
- Save/load and single-player death→reload crash fixes, MP accessory flicker
  fix, fullscreen/DPI fixes, bounds hardening on server input paths.
- Android immersive edge-to-edge fullscreen (`adjustNothing`, cutout
  `ALWAYS`), fixed-size surface logic removed, soft keyboard overlays the
  console.

---

## Building (Windows / MSVC)

Requirements:

- Visual Studio 2022 (MSVC, **Win32/x86**)
- CMake
- `yasm.exe` (vsyasm) available to the MSVC toolchain
- Git submodules checked out under `external/`

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release --target hw
cmake --build build --config Release --target GameUI
```

Copy the outputs into the game folder:

```powershell
Copy-Item build\engine\Release\hw.dll game\hw.dll -Force
Copy-Item build\GameUI\Release\GameUI.dll game\valve\cl_dlls\GameUI.dll -Force
```

The bundled HLSDK (client / server) builds with `build-hlsdk-win` (CMake
Visual Studio generator). `game/` and build directories are ignored by git.

Run locally:

```powershell
Start-Process game\hl.exe -ArgumentList '-gl','-windowed','-novid','-nobreakpad' -WorkingDirectory game
```

Use `-gl`; otherwise a stale registry `sw.dll` setting may load the software
renderer.

---

## Building (Android arm64-v8a)

Requirements:

- Android SDK: build-tools **34.0.0**, platform **android-34**
- JDK 17+
- CMake + Ninja
- Android NDK **27.2.12479018**
- PowerShell

From the repository root:

```powershell
.\android\build_engine.ps1 -Ndk C:\path\to\android-sdk\ndk\27.2.12479018 -Config Release
.\android\build_apk.ps1 -SdkPath C:\path\to\android-sdk -JdkPath C:\path\to\jdk-17
```

- `build_engine.ps1` builds the bundled HLSDK modules (`libclient.so`,
  `libhl.so`), configures `build-android`, links `libregoldsrc.so` and stages
  all `.so` files into `android/app/libs/arm64-v8a/`.
- `build_apk.ps1` compiles resources/Java/DEX, zipaligns and signs the APK.
- Output: `android\regoldsrc.apk`.
- Version name/code live in `android/app/src/main/AndroidManifest.xml`.

### Install & first launch

1. Install `android\regoldsrc.apk` (`adb install -r android\regoldsrc.apk` or
   copy it to the device).
2. Copy a GoldSrc game folder to the device, e.g.
   `/storage/emulated/0/CS 1.6 Android by Sami OZAN`, containing `valve/`
   (and optionally `cstrike/`), each with `liblist.gam`.
3. Open the launcher, pick the **parent folder** (not `valve/` itself) and
   press launch.
4. `valve/` is used when present, otherwise the launcher falls back to
   `cstrike/`. `game='valve'` is the default; the engine's module resolver
   always loads the arm64 modules bundled in the APK because external storage
   is mounted `noexec`.

Launcher extras: SAF folder picker, all-files access, saved startup commands
(one per line), built-in log viewer/export.

---

## Useful console variables

| Cvar | Default | Description |
|------|---------|-------------|
| `gyro` | `0` | Enable gyroscope aiming (Android) |
| `gyro_sens` | `1.0` | Gyro sensitivity multiplier |
| `gl_vsync` | `1` | Vsync on/off |
| `fps_max` | `100` | Desktop frame cap (`fps_override 1` to exceed 100) |
| `gl_mdl_vbo` | `1` | Cached VBO alias-model renderer (desktop GL) |
| `hud_deathnotice_time` | `6` | Kill-feed notice lifetime (seconds) |
| `sensitivity` | `3` | Look sensitivity (touch/look/gyro scaling) |
| `developer` | `0` | Verbose diagnostics |
| `net_graph` | `0` | FPS / network graph |
| `gl_android_*` | — | FBO sizing is automatic at startup (1024×512 max) |

Server browser: type `xash_serverbrowser` in the console or use **Find
Servers** in GameUI.

---

## Project layout

```
engine/                   GoldSrc-derived engine sources (GL, client, server, VGUI wrap)
GameUI/                   GameUI implementation (menu, server browser hook)
cl_dll/  dlls/  pm_shared/  game_shared/  public/  common/   HLSDK-shared headers/code
filesystem/  tier0/  tier1/  vgui2/  utils/  launcher/      Support libraries
android/                  Android host, launcher, build scripts, JNI bridge
common/android_support.*  JNI globals, module resolver, log mirror, crash handler
external/sdl2-src/        Vendored SDL2
external/hlsdk-portable/  Vendored FWGS HLSDK client/server sources
external/freetype-src/    Vendored FreeType
external/fonts/           DejaVu fonts
cstrike/dlls/             Shared CS weapon type tables (reserved for CS client work)
```

Android build architecture in short:

- `libregoldsrc.so`: engine, VGUI2, GameUI and SDL glue in one shared object
  (single `CreateInterface` registry); SDL2 stays a `DT_NEEDED` dependency.
- `libclient.so` / `libhl.so`: bundled arm64 client and server game modules,
  mapped from `nativeLibraryDir` via `Android_ResolveModulePath`.
- `android/jni_bridge.cpp`: SDL entry (`SDL_main`), game path / startup command
  handoff, cstrike fallback detection.
- Rendering goes through GLES1 with the compatibility shim in `engine/qgl.cpp`
  and the scaled FBO in `engine/gl_vidnt.cpp`.

See `android/README.md` for launcher/JNI details and tool path overrides.

---

## Debugging

- Native logs are mirrored to the app-internal `files/regoldsrc.log` and
  exported to `Downloads/regoldsrc_crash.log`; the launcher can display and
  export them without adb.
- Look for `STAGE ...` log lines (startup, resource download, touch layout
  `STAGE 30`, gyro `STAGE 30 GYRO ...`, world/render stats).
- On desktop, set the `REGOLDSRC_LOG` environment variable to mirror the same
  log to a file.
- The touch layout file is plain text: `touchlayout.cfg` (delete it to reset
  controls to defaults).

## Known limitations

- Server browser only lists GoldSrc protocol 48 (`gs`) servers; Xash3D protocol
  49 (`ip`) servers require a protocol-49 client and are filtered out.
- The bundled Android client is the FWGS Half-Life SDK client. Counter-Strike
  specific HUD/menus are not bundled yet; CS 1.6 protocol-48 servers can be
  joined with the HL client HUD (including the fixed kill feed) and their
  resources are downloaded over UDP.
- Android runtime verification is done on physical devices; the Android
  emulator is not usable on the development machine.
- `-novoice` is used on Android; `voice_speex` is not bundled.

## Credits / third-party

- Original GoldSrc engine fork lineage and `hw.dll`/`GameUI` work.
- **FWGS** — `hlsdk-portable` (client/server), server-list endpoint and
  reference behavior for mobile extensions.
- **SDL2**, **FreeType**, **DejaVu fonts**, **VGUI2 / vgui_controls**, and the
  other vendored components under `external/`.
