//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: POSIX/Android implementation of the small Win32 utility surface
//          used by GameUI. Mutexes are backed by pthreads; window and message
//          APIs are no-ops because SDL owns the window on this platform.
//
//=============================================================================//

#include "Sys_Utils.h"

#include <pthread.h>
#include <string.h>

const unsigned int SYS_NO_ERROR = 0;
const unsigned int SYS_ERROR_INVALID_HANDLE = 6;
const unsigned int SYS_WAIT_OBJECT_0 = 0;
const unsigned int SYS_WAIT_ABANDONED = 128;

namespace
{
	const int MAX_SYS_MUTEXES = 64;

	pthread_mutex_t g_Mutexes[ MAX_SYS_MUTEXES ];
	bool g_MutexUsed[ MAX_SYS_MUTEXES ] = { false };
	int g_MutexCount = 0;

	bool IsValidHandle( WHANDLE handle )
	{
		return handle > 0 && handle <= MAX_SYS_MUTEXES && g_MutexUsed[ handle - 1 ];
	}
}

void Sys_SetLastError( unsigned long error )
{
	( void )error;
}

unsigned long Sys_GetLastError()
{
	return SYS_NO_ERROR;
}

WHANDLE Sys_CreateMutex( const char *mutexName )
{
	( void )mutexName;

	for( int i = 0; i < MAX_SYS_MUTEXES; ++i )
	{
		if( !g_MutexUsed[ i ] )
		{
			if( pthread_mutex_init( &g_Mutexes[ i ], nullptr ) != 0 )
				return 0;

			g_MutexUsed[ i ] = true;
			++g_MutexCount;
			return i + 1;
		}
	}

	return 0;
}

void Sys_ReleaseMutex( WHANDLE mutexHandle )
{
	if( !IsValidHandle( mutexHandle ) )
		return;

	pthread_mutex_destroy( &g_Mutexes[ mutexHandle - 1 ] );
	g_MutexUsed[ mutexHandle - 1 ] = false;
	--g_MutexCount;
}

unsigned int Sys_WaitForSingleObject( WHANDLE mutexHandle, int milliseconds )
{
	( void )milliseconds;

	if( !IsValidHandle( mutexHandle ) )
		return SYS_ERROR_INVALID_HANDLE;

	return pthread_mutex_trylock( &g_Mutexes[ mutexHandle - 1 ] ) == 0
		? SYS_WAIT_OBJECT_0
		: 258; // WAIT_TIMEOUT
}

unsigned int Sys_RegisterWindowMessage( const char *msgName )
{
	( void )msgName;
	return 0;
}

WHANDLE Sys_FindWindow( const char *className, const char *windowName )
{
	( void )className;
	( void )windowName;
	return 0;
}

void Sys_EnumWindows( SysEnumWindowsCallback_t callbackFunction, int lparam )
{
	( void )callbackFunction;
	( void )lparam;
}

void Sys_GetWindowText( WHANDLE wnd, char *buffer, int bufferSize )
{
	( void )wnd;

	if( buffer && bufferSize > 0 )
		buffer[ 0 ] = '\0';
}

void Sys_PostMessage( WHANDLE wnd, unsigned int msg, unsigned int wParam, unsigned int lParam )
{
	( void )wnd;
	( void )msg;
	( void )wParam;
	( void )lParam;
}

WHANDLE Sys_CreateWindowEx( const char *windowName )
{
	( void )windowName;
	return 1;
}

void Sys_DestroyWindow( WHANDLE wnd )
{
	( void )wnd;
}

void Sys_SetCursorPos( int x, int y )
{
	( void )x;
	( void )y;
}
