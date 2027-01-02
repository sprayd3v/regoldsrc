// Android platform glue: JNI-facing globals and logcat helpers.
#include "android_support.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <mutex>

#ifdef __ANDROID__
#include <android/log.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <ucontext.h>
#include <unwind.h>
#include <unistd.h>
#endif

namespace
{
std::mutex g_PlatformMutex;
char g_GamePath[ 2048 ] = {};
char g_FontPath[ 1024 ] = {};
char g_BoldFontPath[ 1024 ] = {};
char g_PlatformPath[ 1024 ] = {};
char g_LaunchGame[ 64 ] = {};
int g_RenderWidth = 0;
int g_RenderHeight = 480;
int g_StretchMode = 0;
char g_NativeLibraryDir[ 2048 ] = {};
char g_ConfigPath[ 2048 ] = {};
char g_StartupCommands[ 4096 ] = {};
}

static void CopyPath( char* dest, size_t size, const char* path )
{
	dest[ 0 ] = '\0';
	if( path )
	{
		strncpy( dest, path, size - 1 );
		dest[ size - 1 ] = '\0';
	}
}

extern "C" void Android_SetGamePath( const char* path )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	CopyPath( g_GamePath, sizeof( g_GamePath ), path );
}

extern "C" const char* Android_GetGamePath( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_GamePath;
}

extern "C" void Android_SetFontPath( const char* path )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	CopyPath( g_FontPath, sizeof( g_FontPath ), path );
}

extern "C" const char* Android_GetFontPath( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_FontPath;
}

extern "C" void Android_SetBoldFontPath( const char* path )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	CopyPath( g_BoldFontPath, sizeof( g_BoldFontPath ), path );
}

extern "C" const char* Android_GetBoldFontPath( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_BoldFontPath;
}

extern "C" void Android_SetPlatformPath( const char* path )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	CopyPath( g_PlatformPath, sizeof( g_PlatformPath ), path );
}

extern "C" const char* Android_GetPlatformPath( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_PlatformPath;
}

extern "C" void Android_SetLaunchGame( const char* game )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	CopyPath( g_LaunchGame, sizeof( g_LaunchGame ), game );
}

extern "C" const char* Android_GetLaunchGame( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_LaunchGame;
}

extern "C" void Android_SetRenderWidth( int width )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	g_RenderWidth = width;
}

extern "C" int Android_GetRenderWidth( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_RenderWidth;
}

extern "C" void Android_SetRenderHeight( int height )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	g_RenderHeight = height;
}

extern "C" int Android_GetRenderHeight( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_RenderHeight;
}

extern "C" void Android_SetStretchMode( int enabled )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	g_StretchMode = enabled;
}

extern "C" int Android_GetStretchMode( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_StretchMode;
}

extern "C" void Android_SetNativeLibraryDir( const char* path )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	CopyPath( g_NativeLibraryDir, sizeof( g_NativeLibraryDir ), path );
}

extern "C" const char* Android_GetNativeLibraryDir( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_NativeLibraryDir;
}

extern "C" void Android_SetConfigPath( const char* path )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	CopyPath( g_ConfigPath, sizeof( g_ConfigPath ), path );
}

extern "C" const char* Android_GetConfigPath( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_ConfigPath;
}

extern "C" void Android_SetStartupCommands( const char* commands )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	CopyPath( g_StartupCommands, sizeof( g_StartupCommands ), commands );
}

extern "C" const char* Android_GetStartupCommands( void )
{
	std::lock_guard< std::mutex > lock( g_PlatformMutex );
	return g_StartupCommands;
}

static bool g_CStrikeModuleMode = false;

extern "C" void Android_SetCStrikeModuleMode( int enabled )
{
	g_CStrikeModuleMode = enabled != 0;
}

extern "C" const char* Android_ResolveModulePath( const char* path )
{
	if( !path || !*path )
		return path;

	const char* dir = Android_GetNativeLibraryDir();
	if( !dir || !*dir )
		return path;

	const char* file = strrchr( path, '/' );
	if( !file )
		file = strrchr( path, '\\' );
	file = file ? file + 1 : path;

	const char* bundled = NULL;
	if( !strcmp( file, "client.so" ) || !strcmp( file, "client.dll" ) )
	{
		bundled = g_CStrikeModuleMode ? "libcsclient.so" : "libclient.so";
	}
	else if( !strcmp( file, "hl.so" ) || !strcmp( file, "hl.dll" ) )
	{
		bundled = g_CStrikeModuleMode ? "libcs.so" : "libhl.so";
	}
	else if( !strcmp( file, "mp.so" ) || !strcmp( file, "mp.dll" ) ||
		!strcmp( file, "cs.so" ) || !strcmp( file, "cs.dll" ) ||
		!strcmp( file, "rg.so" ) || !strcmp( file, "rg.dll" ) ||
		!strcmp( file, "cstrike.so" ) || !strcmp( file, "cstrike.dll" ) )
	{
		bundled = "libcs.so";
	}

	if( !bundled )
		return path;

	static thread_local char resolved[ 2048 ];
	snprintf( resolved, sizeof( resolved ), "%s/%s", dir, bundled );
	return resolved;
}

#ifdef __ANDROID__
static char g_CrashLogPath[ 2300 ] = {};
static char g_CrashLogPathExternal[ 2300 ] = {};

// Async-signal-safe raw write: open/write/close are safe inside a signal
// handler, unlike stdio. Each line is its own open so a crash mid-write
// cannot lose the buffered data.
static void Android_WriteCrashLineTo( const char* path, const char* line )
{
	if( !path || !path[ 0 ] )
		return;

	const int fd = open( path, O_WRONLY | O_CREAT | O_APPEND, 0600 );
	if( fd < 0 )
		return;

	size_t length = strlen( line );
	if( length > 0 )
	{
		ssize_t written = write( fd, line, length );
		(void)written;
	}
	if( length > 0 && line[ length - 1 ] != '\n' )
	{
		ssize_t written = write( fd, "\n", 1 );
		(void)written;
	}
	close( fd );
}

static void Android_WriteCrashLine( const char* line )
{
	__android_log_write( 6, "regoldsrc", line );

	Android_WriteCrashLineTo( g_CrashLogPath, line );
	Android_WriteCrashLineTo( g_CrashLogPathExternal, line );
}

struct Android_BacktraceState
{
	void** current;
	void** end;
};

static _Unwind_Reason_Code Android_BacktraceCallback( struct _Unwind_Context* context, void* argument )
{
	Android_BacktraceState* state = static_cast<Android_BacktraceState*>( argument );
	const uintptr_t pc = static_cast<uintptr_t>( _Unwind_GetIP( context ) );

	if( pc && state->current != state->end )
		*state->current++ = reinterpret_cast<void*>( pc );

	return state->current == state->end ? _URC_END_OF_STACK : _URC_NO_REASON;
}

static void Android_LogBacktrace( void )
{
	void* frames[ 64 ] = {};
	Android_BacktraceState state = { frames, frames + sizeof( frames ) / sizeof( frames[ 0 ] ) };
	_Unwind_Backtrace( Android_BacktraceCallback, &state );
	const int frameCount = static_cast<int>( state.current - frames );

	char line[ 512 ];
	for( int i = 0; i < frameCount; ++i )
	{
		const uintptr_t pc = reinterpret_cast<uintptr_t>( frames[ i ] );
		Dl_info info = {};

		if( dladdr( frames[ i ], &info ) && info.dli_fbase )
		{
			const uintptr_t imageOffset = pc - reinterpret_cast<uintptr_t>( info.dli_fbase );
			const char* image = info.dli_fname ? info.dli_fname : "?";
			const char* shortImage = strrchr( image, '/' );
			shortImage = shortImage ? shortImage + 1 : image;

			if( info.dli_sname )
			{
				const uintptr_t symbolOffset = pc - reinterpret_cast<uintptr_t>( info.dli_saddr );
				snprintf( line, sizeof( line ),
					"  #%02d %s  %s+0x%" PRIxPTR "  [image 0x%" PRIxPTR "]",
					i, shortImage,
					info.dli_sname, symbolOffset, imageOffset );
			}
			else
			{
				snprintf( line, sizeof( line ),
					"  #%02d %s  [image 0x%" PRIxPTR "]",
					i, shortImage, imageOffset );
			}
		}
		else
		{
			snprintf( line, sizeof( line ), "  #%02d 0x%" PRIxPTR,
				i, pc );
		}

		Android_WriteCrashLine( line );
	}
}

extern "C" void Android_LogCurrentBacktrace( void )
{
#ifdef __ANDROID__
	Android_LogBacktrace();
#endif
}

static const char* Android_SignalName( int signalNumber )
{
	switch( signalNumber )
	{
	case SIGSEGV: return "SIGSEGV";
	case SIGBUS:  return "SIGBUS";
	case SIGILL:  return "SIGILL";
	case SIGABRT: return "SIGABRT";
	case SIGFPE:  return "SIGFPE";
	default:      return "unknown";
	}
}

static char g_CrashAltStack[ 65536 ];

static void Android_WriteCrashAddress( const char* label, void* address )
{
	char line[ 512 ];
	Dl_info info = {};

	if( dladdr( address, &info ) && info.dli_fbase )
	{
		const uintptr_t imageOffset = reinterpret_cast<uintptr_t>( address ) -
			reinterpret_cast<uintptr_t>( info.dli_fbase );
		const char* image = info.dli_fname ? info.dli_fname : "?";
		const char* shortImage = strrchr( image, '/' );
		shortImage = shortImage ? shortImage + 1 : image;

		if( info.dli_sname )
		{
			const uintptr_t symbolOffset = reinterpret_cast<uintptr_t>( address ) -
				reinterpret_cast<uintptr_t>( info.dli_saddr );
			snprintf( line, sizeof( line ),
				"%s %p = %s  %s+0x%" PRIxPTR "  [image 0x%" PRIxPTR "]",
				label, address, shortImage, info.dli_sname, symbolOffset, imageOffset );
		}
		else
		{
			snprintf( line, sizeof( line ),
				"%s %p = %s  [image 0x%" PRIxPTR "]",
				label, address, shortImage, imageOffset );
		}
	}
	else
	{
		snprintf( line, sizeof( line ), "%s %p = ?", label, address );
	}

	Android_WriteCrashLine( line );
}

static void Android_CrashSignalHandler( int signalNumber, siginfo_t* info, void* ucontext )
{
	// Prevent a second fault inside the handler from recurring forever.
	signal( signalNumber, SIG_DFL );

	char message[ 256 ];
	snprintf( message, sizeof( message ),
		"===== CRASH signal=%d (%s) addr=%p code=%d =====",
		signalNumber, Android_SignalName( signalNumber ),
		info ? info->si_addr : nullptr, info ? info->si_code : 0 );
	Android_WriteCrashLine( message );

	if( ucontext )
	{
		ucontext_t* uc = static_cast<ucontext_t*>( ucontext );
		const uintptr_t pc = static_cast<uintptr_t>( uc->uc_mcontext.pc );
		const uintptr_t lr = static_cast<uintptr_t>( uc->uc_mcontext.regs[ 30 ] );
		const uintptr_t sp = static_cast<uintptr_t>( uc->uc_mcontext.sp );
		const uintptr_t fp = static_cast<uintptr_t>( uc->uc_mcontext.regs[ 29 ] );

		snprintf( message, sizeof( message ),
			"  pc=0x%" PRIxPTR " lr=0x%" PRIxPTR " sp=0x%" PRIxPTR " fp=0x%" PRIxPTR,
			pc, lr, sp, fp );
		Android_WriteCrashLine( message );

		Android_WriteCrashAddress( "  at pc:", reinterpret_cast<void*>( pc ) );
		Android_WriteCrashAddress( "  at lr:", reinterpret_cast<void*>( lr ) );
	}

	// On a signal-interrupted frame _Unwind_Backtrace cannot cross the signal
	// trampoline, so this only lists the handler itself. Keep it for the
	// non-signal Android_LogCurrentBacktrace() path; pc/lr above are the real
	// crash location.

	Android_WriteCrashLine( "===== END CRASH =====" );

	raise( signalNumber );
}

extern "C" void Android_InstallCrashHandlers( void )
{
	const char* configPath = Android_GetConfigPath();
	if( configPath && *configPath )
	{
		char dir[ 2200 ];
		snprintf( dir, sizeof( dir ), "%s", configPath );
		char* slash = strrchr( dir, '/' );
		if( slash )
			*slash = '\0';
		snprintf( g_CrashLogPath, sizeof( g_CrashLogPath ), "%s/regoldsrc.log", dir );
	}

	const char* gamePath = Android_GetGamePath();
	if( gamePath && *gamePath )
		snprintf( g_CrashLogPathExternal, sizeof( g_CrashLogPathExternal ), "%s/regoldsrc.log", gamePath );
	else
		snprintf( g_CrashLogPathExternal, sizeof( g_CrashLogPathExternal ), "/storage/emulated/0/Download/regoldsrc.log" );

	// Make sure the public crash log starts with a fresh session header even if
	// no regular Android_Log line has been mirrored yet.
	{
		const int fd = open( g_CrashLogPathExternal, O_WRONLY | O_CREAT | O_TRUNC, 0600 );
		if( fd >= 0 )
			close( fd );
	}

	stack_t ss = {};
	ss.ss_sp = g_CrashAltStack;
	ss.ss_size = sizeof( g_CrashAltStack );
	ss.ss_flags = 0;
	sigaltstack( &ss, nullptr );

	struct sigaction sa = {};
	sa.sa_sigaction = Android_CrashSignalHandler;
	sigemptyset( &sa.sa_mask );
	sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;

	sigaction( SIGSEGV, &sa, nullptr );
	sigaction( SIGBUS, &sa, nullptr );
	sigaction( SIGILL, &sa, nullptr );
	sigaction( SIGABRT, &sa, nullptr );
	sigaction( SIGFPE, &sa, nullptr );
}
#else
extern "C" void Android_InstallCrashHandlers( void )
{
}

extern "C" void Android_LogCurrentBacktrace( void )
{
}
#endif

extern "C" void Android_Log( int priority, const char* fmt, ... )
{
	char buffer[ 2048 ];
	va_list args;
	va_start( args, fmt );
	vsnprintf( buffer, sizeof( buffer ), fmt, args );
	va_end( args );

#ifdef __ANDROID__
	__android_log_write( priority, "regoldsrc", buffer );

	// Mirror the logcat stream into app-internal storage so users can review
	// the exact startup/Options path without a USB connection.
	static std::mutex logFileMutex;
	{
		std::lock_guard< std::mutex > lock( logFileMutex );
		const char* configPath = Android_GetConfigPath();
		if( configPath && *configPath )
		{
			// The platform setter stores the full path to hl.conf; the log
			// belongs next to it in the app-internal files directory.
			char dir[ 2200 ];
			snprintf( dir, sizeof( dir ), "%s", configPath );
			char* slash = strrchr( dir, '/' );
			if( slash )
				*slash = '\0';

			char path[ 2300 ];
			snprintf( path, sizeof( path ), "%s/regoldsrc.log", dir );

			FILE* file = fopen( path, strncmp( buffer, "=====", 5 ) == 0 ? "w" : "a" );
			if( file )
			{
				fprintf( file, "%s\n", buffer );
				fclose( file );
			}
		}
	}

	// Also mirror important diagnostics to public storage so they can be
	// collected without adb even if the launcher is never reopened. Per-object
	// entity/model spam stays in the internal log to keep map loading fast.
	const bool mirrorExternal =
		strncmp( buffer, "=====", 5 ) == 0 ||
		strncmp( buffer, "STAGE", 5 ) == 0 ||
		strncmp( buffer, "GL", 2 ) == 0 ||
		strncmp( buffer, "WORLD", 5 ) == 0 ||
		strncmp( buffer, "SDL ", 4 ) == 0 ||
		strncmp( buffer, "XASH", 4 ) == 0 ||
		strncmp( buffer, "Sys_Error", 9 ) == 0 ||
		strstr( buffer, "ERROR" ) != NULL ||
		strstr( buffer, "CRASH" ) != NULL ||
		priority >= 6;
	if( mirrorExternal )
	{
		const char* externalPaths[ 3 ] = { NULL, NULL, NULL };
		static char gamePathLog[ 2300 ];
		const char* gamePath = Android_GetGamePath();
		if( gamePath && *gamePath )
		{
			snprintf( gamePathLog, sizeof( gamePathLog ), "%s/regoldsrc.log", gamePath );
			externalPaths[ 0 ] = gamePathLog;
		}
		externalPaths[ 1 ] = "/storage/emulated/0/Download/regoldsrc.log";
		externalPaths[ 2 ] = "/storage/emulated/0/regoldsrc.log";

		for( int i = 0; i < 3; ++i )
		{
			if( !externalPaths[ i ] || !*externalPaths[ i ] )
				continue;

			FILE* file = fopen( externalPaths[ i ], strncmp( buffer, "=====", 5 ) == 0 ? "w" : "a" );
			if( file )
			{
				fprintf( file, "%s\n", buffer );
				fclose( file );
			}
		}
	}
#else
	fprintf( stderr, "%s\n", buffer );

	// Desktop diagnostics: when REGOLDSRC_LOG points at a file, mirror the
	// engine's stage log there. This keeps Windows GUI launches debuggable
	// without a console.
	const char* logPath = getenv( "REGOLDSRC_LOG" );
	if( logPath && *logPath )
	{
		FILE* logFile = fopen( logPath, "a" );
		if( logFile )
		{
			fprintf( logFile, "%s\n", buffer );
			fclose( logFile );
		}
	}
#endif
}

// tier0/testthread.cpp is Windows-only. dbg.cpp still reports assertion
// failures through this hook, so provide a no-op on Android.
extern "C" void Test_SetFailed()
{
}
