// POSIX/Android implementation of VGUI's ISystem.
// Mirrors the methods used by VGUI panels without depending on Win32 shell,
// clipboard or registry APIs.
#include "system_win32.h"

#include <SDL.h>

#include <tier0/icommandline.h>
#include <tier0/platform.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "FileSystem.h"
#include "KeyValues.h"
#include "vgui_key_translation.h"
#include "vgui_internal.h"

using vgui2::ISystem;

CSystem g_System;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CSystem, ISystem, VGUI_SYSTEM_INTERFACE_VERSION, g_System );

namespace vgui2
{
vgui2::ISystem* g_pSystem = &g_System;
}

CSystem::CSystem()
{
	m_LowShift = 0;
	m_flPFreq = 1.0 / (double)SDL_GetPerformanceFrequency();
	InitializeTime();
}

CSystem::~CSystem()
{
}

void CSystem::InitializeTime()
{
	m_flPFreq = 1.0 / (double)SDL_GetPerformanceFrequency();
}

void CSystem::Shutdown()
{
	if( m_pUserConfigData )
	{
		m_pUserConfigData->deleteThis();
		m_pUserConfigData = nullptr;
	}
}

void CSystem::RunFrame()
{
	m_flFrameTime = GetCurrentTime();

	if( m_bStaticWatchForComputerUse )
	{
		int x = 0;
		int y = 0;
		vgui2::g_pInput->GetCursorPos( x, y );

		const int deltaX = m_iStaticMouseOldX - x;
		const int deltaY = m_iStaticMouseOldY - y;

		if( ( deltaX * deltaX + deltaY * deltaY ) > 2500 )
		{
			m_iStaticMouseOldX = x;
			m_iStaticMouseOldY = y;
			m_StaticLastComputerUseTime = GetTimeMillis() * 0.001;
		}
	}
}

void CSystem::ShellExecute( const char* command, const char* file )
{
	(void)command;
	(void)file;
	// Opening external applications is not supported on Android.
}

double CSystem::GetFrameTime()
{
	return m_flFrameTime;
}

double CSystem::GetCurrentTime()
{
	return (double)SDL_GetPerformanceCounter() * m_flPFreq;
}

long CSystem::GetTimeMillis()
{
	return (long)( GetCurrentTime() * 1000.0 );
}

int CSystem::GetClipboardTextCount()
{
	const char* text = SDL_GetClipboardText();
	if( !text )
		return 0;
	const int length = (int)strlen( text );
	SDL_free( (void*)text );
	return length;
}

void CSystem::SetClipboardText( const char* text, int textLen )
{
	(void)textLen;
	if( text )
		SDL_SetClipboardText( text );
}

void CSystem::SetClipboardText( const wchar_t* text, int textLen )
{
	(void)text;
	(void)textLen;
}

int CSystem::GetClipboardText( int offset, char* buf, int bufLen )
{
	if( !buf || bufLen <= 0 || offset < 0 )
		return 0;

	char* text = SDL_GetClipboardText();
	if( !text )
		return 0;

	const int length = (int)strlen( text );
	int count = length - offset;
	if( count < 0 )
		count = 0;
	if( count > bufLen )
		count = bufLen;

	memcpy( buf, text + offset, count );
	buf[ count ] = '\0';
	SDL_free( text );
	return count;
}

int CSystem::GetClipboardText( int offset, wchar_t* buf, int bufLen )
{
	if( !buf || bufLen <= 0 || offset < 0 )
		return 0;

	char* text = SDL_GetClipboardText();
	if( !text )
		return 0;

	int count = 0;
	for( int i = offset; text[ i ] && count < bufLen - 1; ++i )
		buf[ count++ ] = (wchar_t)(unsigned char)text[ i ];
	buf[ count ] = 0;
	SDL_free( text );
	return count;
}

bool CSystem::SetRegistryString( const char* key, const char* value )
{
	(void)key;
	(void)value;
	return false;
}

bool CSystem::GetRegistryString( const char* key, char* value, int valueLen )
{
	(void)key;
	if( value && valueLen > 0 )
		value[ 0 ] = '\0';
	return false;
}

bool CSystem::SetRegistryInteger( const char* key, int value )
{
	(void)key;
	(void)value;
	return false;
}

bool CSystem::GetRegistryInteger( const char* key, int& value )
{
	(void)key;
	value = 0;
	return false;
}

KeyValues* CSystem::GetUserConfigFileData( const char* dialogName, int dialogID )
{
	(void)dialogName;
	(void)dialogID;
	return m_pUserConfigData;
}

void CSystem::SetUserConfigFile( const char* fileName, const char* pathName )
{
	snprintf( m_szFileName, sizeof( m_szFileName ), "%s", fileName ? fileName : "" );
	snprintf( m_szPathID, sizeof( m_szPathID ), "%s", pathName ? pathName : "" );

	if( m_pUserConfigData )
	{
		m_pUserConfigData->deleteThis();
		m_pUserConfigData = nullptr;
	}
}

void CSystem::SaveUserConfigFile()
{
	// User configuration persistence is not implemented on Android.
}

bool CSystem::SetWatchForComputerUse( bool state )
{
	m_bStaticWatchForComputerUse = state;
	m_iStaticMouseOldX = -1;
	m_iStaticMouseOldY = -1;
	return state;
}

double CSystem::GetTimeSinceLastUse()
{
	return GetCurrentTime() - m_StaticLastComputerUseTime;
}

int CSystem::GetAvailableDrives( char* buf, int bufLen )
{
	if( buf && bufLen > 0 )
		buf[ 0 ] = '\0';
	return 0;
}

bool CSystem::CommandLineParamExists( const char* paramName )
{
	return CommandLine() && paramName ? CommandLine()->FindParm( paramName ) != 0 : false;
}

const char* CSystem::GetFullCommandLine()
{
	return CommandLine() ? CommandLine()->GetCmdLine() : "";
}

bool CSystem::GetCurrentTimeAndDate( int* year, int* month, int* dayOfWeek, int* day, int* hour, int* minute, int* second )
{
	const time_t now = time( nullptr );
	struct tm localTime;
	if( !localtime_r( &now, &localTime ) )
		return false;

	if( year ) *year = localTime.tm_year + 1900;
	if( month ) *month = localTime.tm_mon + 1;
	if( dayOfWeek ) *dayOfWeek = localTime.tm_wday;
	if( day ) *day = localTime.tm_mday;
	if( hour ) *hour = localTime.tm_hour;
	if( minute ) *minute = localTime.tm_min;
	if( second ) *second = localTime.tm_sec;
	return true;
}

double CSystem::GetFreeDiskSpace( const char* path )
{
	if( !path )
		return 0.0;

	struct statvfs info;
	if( statvfs( path, &info ) != 0 )
		return 0.0;

	return (double)info.f_bavail * (double)info.f_frsize;
}

bool CSystem::CreateShortcut( const char*, const char*, const char*, const char*, const char* )
{
	return false;
}

bool CSystem::GetShortcutTarget( const char*, char* targetPath, char* arguments, int destBufferSizes )
{
	if( targetPath && destBufferSizes > 0 ) targetPath[ 0 ] = '\0';
	if( arguments && destBufferSizes > 0 ) arguments[ 0 ] = '\0';
	return false;
}

bool CSystem::ModifyShortcutTarget( const char*, const char*, const char*, const char* )
{
	return false;
}

bool CSystem::GetCommandLineParamValue( const char* paramName, char* value, int valueBufferSize )
{
	if( !CommandLine() || !paramName || !value || valueBufferSize <= 0 )
		return false;

	const char* found = CommandLine()->ParmValue( paramName, "" );
	if( !found )
		return false;

	strncpy( value, found, valueBufferSize - 1 );
	value[ valueBufferSize - 1 ] = '\0';
	return true;
}

bool CSystem::DeleteRegistryKey( const char* keyName )
{
	(void)keyName;
	return false;
}

const char* CSystem::GetDesktopFolderPath()
{
	strncpy( m_szDesktopFolderPath, "/sdcard", sizeof( m_szDesktopFolderPath ) - 1 );
	m_szDesktopFolderPath[ sizeof( m_szDesktopFolderPath ) - 1 ] = '\0';
	return m_szDesktopFolderPath;
}

vgui2::KeyCode CSystem::KeyCode_VirtualKeyToVGUI( int keyCode )
{
	return ::KeyCode_VirtualKeyToVGUI( keyCode );
}

int CSystem::KeyCode_VGUIToVirtualKey( vgui2::KeyCode keyCode )
{
	return ::KeyCode_VGUIToVirtualKey( keyCode );
}

const char* CSystem::GetStartMenuFolderPath()
{
	return GetDesktopFolderPath();
}

const char* CSystem::GetAllUserDesktopFolderPath()
{
	return GetDesktopFolderPath();
}

const char* CSystem::GetAllUserStartMenuFolderPath()
{
	return GetDesktopFolderPath();
}
