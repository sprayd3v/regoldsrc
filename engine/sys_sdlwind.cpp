#include <cstdio>
#include <cmath>
#include <cctype>
#include <mutex>

#include "winheaders.h"

#include <SDL2/SDL.h>

#include "android_support.h"
#ifdef __ANDROID__
#include <SDL2/SDL_sensor.h>
#endif

#include "quakedef.h"
#include "client.h"

#include "vgui2/BaseUISurface.h"

#include "cdll_int.h"
//#include "gl_vidnt.h"
#include "IGame.h"
#include "qgl.h"
#include "render.h"
#include "IEngine.h"
#include "sys_getmodes.h"
#include "vgui_int.h"
#include "cd.h"
// [HL25]
#if defined( FEATURE_HL25_WEBM_PLAYER )
#include "webm_video.h"
#endif // FEATURE_HL25_WEBM_PLAYER

extern bool CS16_Menu_IsVisible( void );

static bool IsCStrikeModule( void )
{
	return !Q_stricmp( com_gamedir, "cstrike" ) || !Q_stricmp( com_gamedir, "cstrike_beta" ) || !Q_stricmp( com_gamedir, "czero" );
}



uint32 mouseCode = 0;

// Mobile gyroscope aiming. `gyro 1` enables, `gyro_sens` scales sensitivity.
cvar_t gyro = { const_cast<char*>( "gyro" ), const_cast<char*>( "0" ), FCVAR_ARCHIVE };
cvar_t gyro_sens = { const_cast<char*>( "gyro_sens" ), const_cast<char*>( "1.0" ), FCVAR_ARCHIVE };
cvar_t touch_look_sens = { const_cast<char*>( "touch_look_sens" ), const_cast<char*>( "1.0" ), FCVAR_ARCHIVE };
cvar_t touch_invert_y = { const_cast<char*>( "touch_invert_y" ), const_cast<char*>( "0" ), FCVAR_ARCHIVE };

static bool bPausedByCareer = false;

bool BUsesSDLInput()
{
	static bool s_bUseRawInput;

	s_bUseRawInput = false;

	if( BIsValveGame() ||
		strstr( g_szfullClientName, "valve/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "cstrike/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "tfc/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "dod/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "gearbox/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "bshift/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "czeror/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "czero/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "opfor/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "dmc/cl_dlls/client" ) ||
		strstr( g_szfullClientName, "richchet/cl_dlls/client" ) )
	{
		s_bUseRawInput = true;
	}

	return s_bUseRawInput;
}

void GetWindowNameFromGameDir( char* output, int outputBufferSize )
{
	FileHandle_t hLiblist = FS_Open( "liblist.gam", "rt" );

	if( hLiblist )
	{
		char line[ 512 ];

		while( !FS_EndOfFile( hLiblist ) )
		{
			*line = '\0';
			FS_ReadLine( line, sizeof( line ) - 1, hLiblist );

			if( !strnicmp( line, "game", 4 ) )
			{
				auto pszStart = strchr( line, '"' );

				if( pszStart )
				{
					auto pszEnd = strchr( pszStart + 1, '"' );

					if( pszEnd )
					{
						const int uiLength = pszEnd - pszStart;

						if( ( uiLength - 1 ) < outputBufferSize )
						{
							strncpy( output, pszStart + 1, uiLength - 1 );
							output[ uiLength - 1 ] = '\0';
						}
					}
				}
				break;
			}
		}

		FS_Close( hLiblist );
	}
}

#ifdef __ANDROID__
#include "keys.h"
#include "draw.h"
#include "gl_screen.h"
#include "vgui2/text_draw.h"

// PojavLauncher-style touch controls for gameplay:
//  - left side fixed virtual joystick (analog movement, auto-centering)
//  - anywhere else on the screen drags the view (look)
//  - rounded translucent action buttons on the right (swipe between buttons
//    switches the held action, matching ControlLayout's swipeable controls)
//  - touches in menus/GameUI are converted to synthetic mouse events
#ifdef __ANDROID__
extern int g_AndroidRenderWidth;
extern int g_AndroidRenderHeight;
#endif

namespace
{
enum class TouchRole : unsigned char
{
	None,
	Menu,
	Look,
	Button,
	Joystick,
	EditDrag,
	EditAction
};

enum TouchButton : int
{
	None = 0,
	Joystick, // layout-only entry for the square movement pad
	Fire,
	Jump,
	Use,
	Reload,
	Crouch,
	Weapon,
	Weapon1,
	Weapon2,
	Weapon3,
	Weapon4,
	Weapon5,
	Attack2,
	Menu,
	Console,
	Layout,
	Score,
	Buy,
	Gyro,
	Count
};

const int MAX_TOUCH_BUTTONS = 32;
const int MAX_CUSTOM_TOUCH_BUTTONS = MAX_TOUCH_BUTTONS - static_cast<int>( TouchButton::Count );

struct CustomTouchButtonDef
{
	char key[ 16 ];
	char label[ 20 ];
	char command[ 96 ];
	bool toggle;
};

CustomTouchButtonDef g_CustomTouchButtons[ MAX_CUSTOM_TOUCH_BUTTONS ];
int g_CustomTouchButtonCount = 0;
bool g_CustomTouchButtonsLoaded = false;
bool g_CustomTouchButtonToggled[ MAX_CUSTOM_TOUCH_BUTTONS ] = {};

struct TouchButtonRect
{
	int button;
	float x;
	float y;
	float w;
	float h;
	const char* label;
};

struct TouchJoystickLayout
{
	float cx;
	float cy;
	float radius;
};

struct TouchLayoutEntry
{
	float cx;    // normalized center X (0..1 of render width)
	float cy;    // normalized center Y (0..1 of render height)
	float size;  // square side length normalized to render height
};

struct TouchEditActionRect
{
	int action;
	float x;
	float y;
	float w;
	float h;
	const char* label;
};

enum
{
	TOUCH_EDIT_NONE = 0,
	TOUCH_EDIT_SIZE_MINUS,
	TOUCH_EDIT_SIZE_PLUS,
	TOUCH_EDIT_SAVE,
	TOUCH_EDIT_CLOSE,
};

struct TouchPoint_t
{
	SDL_FingerID id = 0;
	bool down = false;
	float startX = 0.0f;
	float startY = 0.0f;
	float x = 0.0f;
	float y = 0.0f;
	float lastX = 0.0f;
	float lastY = 0.0f;
	float joyX = 0.0f;
	float joyY = 0.0f;
	TouchRole role = TouchRole::None;
	int button = TouchButton::None;
};

TouchPoint_t g_TouchPoints[ 10 ];
int g_TouchButtonCount[ MAX_TOUCH_BUTTONS ] = {};

TouchLayoutEntry g_TouchLayout[ MAX_TOUCH_BUTTONS ];
TouchLayoutEntry g_TouchLayoutEdit[ MAX_TOUCH_BUTTONS ];
bool g_TouchLayoutReady = false;
bool g_TouchLayoutEditMode = false;
int g_TouchLayoutSelected = TouchButton::None;
float g_TouchEditDragOffsetX = 0.0f;
float g_TouchEditDragOffsetY = 0.0f;
char g_TouchLayoutStatus[ 128 ] = "";
double g_TouchLayoutStatusTime = 0.0;

const float TOUCH_JOYSTICK_DEADZONE = 0.16f;
const float TOUCH_LOOK_SCALE = 0.022f;
const float TOUCH_PI = 3.14159265358979323846f;

bool IsCustomTouchButton( int button )
{
	return button >= static_cast<int>( TouchButton::Count ) &&
		button < static_cast<int>( TouchButton::Count ) + g_CustomTouchButtonCount;
}

int CustomTouchButtonIndex( int button )
{
	return button - static_cast<int>( TouchButton::Count );
}

int TotalTouchButtons( void )
{
	return static_cast<int>( TouchButton::Count ) + g_CustomTouchButtonCount;
}

const char* TouchButtonLabel( int button )
{
	if( IsCustomTouchButton( button ) )
		return g_CustomTouchButtons[ CustomTouchButtonIndex( button ) ].label;

	switch( button )
	{
	case TouchButton::Joystick: return "MOVE";
	case TouchButton::Fire: return "FIRE";
	case TouchButton::Jump: return "JUMP";
	case TouchButton::Use: return "USE";
	case TouchButton::Reload: return "RELOAD";
	case TouchButton::Crouch: return "CROUCH";
	case TouchButton::Weapon: return "NEXT";
	case TouchButton::Weapon1: return "1";
	case TouchButton::Weapon2: return "2";
	case TouchButton::Weapon3: return "3";
	case TouchButton::Weapon4: return "4";
	case TouchButton::Weapon5: return "5";
	case TouchButton::Attack2: return "ATK2";
	case TouchButton::Menu: return "MENU";
	case TouchButton::Console: return "CONSOLE";
	case TouchButton::Layout: return "LAYOUT";
	case TouchButton::Buy: return "BUY";
	case TouchButton::Score: return "SCORE";
	case TouchButton::Gyro: return "GYRO";
	default: return "";
	}
}

const char* TouchButtonKey( int button )
{
	if( IsCustomTouchButton( button ) )
		return g_CustomTouchButtons[ CustomTouchButtonIndex( button ) ].key;

	switch( button )
	{
	case TouchButton::Joystick: return "joystick";
	case TouchButton::Fire: return "fire";
	case TouchButton::Jump: return "jump";
	case TouchButton::Use: return "use";
	case TouchButton::Reload: return "reload";
	case TouchButton::Crouch: return "crouch";
	case TouchButton::Weapon: return "weapon";
	case TouchButton::Weapon1: return "slot1";
	case TouchButton::Weapon2: return "slot2";
	case TouchButton::Weapon3: return "slot3";
	case TouchButton::Weapon4: return "slot4";
	case TouchButton::Weapon5: return "slot5";
	case TouchButton::Attack2: return "attack2";
	case TouchButton::Menu: return "menu";
	case TouchButton::Console: return "console";
	case TouchButton::Layout: return "layout";
	case TouchButton::Buy: return "buy";
	case TouchButton::Score: return "score";
	case TouchButton::Gyro: return "gyro";
	default: return "";
	}
}

void TouchButtonColor( int button, GLubyte& r, GLubyte& g, GLubyte& b )
{
	if( IsCustomTouchButton( button ) )
	{
		static const GLubyte palette[][3] =
		{
			{ 255, 170, 90 }, { 120, 230, 180 }, { 170, 170, 255 }, { 255, 130, 160 },
			{ 130, 220, 255 }, { 240, 210, 100 }, { 200, 160, 255 }, { 160, 240, 130 },
		};
		const int idx = CustomTouchButtonIndex( button ) % (int)( sizeof( palette ) / sizeof( palette[0] ) );
		r = palette[ idx ][ 0 ];
		g = palette[ idx ][ 1 ];
		b = palette[ idx ][ 2 ];
		return;
	}

	switch( button )
	{
	case TouchButton::Fire:    r = 255; g = 72;  b = 72;  break; // red
	case TouchButton::Jump:    r = 64;  g = 200; b = 255; break; // cyan
	case TouchButton::Crouch:  r = 190; g = 110; b = 255; break; // purple
	case TouchButton::Attack2: r = 255; g = 150; b = 40;  break; // orange
	case TouchButton::Use:     r = 80;  g = 230; b = 120; break; // green
	case TouchButton::Reload:  r = 245; g = 220; b = 70;  break; // yellow
	case TouchButton::Weapon:  r = 255; g = 120; b = 200; break; // pink
	case TouchButton::Weapon1: r = 255; g = 185; b = 95;  break; // orange
	case TouchButton::Weapon2: r = 130; g = 195; b = 255; break; // sky
	case TouchButton::Weapon3: r = 225; g = 225; b = 225; break; // silver
	case TouchButton::Weapon4: r = 155; g = 240; b = 165; break; // mint
	case TouchButton::Weapon5: r = 255; g = 235; b = 110; break; // gold
	case TouchButton::Console: r = 70;  g = 220; b = 210; break; // teal
	case TouchButton::Menu:    r = 130; g = 170; b = 255; break; // blue
	case TouchButton::Layout:  r = 190; g = 255; b = 90;  break; // lime
	case TouchButton::Joystick: r = 200; g = 220; b = 255; break; // light periwinkle
	case TouchButton::Buy:     r = 255; g = 200; b = 120; break; // amber
	case TouchButton::Score:   r = 255; g = 255; b = 255; break; // white
	case TouchButton::Gyro:    r = 210; g = 140; b = 255; break; // violet
	default:                   r = 245; g = 245; b = 245; break;
	}
}

int TouchToPixelX( float normalizedX, int windowWidth )
{
	return SDL_clamp( (int)( normalizedX * (float)windowWidth ), 0, windowWidth - 1 );
}

int TouchToPixelY( float normalizedY, int windowHeight )
{
	return SDL_clamp( (int)( normalizedY * (float)windowHeight ), 0, windowHeight - 1 );
}

void PushTouchMouseButton( Uint32 eventType, Uint8 button, int x, int y )
{
	SDL_Event event;
	SDL_zero( event );
	event.type = eventType;
	event.button.type = eventType;
	// BaseUISurface uses timestamp for double-click detection. Leaving it at
	// zero made every second tap an accidental double-click.
	event.button.timestamp = SDL_GetTicks();
	event.button.button = button;
	event.button.state = ( eventType == SDL_MOUSEBUTTONDOWN ) ? SDL_PRESSED : SDL_RELEASED;
	event.button.clicks = 1;
	event.button.x = x;
	event.button.y = y;
	SDL_PushEvent( &event );
}

void PushTouchMouseMotion( int x, int y )
{
	SDL_Event event;
	SDL_zero( event );
	event.type = SDL_MOUSEMOTION;
	event.motion.type = SDL_MOUSEMOTION;
	event.motion.timestamp = SDL_GetTicks();
	event.motion.x = x;
	event.motion.y = y;
	event.motion.state = SDL_GetMouseState( nullptr, nullptr );
	SDL_PushEvent( &event );
}

void SetTouchLayoutEntry( int button, float px, float py, float side, int width, int height )
{
	const int idx = button;
	if( idx <= 0 || idx >= MAX_TOUCH_BUTTONS || width <= 0 || height <= 0 )
		return;
	g_TouchLayout[idx].cx = px / (float)width;
	g_TouchLayout[idx].cy = py / (float)height;
	g_TouchLayout[idx].size = side / (float)height;
}

void TrimTouchString( char* s )
{
	if( !s )
		return;
	char* start = s;
	while( *start == ' ' || *start == '\t' )
		++start;
	if( start != s )
		memmove( s, start, strlen( start ) + 1 );
	size_t len = strlen( s );
	while( len > 0 && ( s[ len - 1 ] == ' ' || s[ len - 1 ] == '\t' || s[ len - 1 ] == '\r' || s[ len - 1 ] == '\n' ) )
		s[ --len ] = '\0';
}

bool GetAndroidConfigFile( char* out, size_t outSize, const char* filename )
{
	const char* cfg = Android_GetConfigPath();
	if( !cfg || !*cfg )
		return false;
	char dir[ 1024 ];
	snprintf( dir, sizeof( dir ), "%s", cfg );
	char* slash = strrchr( dir, '/' );
	char* backslash = strrchr( dir, '\\' );
	if( backslash && ( !slash || backslash > slash ) )
		slash = backslash;
	if( slash )
		*slash = '\0';
	else
		dir[ 0 ] = '\0';
	if( dir[ 0 ] )
		snprintf( out, outSize, "%s/%s", dir, filename );
	else
		snprintf( out, outSize, "%s", filename );
	return true;
}

void LoadCustomTouchButtons( void )
{
	if( g_CustomTouchButtonsLoaded )
		return;
	g_CustomTouchButtonsLoaded = true;
	g_CustomTouchButtonCount = 0;
	memset( g_CustomTouchButtonToggled, 0, sizeof( g_CustomTouchButtonToggled ) );

	char path[ 1200 ];
	if( !GetAndroidConfigFile( path, sizeof( path ), "touchbuttons.cfg" ) )
	{
		Android_Log( 4, "STAGE 30 TOUCH_CUSTOM no config path" );
		return;
	}
	FILE* file = fopen( path, "rb" );
	if( !file )
	{
		Android_Log( 4, "STAGE 30 TOUCH_CUSTOM no touchbuttons.cfg" );
		return;
	}

	char line[ 256 ];
	while( fgets( line, sizeof( line ), file ) && g_CustomTouchButtonCount < MAX_CUSTOM_TOUCH_BUTTONS )
	{
		char* p = line;
		while( *p == ' ' || *p == '\t' )
			++p;
		if( *p == '#' || *p == '\0' || *p == '\r' || *p == '\n' )
			continue;
		char* eol = strpbrk( p, "\r\n" );
		if( eol )
			*eol = '\0';

		// Format: Label|console command|hold|toggle
		char* sep1 = strchr( p, '|' );
		if( !sep1 )
			continue;
		*sep1++ = '\0';
		char* sep2 = strchr( sep1, '|' );
		char* mode = nullptr;
		if( sep2 )
		{
			*sep2++ = '\0';
			mode = sep2;
		}
		TrimTouchString( p );
		TrimTouchString( sep1 );
		if( mode )
			TrimTouchString( mode );
		if( !*p || !*sep1 )
			continue;

		CustomTouchButtonDef& def = g_CustomTouchButtons[ g_CustomTouchButtonCount ];
		snprintf( def.key, sizeof( def.key ), "custom%d", g_CustomTouchButtonCount + 1 );
		snprintf( def.label, sizeof( def.label ), "%s", p );
		for( char* c = def.label; *c; ++c )
			*c = (char)toupper( (unsigned char)*c );
		snprintf( def.command, sizeof( def.command ), "%s", sep1 );
		def.toggle = mode && ( !Q_stricmp( mode, "toggle" ) || !Q_stricmp( mode, "true" ) || !strcmp( mode, "1" ) );
		g_CustomTouchButtonCount++;
	}
	fclose( file );
	Android_Log( 4, "STAGE 30 TOUCH_CUSTOM loaded %d custom buttons from touchbuttons.cfg", g_CustomTouchButtonCount );
}

void InitDefaultTouchLayout( int width, int height )
{
	const float w = (float)width;
	const float h = (float)height;
	float u = height * 0.115f;
	if( u < 72.0f ) u = 72.0f;
	const float margin = height * 0.04f;
	const float gap = u * 0.16f;

	const float fireSide = u * 1.25f;
	const float midSide = u * 0.95f;
	const float smallSide = u * 0.86f;
	const float topSide = u * 0.95f;

	const float fireCx = w - margin - fireSide * 0.5f;
	const float fireCy = h - margin - fireSide * 0.5f;

	const float jumpCx = fireCx - fireSide * 0.5f - gap - midSide * 0.5f;
	const float jumpCy = h - margin - midSide * 0.5f;
	const float crouchCx = jumpCx - midSide * 0.5f - gap - midSide * 0.5f;
	const float attack2Cy = jumpCy - midSide * 0.5f - gap - midSide * 0.5f;

	const float rowCy = fireCy - fireSide * 0.5f - gap - smallSide * 0.5f;
	const float useCx = w - margin - smallSide * 0.5f;

	const float topCy = margin + topSide * 0.5f;
	const float menuCx = w - margin - topSide * 0.5f;
	const float consoleCx = menuCx - topSide - gap;
	const float layoutCx = consoleCx - topSide - gap;
	const float scoreCx = layoutCx - topSide - gap;
	const float buyCx = scoreCx - topSide - gap;
	const float gyroCx = buyCx - topSide - gap;

	const float joyRadius = u * 1.25f;
	SetTouchLayoutEntry( TouchButton::Joystick, margin + joyRadius, h - margin - joyRadius, joyRadius * 2.0f, width, height );
	SetTouchLayoutEntry( TouchButton::Score, scoreCx, topCy, topSide, width, height );
	SetTouchLayoutEntry( TouchButton::Buy, buyCx, topCy, topSide, width, height );
	SetTouchLayoutEntry( TouchButton::Gyro, gyroCx, topCy, topSide, width, height );
	SetTouchLayoutEntry( TouchButton::Fire, fireCx, fireCy, fireSide, width, height );
	SetTouchLayoutEntry( TouchButton::Jump, jumpCx, jumpCy, midSide, width, height );
	SetTouchLayoutEntry( TouchButton::Crouch, crouchCx, jumpCy, midSide, width, height );
	SetTouchLayoutEntry( TouchButton::Attack2, jumpCx, attack2Cy, midSide, width, height );
	SetTouchLayoutEntry( TouchButton::Use, useCx, rowCy, smallSide, width, height );
	SetTouchLayoutEntry( TouchButton::Reload, useCx - smallSide - gap, rowCy, smallSide, width, height );
	SetTouchLayoutEntry( TouchButton::Weapon, useCx - 2.0f * ( smallSide + gap ), rowCy, smallSide, width, height );

	// Weapon-slot quick select row (1 primary, 2 pistol, 3 knife, 4 grenade, 5 C4)
	// stacked just above the USE / RELOAD / NEXT row on the right side.
	const float slotSide = smallSide * 0.92f;
	const float slotCy = rowCy - smallSide * 0.5f - gap - slotSide * 0.5f;
	const float slotRight = w - margin - slotSide * 0.5f;
	for( int slot = 0; slot < 5; ++slot )
	{
		SetTouchLayoutEntry( static_cast<TouchButton>( static_cast<int>( TouchButton::Weapon1 ) + slot ),
			slotRight - (float)( 4 - slot ) * ( slotSide + gap ), slotCy, slotSide, width, height );
	}
	SetTouchLayoutEntry( TouchButton::Menu, menuCx, topCy, topSide, width, height );
	SetTouchLayoutEntry( TouchButton::Console, consoleCx, topCy, topSide, width, height );
	SetTouchLayoutEntry( TouchButton::Layout, layoutCx, topCy, topSide, width, height );

	// User-defined buttons default to a compact grid on the left side above
	// the movement pad. They can be dragged/resized in the Layout editor.
	if( g_CustomTouchButtonCount > 0 )
	{
		const float customSide = smallSide * 0.92f;
		const float startX = margin + customSide * 0.5f;
		const float startY = h * 0.34f;
		for( int i = 0; i < g_CustomTouchButtonCount; ++i )
		{
			const int col = i % 3;
			const int row = i / 3;
			const float cx = startX + (float)col * ( customSide + gap );
			const float cy = startY + (float)row * ( customSide + gap );
			SetTouchLayoutEntry( static_cast<int>( TouchButton::Count ) + i, cx, cy, customSide, width, height );
		}
	}
}

bool TouchLayoutLoadFile( void )
{
	FileHandle_t file = FS_OpenPathID( "touchlayout.cfg", "rb", "GAMECONFIG" );
	if( !file )
		return false;

	const unsigned int fileSize = FS_Size( file );
	if( fileSize == 0 || fileSize > 16384 )
	{
		FS_Close( file );
		return false;
	}

	char buffer[ 16385 ];
	memset( buffer, 0, sizeof( buffer ) );
	const int bytesRead = FS_Read( buffer, (int)fileSize, 1, file );
	FS_Close( file );
	if( bytesRead <= 0 )
		return false;

	int loaded = 0;
	char* line = buffer;
	while( line && *line )
	{
		char* next = strchr( line, '\n' );
		if( next )
			*next++ = '\0';
		char id[32];
		float cx = 0.0f, cy = 0.0f, size = 0.0f;
		if( sscanf( line, "%31s %f %f %f", id, &cx, &cy, &size ) == 4 )
		{
			for( int b = 1; b < TotalTouchButtons(); ++b )
			{
				if( !Q_stricmp( id, TouchButtonKey( b ) ) )
				{
					if( cx < 0.0f ) cx = 0.0f;
					if( cx > 1.0f ) cx = 1.0f;
					if( cy < 0.0f ) cy = 0.0f;
					if( cy > 1.0f ) cy = 1.0f;
					if( size < 0.04f ) size = 0.04f;
					if( size > 0.55f ) size = 0.55f;
					g_TouchLayout[b].cx = cx;
					g_TouchLayout[b].cy = cy;
					g_TouchLayout[b].size = size;
					loaded++;
					break;
				}
			}
		}
		line = next;
	}
	Android_Log( 4, "STAGE 30 TOUCH_LAYOUT loaded %d entries from touchlayout.cfg", loaded );
	return loaded > 0;
}

void TouchLayoutSaveFile( void )
{
	FileHandle_t file = FS_OpenPathID( "touchlayout.cfg", "wb", "GAMECONFIG" );
	if( !file )
	{
		Android_Log( 6, "STAGE 30 TOUCH_LAYOUT save failed (open)" );
		return;
	}

	char buffer[ 4096 ];
	int len = snprintf( buffer, sizeof( buffer ), "# regoldsrc touch layout v2\n# id centerX(0..1) centerY(0..1) size(relative to height)\n" );
	for( int b = 1; b < TotalTouchButtons() && len < (int)sizeof( buffer ) - 96; ++b )
	{
		const TouchLayoutEntry& e = g_TouchLayout[b];
		len += snprintf( buffer + len, sizeof( buffer ) - len, "%s %.5f %.5f %.5f\n",
			TouchButtonKey( b ), e.cx, e.cy, e.size );
	}
	FS_Write( buffer, len, 1, file );
	FS_Close( file );
	Android_Log( 4, "STAGE 30 TOUCH_LAYOUT saved %d bytes to touchlayout.cfg", len );
}

void TouchLayoutSetStatus( const char* text )
{
	snprintf( g_TouchLayoutStatus, sizeof( g_TouchLayoutStatus ), "%s", text );
	g_TouchLayoutStatusTime = 2.5;
}

void EnsureTouchLayout( int width, int height )
{
	if( g_TouchLayoutReady || width <= 0 || height <= 0 )
		return;
	LoadCustomTouchButtons();
	InitDefaultTouchLayout( width, height );
	TouchLayoutLoadFile();
	g_TouchLayoutReady = true;
}

void TouchLayoutBeginEdit( int width, int height )
{
	EnsureTouchLayout( width, height );
	for( int i = 0; i < TotalTouchButtons(); ++i )
		g_TouchLayoutEdit[i] = g_TouchLayout[i];
	g_TouchLayoutEditMode = true;
	g_TouchLayoutSelected = TouchButton::None;
	TouchLayoutSetStatus( "Drag MOVE or buttons, SIZE- / SIZE+ to resize, then SAVE" );
	Android_Log( 4, "STAGE 30 TOUCH_LAYOUT edit mode on" );
}

void TouchLayoutFinishEdit( bool save )
{
	if( save )
	{
		for( int i = 0; i < TotalTouchButtons(); ++i )
			g_TouchLayout[i] = g_TouchLayoutEdit[i];
		TouchLayoutSaveFile();
		TouchLayoutSetStatus( "Layout saved" );
	}
	else
	{
		TouchLayoutSetStatus( "Layout closed (not saved)" );
	}
	g_TouchLayoutEditMode = false;
	g_TouchLayoutSelected = TouchButton::None;
	Android_Log( 4, "STAGE 30 TOUCH_LAYOUT edit mode off save=%d", save ? 1 : 0 );
}

int GetTouchButtons( TouchButtonRect* out, int maxCount, int width, int height )
{
	EnsureTouchLayout( width, height );
	int count = 0;
	const TouchLayoutEntry* layout = g_TouchLayoutEditMode ? g_TouchLayoutEdit : g_TouchLayout;
	for( int b = static_cast<int>( TouchButton::Fire ); b < TotalTouchButtons() && count < maxCount; ++b )
	{
		const TouchLayoutEntry& e = layout[b];
		const float side = e.size * (float)height;
		const float cx = e.cx * (float)width;
		const float cy = e.cy * (float)height;
		out[count].button = b;
		out[count].x = cx - side * 0.5f;
		out[count].y = cy - side * 0.5f;
		out[count].w = side;
		out[count].h = side;
		out[count].label = TouchButtonLabel( b );
		count++;
	}
	return count;
}

int GetTouchEditActions( TouchEditActionRect* out, int maxCount, int width, int height )
{
	float u = height * 0.115f;
	if( u < 72.0f ) u = 72.0f;
	const float side = u * 0.85f;
	const float gap = u * 0.14f;
	const float margin = height * 0.04f;
	const float total = 4.0f * side + 3.0f * gap;
	const float x0 = ( (float)width - total ) * 0.5f;
	const float y = (float)height - margin - side;

	TouchEditActionRect actions[] =
	{
		{ TOUCH_EDIT_SIZE_MINUS, x0, y, side, side, "SIZE-" },
		{ TOUCH_EDIT_SIZE_PLUS, x0 + side + gap, y, side, side, "SIZE+" },
		{ TOUCH_EDIT_SAVE, x0 + 2.0f * ( side + gap ), y, side, side, "SAVE" },
		{ TOUCH_EDIT_CLOSE, x0 + 3.0f * ( side + gap ), y, side, side, "CLOSE" },
	};
	const int count = (int)( sizeof( actions ) / sizeof( actions[ 0 ] ) );
	const int result = count < maxCount ? count : maxCount;
	for( int i = 0; i < result; ++i )
		out[i] = actions[i];
	return result;
}

void GetTouchJoystickLayout( TouchJoystickLayout& out, int width, int height )
{
	EnsureTouchLayout( width, height );
	const TouchLayoutEntry* layout = g_TouchLayoutEditMode ? g_TouchLayoutEdit : g_TouchLayout;
	const TouchLayoutEntry& e = layout[ static_cast<int>( TouchButton::Joystick ) ];
	out.radius = e.size * (float)height * 0.5f;
	out.cx = e.cx * (float)width;
	out.cy = e.cy * (float)height;
}

bool TouchPointInRect( float px, float py, const TouchButtonRect& r )
{
	return px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h;
}

int HitTestTouchButton( float normalizedX, float normalizedY, int width, int height )
{
	const float px = normalizedX * (float)width;
	const float py = normalizedY * (float)height;

	TouchButtonRect buttons[ MAX_TOUCH_BUTTONS ];
	const int count = GetTouchButtons( buttons, MAX_TOUCH_BUTTONS, width, height );
	for( int i = 0; i < count; ++i )
	{
		if( TouchPointInRect( px, py, buttons[ i ] ) )
			return buttons[ i ].button;
	}

	return TouchButton::None;
}

bool HitTestTouchJoystick( float normalizedX, float normalizedY, int width, int height )
{
	TouchJoystickLayout joy;
	GetTouchJoystickLayout( joy, width, height );
	const float px = normalizedX * (float)width;
	const float py = normalizedY * (float)height;
	const float dx = px - joy.cx;
	const float dy = py - joy.cy;
	const float half = joy.radius;
	return fabsf( dx ) <= half && fabsf( dy ) <= half;
}

void UpdateTouchJoystickVector( TouchPoint_t& point, int width, int height )
{
	TouchJoystickLayout joy;
	GetTouchJoystickLayout( joy, width, height );
	const float maxOffset = joy.radius * 0.62f;
	float dx = point.x * (float)width - joy.cx;
	float dy = point.y * (float)height - joy.cy;
	const float len = sqrtf( dx * dx + dy * dy );
	if( len > maxOffset && len > 0.0f )
	{
		dx = dx * ( maxOffset / len );
		dy = dy * ( maxOffset / len );
	}
	float nx = dx / maxOffset;
	float ny = dy / maxOffset;

	const float mag = sqrtf( nx * nx + ny * ny );
	if( mag <= TOUCH_JOYSTICK_DEADZONE )
	{
		point.joyX = 0.0f;
		point.joyY = 0.0f;
		return;
	}
	const float scale = ( mag - TOUCH_JOYSTICK_DEADZONE ) / ( 1.0f - TOUCH_JOYSTICK_DEADZONE );
	nx = nx / mag * scale;
	ny = ny / mag * scale;
	point.joyX = nx;
	point.joyY = ny;
}

void ReleaseAllTouchButtons( void );

void SendTouchButtonState( int button, bool down )
{
	if( !eng )
		return;

	switch( button )
	{
	case TouchButton::Fire:
		// GoldSrc/HLSDK mouse state bits: bit0 = MOUSE1 (left/fire),
		// bit1 = MOUSE2 (right/+attack2), bit2 = MOUSE3 (middle).
		if( down )
			mouseCode |= ( 1 << 0 );
		else
			mouseCode &= ~( 1 << 0 );
		eng->TrapMouse_Event( mouseCode, down );
		break;

	case TouchButton::Attack2:
		if( down )
			mouseCode |= ( 1 << 1 );
		else
			mouseCode &= ~( 1 << 1 );
		eng->TrapMouse_Event( mouseCode, down );
		break;

	case TouchButton::Jump:
		eng->TrapKey_Event( K_SPACE, down );
		break;

	case TouchButton::Use:
		eng->TrapKey_Event( 'e', down );
		break;

	case TouchButton::Reload:
		eng->TrapKey_Event( 'r', down );
		break;

	case TouchButton::Crouch:
		eng->TrapKey_Event( K_CTRL, down );
		break;

	case TouchButton::Weapon:
		// Default GoldSrc binding for mouse wheel down is invnext. Trigger on
		// press only; there is no held state for a wheel notch.
		if( down )
		{
			eng->TrapKey_Event( K_MWHEELDOWN, true );
			eng->TrapKey_Event( K_MWHEELDOWN, false );
		}
		break;

	case TouchButton::Weapon1:
	case TouchButton::Weapon2:
	case TouchButton::Weapon3:
	case TouchButton::Weapon4:
	case TouchButton::Weapon5:
		// Number keys select weapon slots in Counter-Strike:
		// 1 primary, 2 pistol, 3 knife, 4 grenade, 5 C4/bomb.
		if( down )
		{
			const int key = '1' + ( static_cast<int>( button ) - static_cast<int>( TouchButton::Weapon1 ) );
			eng->TrapKey_Event( key, true );
			eng->TrapKey_Event( key, false );
		}
		break;

	case TouchButton::Menu:
		if( down )
		{
			// Do not leave fire/jump/use latched while the GameUI menu opens.
			ReleaseAllTouchButtons();
			eng->TrapKey_Event( K_ESCAPE, true );
			eng->TrapKey_Event( K_ESCAPE, false );
		}
		break;

	case TouchButton::Console:
		if( down )
		{
			// Toggle the VGUI2 developer console. Opening it also brings up the
			// Android soft keyboard and focuses the console input line; closing it
			// hides the keyboard again.
			ReleaseAllTouchButtons();
			const bool wasVisible = VGuiWrap2_IsConsoleVisible() != 0;
			if( wasVisible )
				VGuiWrap2_HideConsole();
			else
				VGuiWrap2_ShowConsole();

			if( !wasVisible )
				SDL_StartTextInput();
			else
				SDL_StopTextInput();
		}
		break;

	case TouchButton::Buy:
		if( down )
		{
			// Counter-Strike: ask the server to open the buy menu. The server
			// replies with VGUIMenu which opens the engine CS menu panel.
			if( !Q_stricmp( com_gamedir, "cstrike" ) || !Q_stricmp( com_gamedir, "cstrike_beta" ) || !Q_stricmp( com_gamedir, "czero" ) )
				Cmd_ExecuteString( const_cast<char*>( "buy" ), src_command );
		}
		break;

	case TouchButton::Score:
		// Hold-to-view scoreboard. The client module registers +showscores /
		// -showscores through pfnAddCommand, so execute them directly instead
		// of relying on the TAB key binding.
		Cmd_ExecuteString( const_cast<char*>( down ? "+showscores" : "-showscores" ), src_command );
		break;

	case TouchButton::Gyro:
		if( down )
		{
			const bool enable = gyro.value <= 0.5f;
			Cvar_SetValue( const_cast<char*>( "gyro" ), enable ? 1.0f : 0.0f );
			TouchLayoutSetStatus( enable ? "Gyroscope ON" : "Gyroscope OFF" );
			Android_Log( 4, "STAGE 30 GYRO button toggle=%d", enable ? 1 : 0 );
		}
		break;

	case TouchButton::Layout:
		if( down )
		{
			ReleaseAllTouchButtons();
			ClientDLL_IN_ClientMoveEvent( 0.0f, 0.0f );
			int layoutW = glwidth;
			int layoutH = glheight;
			if( layoutW <= 0 || layoutH <= 0 )
			{
				if( g_AndroidRenderWidth > 0 && g_AndroidRenderHeight > 0 )
				{
					layoutW = g_AndroidRenderWidth;
					layoutH = g_AndroidRenderHeight;
				}
				else
				{
					layoutW = 1280;
					layoutH = 720;
				}
			}
			TouchLayoutBeginEdit( layoutW, layoutH );
		}
		break;

	default:
		if( IsCustomTouchButton( button ) )
		{
			const CustomTouchButtonDef& def = g_CustomTouchButtons[ CustomTouchButtonIndex( button ) ];
			const int customIndex = CustomTouchButtonIndex( button );
			char cmd[ 160 ];

			if( def.toggle )
			{
				if( !down )
					break;
				const bool nowOn = !g_CustomTouchButtonToggled[ customIndex ];
				g_CustomTouchButtonToggled[ customIndex ] = nowOn;
				if( def.command[ 0 ] == '+' )
					snprintf( cmd, sizeof( cmd ), "%c%s\n", nowOn ? '+' : '-', def.command + 1 );
				else
				{
					if( !nowOn )
						break;
					snprintf( cmd, sizeof( cmd ), "%s\n", def.command );
				}
				Cbuf_AddText( cmd );
				char status[ 96 ];
				snprintf( status, sizeof( status ), "%s %s", def.label, nowOn ? "ON" : "OFF" );
				TouchLayoutSetStatus( status );
			}
			else
			{
				if( down )
				{
					snprintf( cmd, sizeof( cmd ), "%s\n", def.command );
					Cbuf_AddText( cmd );
				}
				else if( def.command[ 0 ] == '+' )
				{
					snprintf( cmd, sizeof( cmd ), "-%s\n", def.command + 1 );
					Cbuf_AddText( cmd );
				}
			}
		}
		break;
	}
}

bool IsInstantTouchButton( int button )
{
	if( IsCustomTouchButton( button ) )
	{
		const CustomTouchButtonDef& def = g_CustomTouchButtons[ CustomTouchButtonIndex( button ) ];
		// Toggles and one-shot commands only fire on press. Commands starting
		// with '+' are held (press sends +cmd, release sends -cmd).
		return def.toggle || def.command[ 0 ] != '+';
	}
	return button == TouchButton::Menu || button == TouchButton::Console || button == TouchButton::Layout || button == TouchButton::Buy
		|| button == TouchButton::Gyro
		|| button == TouchButton::Weapon1 || button == TouchButton::Weapon2 || button == TouchButton::Weapon3
		|| button == TouchButton::Weapon4 || button == TouchButton::Weapon5;
}

void PressTouchButton( int button )
{
	if( button == TouchButton::None || button < 0 || button >= MAX_TOUCH_BUTTONS )
		return;

	const int index = button;
	if( IsInstantTouchButton( button ) )
	{
		SendTouchButtonState( button, true );
		return;
	}

	if( g_TouchButtonCount[ index ]++ == 0 )
		SendTouchButtonState( button, true );
}

void ReleaseTouchButton( int button )
{
	if( button == TouchButton::None || button < 0 || button >= MAX_TOUCH_BUTTONS || IsInstantTouchButton( button ) )
		return;

	const int index = button;
	if( g_TouchButtonCount[ index ] > 0 && --g_TouchButtonCount[ index ] == 0 )
		SendTouchButtonState( button, false );
}

void ReleaseAllTouchButtons( void )
{
	for( int i = 1; i < TotalTouchButtons(); ++i )
	{
		while( g_TouchButtonCount[ i ] > 0 )
			ReleaseTouchButton( i );
	}
	// Also release any latched custom toggle "+cmd" buttons so opening a menu
	// or losing focus cannot leave the player stuck crouched or walking.
	for( int i = 0; i < g_CustomTouchButtonCount; ++i )
	{
		if( !g_CustomTouchButtonToggled[ i ] )
			continue;
		g_CustomTouchButtonToggled[ i ] = false;
		const CustomTouchButtonDef& def = g_CustomTouchButtons[ i ];
		if( def.toggle && def.command[ 0 ] == '+' )
		{
			char cmd[ 160 ];
			snprintf( cmd, sizeof( cmd ), "-%s\n", def.command + 1 );
			Cbuf_AddText( cmd );
		}
	}
}

void ApplyTouchLook( TouchPoint_t& point, int windowWidth, int windowHeight )
{
	const float dx = ( point.x - point.lastX ) * (float)windowWidth;
	const float dy = ( point.y - point.lastY ) * (float)windowHeight;
	if( dx != 0.0f || dy != 0.0f )
	{
		float sens = touch_look_sens.value;
		if( sens <= 0.0f )
			sens = 1.0f;
		const float yScale = touch_invert_y.value > 0.0f ? -1.0f : 1.0f;
		ClientDLL_IN_ClientLookEvent( -dx * TOUCH_LOOK_SCALE * sens,
			dy * TOUCH_LOOK_SCALE * sens * yScale );
	}

	point.lastX = point.x;
	point.lastY = point.y;
}

bool HasActiveJoystick( const TouchPoint_t* exclude = nullptr )
{
	for( int i = 0; i < 10; ++i )
	{
		const TouchPoint_t& other = g_TouchPoints[ i ];
		if( &other != exclude && other.down && other.role == TouchRole::Joystick )
			return true;
	}
	return false;
}

void UpdateTouchMovement( void )
{
	if( g_TouchLayoutEditMode )
		return;
	// IN_ClientMoveEvent only accumulates samples; the client resolves the
	// accumulated move once per frame and clears it. Re-send the held joystick
	// vector every frame for continuous movement.
	for( int i = 0; i < 10; ++i )
	{
		const TouchPoint_t& point = g_TouchPoints[ i ];
		if( point.down && point.role == TouchRole::Joystick )
		{
			ClientDLL_IN_ClientMoveEvent( -point.joyY, point.joyX );
			return;
		}
	}
}

void ReleaseTouchPoint( TouchPoint_t& point )
{
	if( !point.down )
		return;

	if( point.role == TouchRole::Joystick && !HasActiveJoystick( &point ) )
		ClientDLL_IN_ClientMoveEvent( 0.0f, 0.0f );
	else if( point.role == TouchRole::Button )
		ReleaseTouchButton( point.button );

	point.down = false;
	point.id = 0;
	point.role = TouchRole::None;
	point.button = TouchButton::None;
	point.joyX = 0.0f;
	point.joyY = 0.0f;
}

void ReleaseAllTouchPoints()
{
	for( int i = 0; i < 10; ++i )
	{
		if( g_TouchPoints[ i ].down )
			ReleaseTouchPoint( g_TouchPoints[ i ] );
	}
	ReleaseAllTouchButtons();
}

void DrawTouchCircle( float cx, float cy, float radius, GLubyte r, GLubyte g, GLubyte b, GLubyte a )
{
	const int segments = 28;
	qglColor4ub( r, g, b, a );
	qglBegin( GL_TRIANGLE_FAN );
	qglVertex2f( cx, cy );
	for( int i = 0; i <= segments; ++i )
	{
		const float angle = (float)i * ( 2.0f * TOUCH_PI ) / (float)segments;
		qglVertex2f( cx + cosf( angle ) * radius, cy + sinf( angle ) * radius );
	}
	qglEnd();
}

void DrawTouchRoundedRect( float x, float y, float w, float h, float radius,
	GLubyte r, GLubyte g, GLubyte b, GLubyte a )
{
	float cr = radius;
	if( cr > w * 0.5f ) cr = w * 0.5f;
	if( cr > h * 0.5f ) cr = h * 0.5f;
	if( cr < 0.0f ) cr = 0.0f;

	qglColor4ub( r, g, b, a );
	qglBegin( GL_TRIANGLE_FAN );
	qglVertex2f( x + w * 0.5f, y + h * 0.5f );

	if( cr <= 0.5f )
	{
		qglVertex2f( x, y );
		qglVertex2f( x + w, y );
		qglVertex2f( x + w, y + h );
		qglVertex2f( x, y + h );
	}
	else
	{
		const float centers[4][2] =
		{
			{ x + cr, y + cr },
			{ x + w - cr, y + cr },
			{ x + w - cr, y + h - cr },
			{ x + cr, y + h - cr },
		};
		const float startAngles[4] = { TOUCH_PI, -0.5f * TOUCH_PI, 0.0f, 0.5f * TOUCH_PI };
		const int stepsPerCorner = 5;
		for( int c = 0; c < 4; ++c )
		{
			for( int i = 0; i <= stepsPerCorner; ++i )
			{
				const float angle = startAngles[ c ] +
					( (float)i / (float)stepsPerCorner ) * ( 0.5f * TOUCH_PI );
				qglVertex2f( centers[ c ][ 0 ] + cosf( angle ) * cr,
					centers[ c ][ 1 ] + sinf( angle ) * cr );
			}
		}
	}

	qglEnd();
}
} // namespace

void DrawTouchRect( float x, float y, float w, float h, GLubyte r, GLubyte g, GLubyte b, GLubyte a )
{
	qglColor4ub( r, g, b, a );
	qglBegin( GL_QUADS );
	qglVertex2f( x, y );
	qglVertex2f( x + w, y );
	qglVertex2f( x + w, y + h );
	qglVertex2f( x, y + h );
	qglEnd();
}

void DrawTouchRectOutline( float x, float y, float w, float h, float thickness,
	GLubyte r, GLubyte g, GLubyte b, GLubyte a )
{
	if( thickness < 1.0f ) thickness = 1.0f;
	DrawTouchRect( x, y, w, thickness, r, g, b, a );
	DrawTouchRect( x, y + h - thickness, w, thickness, r, g, b, a );
	DrawTouchRect( x, y + thickness, thickness, h - thickness * 2.0f, r, g, b, a );
	DrawTouchRect( x + w - thickness, y + thickness, thickness, h - thickness * 2.0f, r, g, b, a );
}

void Android_DrawTouchControls( void )
{
	if( cls.state != ca_active || cls.signon != SIGNONS )
		return;

	const bool consoleVisible = VGuiWrap2_IsConsoleVisible() != 0;
	const bool gameplay = key_dest == key_game && !VGuiWrap2_IsGameUIVisible() && !CS16_Menu_IsVisible();
	const bool editMode = g_TouchLayoutEditMode;
	if( !gameplay && !consoleVisible )
		return;

	const int width = glwidth;
	const int height = glheight;
	if( width <= 0 || height <= 0 )
		return;

	TouchButtonRect buttons[ MAX_TOUCH_BUTTONS ];
	const int count = GetTouchButtons( buttons, MAX_TOUCH_BUTTONS, width, height );
	TouchJoystickLayout joy;
	GetTouchJoystickLayout( joy, width, height );

	// HUD orthographic state is active here (GLBeginHud was called by
	// SCR_UpdateScreen).
	qglDisable( GL_TEXTURE_2D );
	qglEnable( GL_BLEND );
	qglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
	qglDisable( GL_DEPTH_TEST );
	qglDisable( GL_CULL_FACE );
	qglDisable( GL_ALPHA_TEST );

	float baseThickness = height * 0.004f;
	if( baseThickness < 2.0f ) baseThickness = 2.0f;

	// Square movement pad (outline only, draggable/resizable in layout edit mode).
	{
		float joyOffsetX = 0.0f;
		float joyOffsetY = 0.0f;
		bool joyActive = false;
		if( gameplay && !editMode )
		{
			for( int i = 0; i < 10; ++i )
			{
				const TouchPoint_t& point = g_TouchPoints[ i ];
				if( point.down && point.role == TouchRole::Joystick )
				{
					const float maxOffset = joy.radius * 0.62f;
					joyOffsetX = point.joyX * maxOffset;
					joyOffsetY = point.joyY * maxOffset;
					joyActive = true;
					break;
				}
			}
		}
		const float side = joy.radius * 2.0f;
		const float jx = joy.cx - joy.radius;
		const float jy = joy.cy - joy.radius;
		GLubyte jr = 200, jg = 220, jb = 255;
		TouchButtonColor( TouchButton::Joystick, jr, jg, jb );
		const bool joySelected = editMode && g_TouchLayoutSelected == TouchButton::Joystick;
		if( joySelected ) { jr = 255; jg = 255; jb = 255; }
		DrawTouchRectOutline( jx, jy, side, side, ( joySelected || joyActive ) ? baseThickness * 2.0f : baseThickness, jr, jg, jb, 235 );
		const float knobSide = side * 0.42f;
		const float kx = joy.cx + joyOffsetX - knobSide * 0.5f;
		const float ky = joy.cy + joyOffsetY - knobSide * 0.5f;
		DrawTouchRect( kx, ky, knobSide, knobSide, jr, jg, jb, 36 );
		DrawTouchRectOutline( kx, ky, knobSide, knobSide, baseThickness, jr, jg, jb, joyActive ? 255 : 210 );
	}

	// Square, colored, outline-only touch buttons.
	for( int i = 0; i < count; ++i )
	{
		const TouchButtonRect& b = buttons[ i ];
		if( !gameplay && b.button != TouchButton::Console )
			continue;
		const bool pressed = ( editMode && b.button == g_TouchLayoutSelected )
			|| ( b.button == TouchButton::Console && consoleVisible && !editMode )
			|| g_TouchButtonCount[ static_cast<int>( b.button ) ] > 0;
		GLubyte r = 245, g = 245, bl = 245;
		TouchButtonColor( b.button, r, g, bl );
		const float thickness = pressed ? baseThickness * 2.0f : baseThickness;
		DrawTouchRectOutline( b.x, b.y, b.w, b.h, thickness,
			pressed ? 255 : r, pressed ? 255 : g, pressed ? 255 : bl, 240 );
	}

	const unsigned int font = static_cast<unsigned int>( VGUI2_GetConsoleFont() );
	const int fontTall = VGUI2_GetFontTall( font );

	qglEnable( GL_TEXTURE_2D );
	qglColor4ub( 255, 255, 255, 255 );
	for( int i = 0; i < count; ++i )
	{
		const TouchButtonRect& b = buttons[ i ];
		if( !gameplay && b.button != TouchButton::Console )
			continue;
		const bool pressed = ( editMode && b.button == g_TouchLayoutSelected )
			|| ( b.button == TouchButton::Console && consoleVisible && !editMode )
			|| g_TouchButtonCount[ static_cast<int>( b.button ) ] > 0;
		GLubyte r = 245, g = 245, bl = 245;
		TouchButtonColor( b.button, r, g, bl );
		if( pressed ) { r = 255; g = 255; bl = 255; }
		const int textWidth = Draw_StringLen( b.label, font );
		const int textX = (int)( b.x + ( b.w - (float)textWidth ) * 0.5f );
		const int textY = (int)( b.y + ( b.h - (float)fontTall ) * 0.5f );
		Draw_SetTextColor( r / 255.0f, g / 255.0f, bl / 255.0f );
		Draw_String( textX, textY, const_cast<char*>( b.label ) );
	}

	if( editMode )
	{
		GLubyte r = 200, g = 220, bl = 255;
		TouchButtonColor( TouchButton::Joystick, r, g, bl );
		if( g_TouchLayoutSelected == TouchButton::Joystick ) { r = 255; g = 255; bl = 255; }
		const char* joyLabel = TouchButtonLabel( TouchButton::Joystick );
		const int textWidth = Draw_StringLen( joyLabel, font );
		Draw_SetTextColor( r / 255.0f, g / 255.0f, bl / 255.0f );
		Draw_String( (int)( joy.cx - textWidth * 0.5f ), (int)( joy.cy - fontTall * 0.5f ), const_cast<char*>( joyLabel ) );

		TouchEditActionRect actions[ 4 ];
		const int actionCount = GetTouchEditActions( actions, 4, width, height );
		qglDisable( GL_TEXTURE_2D );
		for( int a = 0; a < actionCount; ++a )
		{
			const TouchEditActionRect& act = actions[ a ];
			GLubyte r = 245, g = 245, bl = 245;
			if( act.action == TOUCH_EDIT_SAVE ) { r = 90; g = 240; bl = 120; }
			else if( act.action == TOUCH_EDIT_CLOSE ) { r = 255; g = 90; bl = 90; }
			else { r = 255; g = 210; bl = 90; }
			DrawTouchRectOutline( act.x, act.y, act.w, act.h, baseThickness, r, g, bl, 245 );
		}
		qglEnable( GL_TEXTURE_2D );
		for( int a = 0; a < actionCount; ++a )
		{
			const TouchEditActionRect& act = actions[ a ];
			GLubyte r = 245, g = 245, bl = 245;
			if( act.action == TOUCH_EDIT_SAVE ) { r = 90; g = 240; bl = 120; }
			else if( act.action == TOUCH_EDIT_CLOSE ) { r = 255; g = 90; bl = 90; }
			else { r = 255; g = 210; bl = 90; }
			const int textWidth = Draw_StringLen( act.label, font );
			const int textX = (int)( act.x + ( act.w - (float)textWidth ) * 0.5f );
			const int textY = (int)( act.y + ( act.h - (float)fontTall ) * 0.5f );
			Draw_SetTextColor( r / 255.0f, g / 255.0f, bl / 255.0f );
			Draw_String( textX, textY, const_cast<char*>( act.label ) );
		}
		qglDisable( GL_TEXTURE_2D );
	}

	qglEnable( GL_TEXTURE_2D );
	if( g_TouchLayoutStatus[0] && ( editMode || g_TouchLayoutStatusTime > 0.0 ) )
	{
		const int textWidth = Draw_StringLen( g_TouchLayoutStatus, font );
		Draw_SetTextColor( 1.0f, 1.0f, 0.75f );
		Draw_String( ( width - textWidth ) / 2, (int)( height * 0.02f ), g_TouchLayoutStatus );
	}
	if( g_TouchLayoutStatusTime > 0.0 )
		g_TouchLayoutStatusTime -= 0.016;

	qglEnable( GL_DEPTH_TEST );
	qglEnable( GL_CULL_FACE );
	qglEnable( GL_ALPHA_TEST );
	qglDisable( GL_BLEND );
	qglEnable( GL_TEXTURE_2D );
	qglColor4f( 1.0f, 1.0f, 1.0f, 1.0f );
}
#endif // __ANDROID__

class CGame final : public IGame
{
public:
	CGame() = default;
	~CGame() = default;

	bool Init( void *pvInstance ) override;
	bool Shutdown() override;

	bool CreateGameWindow() override;
	void SleepUntilInput( int time ) override;

	void* GetMainWindow() override;
	void** GetMainWindowAddress() override;

	void SetWindowXY( int x, int y ) override;
	void SetWindowSize( int w, int h ) override;
	void GetWindowRect( int* x, int* y, int* w, int* h ) override;

	bool IsActiveApp() override;
	bool IsMultiplayer() override;

	void PlayStartupVideos() override;
	void PlayAVIAndWait( const char *fileName ) override;

	void SetCursorVisible( bool bState ) override;

	bool OnlyLegacyRender(void) override;

	void SetActiveApp( bool active );

	void AppActivate( bool fActive );

	void ClearScreen();

private:
	bool m_bActiveApp = true;

	SDL_Window* m_hSDLWindow = nullptr;
	SDL_GLContext m_hSDLGLContext = nullptr;
	SDL_Renderer* m_hSDLRenderer = nullptr;
	bool m_bCreatedRenderer = false;

	bool m_bExpectSyntheticMouseMotion = false;
	int m_nMouseTargetX = 0;
	int m_nMouseTargetY = 0;

	int m_nWarpDelta = 0;

	bool m_bCursorVisible = true;

	int m_x = 0;
	int m_y = 0;

	int m_width = 0;
	int m_height = 0;

	bool m_bMultiplayer = false;

	// HL25
	bool m_bLegacyRender = false;
};

namespace
{
static CGame g_Game;
}

IGame* game = &g_Game;

bool CGame::Init( void *pvInstance )
{
	return true;
}

bool CGame::Shutdown()
{
#ifdef __ANDROID__
	ReleaseAllTouchPoints();
#endif

	if (m_hSDLRenderer && m_bCreatedRenderer)
		SDL_DestroyRenderer(this->m_hSDLRenderer);

	m_hSDLRenderer = NULL;

	SDL_DestroyWindow( m_hSDLWindow );
	m_hSDLWindow = nullptr;
	SDL_Quit();

	return true;
}

void SDL_SetAttributes(bool tryNewCtx)
{
	SDL_InitSubSystem(SDL_INIT_EVERYTHING);

#ifdef __ANDROID__
	// Android only exposes OpenGL ES. The renderer uses the fixed-function
	// GLES1 entry points loaded in qgl.cpp (glBegin/glEnd/etc.), so requesting
	// an ES 2.0 context would leave those pointers null. Force a GLES1 context.
	tryNewCtx = false;
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 1 );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 0 );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES );
	SDL_SetHint( SDL_HINT_TOUCH_MOUSE_EVENTS, "0" );
	SDL_SetHint( SDL_HINT_MOUSE_TOUCH_EVENTS, "0" );
#endif

	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 1);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 4);
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 4);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 4);
	SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);

#ifndef __ANDROID__
	// Android EGL configs with 4x MSAA do not exist on every device and the
	// engine renders directly into the default framebuffer on Android (the
	// scaled/MSAA FBO path is disabled), so do not require a multisampled
	// config. Requesting it could silently fall back to a config without a
	// usable depth buffer.
	if (videomode->IsWindowedMode())
	{
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
	}
#endif

	if (tryNewCtx)
	{
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 2);
	}
}

bool CGame::CreateGameWindow()
{
#ifdef _WIN32
	{
		typedef BOOL ( WINAPI *PFN_SetProcessDpiAwarenessContext )( HANDLE );
		typedef HRESULT ( WINAPI *PFN_SetProcessDpiAwareness )( int );

		PFN_SetProcessDpiAwarenessContext pSetDpiCtx = ( PFN_SetProcessDpiAwarenessContext )GetProcAddress( GetModuleHandleA( "user32.dll" ), "SetProcessDpiAwarenessContext" );
		BOOL bOk = pSetDpiCtx ? pSetDpiCtx( ( HANDLE )-4 ) : FALSE;

		if ( !bOk )
		{
			PFN_SetProcessDpiAwareness pSetDpi = ( PFN_SetProcessDpiAwareness )GetProcAddress( GetModuleHandleA( "shcore.dll" ), "SetProcessDpiAwareness" );

			if ( pSetDpi )
				pSetDpi( 2 );
		}
	}
#endif

	SDL_SetHint( SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2" );

	if( COM_CheckParm( const_cast<char*>("-noontop") ) )
		SDL_SetHint( "SDL_ALLOW_TOPMOST", "0" );

//	SDL_SetHint( "SDL_VIDEO_X11_XRANDR", "1" );
//	SDL_SetHint( "SDL_VIDEO_X11_XVIDMODE", "1" );

	SDL_InitSubSystem( SDL_INIT_EVERYTHING );
	SDL_SetAttributes(true);

	char gameWindowName[ 512 ];
	strcpy( gameWindowName, "Half-Life" );

	//Check if liblist overrides the window title.
	GetWindowNameFromGameDir( gameWindowName, sizeof( gameWindowName ) );

	// no SDL_WINDOW_RESIZABLE since HL25
	Uint32 uiFlags = SDL_WINDOW_HIDDEN
#if defined(GLQUAKE)
		| SDL_WINDOW_OPENGL
#endif
		;

	if( COM_CheckParm( const_cast<char*>("-noborder") ) )
		uiFlags |= SDL_WINDOW_BORDERLESS;

	m_hSDLWindow = SDL_CreateWindow( gameWindowName, 0, 0, 640, 480, uiFlags );

	if( !m_hSDLWindow )
	{
		//Try 16 bit color depth.
		SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 16 );
		SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 3 );
		SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 3 );
		SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 3 );
		m_hSDLWindow = SDL_CreateWindow( gameWindowName, 0, 0, 640, 480, uiFlags );

		if( !m_hSDLWindow )
			Sys_Error( "Failed to create SDL Window" );
	}

	byte* buffer = ( byte* ) malloc( 512 * 512 );
	int width, height;
	if( LoadTGA( const_cast<char*>("game.tga"), buffer, 512 * 512, &width, &height ) )
	{
		//Flip the image vertically.
		// UPD HL25: not needed since valve provided truecolor version of game.tga
#if !defined( FEATURE_HL25 )
		byte* bufferline = ( byte* ) malloc( 4 * width );

		for( int i = 0; i < height / 2; ++i )
		{
			memcpy( bufferline, &buffer[ width * i * 4 ], width * 4 );
			memcpy( &buffer[ width * i * 4 ], &buffer[ width * ( height - i - 1 ) * 4 ], width * 4 );
			memcpy( &buffer[ width * ( height - i - 1 ) * 4 ], bufferline, width * 4 );
		}

		free( bufferline );
#endif // !FEATURE_HL25

		SDL_Surface* pSurface = SDL_CreateRGBSurfaceFrom( buffer, width, height, 32, 4 * width, 0xFF, 0xFF << 8, 0xFF << 16, 0xFF << 24 );
	
		if( pSurface )
		{
			SDL_SetWindowIcon( m_hSDLWindow, pSurface );
			SDL_FreeSurface( pSurface );
		}
	}

	free( buffer );

	SDL_ShowWindow( m_hSDLWindow );
	// HL25
#ifndef __ANDROID__
	// On Android the soft keyboard is opened on demand (CONSOLE button, console
	// input tap, chat) instead of popping up over the game at startup.
	SDL_StartTextInput();
#endif

	m_bCreatedRenderer = false;

#if !defined(GLQUAKE)
	m_hSDLRenderer = SDL_GetRenderer(m_hSDLWindow);
	if (m_hSDLRenderer == NULL)
		m_hSDLRenderer = SDL_CreateRenderer(m_hSDLWindow, -1, 0);

	if (m_hSDLRenderer != NULL)
	{
		m_bCreatedRenderer = true;
		ClearScreen();
	}
#endif

#if defined(GLQUAKE)
#ifdef __ANDROID__
	// Android's SDL video backend only supports one EGL surface/window. The
	// desktop fallback below intentionally creates a second context after
	// changing attributes; on Android that leaked the first context and could
	// leave the EGL surface bound to stale state. Create exactly one GLES1
	// context with the attributes selected in SDL_SetAttributes().
	m_bLegacyRender = true;
	m_hSDLGLContext = SDL_GL_CreateContext( m_hSDLWindow );
	if( !m_hSDLGLContext )
	{
		const char* glErr = SDL_GetError();
		Android_Log( 6, "SDL_GL_CreateContext failed: %s", glErr ? glErr : "(null)" );
		Sys_Error( "Failed to create SDL GL context: %s", glErr ? glErr : "unknown error" );
	}
#else
	m_hSDLGLContext = SDL_GL_CreateContext( m_hSDLWindow );

	if (!m_hSDLGLContext)
	{
		if (!m_hSDLWindow)
			Sys_Error("Failed to create SDL Window");
	}
	else
	{
		SDL_SetAttributes(false);
		m_bLegacyRender = true;
		m_hSDLGLContext = SDL_GL_CreateContext( m_hSDLWindow );
	}

	if( !m_hSDLWindow || !m_hSDLGLContext )
		Sys_Error( "Failed to create SDL Window" );
#endif

	int r, g, b, a, depth;

	if( SDL_GL_GetAttribute( SDL_GL_RED_SIZE, &r ) )
	{
		r = 0;
		Con_Printf(const_cast<char*>("Failed to get GL RED size (%s)\n"), SDL_GetError());
	}
	if( SDL_GL_GetAttribute( SDL_GL_GREEN_SIZE, &g ) )
	{
		g = 0;
		Con_Printf(const_cast<char*>("Failed to get GL GREEN size (%s)\n"), SDL_GetError());
	}
	if( SDL_GL_GetAttribute( SDL_GL_BLUE_SIZE, &b ) )
	{
		b = 0;
		Con_Printf(const_cast<char*>("Failed to get GL BLUE size (%s)\n"), SDL_GetError());
	}
	if( SDL_GL_GetAttribute( SDL_GL_ALPHA_SIZE, &a ) )
	{
		a = 0;
		Con_Printf(const_cast<char*>("Failed to get GL ALPHA size (%s)\n"), SDL_GetError());
	}
	if( SDL_GL_GetAttribute( SDL_GL_DEPTH_SIZE, &depth ) )
	{
		depth = 0;
		Con_Printf(const_cast<char*>("Failed to get GL DEPTH size (%s)\n"), SDL_GetError());
	}
	Con_Printf(const_cast<char*>("GL_SIZES:  r:%d g:%d b:%d a:%d depth:%d\n"), r, g, b, a, depth);
#ifdef __ANDROID__
	{
		int winW = 0, winH = 0, drawW = 0, drawH = 0;
		SDL_GetWindowSize( m_hSDLWindow, &winW, &winH );
		SDL_GL_GetDrawableSize( m_hSDLWindow, &drawW, &drawH );
		Android_Log( 4, "SDL window created: r=%d g=%d b=%d a=%d depth=%d window=%dx%d drawable=%dx%d",
			r, g, b, a, depth, winW, winH, drawW, drawH );
	}
#endif
	if( r <= 4 || g <= 4 || b <= 4 || depth <= 15 || gl_renderer && strstr( gl_renderer, "GDI Generic" ) )
		Sys_Error( "Failed to create SDL Window, unsupported video mode. A 16-bit color depth desktop is required and a supported GL driver.\n" );
#endif

	m_nMouseTargetX = 320;
	m_nMouseTargetY = 240;
	m_nWarpDelta = 213;

	return true;
}

#ifdef __ANDROID__
static SDL_Sensor* g_GyroSensor = nullptr;
static double g_GyroLastTime = 0.0;
static double g_GyroNextOpenTime = 0.0;
static bool g_GyroLoggedSample = false;

// Java SensorManager bridge. SDL's Android NDK sensor event queue silently
// produced no updates on some phones, so SDLSurface forwards every gyroscope
// sample here on the Java thread. We integrate the rotation delta per sample
// so aiming speed is independent of the render frame rate.
static std::mutex g_JavaGyroMutex;
static bool g_JavaGyroAvailable = false;
static bool g_JavaGyroLogged = false;
static long long g_JavaGyroLastTimestamp = 0;
static double g_JavaGyroAccumYaw = 0.0;
static double g_JavaGyroAccumPitch = 0.0;

extern "C" void Android_OnGyroJavaSample( float x, float y, float z, long long timestampNanos, int rotation )
{
	std::lock_guard< std::mutex > lock( g_JavaGyroMutex );

	if( !g_JavaGyroLogged )
	{
		g_JavaGyroLogged = true;
		Android_Log( 4, "STAGE 30 GYRO_JAVA first sample x=%.4f y=%.4f z=%.4f rot=%d",
			x, y, z, rotation );
	}

	double dt = 0.0;
	if( g_JavaGyroLastTimestamp > 0 && timestampNanos > g_JavaGyroLastTimestamp )
	{
		dt = (double)( timestampNanos - g_JavaGyroLastTimestamp ) * 1e-9;
		if( dt > 0.1 )
			dt = 0.1;
	}
	g_JavaGyroLastTimestamp = timestampNanos;
	g_JavaGyroAvailable = true;

	if( gyro.value <= 0.0 || dt <= 0.0 )
		return;

	// Landscape mapping (matches Xash3D FWGS): device X -> yaw, device Y ->
	// pitch. ROTATION_270 is the flipped landscape orientation, where both
	// axes are reversed relative to ROTATION_90.
	const float sign = ( rotation == 3 /* Surface.ROTATION_270 */ ) ? -1.0f : 1.0f;
	g_JavaGyroAccumYaw += (double)( x * sign ) * dt;
	g_JavaGyroAccumPitch += (double)( y * sign ) * dt;
}

void Android_UpdateGyro( void )
{
	if( gyro.value <= 0.0 )
	{
		if( g_GyroSensor )
		{
			SDL_SensorClose( g_GyroSensor );
			g_GyroSensor = nullptr;
			Android_Log( 4, "STAGE 30 GYRO closed" );
		}
		g_GyroNextOpenTime = 0.0;
		g_GyroLastTime = 0.0;
		g_GyroLoggedSample = false;
		std::lock_guard< std::mutex > lock( g_JavaGyroMutex );
		g_JavaGyroAccumYaw = 0.0;
		g_JavaGyroAccumPitch = 0.0;
		return;
	}

	const bool active = cls.state == ca_active && cls.signon == SIGNONS &&
		key_dest == key_game && !VGuiWrap2_IsGameUIVisible() && !CS16_Menu_IsVisible();

	// Prefer the Java SensorManager bridge whenever it has delivered data.
	bool javaAvailable = false;
	double accumYaw = 0.0, accumPitch = 0.0;
	{
		std::lock_guard< std::mutex > lock( g_JavaGyroMutex );
		javaAvailable = g_JavaGyroAvailable;
		if( javaAvailable )
		{
			accumYaw = g_JavaGyroAccumYaw;
			accumPitch = g_JavaGyroAccumPitch;
			g_JavaGyroAccumYaw = 0.0;
			g_JavaGyroAccumPitch = 0.0;
		}
	}
	if( javaAvailable )
	{
		if( !active )
			return;
		if( fabs( accumYaw ) <= 1e-8 && fabs( accumPitch ) <= 1e-8 )
			return;

		const float radToDeg = 57.2957795f;
		float mouseSens = Cvar_VariableValue( const_cast<char*>( "sensitivity" ) );
		if( mouseSens < 0.01f )
			mouseSens = 0.01f;
		const float sensitivity = gyro_sens.value / mouseSens;
		const float relyaw = (float)accumYaw * radToDeg * sensitivity;
		const float relpitch = (float)accumPitch * radToDeg * sensitivity;
		if( fabsf( relyaw ) > 0.0001f || fabsf( relpitch ) > 0.0001f )
			ClientDLL_IN_ClientLookEvent( relyaw, relpitch );
		return;
	}

	const double now = Sys_FloatTime();

	if( !g_GyroSensor )
	{
		if( now < g_GyroNextOpenTime )
			return;
		g_GyroNextOpenTime = now + 2.0;

		// SDL_InitSubSystem(SDL_INIT_EVERYTHING) can abort early when an
		// unrelated subsystem (audio/haptic) fails on a device, leaving the
		// sensor subsystem uninitialized. Initialize it explicitly here.
		if( SDL_WasInit( SDL_INIT_SENSOR ) == 0 )
		{
			const int initResult = SDL_InitSubSystem( SDL_INIT_SENSOR );
			Android_Log( initResult == 0 ? 4 : 6,
				"STAGE 30 GYRO sensor subsystem init=%d err='%s'",
				initResult, SDL_GetError() );
			if( initResult != 0 )
				return;
		}

		const int sensorCount = SDL_NumSensors();
		for( int i = 0; i < sensorCount; ++i )
		{
			if( SDL_SensorGetDeviceType( i ) == SDL_SENSOR_GYRO )
			{
				g_GyroSensor = SDL_SensorOpen( i );
				if( g_GyroSensor )
				{
					Android_Log( 4, "STAGE 30 GYRO opened device=%d name='%s'", i, SDL_SensorGetDeviceName( i ) );
					break;
				}
			}
		}
		if( !g_GyroSensor )
		{
			Android_Log( 6, "STAGE 30 GYRO not available (sensors=%d) err='%s'", sensorCount, SDL_GetError() );
			return;
		}
		g_GyroLastTime = 0.0;
		g_GyroLoggedSample = false;
	}

	SDL_SensorUpdate();

	const double dt = ( g_GyroLastTime > 0.0 ) ? ( now - g_GyroLastTime ) : 0.0;
	if( dt < 0.005 )
		return;
	g_GyroLastTime = now;
	const double clampedDt = ( dt > 0.1 ) ? 0.1 : dt;

	// Only aim while actively playing (not in menus/console/death camera UI).
	if( !active )
		return;

	float data[3] = { 0.0f, 0.0f, 0.0f };
	if( SDL_SensorGetData( g_GyroSensor, data, 3 ) != 0 )
		return;

	if( !g_GyroLoggedSample )
	{
		g_GyroLoggedSample = true;
		Android_Log( 4, "STAGE 30 GYRO sample x=%.4f y=%.4f z=%.4f", data[0], data[1], data[2] );
	}

	// Landscape mapping (same as Xash3D FWGS): device X -> yaw, device Y -> pitch.
	// The client module multiplies look events by the mouse `sensitivity` cvar,
	// so divide it out here to keep `gyro_sens` independent of mouse settings.
	const float radToDeg = 57.2957795f;
	float mouseSens = Cvar_VariableValue( const_cast<char*>( "sensitivity" ) );
	if( mouseSens < 0.01f )
		mouseSens = 0.01f;
	const float sensitivity = gyro_sens.value / mouseSens;
	const float relyaw = data[0] * radToDeg * sensitivity * (float)clampedDt;
	const float relpitch = data[1] * radToDeg * sensitivity * (float)clampedDt;
	if( fabsf( relyaw ) > 0.0001f || fabsf( relpitch ) > 0.0001f )
		ClientDLL_IN_ClientLookEvent( relyaw, relpitch );
}

#endif // __ANDROID__

void CGame::SleepUntilInput( int time )
{
	SDL_PumpEvents();
#ifdef __ANDROID__
	Android_UpdateGyro();
#endif

	SDL_Event ev;

	if( SDL_WaitEventTimeout( &ev, time ) > 0 )
	{
		do
		{
			switch( ev.type )
			{
			case SDL_TEXTINPUT:
				{
					if( key_dest == key_message )
					{
						size_t uiSpaceLeft = ( MAX_CHAT_BUFFER - 1 ) - chat_bufferlen;

						const int iLength = Q_strlen( ev.text.text );

						if( static_cast<size_t>( iLength ) <= uiSpaceLeft )
							uiSpaceLeft = iLength;

						Q_strncpy( &chat_buffer[chat_bufferlen], ev.text.text, uiSpaceLeft);
						chat_bufferlen += uiSpaceLeft;

						chat_buffer[chat_bufferlen] = 0;
					}

					break;
				}

			case SDL_WINDOWEVENT:
				{
					switch( ev.window.event )
					{
					case SDL_WINDOWEVENT_CLOSE:
#ifdef __ANDROID__
						ReleaseAllTouchPoints();
#endif
						if( eng->GetState() == 1 )
							eng->SetQuitting( IEngine::QUIT_TODESKTOP );
						if (m_hSDLRenderer != NULL && m_bCreatedRenderer )
							SDL_DestroyRenderer(m_hSDLRenderer);
						m_hSDLRenderer = NULL;
						SDL_DestroyWindow( m_hSDLWindow );
						m_hSDLWindow = nullptr;
						return;

					case SDL_WINDOWEVENT_HIDDEN:
					case SDL_WINDOWEVENT_FOCUS_LOST:
#ifdef __ANDROID__
						ReleaseAllTouchPoints();
#endif
						AppActivate( false );
						break;

					case SDL_WINDOWEVENT_SHOWN:
					case SDL_WINDOWEVENT_FOCUS_GAINED:
						AppActivate( true );
						break;

					case SDL_WINDOWEVENT_RESIZED:
						game->SetWindowSize( ev.window.data1, ev.window.data2 );

						videomode->UpdateWindowPosition();
						break;

					case SDL_WINDOWEVENT_MOVED:
						if( videomode->IsWindowedMode() )
						{
							game->SetWindowXY( ev.window.data1, ev.window.data2 );
							videomode->UpdateWindowPosition();
						}
						break;

					default: break;
					}
					break;
				}

			case SDL_KEYDOWN:
				{
					Android_Log( 4, "INPUT keydown scancode=%d key_dest=%d gameui=%d csmenu=%d", (int)ev.key.keysym.scancode, (int)key_dest, VGuiWrap2_IsGameUIVisible() ? 1 : 0, CS16_Menu_IsVisible() ? 1 : 0 );
					eng->TrapKey_Event( GetEngineKeyFromSDLScancode( ev.key.keysym.scancode ), true );
					break;
				}
			case SDL_KEYUP:
				{
					eng->TrapKey_Event( GetEngineKeyFromSDLScancode( ev.key.keysym.scancode ), false );
					break;
				}

#ifdef __ANDROID__
			case SDL_FINGERDOWN:
			case SDL_FINGERUP:
			case SDL_FINGERMOTION:
				{
					int windowW = 1;
					int windowH = 1;
					if( g_AndroidRenderWidth > 0 && g_AndroidRenderHeight > 0 )
					{
						// Touch coordinates are normalized; map them into the
						// active internal render target (scaled FBO) so hit tests
						// match the overlay drawn in render pixels.
						windowW = g_AndroidRenderWidth;
						windowH = g_AndroidRenderHeight;
					}
					else
					{
						SDL_GetWindowSize( m_hSDLWindow, &windowW, &windowH );
					}

					const SDL_FingerID fingerId = ev.tfinger.fingerId;

					TouchPoint_t* point = nullptr;
					for( int i = 0; i < 10; ++i )
					{
						if( g_TouchPoints[ i ].down && g_TouchPoints[ i ].id == fingerId )
						{
							point = &g_TouchPoints[ i ];
							break;
						}
					}

					if( ev.type == SDL_FINGERDOWN )
					{
						if( point )
							break;

						for( int i = 0; i < 10; ++i )
						{
							if( !g_TouchPoints[ i ].down )
							{
								point = &g_TouchPoints[ i ];
								point->id = fingerId;
								point->startX = ev.tfinger.x;
								point->startY = ev.tfinger.y;
								point->x = ev.tfinger.x;
								point->y = ev.tfinger.y;
								point->lastX = ev.tfinger.x;
								point->lastY = ev.tfinger.y;
								point->role = TouchRole::None;
								point->down = true;
								break;
							}
						}
					}
					else if( point )
					{
						point->x = ev.tfinger.x;
						point->y = ev.tfinger.y;
					}

					if( !point )
						break;

					const int pixelX = TouchToPixelX( point->x, windowW );
					const int pixelY = TouchToPixelY( point->y, windowH );

					if( g_TouchLayoutEditMode )
					{
						if( ev.type == SDL_FINGERDOWN )
						{
							TouchEditActionRect actions[ 4 ];
							const int actionCount = GetTouchEditActions( actions, 4, windowW, windowH );
							int action = TOUCH_EDIT_NONE;
							for( int a = 0; a < actionCount; ++a )
							{
								if( pixelX >= (int)actions[a].x && pixelX <= (int)( actions[a].x + actions[a].w ) &&
									pixelY >= (int)actions[a].y && pixelY <= (int)( actions[a].y + actions[a].h ) )
								{
									action = actions[a].action;
									break;
								}
							}

							if( action == TOUCH_EDIT_SAVE || action == TOUCH_EDIT_CLOSE )
							{
								TouchLayoutFinishEdit( action == TOUCH_EDIT_SAVE );
								ReleaseAllTouchButtons();
								point->down = false;
								point->id = 0;
								point->role = TouchRole::None;
								point->button = TouchButton::None;
								break;
							}
							else if( action == TOUCH_EDIT_SIZE_MINUS || action == TOUCH_EDIT_SIZE_PLUS )
							{
								point->role = TouchRole::EditAction;
								if( g_TouchLayoutSelected == TouchButton::None )
								{
									TouchLayoutSetStatus( "Tap a button first, then SIZE- / SIZE+" );
								}
								else
								{
									TouchLayoutEntry& e = g_TouchLayoutEdit[ static_cast<int>( g_TouchLayoutSelected ) ];
									e.size *= ( action == TOUCH_EDIT_SIZE_MINUS ) ? 0.9f : 1.1f;
									if( e.size < 0.04f ) e.size = 0.04f;
									if( e.size > 0.55f ) e.size = 0.55f;
									char status[128];
									snprintf( status, sizeof( status ), "%s size %d%%", TouchButtonLabel( g_TouchLayoutSelected ), (int)( e.size * 100.0f ) );
									TouchLayoutSetStatus( status );
								}
							}
							else
							{
								int hit = HitTestTouchButton( point->x, point->y, windowW, windowH );
								if( hit == TouchButton::None && HitTestTouchJoystick( point->x, point->y, windowW, windowH ) )
									hit = TouchButton::Joystick;
								if( hit != TouchButton::None )
								{
									point->role = TouchRole::EditDrag;
									point->button = hit;
									g_TouchLayoutSelected = hit;
									const TouchLayoutEntry& e = g_TouchLayoutEdit[ static_cast<int>( hit ) ];
									g_TouchEditDragOffsetX = e.cx * (float)windowW - (float)pixelX;
									g_TouchEditDragOffsetY = e.cy * (float)windowH - (float)pixelY;
									char status[128];
									snprintf( status, sizeof( status ), "Selected %s - drag to move", TouchButtonLabel( hit ) );
									TouchLayoutSetStatus( status );
								}
								else
								{
									g_TouchLayoutSelected = TouchButton::None;
									point->role = TouchRole::None;
								}
							}
						}
						else if( ev.type == SDL_FINGERMOTION )
						{
							if( point->role == TouchRole::EditDrag && point->button != TouchButton::None )
							{
								TouchLayoutEntry& e = g_TouchLayoutEdit[ static_cast<int>( point->button ) ];
								float cx = ( (float)pixelX + g_TouchEditDragOffsetX ) / (float)windowW;
								float cy = ( (float)pixelY + g_TouchEditDragOffsetY ) / (float)windowH;
								if( cx < 0.0f ) cx = 0.0f;
								if( cx > 1.0f ) cx = 1.0f;
								if( cy < 0.0f ) cy = 0.0f;
								if( cy > 1.0f ) cy = 1.0f;
								e.cx = cx;
								e.cy = cy;
							}
						}
						else if( ev.type == SDL_FINGERUP )
						{
							point->down = false;
							point->id = 0;
							point->role = TouchRole::None;
							point->button = TouchButton::None;
						}
						break;
					}

					if( ev.type == SDL_FINGERDOWN )
					{
						// IsCursorVisible() is not a reliable gameplay test: the HUD can
						// leave a cursor set while key_dest is still key_game, which made
						// every gameplay touch turn into a synthetic menu click.
						const bool bMenuInput = key_dest != key_game || VGuiWrap2_IsGameUIVisible() || CS16_Menu_IsVisible();
						if( bMenuInput )
						{
							const bool consoleVisible = VGuiWrap2_IsConsoleVisible() != 0;
							const int menuButton = HitTestTouchButton( point->x, point->y, windowW, windowH );

							if( consoleVisible && menuButton == TouchButton::Console )
							{
								// The CONSOLE button stays on top of the open console and
								// closes it (and the soft keyboard) when tapped.
								point->role = TouchRole::Button;
								point->button = TouchButton::Console;
								PressTouchButton( TouchButton::Console );
							}
							else
							{
								if( consoleVisible || key_dest == key_message )
								{
									// Tapping the console/chat area reopens the Android soft
									// keyboard if it was dismissed (e.g. with the Back key).
									SDL_StartTextInput();
								}
								point->role = TouchRole::Menu;
								// VGUI resolves the clicked panel from the last cursor
								// position, so move the cursor to the touch point first.
								PushTouchMouseMotion( pixelX, pixelY );
								PushTouchMouseButton( SDL_MOUSEBUTTONDOWN,
									SDL_BUTTON_LEFT, pixelX, pixelY );
							}
						}
						else
						{
							const int button = HitTestTouchButton( point->x, point->y, windowW, windowH );
							if( HitTestTouchJoystick( point->x, point->y, windowW, windowH ) )
							{
								point->role = TouchRole::Joystick;
								UpdateTouchJoystickVector( *point, windowW, windowH );
							}
							else if( button != TouchButton::None )
							{
								point->role = TouchRole::Button;
								point->button = button;
								PressTouchButton( button );
							}
							else
							{
								// Anywhere outside the joystick/buttons drags the view.
								point->role = TouchRole::Look;
								point->lastX = point->x;
								point->lastY = point->y;
							}
						}
					}
					else if( ev.type == SDL_FINGERMOTION )
					{
						switch( point->role )
						{
						case TouchRole::Menu:
							PushTouchMouseMotion( pixelX, pixelY );
							break;
						case TouchRole::Joystick:
							UpdateTouchJoystickVector( *point, windowW, windowH );
							break;
						case TouchRole::Look:
							ApplyTouchLook( *point, windowW, windowH );
							break;
						case TouchRole::Button:
							{
								// MENU/CONSOLE are instant toggle buttons; don't let a
								// finger drag trigger hidden gameplay buttons underneath.
								if( IsInstantTouchButton( point->button ) )
									break;
								// PojavLauncher-style swipeable controls: sliding the
								// finger onto another button releases the old one and
								// presses the new one.
								const int button = HitTestTouchButton( point->x, point->y, windowW, windowH );
								if( button != point->button )
								{
									if( point->button != TouchButton::None )
										ReleaseTouchButton( point->button );
									point->button = button;
									if( button != TouchButton::None )
										PressTouchButton( button );
								}
							}
							break;
						default:
							break;
						}
					}
					else if( ev.type == SDL_FINGERUP )
					{
						if( point->role == TouchRole::Menu )
						{
							PushTouchMouseButton( SDL_MOUSEBUTTONUP,
								SDL_BUTTON_LEFT, pixelX, pixelY );
						}
						ReleaseTouchPoint( *point );
					}
					break;
				}
#endif // __ANDROID__

			case SDL_QUIT:
				{
					if( eng->GetState() == 1 )
					{
						eng->SetQuitting( IEngine::QUIT_TODESKTOP );
					}
					break;
				}

			case SDL_MOUSEWHEEL:
				{
					eng->TrapKey_Event(
						( ev.wheel.y > 0 ) ? K_MWHEELUP : K_MWHEELDOWN, true );

					eng->TrapKey_Event(
						( ev.wheel.y > 0 ) ? K_MWHEELUP : K_MWHEELDOWN, false );
					break;
				}

			case SDL_MOUSEBUTTONDOWN:
				Android_Log( 4, "INPUT mousedown button=%d x=%d y=%d key_dest=%d gameui=%d csmenu=%d", (int)ev.button.button, (int)ev.button.x, (int)ev.button.y, (int)key_dest, VGuiWrap2_IsGameUIVisible() ? 1 : 0, CS16_Menu_IsVisible() ? 1 : 0 );
				// fallthrough
			case SDL_MOUSEBUTTONUP:
				{
					switch( ev.button.button )
					{
					case SDL_BUTTON_LEFT:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= ( 1 << 0 );
						}
						else
						{
							mouseCode &= ~( 1 << 0 );
						}
						break;
					case SDL_BUTTON_X2:
					case 7:
					case 9:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= ( 1 << 4 );
						}
						else
						{
							mouseCode &= ~( 1 << 4 );
						}
						break;
					case SDL_BUTTON_X1:
					case 6:
					case 8:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= ( 1 << 3 );
						}
						else
						{
							mouseCode &= ~( 1 << 3 );
						}
						break;
					case SDL_BUTTON_RIGHT:
						// GoldSrc expects bit1 = right button (K_MOUSE2 -> +attack2).
						// SDL's SDL_BUTTON_RMASK is bit2, which made right-click
						// trigger middle mouse and left +attack2 dead.
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= ( 1 << 1 );
						}
						else
						{
							mouseCode &= ~( 1 << 1 );
						}
						break;
					case SDL_BUTTON_MIDDLE:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= ( 1 << 2 );
						}
						else
						{
							mouseCode &= ~( 1 << 2 );
						}
						break;

					default: break;
					}

					eng->TrapMouse_Event( mouseCode, ev.type == SDL_MOUSEBUTTONDOWN );
					break;
				}

			case SDL_MOUSEMOTION:
				{
					if( !cl_mousegrab.value && !m_bActiveApp )
						break;

					// Counter-Strike 1.6 client (cs16-client) uses the Xash input backend which
					// expects the engine to feed relative mouse motion through IN_ClientLookEvent.
					if( m_bActiveApp && IsCStrikeModule() && key_dest == key_game &&
						!VGuiWrap2_IsGameUIVisible() && !CS16_Menu_IsVisible() && !g_BaseUISurface.IsCursorVisible() )
					{
						ClientDLL_IN_ClientLookEvent( -(float)ev.motion.xrel * 0.022f, (float)ev.motion.yrel * 0.022f );
					}

					if( m_rawinput.value || !m_bActiveApp )
						break;

					if( g_BaseUISurface.IsCursorVisible() && !s_bCursorVisible && BUsesSDLInput() )
					{
						if( m_bExpectSyntheticMouseMotion &&
							ev.motion.x == m_nMouseTargetX &&
							ev.motion.y == m_nMouseTargetY )
						{
							m_bExpectSyntheticMouseMotion = false;

							if( !m_rawinput.value )
							{
								int deltaX, deltaY;
								SDL_GetRelativeMouseState( &deltaX, &deltaY );
							}
							continue;
						}

						if( !m_bCursorVisible )
						{
							if( ev.window.data2 >= m_nMouseTargetX - m_nWarpDelta &&
								ev.window.data2 >= m_nMouseTargetX + m_nWarpDelta &&
								ev.motion.y >= m_nMouseTargetY - m_nWarpDelta &&
								ev.motion.y <= m_nMouseTargetY + m_nWarpDelta )
							{
									break;
							}

							SDL_WarpMouseInWindow( m_hSDLWindow, m_nMouseTargetX, m_nMouseTargetY );
							m_bExpectSyntheticMouseMotion = true;
						}
					}

					break;
				}
			}

			VGui_CallEngineSurfaceAppHandler( &ev, 0 );
		}
		while( SDL_PollEvent( &ev ) > 0 );
	}

#ifdef __ANDROID__
	if( key_dest == key_game && !VGuiWrap2_IsGameUIVisible() && !CS16_Menu_IsVisible() )
		UpdateTouchMovement();
#endif
}

void* CGame::GetMainWindow()
{
	return m_hSDLWindow;
}

void** CGame::GetMainWindowAddress()
{
	return reinterpret_cast<void**>( &m_hSDLWindow );
}

void CGame::SetWindowXY( int x, int y )
{
	m_x = x;
	m_y = y;
}

void CGame::SetWindowSize( int w, int h )
{
#ifdef __ANDROID__
	// Android's SurfaceView owns the real framebuffer size. SDL_SetWindowSize
	// only changes SDL's logical window size (there is no native resize hook),
	// which desynchronised SDL_GetWindowSize/our VGUI extents (e.g. 960x540 from
	// the launcher's -w/-h flags) from the EGL surface (e.g. 2290x970). The
	// world was then rendered into a small sub-viewport of the screen. Ignore
	// the requested size and keep the SDL window matched to the actual surface.
	int actualW = 0, actualH = 0;
	if( m_hSDLWindow )
	{
		SDL_GetWindowSize( m_hSDLWindow, &actualW, &actualH );
	}
	if( actualW > 0 && actualH > 0 )
	{
		w = actualW;
		h = actualH;
	}
#else
	SDL_SetWindowSize( m_hSDLWindow, w, h );
#endif

	m_width = w;
	m_height = h;

	m_nMouseTargetX = m_width / 2;
	m_nMouseTargetY = m_height / 2;

	int iMinWarp = 200;

	if( ( m_height / 3 ) >= iMinWarp )
		iMinWarp = m_height / 3;

	m_nWarpDelta = iMinWarp;

	ClearScreen();
}

void CGame::GetWindowRect( int* x, int* y, int* w, int* h )
{
	if( x )
		*x = m_x;

	if( y )
		*y = m_y;

	if( w )
		*w = m_width;

	if( h )
		*h = m_height;
}

bool CGame::IsActiveApp()
{
	return m_bActiveApp;
}

bool CGame::IsMultiplayer()
{
	return m_bMultiplayer;
}

void CGame::PlayStartupVideos()
{
#ifndef DEDICATED
	if (COM_CheckParm(const_cast<char*>("-novid")) != 0 )//|| COM_CheckParm("-dev") != 0)
		return;

	Con_Printf(const_cast<char*>("Playing Startup Videos...\n"));

	int length = 0;

	char *pbuffer = (char *)COM_LoadFile(const_cast<char*>("media/StartupVids.txt"), 5, &length);

	if (!length || !pbuffer)
		return;

	SetCursorVisible(false);

	char* ptoken = pbuffer;
	char szFileName[4096];
	while (true)
	{
		ptoken = COM_Parse(ptoken);

		if (Q_strlen(com_token) <= 0)
			break;

		FS_GetLocalPath(com_token, szFileName, 4096);

		PlayAVIAndWait(szFileName);
	}

	free(pbuffer);

	SetCursorVisible(true);
#endif
}

void CGame::PlayAVIAndWait( const char *fileName )
{
#ifndef DEDICATED
	
#if defined( FEATURE_HL25_WEBM_PLAYER )
	WebMPlayer player;
	player.PlayVideo( fileName, m_hSDLWindow );
#endif // FEATURE_HL25_WEBM_PLAYER
	
#endif
}

void CGame::SetCursorVisible( bool bState )
{
	m_bCursorVisible = bState;

	if( !bState && !cl_mousegrab.value )
		SDL_SetWindowGrab( m_hSDLWindow, SDL_FALSE );
}

bool CGame::OnlyLegacyRender(void)
{
	return m_bLegacyRender;
}

void CGame::SetActiveApp( bool active )
{
	m_bActiveApp = active;
}

void CGame::AppActivate( bool fActive )
{
	if( fActive )
	{
		fputs( "AppActive: active\n", stderr );
		
		if( host_initialized )
		{
			ClearIOStates();

			cdaudio->Resume();
			

			if( videomode->GetInitialized() )
			{
				if( !VGuiWrap2_IsGameUIVisible() )
					ClientDLL_ActivateMouse();

				g_BaseUISurface.CalculateMouseVisible();

				int dx, dy;
				g_BaseUISurface.GetMouseDelta( &dx, &dy );
			}

			if( VGuiWrap2_IsInCareerMatch() && bPausedByCareer )
			{
				Cmd_ExecuteString( const_cast<char*>("unpause"), src_command );
				bPausedByCareer = false;
			}
		}
	}
	else
	{
		fputs( "AppActive: not active\n", stderr );

#ifdef __ANDROID__
		ReleaseAllTouchPoints();
#endif

		if( host_initialized )
		{
			if( videomode->GetInitialized() &&
				!VGuiWrap2_IsGameUIVisible() )
				ClientDLL_DeactivateMouse();

			cdaudio->Pause();

			if( VGuiWrap2_IsInCareerMatch() && cl.paused == false )
			{
				Cmd_ExecuteString( const_cast<char*>("setpause"), src_command );
				bPausedByCareer = true;
			}
		}
	}
	m_bActiveApp = fActive;
}

void CGame::ClearScreen()
{
	if (m_hSDLRenderer == NULL)
		return;

	SDL_SetRenderDrawColor(m_hSDLRenderer, 0, 0, 0, 0);
	SDL_RenderClear(m_hSDLRenderer);
	SDL_RenderPresent(m_hSDLRenderer);
}
