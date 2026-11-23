#include <tier0/platform.h>

#include <FileSystem.h>
#include <vgui/ISurface.h>
#include <vgui_controls/Controls.h>

#include <android_support.h>

#include "BasePanel.h"
#include "EngineInterface.h"
#include "GameUI_Interface.h"
#include "igameuifuncs.h"
#include "Taskbar.h"

CBasePanel::CBasePanel()
	: vgui2::Panel( nullptr, "BasePanel" )
{
}

vgui2::VPANEL CBasePanel::IsWithinTraverse( int x, int y, bool traversePopups )
{
	if( !IsVisible() )
		return NULL_HANDLE;

	return BaseClass::IsWithinTraverse( x, y, false );
}

void CBasePanel::OnChildAdded( vgui2::VPANEL child )
{
	if( g_pTaskbar )
		g_pTaskbar->AddTask( child );
}

void CBasePanel::PaintBackground()
{
	int swide, stall;
	vgui2::surface()->GetScreenSize( swide, stall );

	auto pszLevelName = engine->pfnGetLevelName();

	const bool bLoadingState =
		m_eBackgroundState == BACKGROUND_LOADING ||
		m_eBackgroundState == BACKGROUND_LOADINGTRANSITION;

	// Draw transparently if a level is loaded, but keep the loading background
	// visible during transitions and never dim a career match.
	const bool bInGameOverlay =
		pszLevelName && *pszLevelName &&
		m_eBackgroundState != BACKGROUND_CAREERLOAD &&
		!bLoadingState;

	static int s_iLogCount = 0;
	if( s_iLogCount++ < 24 )
	{
		Android_Log( 4, "GUI_BG state=%d level='%s' sw=%d stall=%d",
			static_cast<int>( m_eBackgroundState ),
			pszLevelName ? pszLevelName : "", swide, stall );
		Android_Log( 4, "GUI_BG_DECIDE overlay=%d loading=%d career=%d",
			bInGameOverlay ? 1 : 0, bLoadingState ? 1 : 0,
			m_eBackgroundState == BACKGROUND_CAREERLOAD ? 1 : 0 );
	}

#ifdef __ANDROID__
	// A dark, non-black base layer is painted first on Android. It survives
	// every state below, including the in-game overlay and black states.
	DrawFallbackBackground( swide, stall );
#endif

	if( bInGameOverlay )
	{
#ifdef __ANDROID__
		// The old 50% black overlay made the screen look pitch black over an
		// uninitialized/loading scene. Keep only a light dim.
		vgui2::surface()->DrawSetColor( 0, 0, 0, 64 );
#else
		vgui2::surface()->DrawSetColor( 0, 0, 0, 128 );
#endif
		vgui2::surface()->DrawFilledRect( 0, 0, swide, stall );
		return;
	}

	switch( m_eBackgroundState )
	{
	case BACKGROUND_BLACK:
	case BACKGROUND_CAREERLOAD:
#ifdef __ANDROID__
		DrawFallbackBackground( swide, stall );
#else
		vgui2::surface()->DrawSetColor( 0, 0, 0, 255 );
		vgui2::surface()->DrawFilledRect( 0, 0, swide, stall );
#endif
		break;

	case BACKGROUND_DESKTOPIMAGE:
	case BACKGROUND_LOADING:
	case BACKGROUND_LOADINGTRANSITION:
		// Always paint an opaque base first. If the TGA layout is missing on
		// Android the menu must not degrade to a black screen.
		DrawFallbackBackground( swide, stall );
		DrawBackgroundImage();
		break;

	default:
		DrawFallbackBackground( swide, stall );
		break;
	}
}

void CBasePanel::ApplySchemeSettings( vgui2::IScheme* pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );

	// Scheme can be reapplied; never keep stale textures or resolution.
	m_ImageID.RemoveAll();
	m_iBaseResX = 800;
	m_iBaseResY = 600;

	auto hFile = vgui2::filesystem()->Open( "resource/BackgroundLayout.txt", "rt" );

	if( FILESYSTEM_INVALID_HANDLE == hFile )
	{
		Android_Log( 4, "GameUI: BackgroundLayout.txt missing; using fallback background\n" );
		return;
	}

	auto size = vgui2::filesystem()->Size( hFile );
	if( size <= 0 || size > ( 1 << 20 ) )
	{
		vgui2::filesystem()->Close( hFile );
		Android_Log( 4, "GameUI: BackgroundLayout.txt invalid; using fallback background\n" );
		return;
	}

	auto pszBuffer = reinterpret_cast<char*>( stackalloc( size + 1 ) );

	vgui2::filesystem()->Read( pszBuffer, size, hFile );
	pszBuffer[ size ] = '\0';

	vgui2::filesystem()->Close( hFile );

	int vid_level = 0;
	gameuifuncs->GetCurrentRenderer( nullptr, 0, nullptr, nullptr, nullptr, &vid_level );

	auto pszData = pszBuffer;

	char token[ 512 ];

	while( pszData && *pszData )
	{
		pszData = vgui2::filesystem()->ParseFile( pszData, token, nullptr );

		if( !pszData || !token[ 0 ] )
			break;

		if( !stricmp( token, "resolution" ) )
		{
			pszData = vgui2::filesystem()->ParseFile( pszData, token, nullptr );
			m_iBaseResX = strtol( token, nullptr, 10 );

			pszData = vgui2::filesystem()->ParseFile( pszData, token, nullptr );
			m_iBaseResY = strtol( token, nullptr, 10 );
		}
		else
		{
			char imageName[ 512 ];
			Q_strncpy( imageName, token, sizeof( imageName ) );

			auto pszExt = strstr( imageName, ".tga" );
			if( pszExt )
				*pszExt = '\0';

			const int imageID = vgui2::surface()->CreateNewTextureID();
			vgui2::surface()->DrawSetTextureFile( imageID, imageName, vid_level == 0, false );

			int imageW = 0;
			int imageH = 0;
			vgui2::surface()->DrawGetTextureSize( imageID, imageW, imageH );

			pszData = vgui2::filesystem()->ParseFile( pszData, token, nullptr );
			const bool bScaled = !stricmp( token, "scaled" ) || !stricmp( token, "fit" );

			pszData = vgui2::filesystem()->ParseFile( pszData, token, nullptr );
			const int imageX = strtol( token, nullptr, 10 );

			pszData = vgui2::filesystem()->ParseFile( pszData, token, nullptr );
			const int imageY = strtol( token, nullptr, 10 );

			if( !vgui2::surface()->IsTextureIDValid( imageID ) || imageW <= 0 || imageH <= 0 )
			{
				Android_Log( 4, "GameUI: background texture missing: %s\n", imageName );
				continue;
			}

			auto& image = m_ImageID[ m_ImageID.AddToTail() ];
			image.imageID = imageID;
			image.width = imageW;
			image.height = imageH;
			image.x = imageX;
			image.y = imageY;
			image.scaled = bScaled;
		}
	}

	stackfree( pszBuffer );
}

void CBasePanel::SetBackgroundRenderState( EBackgroundState state )
{
	m_eBackgroundState = state;
}

void CBasePanel::DrawFallbackBackground( int wide, int tall )
{
	static int s_iLogCount = 0;
	if( s_iLogCount++ < 12 )
		Android_Log( 4, "GUI_FALLBACK wide=%d tall=%d", wide, tall );

	if( wide <= 0 || tall <= 0 )
		return;

	constexpr int BANDS = 24;

	for( int i = 0; i < BANDS; ++i )
	{
		const int y0 = i * tall / BANDS;
		const int y1 = ( i + 1 ) * tall / BANDS;

		const float t = static_cast<float>( i ) / static_cast<float>( BANDS - 1 );

		const int r = 18 + static_cast<int>( 26 * t );
		const int g = 34 + static_cast<int>( 44 * t );
		const int b = 58 + static_cast<int>( 70 * t );

		vgui2::surface()->DrawSetColor( r, g, b, 255 );
		vgui2::surface()->DrawFilledRect( 0, y0, wide, y1 );
	}
}

void CBasePanel::DrawBackgroundImage()
{
	if( m_iBaseResX <= 0 || m_iBaseResY <= 0 || m_ImageID.Count() == 0 )
		return;

	int wide, tall;
	GetSize( wide, tall );

	int swide, stall;
	vgui2::surface()->GetScreenSize( swide, stall );

	const float xScale = static_cast<double>( swide ) / m_iBaseResX;
	const float yScale = static_cast<double>( stall ) / m_iBaseResY;

	for( int i = 0; i < m_ImageID.Count(); ++i )
	{
		const auto& image = m_ImageID[ i ];

		const auto xPos = static_cast<int>( round( image.x * xScale ) );
		const auto yPos = static_cast<int>( round( image.y * yScale ) );

		int dw, dt;

		if( image.scaled )
		{
			dw = static_cast<int>( round( ( image.x + image.width ) * xScale ) );
			dt = static_cast<int>( round( ( image.y + image.height ) * yScale ) );
		}
		else
		{
			dw = xPos + image.width;
			dt = yPos + image.height;
		}

		vgui2::surface()->DrawSetColor( 255, 255, 255, 255 );
		vgui2::surface()->DrawSetTexture( image.imageID );
		vgui2::surface()->DrawTexturedRect( xPos, yPos, dw, dt );
	}
}
