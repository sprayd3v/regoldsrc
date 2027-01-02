// Platform glue shared by the Android JNI bridge and the engine/surface lib.
#ifndef COMMON_ANDROID_SUPPORT_H
#define COMMON_ANDROID_SUPPORT_H

#ifdef __cplusplus
extern "C" {
#endif

// Called from Java (RegsActivity.nativeSetGamePath) before SDL starts the engine.
void Android_SetGamePath( const char* path );
const char* Android_GetGamePath( void );

// Called from Java after unpacking the bundled TTFs into app-internal storage.
void Android_SetFontPath( const char* path );
const char* Android_GetFontPath( void );
void Android_SetBoldFontPath( const char* path );
const char* Android_GetBoldFontPath( void );

// Bundled fallback platform directory (extracted from APK assets) that is added
// to the PLATFORM search path so VGUI icons and localization files exist even
// when the selected game folder has no "platform" directory.
void Android_SetPlatformPath( const char* path );
const char* Android_GetPlatformPath( void );

// Launcher-selected game directory ("valve" or "cstrike"). Empty lets the
// engine auto-detect cstrike/ then valve/.
void Android_SetLaunchGame( const char* game );
const char* Android_GetLaunchGame( void );

// Internal Android render-target settings from the launcher.
// renderHeight <= 0 means "native" (no scaled FBO). stretch == 0 keeps the
// display aspect ratio; stretch == 1 renders at renderWidth x renderHeight and
// stretches the result across the full screen (classic CS stretched mode).
void Android_SetRenderWidth( int width );
int Android_GetRenderWidth( void );
void Android_SetRenderHeight( int height );
int Android_GetRenderHeight( void );
void Android_SetStretchMode( int enabled );
int Android_GetStretchMode( void );

// ApplicationInfo.nativeLibraryDir. GoldSrc modules are shipped inside the APK
// because external storage is mounted noexec on modern Android versions.
void Android_SetNativeLibraryDir( const char* path );
const char* Android_GetNativeLibraryDir( void );

// Writable location for the portable registry (hl.conf). Java passes a path
// under Context.getFilesDir() because the process working directory is not
// writable on Android.
void Android_SetConfigPath( const char* path );
const char* Android_GetConfigPath( void );

// Newline-separated engine commands entered in the launcher's Startup Commands
// card. Executed once after eng->Load() succeeds.
void Android_SetStartupCommands( const char* commands );
const char* Android_GetStartupCommands( void );

// Rewrites GoldSrc module names (cl_dlls/client.so, dlls/hl.so, ...) to the
// bundled arm64 libraries in nativeLibraryDir. Other names are returned as-is.
// When the active game directory is cstrike/czero, client modules resolve to
// libcsclient.so (cs16-client) and server modules to libcs.so (CS game DLL).
void Android_SetCStrikeModuleMode( int enabled );
const char* Android_ResolveModulePath( const char* path );

// Writes a line to logcat with the "regoldsrc" tag. Safe from any thread.
void Android_Log( int priority, const char* fmt, ... );

// Installs fatal-signal handlers that record the signal in the debug log.
void Android_InstallCrashHandlers( void );

// Records the current call stack in the debug log. Used by Sys_Error before
// exit so fatal engine errors get a backtrace just like hard crashes do.
void Android_LogCurrentBacktrace( void );

#ifdef __cplusplus
}
#endif

#endif // COMMON_ANDROID_SUPPORT_H
