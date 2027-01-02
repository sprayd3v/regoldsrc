#include "winheaders.h"

#ifndef _WIN32
#include "bitmap_posix.h"
#endif

#include <FileSystem.h>
#include <android_support.h>
#include <UtlBuffer.h>
#include <UtlRBTree.h>
#include <UtlSymbol.h>

#include <vgui/ISurface.h>
#include <vgui_controls/Controls.h>

#include "BitmapImagePanel.h"
#include "CreateMultiplayerGameServerPage.h"
#include "CvarSlider.h"
#include "CvarTextEntry.h"
#include "CvarToggleCheckButton.h"
#include "EngineInterface.h"
#include "LabeledCommandComboBox.h"
#include "LogoFile.h"
#include "ModInfo.h"
#include "OptionsSubMultiplayer.h"
#include "shared_util.h"

#define DIB_HEADER_MARKER   ((WORD) ('M' << 8) | 'B')
#define SUIT_HUE_START 192
#define SUIT_HUE_END 223
#define PLATE_HUE_START 160
#define PLATE_HUE_END 191

struct ColorItem_t
{
	const char* name;
	int r;
	int g;
	int b;
};

static const ColorItem_t itemlist[] = 
{
	{ "#Valve_Orange", 255, 120, 24 },
	{ "#Valve_Yellow", 225, 180, 24 },
	{ "#Valve_Blue", 0, 60, 255 },
	{ "#Valve_Ltblue", 0, 167, 255 },
	{ "#Valve_Green", 0, 167, 0 },
	{ "#Valve_Red", 255, 43, 0 },
	{ "#Valve_Brown", 123, 73, 0 },
	{ "#Valve_Ltgray", 100, 100, 100 },
	{ "#Valve_Dkgray", 36, 36, 36 }
};

static const ColorItem_t s_crosshairColors[] =
{
	{ "#Valve_Green",	50,		250,	50 },
	{ "#Valve_Red",		250,	50,		50 },
	{ "#Valve_Blue",	50,		50,		250 },
	{ "#Valve_Yellow",	250,	250,	50 },
	{ "#Valve_Ltblue",	50,		250,	250 }
};

static void PaletteHueReplace( RGBQUAD *palSrc, int newHue, int Start, int end )
{
	int i;
	float r, b, g;
	float maxcol, mincol;
	float hue, val, sat;

	hue = ( float ) ( newHue * ( 360.0 / 255 ) );

	for( i = Start; i <= end; i++ )
	{
		b = palSrc[ i ].rgbBlue;
		g = palSrc[ i ].rgbGreen;
		r = palSrc[ i ].rgbRed;

		maxcol = max( max( r, g ), b ) / 255.0f;
		mincol = min( min( r, g ), b ) / 255.0f;

		val = maxcol;
		sat = ( maxcol - mincol ) / maxcol;

		mincol = val * ( 1.0f - sat );

		if( hue <= 120 )
		{
			b = mincol;
			if( hue < 60 )
			{
				r = val;
				g = mincol + hue * ( val - mincol ) / ( 120 - hue );
			}
			else
			{
				g = val;
				r = mincol + ( 120 - hue )*( val - mincol ) / hue;
			}
		}
		else if( hue <= 240 )
		{
			r = mincol;
			if( hue < 180 )
			{
				g = val;
				b = mincol + ( hue - 120 )*( val - mincol ) / ( 240 - hue );
			}
			else
			{
				b = val;
				g = mincol + ( 240 - hue )*( val - mincol ) / ( hue - 120 );
			}
		}
		else
		{
			g = mincol;
			if( hue < 300 )
			{
				b = val;
				r = mincol + ( hue - 240 )*( val - mincol ) / ( 360 - hue );
			}
			else
			{
				r = val;
				b = mincol + ( 360 - hue )*( val - mincol ) / ( hue - 240 );
			}
		}

		palSrc[ i ].rgbBlue = ( unsigned char ) ( b * 255 );
		palSrc[ i ].rgbGreen = ( unsigned char ) ( g * 255 );
		palSrc[ i ].rgbRed = ( unsigned char ) ( r * 255 );
	}
}

CrosshairImagePanel::CrosshairImagePanel( vgui2::Panel* parent, const char* name, CCvarToggleCheckButton* pAdditive )
	: BaseClass( parent, name )
{
	m_pAdditive = pAdditive;
	UpdateCrosshair( 50, 250, 50, 0 );
}

void CrosshairImagePanel::UpdateCrosshair( int r, int g, int b, int size )
{
	m_R = r;
	m_G = g;
	m_B = b;

	int screenWide, screenTall;
	vgui2::surface()->GetScreenSize( screenWide, screenTall );
	if( size == 0 )
	{
		if( screenWide <= 640 )
		{
			// if the screen width is 640 or less, set the crosshair num to 3 (large)
			size = 1;
		}
		else if( screenWide < 1024 )
		{
			// if the screen width is between 640 and 1024, set the crosshair num to 2 (medium)
			size = 2;
		}
		else
		{
			// if the screen width is 1024 or greater, set the crosshair num to 1 (small)
			size = 3;
		}
	}

	int scaleBase = 1024;
	switch( size )
	{
	case 3:
		scaleBase = 640;
		break;
	case 2:
		scaleBase = 800;
		break;
	default:
		scaleBase = 1024;
		break;
	}

	m_barSize = ( int ) 9 * screenWide / scaleBase;
	m_barGap = ( int ) 5 * screenWide / scaleBase;
}

void CrosshairImagePanel::Paint()
{
	BaseClass::Paint();

	if( !m_pAdditive )
		return;

	int wide, tall;
	GetSize( wide, tall );

	bool additive = m_pAdditive->IsSelected();

	auto pfnFill = additive ? engine->pfnFillRGBA : engine->pfnFillRGBABlend;

	pfnFill( ( wide / 2 - m_barGap - m_barSize ) + 1, tall / 2, m_barSize, 1, m_R, m_G, m_B, 255 );
	pfnFill( wide / 2 + m_barGap, tall / 2, m_barSize, 1, m_R, m_G, m_B, 255 );
	pfnFill( wide / 2, tall / 2 - m_barGap - m_barSize, 1, m_barSize, m_R, m_G, m_B, 255 );
	pfnFill( wide / 2, tall / 2 + m_barGap, 1, m_barSize, m_R, m_G, m_B, 255 );
}

COptionsSubMultiplayer::COptionsSubMultiplayer( vgui2::Panel* parent )
	: BaseClass( parent, "OptionsSubMultiplayer" )
{
	auto pCancel = new vgui2::Button( this, "Cancel", "#GameUI_Cancel" );
	pCancel->SetCommand( "Close" );

	auto pOk = new vgui2::Button( this, "OK", "#GameUI_OK" );
	pOk->SetCommand( "Ok" );

	auto pApply = new vgui2::Button( this, "Apply", "#GameUI_Apply" );
	pApply->SetCommand( "Apply" );

	auto pAdvanced = new vgui2::Button( this, "Advanced", "#GameUI_AdvancedEllipsis" );
	pAdvanced->SetCommand( "Advanced" );

	auto pPlayerName = new vgui2::Label( this, "NameLabel", "#GameUI_PlayerName" );

	m_pNameTextEntry = new CCvarTextEntry( this, "NameEntry", "name" );

	m_pPrimaryColorSlider = new CCvarSlider( this, "Primary Color Slider", "#GameUI_PrimaryColor", 0.0, 255.0, "topcolor", false );
	m_pSecondaryColorSlider = new CCvarSlider( this, "Secondary Color Slider", "#GameUI_SecondaryColor", 0.0, 255.0, "bottomcolor", false );
	
	m_pHighQualityModelCheckBox = new CCvarToggleCheckButton( this, "High Quality Models", "#GameUI_HighModels", "cl_himodels" );
	
	m_pModelList = new CLabeledCommandComboBox( this, "Player model" );
	InitModelList( m_pModelList );

	m_pLogoList = new CLabeledCommandComboBox( this, "SpraypaintList" );
	m_LogoName[ 0 ] = '\0';
	InitLogoList( m_pLogoList );

	m_pColorList = new CLabeledCommandComboBox( this, "SpraypaintColor" );

	auto pszLogoColor = engine->pfnGetCvarString( "cl_logocolor" );

	char sz[ 128 ];

	int selected = 0;

	for( int i = 0; i < ARRAYSIZE( itemlist ); ++i )
	{
		const auto& color = itemlist[ i ];

		sprintf( sz, "cl_logocolor %s\n", color.name );
		m_pColorList->AddItem( color.name, sz );

		if( pszLogoColor && !stricmp( pszLogoColor, color.name ) )
			selected = i;
	}

	m_pColorList->SetInitialItem( selected );
	m_pColorList->AddActionSignalTarget( this );

	m_pModelImage = new CBitmapImagePanel( this, "ModelImage", nullptr );
	m_pModelImage->AddActionSignalTarget( this );

	m_pLogoImage = new CBitmapImagePanel( this, "LogoImage", nullptr );
	m_pLogoImage->AddActionSignalTarget( this );

	m_nTopColor = 30;
	m_nBottomColor = 6;
	m_pCrosshairImage = 0;
	m_pCrosshairSize = 0;
	m_pCrosshairTranslucencyCheckbox = 0;
	m_pCrosshairColorComboBox = 0;
	m_displayedCrosshairColorRed = -1;
	m_displayedCrosshairColorGreen = -1;
	m_displayedCrosshairColorBlue = -1;

	const char* pszGameDirectory = gEngfuncs.pfnGetGameDirectory();
	const bool bIsCounterStrike = pszGameDirectory &&
		( !stricmp( pszGameDirectory, "czero" ) ||
		  !stricmp( pszGameDirectory, "terror" ) ||
		  !stricmp( pszGameDirectory, "cstrike" ) ||
		  !stricmp( pszGameDirectory, "cstrike_beta" ) );

	if( bIsCounterStrike )
	{
		m_displayedCrosshairColorGreen = 250;
		m_displayedCrosshairColorBlue = 50;
		m_displayedCrosshairColorRed = 50;

		m_pCrosshairColorComboBox = new vgui2::ComboBox( this, "CrosshairColorComboBox", 6, false );

		InitCrosshairColorEntries();

		m_pCrosshairSize = new CLabeledCommandComboBox( this, "CrosshairSizeComboBox" );

		m_pCrosshairTranslucencyCheckbox = new CCvarToggleCheckButton( this, "CrosshairTranslucencyCheckbox", "#GameUI_Translucent", "cl_crosshair_translucent" );
		
		InitCrosshairSizeList( m_pCrosshairSize );

		m_pCrosshairImage = new CrosshairImagePanel( this, "CrosshairImage", m_pCrosshairTranslucencyCheckbox );
		
		RedrawCrosshairImage();
	}

	m_nLogoR = 255;
	m_nLogoG = 255;
	m_nLogoB = 255;

	LoadControlSettings( "resource/OptionsSubMultiplayer.res" );

	if( ModInfo().NoModels() )
	{
		if( m_pModelImage )
			m_pModelImage->SetVisible( false );

		if( m_pModelList )
			m_pModelList->SetVisible( false );

		if( m_pPrimaryColorSlider )
			m_pPrimaryColorSlider->SetVisible( false );

		if( m_pSecondaryColorSlider )
			m_pSecondaryColorSlider->SetVisible( false );

		auto pLabel1 = FindChildByName( "Label1", false );
		if( pLabel1 )
			pLabel1->SetVisible( false );

		auto pColors = FindChildByName( "Colors", false );
		if( pColors )
			pColors->SetVisible( false );
	}

	if( ModInfo().NoHiModel() )
	{
		if( m_pHighQualityModelCheckBox )
			m_pHighQualityModelCheckBox->SetVisible( false );
	}
}

void COptionsSubMultiplayer::OnResetData()
{
	//Nothing
}

void COptionsSubMultiplayer::OnApplyButtonEnable()
{
	PostMessage( GetParent(), new KeyValues( "ApplyButtonEnable" ) );

	InvalidateLayout();
}

void COptionsSubMultiplayer::OnCommand( const char* command )
{
	if( !stricmp( command, "Advanced" ) )
	{
		if( !m_hMultiplayerAdvancedDialog )
		{
			m_hMultiplayerAdvancedDialog = new CMultiplayerAdvancedDialog( this );
		}
		
		m_hMultiplayerAdvancedDialog->Activate();
	}

	BaseClass::OnCommand( command );
}

void COptionsSubMultiplayer::OnApplyChanges()
{
	m_pPrimaryColorSlider->ApplyChanges();
	m_pSecondaryColorSlider->ApplyChanges();
	m_pModelList->ApplyChanges();
	m_pLogoList->ApplyChanges();

	m_pLogoList->GetText( m_LogoName, ARRAYSIZE( m_LogoName ) );

	m_pColorList->ApplyChanges();
	m_pHighQualityModelCheckBox->ApplyChanges();

	m_pNameTextEntry->ApplyChanges( false );

	if( m_pCrosshairSize )
		m_pCrosshairSize->ApplyChanges();

	if( m_pCrosshairTranslucencyCheckbox )
		m_pCrosshairTranslucencyCheckbox->ApplyChanges();

	ApplyCrosshairColorChanges();

	auto pszItem = m_pColorList->GetActiveItemCommand();

	if( pszItem && *pszItem && !strncmp( pszItem, "cl_logocolor ", 13 ) )
	{
		auto pszFileName = pszItem + 13;
		char cmd[ 512 ];
		snprintf( cmd, ARRAYSIZE( cmd ) - 1, "cl_logofile %s\n", m_LogoName );
		engine->pfnClientCmd( cmd );

		char infile[ 256 ];
		snprintf( infile, sizeof( infile ), "logos/%s.tga", m_LogoName );

		if( vgui2::filesystem()->FileExists( infile ) )
		{
			UpdateLogoWADFromTGA( infile );
			return;
		}

		int r = 0, g = 0, b = 0;

		for( int i = 0; i < ARRAYSIZE( itemlist ); ++i )
		{
			if( !strnicmp( pszFileName, itemlist[ i ].name, strlen( itemlist[ i ].name ) ) )
			{
				r = itemlist[ i ].r;
				g = itemlist[ i ].g;
				b = itemlist[ i ].b;
				break;
			}
		}

		strcpy( infile, "logos/remapped.bmp" );

		auto hFile = vgui2::filesystem()->Open( infile, "rb" );

		if( hFile )
		{
			const int uiSize = static_cast<int>( vgui2::filesystem()->Size( hFile ) );

			BITMAPFILEHEADER bmfHeader = {};

			if( uiSize > static_cast<int>( sizeof( bmfHeader ) ) &&
				vgui2::filesystem()->Read( &bmfHeader, sizeof( bmfHeader ), hFile ) ==
					static_cast<int>( sizeof( bmfHeader ) ) &&
				bmfHeader.bfType == DIB_HEADER_MARKER )
			{
				const int uiBufSize = uiSize - static_cast<int>( sizeof( bmfHeader ) );
				char* pBuffer = static_cast<char*>( malloc( uiBufSize ) );
				if( pBuffer )
				{
					if( vgui2::filesystem()->Read( pBuffer, uiBufSize, hFile ) == uiBufSize )
						UpdateLogoWAD( pBuffer, r, g, b );
					free( pBuffer );
				}
			}

			vgui2::filesystem()->Close( hFile );
		}
	}
}

void COptionsSubMultiplayer::InitModelList( CLabeledCommandComboBox* cb )
{
	vgui2::filesystem()->RemoveFile( "models/player/remapped.bmp", "GAMECONFIG" );
	vgui2::filesystem()->RemoveFile( "models/player/remapped.bmp", "GAME" );
	vgui2::filesystem()->RemoveFile( "models/player/remapped.bmp", nullptr );

	auto pszModel = engine->pfnGetCvarString( "model" );

	char currentmodel[ 64 ];
	currentmodel[ 0 ] = '\0';

	if( pszModel )
		Q_strncpy( currentmodel, pszModel, sizeof( currentmodel ) );

	char cmdstring[ 256 ];

	FileFindHandle_t findHandle = -1;
	auto pszFileName = vgui2::filesystem()->FindFirst( "models/player/*.*", &findHandle );

	int iInitialItem = 0;

	if( pszFileName )
	{
		int c = 0;

		do
		{
			if( vgui2::filesystem()->FindIsDirectory( findHandle ) && *pszFileName != '.' )
			{
				snprintf( cmdstring, ARRAYSIZE( cmdstring ), "model %s\n", pszFileName );

				if( !stricmp( currentmodel, pszFileName ) )
					iInitialItem = c;

				cb->AddItem( pszFileName, cmdstring );
				++c;
			}
		}
		while( ( pszFileName = vgui2::filesystem()->FindNext( findHandle ) ) != nullptr );
	}

	if( pszFileName )
		vgui2::filesystem()->FindClose( findHandle );

	cb->SetInitialItem( iInitialItem );
}

void COptionsSubMultiplayer::RedrawCrosshairImage()
{
	if( m_pCrosshairColorComboBox )
	{
		auto pItemData = m_pCrosshairColorComboBox->GetActiveItemUserData();
		if( !pItemData )
			return;

		const int r = pItemData->GetInt( "red", 0 );
		const int g = pItemData->GetInt( "green", 0 );
		const int b = pItemData->GetInt( "blue", 0 );

		if( m_displayedCrosshairColorRed != r ||
			m_displayedCrosshairColorGreen != g ||
			m_displayedCrosshairColorBlue != b )
		{
			m_displayedCrosshairColorRed = r;
			m_displayedCrosshairColorGreen = g;
			m_displayedCrosshairColorBlue = b;

			OnApplyButtonEnable();
		}

		if( m_pCrosshairImage )
		{
			if( m_pCrosshairSize )
			{	
				m_pCrosshairImage->UpdateCrosshair(
					m_displayedCrosshairColorRed,
					m_displayedCrosshairColorGreen,
					m_displayedCrosshairColorBlue,
					m_pCrosshairSize->GetActiveItem()
				);
			}
		}
	}
}

void COptionsSubMultiplayer::InitCrosshairColorEntries()
{
	int r = 50;
	int g = 250;
	int b = 50;

	const char* pszCrosshairColor = engine->pfnGetCvarString( "cl_crosshair_color" );

	if( pszCrosshairColor )
	{
		int parsedR, parsedG, parsedB;

		pszCrosshairColor = SharedParse( pszCrosshairColor );

		auto pszToken = SharedGetToken();

		if( pszToken )
		{
			parsedR = strtol( pszToken, nullptr, 10 );

			pszCrosshairColor = SharedParse( pszCrosshairColor );
			pszToken = SharedGetToken();

			if( pszToken )
			{
				parsedG = strtol( pszToken, nullptr, 10 );

				pszCrosshairColor = SharedParse( pszCrosshairColor );
				pszToken = SharedGetToken();

				if( pszToken )
				{
					parsedB = strtol( pszToken, nullptr, 10 );

					r = parsedR;
					g = parsedG;
					b = parsedB;
				}
			}
		}
	}

	if( m_pCrosshairColorComboBox )
	{
		auto pData = new KeyValues( "data" );

		pData->Clear();

		int iCurrentCrosshairIndex = 0;

		for( int i = 0; i < ARRAYSIZE( s_crosshairColors ); ++i )
		{
			const auto& color = s_crosshairColors[ i ];

			pData->SetInt( "red", color.r );
			pData->SetInt( "green", color.g );
			pData->SetInt( "blue", color.b );

			m_pCrosshairColorComboBox->AddItem( color.name, pData );

			if( color.r == r &&
				color.g == g &&
				color.b == b )
				iCurrentCrosshairIndex = i;
		}

		m_pCrosshairColorComboBox->ActivateItemByRow( iCurrentCrosshairIndex );

		pData->deleteThis();
	}

	RedrawCrosshairImage();
}

void COptionsSubMultiplayer::InitCrosshairSizeList( CLabeledCommandComboBox* cb )
{
	if( cb )
	{
		cb->Reset();

		cb->AddItem( "#GameUI_Auto", "cl_crosshair_size auto" );
		cb->AddItem( "#GameUI_Small", "cl_crosshair_size small" );
		cb->AddItem( "#GameUI_Medium", "cl_crosshair_size medium" );
		cb->AddItem( "#GameUI_Large", "cl_crosshair_size large" );

		// The bundled Android client does not register the Counter-Strike
		// crosshair cvars, so pfnGetCvarString can return null here. Never
		// pass that to stricmp, and default to "auto" when it is missing.
		auto pszSize = engine->pfnGetCvarString( "cl_crosshair_size" );

		int iInitialItem = 0;

		if( pszSize )
		{
			if( !stricmp( pszSize, "small" ) )
			{
				iInitialItem = 1;
			}
			else if( !stricmp( pszSize, "medium" ) )
			{
				iInitialItem = 2;
			}
			else if( !stricmp( pszSize, "large" ) )
			{
				iInitialItem = 3;
			}
		}

		cb->SetInitialItem( iInitialItem );
	}
}

void COptionsSubMultiplayer::RemapPalette( char* filename, int topcolor, int bottomcolor )
{
	if( !filename || !*filename )
		return;

	char infile[ 256 ];
	Q_snprintf( infile, sizeof( infile ), "models/player/%s/%s.bmp", filename, filename );

	FileHandle_t file = vgui2::filesystem()->Open( infile, "rb" );
	if( file == FILESYSTEM_INVALID_HANDLE )
		return;

	const int dwFileSize = static_cast<int>( vgui2::filesystem()->Size( file ) );
	const int minSize = static_cast<int>( sizeof( BITMAPFILEHEADER ) +
		sizeof( BITMAPINFOHEADER ) + 256 * sizeof( RGBQUAD ) );

	BITMAPFILEHEADER bmfHeader = {};
	if( dwFileSize < minSize || dwFileSize > 4 * 1024 * 1024 ||
		vgui2::filesystem()->Read( &bmfHeader, sizeof( bmfHeader ), file ) !=
			static_cast<int>( sizeof( bmfHeader ) ) ||
		bmfHeader.bfType != DIB_HEADER_MARKER )
	{
		vgui2::filesystem()->Close( file );
		return;
	}

	const int dwBitsSize = dwFileSize - static_cast<int>( sizeof( bmfHeader ) );
	char* pDIB = static_cast<char*>( calloc( dwBitsSize, 1 ) );
	if( !pDIB )
	{
		vgui2::filesystem()->Close( file );
		return;
	}

	if( vgui2::filesystem()->Read( pDIB, dwBitsSize, file ) != dwBitsSize )
	{
		free( pDIB );
		vgui2::filesystem()->Close( file );
		return;
	}

	LPBITMAPINFO lpbmi = reinterpret_cast<LPBITMAPINFO>( pDIB );
	if( lpbmi->bmiHeader.biSize < sizeof( BITMAPINFOHEADER ) ||
		lpbmi->bmiHeader.biBitCount != 8 ||
		lpbmi->bmiHeader.biWidth <= 0 || lpbmi->bmiHeader.biHeight == 0 )
	{
		free( pDIB );
		vgui2::filesystem()->Close( file );
		return;
	}

	// A missing biClrUsed means a full 256-entry palette.
	const int colors = lpbmi->bmiHeader.biClrUsed ?
		static_cast<int>( lpbmi->bmiHeader.biClrUsed ) : 256;

	if( colors > 256 )
	{
		PaletteHueReplace( lpbmi->bmiColors, topcolor, SUIT_HUE_START, SUIT_HUE_END );
		PaletteHueReplace( lpbmi->bmiColors, bottomcolor, PLATE_HUE_START, PLATE_HUE_END );
	}
	else if( colors > PLATE_HUE_END )
	{
		PaletteHueReplace( lpbmi->bmiColors, bottomcolor, PLATE_HUE_START, PLATE_HUE_END );
	}

	vgui2::filesystem()->Close( file );

	const char* outfile = "models/player/remapped.bmp";
	vgui2::filesystem()->RemoveFile( outfile, "GAMECONFIG" );
	vgui2::filesystem()->CreateDirHierarchy( "models/player", "GAMECONFIG" );
	file = vgui2::filesystem()->Open( outfile, "wb", "GAMECONFIG" );
	if( file != FILESYSTEM_INVALID_HANDLE )
	{
		vgui2::filesystem()->Write( &bmfHeader, sizeof( bmfHeader ), file );
		vgui2::filesystem()->Write( pDIB, dwBitsSize, file );
		vgui2::filesystem()->Close( file );
	}

	free( pDIB );
}

void COptionsSubMultiplayer::RemapModel()
{
	char modelname[ 256 ];
	m_pModelList->GetText( modelname, ARRAYSIZE( modelname ) );

	if( modelname[ 0 ] )
	{
		char texture[ 256 ] = "models/player/remapped";

		RemapPalette( modelname, m_nTopColor, m_nBottomColor );
		if( vgui2::filesystem()->FileExists( "models/player/remapped.bmp" ) )
			m_pModelImage->setTexture( texture );
	}
}

void COptionsSubMultiplayer::OnSliderMoved( KeyValues* data )
{
	m_nTopColor = static_cast<int>( m_pPrimaryColorSlider->GetSliderValue() );
	m_nBottomColor = static_cast<int>( m_pSecondaryColorSlider->GetSliderValue() );

	RemapModel();
	RedrawCrosshairImage();
}

void COptionsSubMultiplayer::ColorForName( const char* pszColorName, int& r, int& g, int& b )
{
	r = 0;
	g = 0;
	b = 0;

	for( const auto& color : itemlist )
	{
		if( !strnicmp( pszColorName, color.name, strlen( color.name ) ) )
		{
			r = color.r;
			g = color.g;
			b = color.b;
			return;
		}
	}
}

void COptionsSubMultiplayer::RemapLogoPalette( char* filename, int r, int g, int b )
{
	if( !filename || !*filename )
		return;

	char infile[ 256 ];
	snprintf( infile, sizeof( infile ), "logos/%s.bmp", filename );

	auto hInFile = vgui2::filesystem()->Open( infile, "rb" );
	if( !hInFile )
		return;

	const int uiSize = static_cast<int>( vgui2::filesystem()->Size( hInFile ) );
	const int minSize = static_cast<int>( sizeof( BITMAPFILEHEADER ) +
		sizeof( BITMAPINFOHEADER ) + 256 * sizeof( RGBQUAD ) );

	if( uiSize < minSize || uiSize > 4 * 1024 * 1024 )
	{
		vgui2::filesystem()->Close( hInFile );
		return;
	}

	BITMAPFILEHEADER bmfHeader = {};
	if( vgui2::filesystem()->Read( &bmfHeader, sizeof( bmfHeader ), hInFile ) !=
			static_cast<int>( sizeof( bmfHeader ) ) ||
		bmfHeader.bfType != DIB_HEADER_MARKER )
	{
		vgui2::filesystem()->Close( hInFile );
		return;
	}

	const int uiBufferSize = uiSize - static_cast<int>( sizeof( bmfHeader ) );
	char* pBuffer = static_cast<char*>( malloc( uiBufferSize ) );
	if( !pBuffer )
	{
		vgui2::filesystem()->Close( hInFile );
		return;
	}

	if( vgui2::filesystem()->Read( pBuffer, uiBufferSize, hInFile ) != uiBufferSize )
	{
		free( pBuffer );
		vgui2::filesystem()->Close( hInFile );
		return;
	}

	BITMAPINFO* pInfo = reinterpret_cast<BITMAPINFO*>( pBuffer );
	if( pInfo->bmiHeader.biSize < sizeof( BITMAPINFOHEADER ) ||
		pInfo->bmiHeader.biBitCount != 8 ||
		pInfo->bmiHeader.biWidth <= 0 || pInfo->bmiHeader.biHeight == 0 )
	{
		free( pBuffer );
		vgui2::filesystem()->Close( hInFile );
		return;
	}

	const int headerBytes = static_cast<int>( pInfo->bmiHeader.biSize );
	int colors = pInfo->bmiHeader.biClrUsed ? static_cast<int>( pInfo->bmiHeader.biClrUsed ) : 256;
	if( colors > 256 )
		colors = 256;
	if( colors < 1 || headerBytes + colors * 4 > uiBufferSize )
		colors = ( uiBufferSize - headerBytes ) / 4;
	if( colors < 1 )
	{
		free( pBuffer );
		vgui2::filesystem()->Close( hInFile );
		return;
	}

	auto pColor = pInfo->bmiColors;
	for( int i = 0; i < colors; ++i, ++pColor )
	{
		pColor->rgbRed = static_cast<unsigned char>( i * ( r / 255.0 ) );
		pColor->rgbGreen = static_cast<unsigned char>( i * ( g / 255.0 ) );
		pColor->rgbBlue = static_cast<unsigned char>( i * ( b / 255.0 ) );
	}

	vgui2::filesystem()->Close( hInFile );

	const char* outfile = "logos/remapped.bmp";
	vgui2::filesystem()->RemoveFile( outfile, "GAMECONFIG" );
	vgui2::filesystem()->CreateDirHierarchy( "logos", "GAMECONFIG" );
	auto hOutFile = vgui2::filesystem()->Open( outfile, "wb", "GAMECONFIG" );

	if( hOutFile )
	{
		vgui2::filesystem()->Write( &bmfHeader, sizeof( bmfHeader ), hOutFile );
		vgui2::filesystem()->Write( pBuffer, uiBufferSize, hOutFile );
		vgui2::filesystem()->Close( hOutFile );
	}

	free( pBuffer );
}

void COptionsSubMultiplayer::RemapLogo()
{
	char logoname[ 256 ];
	m_pLogoList->GetText( logoname, ARRAYSIZE( logoname ) );

	if( !logoname[ 0 ] )
		return;

	char texture[ 256 ];
	snprintf( texture, sizeof( texture ), "logos/%s.tga", logoname );

	if( vgui2::filesystem()->FileExists( texture ) )
	{
		snprintf( texture, sizeof( texture ), "logos/%s", logoname );
		m_pColorList->SetEnabled( false );
		m_pLogoImage->setTexture( texture );
		return;
	}

	strcpy( texture, "logos/remapped" );

	auto pszItem = m_pColorList->GetActiveItemCommand();

	if( !pszItem || strncmp( pszItem, "cl_logocolor ", 13 ) )
		return;

	auto pszFileName = pszItem + 13;

	int r = 0, g = 0, b = 0;

	for( int i = 0; i < ARRAYSIZE( itemlist ); ++i )
	{
		if( !strnicmp( pszFileName, itemlist[ i ].name, strlen( itemlist[ i ].name ) ) )
		{
			r = itemlist[ i ].r;
			g = itemlist[ i ].g;
			b = itemlist[ i ].b;
			break;
		}
	}

	RemapLogoPalette( logoname, r, g, b );
	m_pColorList->SetEnabled( true );
	if( vgui2::filesystem()->FileExists( "logos/remapped.bmp" ) )
		m_pLogoImage->setTexture( texture );
}

void COptionsSubMultiplayer::OnTextChanged( vgui2::Panel* panel )
{
	if( m_pNameTextEntry != panel )
	{
		RemapModel();
		RemapLogo();
		RedrawCrosshairImage();
	}
}

void COptionsSubMultiplayer::ApplyCrosshairColorChanges()
{
	if( m_displayedCrosshairColorRed != -1 &&
		m_displayedCrosshairColorGreen != -1 &&
		m_displayedCrosshairColorBlue != -1 )
	{
		char cmd[ 256 ];
		cmd[ 0 ] = '\0';

		sprintf(
			cmd, "%d %d %d",
			m_displayedCrosshairColorRed,
			m_displayedCrosshairColorGreen,
			m_displayedCrosshairColorBlue
		);

		engine->Cvar_Set( "cl_crosshair_color", cmd );
	}
}

void COptionsSubMultiplayer::InitLogoList( CLabeledCommandComboBox* cb )
{
	vgui2::filesystem()->RemoveFile( "logos/remapped.bmp", "GAMECONFIG" );
	vgui2::filesystem()->RemoveFile( "logos/remapped.bmp", "GAME" );
	vgui2::filesystem()->RemoveFile( "logos/remapped.bmp", nullptr );

	CUtlRBTree<CUtlSymbol, short> treeMapNames( &CaselessStringLessThan );

	auto logofile = engine->pfnGetCvarString( "cl_logofile" );
	Android_Log( 4, "OptionsMP: cl_logofile=%p '%s'",
		(const void*)logofile, logofile ? logofile : "(null)" );

	char directory[ 512 ] = "logos/*.bmp";

	FileFindHandle_t fh = -1;
	auto pszFileName = vgui2::filesystem()->FindFirst( directory, &fh );

	if( pszFileName )
	{
		char filename[ 512 ];

		do
		{
			if( stricmp( pszFileName, "remapped.bmp" ) && *pszFileName != '.' && *pszFileName )
			{
				Q_strncpy( filename, pszFileName, sizeof( filename ) );

				const auto uiFilenameLength = strlen( filename );

				if( uiFilenameLength > 3 )
					filename[ uiFilenameLength - 4 ] = '\0';

				treeMapNames.InsertIfNotFound( CUtlSymbol( filename ) );
			}
		}
		while( ( pszFileName = vgui2::filesystem()->FindNext( fh ) ) != nullptr );
	}

	if( pszFileName )
		vgui2::filesystem()->FindClose( fh );

	int iItem = 0;

	for( auto i = treeMapNames.FirstInorder();
		 i != treeMapNames.InvalidIndex();
		 i = treeMapNames.NextInorder( i ) )
	{
		const auto& file = treeMapNames[ i ];

		cb->AddItem( file.String(), "" );

		// cl_logofile is not registered by the bundled HLSDK client on
		// Android; stricmp with a null cvar string crashes here.
		if( logofile && !stricmp( file.String(), logofile ) )
			cb->SetInitialItem( iItem );

		++iItem;
	}
}
