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
#include <unwind.h>
#include <unistd.h>
#endif

namespace
{
std::mutex g_PlatformMutex;
char g_GamePath[ 2048 ] = {};
char g_FontPath[ 1024 ] = {};
char g_BoldFontPath[ 1024 ] = {};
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
		bundled = "libclient.so";
	}
	else if( !strcmp( file, "hl.so" ) || !strcmp( file, "hl.dll" ) )
	{
		bundled = "libhl.so";
	}

	if( !bundled )
		return path;

	static thread_local char resolved[ 2048 ];
	snprintf( resolved, sizeof( resolved ), "%s/%s", dir, bundled );
	return resolved;
}

#ifdef __ANDROID__
static char g_CrashLogPath[ 2300 ] = {};

// Async-signal-safe raw write: open/write/close are safe inside a signal
// handler, unlike stdio. Each line is its own open so a crash mid-write
// cannot lose the buffered data.
static void Android_WriteCrashLine( const char* line )
{
	__android_log_write( 6, "regoldsrc", line );

	if( !g_CrashLogPath[ 0 ] )
		return;

	const int fd = open( g_CrashLogPath, O_WRONLY | O_CREAT | O_APPEND, 0600 );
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

static void Android_CrashSignalHandler( int signalNumber )
{
	// Prevent a second fault inside the handler from recurring forever.
	signal( signalNumber, SIG_DFL );

	char message[ 256 ];
	snprintf( message, sizeof( message ),
		"===== CRASH signal=%d (%s) =====", signalNumber, Android_SignalName( signalNumber ) );
	Android_WriteCrashLine( message );

	Android_LogBacktrace();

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

	signal( SIGSEGV, Android_CrashSignalHandler );
	signal( SIGBUS, Android_CrashSignalHandler );
	signal( SIGILL, Android_CrashSignalHandler );
	signal( SIGABRT, Android_CrashSignalHandler );
	signal( SIGFPE, Android_CrashSignalHandler );
}
#else
extern "C" void Android_InstallCrashHandlers( void )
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
#else
	fprintf( stderr, "%s\n", buffer );
#endif
}

// tier0/testthread.cpp is Windows-only. dbg.cpp still reports assertion
// failures through this hook, so provide a no-op on Android.
extern "C" void Test_SetFailed()
{
}
