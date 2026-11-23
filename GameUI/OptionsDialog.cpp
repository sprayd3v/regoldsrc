#include <vgui/ILocalize.h>
#include <vgui_controls/Controls.h>

#include <android_support.h>
#include <vgui_controls/PropertySheet.h>

#include "GameUI_Interface.h"
#include "ModInfo.h"
#include "OptionsDialog.h"
#include "OptionsSubAdvanced.h"
#include "OptionsSubAudio.h"
#include "OptionsSubKeyboard.h"
#include "OptionsSubMouse.h"
#include "OptionsSubMultiplayer.h"
#include "OptionsSubVideo.h"
#include "OptionsSubVoice.h"
#include "Taskbar.h"

COptionsDialog::COptionsDialog( vgui2::Panel* parent )
	: BaseClass( parent, "OptionsDialog" )
{
	SetBounds( 0, 0, 512, 406 );
	SetSizeable( false );

	if( g_pTaskbar )
		g_pTaskbar->AddTask( GetVPanel() );

	SetTitle( "#GameUI_Options", true );

	// Construction order is logged so a bad page can be identified from
	// logcat without a debugger attached.
	#define OPTIONS_STAGE( name ) Android_Log( 4, "Options: creating %s", name )
	#define OPTIONS_STAGE_DONE( name ) Android_Log( 4, "Options: created %s", name )

	const char* pszGameDescription = ModInfo().GetGameDescription();
	const bool bIsHalfLife = pszGameDescription && !stricmp( pszGameDescription, "Half-Life" );

	if( ModInfo().IsMultiplayerOnly() && !ModInfo().IsSinglePlayerOnly() )
	{
		OPTIONS_STAGE( "Multiplayer" );
		AddPage( new COptionsSubMultiplayer( this ),  "#GameUI_Multiplayer" );
		OPTIONS_STAGE_DONE( "Multiplayer" );
	}

	OPTIONS_STAGE( "Keyboard" );
	AddPage( new COptionsSubKeyboard( this ), "#GameUI_Keyboard" );
	OPTIONS_STAGE_DONE( "Keyboard" );
	OPTIONS_STAGE( "Mouse" );
	AddPage( new COptionsSubMouse( this ), "#GameUI_Mouse" );
	OPTIONS_STAGE_DONE( "Mouse" );
	OPTIONS_STAGE( "Audio" );
	AddPage( new COptionsSubAudio( this ), "#GameUI_Audio" );
	OPTIONS_STAGE_DONE( "Audio" );
	OPTIONS_STAGE( "Video" );
	AddPage( new COptionsSubVideo( this ), "#GameUI_Video" );
	OPTIONS_STAGE_DONE( "Video" );

	if( !ModInfo().IsSinglePlayerOnly() || bIsHalfLife )
	{
		OPTIONS_STAGE( "Voice" );
		AddPage( new COptionsSubVoice( this ), "#GameUI_Voice" );
		OPTIONS_STAGE_DONE( "Voice" );
	}

	OPTIONS_STAGE( "Advanced" );
	AddPage( new COptionsSubAdvanced( this ), "#GameUI_Advanced" );
	OPTIONS_STAGE_DONE( "Advanced" );

	if( ModInfo().IsSinglePlayerOnly() && !bIsHalfLife )
	{
		OPTIONS_STAGE( "AdvancedNoEllipsis" );
		AddPage( new CMultiplayerAdvancedPage( this ), "#GameUI_AdvancedNoEllipsis" );
		OPTIONS_STAGE_DONE( "AdvancedNoEllipsis" );
	}

	if( !ModInfo().IsMultiplayerOnly() && 
		( !ModInfo().IsSinglePlayerOnly() || bIsHalfLife ) )
	{
		OPTIONS_STAGE( "Multiplayer" );
		AddPage( new COptionsSubMultiplayer( this ), "#GameUI_Multiplayer" );
		OPTIONS_STAGE_DONE( "Multiplayer" );
	}

	#undef OPTIONS_STAGE
	#undef OPTIONS_STAGE_DONE

	SetApplyButtonVisible( true );

	GetPropertySheet()->SetTabWidth( 72 );
}

void COptionsDialog::OnClose()
{
	BaseClass::OnClose();
	MarkForDeletion();
}

void COptionsDialog::Activate()
{
	BaseClass::Activate();
	EnableApplyButton( false );
}

void COptionsDialog::SetTitle( const char* title, bool surfaceTitle )
{
	BaseClass::SetTitle( title, surfaceTitle );

	if( g_pTaskbar )
	{
		auto pszTitle = vgui2::localize()->Find( title );

		wchar_t w_szTitle[ 1024 ];

		if( !pszTitle )
		{
			vgui2::localize()->ConvertANSIToUnicode( title, w_szTitle, sizeof( w_szTitle ) );
			pszTitle = w_szTitle;
		}

		g_pTaskbar->SetTitle( GetVPanel(), pszTitle );
	}
}

void COptionsDialog::Run()
{
	SetTitle( "#GameUI_Options", true );

	Activate();
}
