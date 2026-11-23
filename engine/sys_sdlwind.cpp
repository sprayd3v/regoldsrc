#include <cstdio>
#include <cmath>

#include "winheaders.h"

#include <SDL2/SDL.h>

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

uint32 mouseCode = 0;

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
// Touch input mapping. VGUI menus receive synthetic SDL mouse events; gameplay
// uses the FWGS client's movement/look exports. On-screen action buttons will be
// added later by the caller, so this layer only handles touch motion.
namespace
{
enum class TouchRole : unsigned char
{
	None,
	Menu,
	Move,
	Look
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
	TouchRole role = TouchRole::None;
};

TouchPoint_t g_TouchPoints[ 10 ];

const float TOUCH_JOYSTICK_DEADZONE = 0.18f;
const float TOUCH_MOVE_SPLIT = 0.5f;
const float TOUCH_LOOK_SCALE = 0.022f;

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

TouchRole TouchRoleFromPoint( float x )
{
	// Left half moves, right half looks. No button zones here yet.
	return x < TOUCH_MOVE_SPLIT ? TouchRole::Move : TouchRole::Look;
}

void ApplyTouchMove( TouchPoint_t& point )
{
	const float dx = point.x - point.startX;
	const float dy = point.y - point.startY;
	float forward = 0.0f;
	float side = 0.0f;

	if( fabsf( dy ) > TOUCH_JOYSTICK_DEADZONE && fabsf( dy ) >= fabsf( dx ) )
		forward = ( dy < 0.0f ) ? 1.0f : -1.0f;
	else if( fabsf( dx ) > TOUCH_JOYSTICK_DEADZONE )
		side = ( dx > 0.0f ) ? 1.0f : -1.0f;

	ClientDLL_IN_ClientMoveEvent( forward, side );
}

void ApplyTouchLook( TouchPoint_t& point, int windowWidth, int windowHeight )
{
	const float dx = ( point.x - point.lastX ) * (float)windowWidth;
	const float dy = ( point.y - point.lastY ) * (float)windowHeight;
	if( dx != 0.0f || dy != 0.0f )
		ClientDLL_IN_ClientLookEvent( -dx * TOUCH_LOOK_SCALE, dy * TOUCH_LOOK_SCALE );

	point.lastX = point.x;
	point.lastY = point.y;
}

bool HasActiveMovePoint( const TouchPoint_t* exclude )
{
	for( int i = 0; i < 10; ++i )
	{
		const TouchPoint_t& other = g_TouchPoints[ i ];
		if( &other != exclude && other.down && other.role == TouchRole::Move )
			return true;
	}
	return false;
}

void ReleaseTouchPoint( TouchPoint_t& point )
{
	// Another finger may still be holding the move zone; do not cancel it.
	if( point.role == TouchRole::Move && !HasActiveMovePoint( &point ) )
		ClientDLL_IN_ClientMoveEvent( 0.0f, 0.0f );

	point.down = false;
	point.id = 0;
	point.role = TouchRole::None;
}

void ReleaseAllTouchPoints()
{
	for( int i = 0; i < 10; ++i )
	{
		if( g_TouchPoints[ i ].down )
			ReleaseTouchPoint( g_TouchPoints[ i ] );
	}
}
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

	if (videomode->IsWindowedMode())
	{
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
	}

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
	SDL_StartTextInput();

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
	if( r <= 4 || g <= 4 || b <= 4 || depth <= 15 || gl_renderer && strstr( gl_renderer, "GDI Generic" ) )
		Sys_Error( "Failed to create SDL Window, unsupported video mode. A 16-bit color depth desktop is required and a supported GL driver.\n" );
#endif

	m_nMouseTargetX = 320;
	m_nMouseTargetY = 240;
	m_nWarpDelta = 213;

	return true;
}

void CGame::SleepUntilInput( int time )
{
	SDL_PumpEvents();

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
					SDL_GetWindowSize( m_hSDLWindow, &windowW, &windowH );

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

					if( ev.type == SDL_FINGERDOWN )
					{
						// IsCursorVisible() is not a reliable gameplay test: the HUD can
						// leave a cursor set while key_dest is still key_game, which made
						// every gameplay touch turn into a synthetic menu click.
						const bool bMenuInput = key_dest != key_game || VGuiWrap2_IsGameUIVisible();
						if( bMenuInput )
						{
							point->role = TouchRole::Menu;
							// VGUI resolves the clicked panel from the last cursor
							// position, so move the cursor to the touch point first.
							PushTouchMouseMotion( pixelX, pixelY );
							PushTouchMouseButton( SDL_MOUSEBUTTONDOWN,
								SDL_BUTTON_LEFT, pixelX, pixelY );
						}
						else
						{
							point->role = TouchRoleFromPoint( point->startX );
							if( point->role == TouchRole::Move )
								ApplyTouchMove( *point );
						}
					}
					else if( ev.type == SDL_FINGERMOTION )
					{
						switch( point->role )
						{
						case TouchRole::Menu:
							PushTouchMouseMotion( pixelX, pixelY );
							break;
						case TouchRole::Move:
							ApplyTouchMove( *point );
							break;
						case TouchRole::Look:
							ApplyTouchLook( *point, windowW, windowH );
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
			case SDL_MOUSEBUTTONUP:
				{
					switch( ev.button.button )
					{
					case SDL_BUTTON_LEFT:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= SDL_BUTTON_LMASK;
						}
						else
						{
							mouseCode &= ~SDL_BUTTON_LMASK;
						}
						break;
					case SDL_BUTTON_X2:
					case 7:
					case 9:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= SDL_BUTTON_X2MASK;
						}
						else
						{
							mouseCode &= ~SDL_BUTTON_X2MASK;
						}
						break;
					case SDL_BUTTON_X1:
					case 6:
					case 8:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= SDL_BUTTON_X1MASK;
						}
						else
						{
							mouseCode &= ~SDL_BUTTON_X1MASK;
						}
						break;
					case SDL_BUTTON_RIGHT:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= SDL_BUTTON_RMASK;
						}
						else
						{
							mouseCode &= ~SDL_BUTTON_RMASK;
						}
						break;
					case SDL_BUTTON_MIDDLE:
						if( ev.type == SDL_MOUSEBUTTONDOWN )
						{
							mouseCode |= SDL_BUTTON_MMASK;
						}
						else
						{
							mouseCode &= ~SDL_BUTTON_MMASK;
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
	m_width = w;
	m_height = h;

	SDL_SetWindowSize( m_hSDLWindow, w, h );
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
