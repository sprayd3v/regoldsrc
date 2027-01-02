// JNI/SDL entry point for the Android build.
//
// libregoldsrc.so contains the engine, VGUI, filesystem and all engine-side
// interfaces in one shared object, so there is a single CreateInterface
// registry. SDL2 remains a DT_NEEDED dependency; its JNI_OnLoad is forwarded
// from ours below because ART only calls JNI_OnLoad for the library passed to
// System.loadLibrary().
#include <jni.h>

#include <android/log.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>

#include <stdio.h>
#include <string.h>

#include "android_support.h"
#include "interface.h"

// Implemented in engine/sys_sdlwind.cpp (Android gyroscope bridge).
extern "C" void Android_OnGyroJavaSample( float x, float y, float z, long long timestampNanos, int rotation );

// Implemented in engine/sys_dll2.cpp. Not published in a header upstream.
extern int RunListenServer(
	void* instance,
	char* basedir,
	char* cmdline,
	char* postRestartCmdLineArgs,
	CreateInterfaceFn launcherFactory,
	CreateInterfaceFn filesystemFactory );

#define LOGTAG "regoldsrc"
#define LOGI(...) __android_log_print( ANDROID_LOG_INFO, LOGTAG, __VA_ARGS__ )
#define LOGE(...) __android_log_print( ANDROID_LOG_ERROR, LOGTAG, __VA_ARGS__ )

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad( JavaVM* vm, void* reserved )
{
	// Initialise SDL's JNI bindings (audio manager, input, surface callbacks).
	void* sdl = dlopen( "libSDL2.so", RTLD_NOW | RTLD_NOLOAD );
	if( sdl )
	{
		typedef jint ( JNICALL *JniOnLoadFn )( JavaVM*, void* );
		JniOnLoadFn sdlOnLoad = reinterpret_cast< JniOnLoadFn >( dlsym( sdl, "JNI_OnLoad" ) );
		if( sdlOnLoad )
		{
			const jint version = sdlOnLoad( vm, reserved );
			LOGI( "SDL JNI_OnLoad returned 0x%x", static_cast< unsigned int >( version ) );
		}
		else
		{
			LOGE( "libSDL2.so has no JNI_OnLoad: %s", dlerror() );
		}
		// Keep the library resident; dlclose would drop SDL's cached JavaVM.
	}
	else
	{
		LOGE( "libSDL2.so is not loaded: %s", dlerror() );
	}

	return JNI_VERSION_1_4;
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetGamePath( JNIEnv* env, jclass, jstring path )
{
	const char* chars = path ? env->GetStringUTFChars( path, nullptr ) : nullptr;
	Android_SetGamePath( chars ? chars : "" );
	if( chars )
		env->ReleaseStringUTFChars( path, chars );
	LOGI( "game path: %s", Android_GetGamePath() );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetFontPath( JNIEnv* env, jclass, jstring path )
{
	const char* chars = path ? env->GetStringUTFChars( path, nullptr ) : nullptr;
	Android_SetFontPath( chars ? chars : "" );
	if( chars )
		env->ReleaseStringUTFChars( path, chars );
	LOGI( "font path: %s", Android_GetFontPath() );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetBoldFontPath( JNIEnv* env, jclass, jstring path )
{
	const char* chars = path ? env->GetStringUTFChars( path, nullptr ) : nullptr;
	Android_SetBoldFontPath( chars ? chars : "" );
	if( chars )
		env->ReleaseStringUTFChars( path, chars );
	LOGI( "bold font path: %s", Android_GetBoldFontPath() );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_GyroBridge_nativeOnGyro( JNIEnv*, jclass, jfloat x, jfloat y, jfloat z, jlong timestampNanos, jint rotation )
{
	Android_OnGyroJavaSample( x, y, z, static_cast<long long>( timestampNanos ), static_cast<int>( rotation ) );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetPlatformPath( JNIEnv* env, jclass, jstring path )
{
	const char* chars = path ? env->GetStringUTFChars( path, nullptr ) : nullptr;
	Android_SetPlatformPath( chars ? chars : "" );
	if( chars )
		env->ReleaseStringUTFChars( path, chars );
	LOGI( "platform path: %s", Android_GetPlatformPath() );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetNativeLibraryDir( JNIEnv* env, jclass, jstring path )
{
	const char* chars = path ? env->GetStringUTFChars( path, nullptr ) : nullptr;
	Android_SetNativeLibraryDir( chars ? chars : "" );
	if( chars )
		env->ReleaseStringUTFChars( path, chars );
	LOGI( "native library dir: %s", Android_GetNativeLibraryDir() );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetConfigPath( JNIEnv* env, jclass, jstring path )
{
	const char* chars = path ? env->GetStringUTFChars( path, nullptr ) : nullptr;
	Android_SetConfigPath( chars ? chars : "" );
	if( chars )
		env->ReleaseStringUTFChars( path, chars );
	LOGI( "config path: %s", Android_GetConfigPath() );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetStartupCommands( JNIEnv* env, jclass, jstring commands )
{
	const char* chars = commands ? env->GetStringUTFChars( commands, nullptr ) : nullptr;
	Android_SetStartupCommands( chars ? chars : "" );
	if( chars )
		env->ReleaseStringUTFChars( commands, chars );
	LOGI( "startup commands set (%d bytes)", (int)strlen( Android_GetStartupCommands() ) );
}

// EngineActivity is the dedicated SDL host used by the rebuilt launcher.
extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetLaunchGame( JNIEnv* env, jclass, jstring game )
{
	const char* chars = game ? env->GetStringUTFChars( game, nullptr ) : nullptr;
	Android_SetLaunchGame( chars ? chars : "" );
	if( chars )
		env->ReleaseStringUTFChars( game, chars );
	LOGI( "launch game: %s", Android_GetLaunchGame() );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetRenderWidth( JNIEnv*, jclass, jint width )
{
	Android_SetRenderWidth( static_cast<int>( width ) );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetRenderHeight( JNIEnv*, jclass, jint height )
{
	Android_SetRenderHeight( static_cast<int>( height ) );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_RegsActivity_nativeSetStretchMode( JNIEnv*, jclass, jint enabled )
{
	Android_SetStretchMode( static_cast<int>( enabled ) );
}

// EngineActivity is the dedicated SDL host used by the rebuilt launcher.
extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetLaunchGame( JNIEnv* env, jclass, jstring game )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetLaunchGame( env, nullptr, game );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetRenderWidth( JNIEnv* env, jclass, jint width )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetRenderWidth( env, nullptr, width );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetRenderHeight( JNIEnv* env, jclass, jint height )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetRenderHeight( env, nullptr, height );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetStretchMode( JNIEnv* env, jclass, jint enabled )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetStretchMode( env, nullptr, enabled );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetGamePath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetGamePath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetFontPath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetFontPath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetBoldFontPath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetBoldFontPath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetPlatformPath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetPlatformPath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetNativeLibraryDir( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetNativeLibraryDir( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetConfigPath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetConfigPath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_EngineActivity_nativeSetStartupCommands( JNIEnv* env, jclass, jstring commands )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetStartupCommands( env, nullptr, commands );
}

// Alternate registration for callers using the SDLActivity subclass directly.
extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_GameActivity_nativeSetGamePath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetGamePath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_GameActivity_nativeSetFontPath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetFontPath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_GameActivity_nativeSetBoldFontPath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetBoldFontPath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_GameActivity_nativeSetPlatformPath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetPlatformPath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_GameActivity_nativeSetNativeLibraryDir( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetNativeLibraryDir( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_GameActivity_nativeSetConfigPath( JNIEnv* env, jclass, jstring path )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetConfigPath( env, nullptr, path );
}

extern "C" JNIEXPORT void JNICALL
Java_com_regoldsrc_regs_GameActivity_nativeSetStartupCommands( JNIEnv* env, jclass, jstring commands )
{
	Java_com_regoldsrc_regs_RegsActivity_nativeSetStartupCommands( env, nullptr, commands );
}

extern "C" __attribute__( ( visibility( "default" ) ) )
int SDL_main( int argc, char* argv[] )
{
	(void)argc;
	(void)argv;

	Android_InstallCrashHandlers();

	LOGI( "regoldsrc SDL_main starting" );
	Android_Log( 4, "===== LAUNCH =====" );
	Android_Log( 4, "STAGE 03 SDL_main entered" );

	const char* gamePath = Android_GetGamePath();
	if( !gamePath || !*gamePath )
	{
		LOGE( "no game path configured" );
		return 2;
	}

	static char basedir[ 1024 ];
	static char cmdline[ 2048 ];
	static char postRestart[ 64 ];

	snprintf( basedir, sizeof( basedir ), "%s", gamePath );

	// Use the game card chosen in the launcher. Fall back to cstrike/ when
	// present (historical default) and then valve/.
	char probe[ 1200 ];
	const char* requestedGame = Android_GetLaunchGame();
	const char* game = "valve";
	if( requestedGame && *requestedGame )
	{
		snprintf( probe, sizeof( probe ), "%s/%s/liblist.gam", gamePath, requestedGame );
		if( access( probe, F_OK ) == 0 )
			game = requestedGame;
	}
	else
	{
		snprintf( probe, sizeof( probe ), "%s/cstrike/liblist.gam", gamePath );
		if( access( probe, F_OK ) == 0 )
			game = "cstrike";
	}

	snprintf( cmdline, sizeof( cmdline ),
		"-game %s -nobreakpad -windowed -w 960 -h 540 -noipx -novoice -nojoy",
		game );
	postRestart[ 0 ] = 0;

	char platformProbe[ 1200 ];
	snprintf( platformProbe, sizeof( platformProbe ), "%s/platform", gamePath );
	Android_Log( 4, "STAGE 04 base='%s' game='%s' platform_exists=%d cmdline='%s'",
		basedir, game, access( platformProbe, F_OK ) == 0 ? 1 : 0, cmdline );

	static const char* assetProbes[] = {
		"%s/valve/liblist.gam",
		"%s/valve/gfx.wad",
		"%s/gfx.wad",
		"%s/cstrike/gfx.wad",
		"%s/valve/fonts.wad"
	};
	for( const char* format : assetProbes )
	{
		char assetPath[ 1200 ];
		snprintf( assetPath, sizeof( assetPath ), format, gamePath );
		struct stat st;
		const int rc = stat( assetPath, &st );
		Android_Log( 4, "STAGE 04 ASSET %s exists=%d size=%lld errno=%d",
			assetPath,
			rc == 0 && S_ISREG( st.st_mode ) ? 1 : 0,
			rc == 0 ? static_cast<long long>( st.st_size ) : -1LL,
			rc == 0 ? 0 : errno );
	}

	LOGI( "starting engine: basedir=%s cmdline=%s", basedir, cmdline );

	CreateInterfaceFn factory = Sys_GetFactoryThis();
	const int result = RunListenServer( nullptr, basedir, cmdline, postRestart, factory, factory );
	LOGI( "engine returned %d", result );

	return result == 0 ? 0 : 1;
}
