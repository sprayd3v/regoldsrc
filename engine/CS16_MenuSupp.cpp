// CS16_MenuSupp.cpp
//
// In-engine Counter-Strike 1.6 menu panel (team/class selection and buy menu)
// shown by the cs16-client when its native Xash3D menu library is unavailable.
// The client forwards its VGUIMenu/BuyClose messages through the
// "cs16_menu" engine command; the panel sends regular CS 1.6 client commands
// (jointeam, joinclass, weapon buy commands) through the command buffer.

#include "quakedef.h"
#include "cmd.h"
#include "vgui_int.h"
#include "vgui2/BaseUISurface.h"
#include "android_support.h"

#include <vgui/ISurface.h>
#include <vgui/IVGui.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Frame.h>
#include <vgui_controls/Label.h>
#include <KeyValues.h>

#include <cstdio>
#include <cstring>
#include <cstdlib>

enum CS16MenuPage
{
	CS16_PAGE_HIDDEN = 0,
	CS16_PAGE_TEAM,
	CS16_PAGE_CLASS_T,
	CS16_PAGE_CLASS_CT,
	CS16_PAGE_BUY_MAIN,
	CS16_PAGE_BUY_PISTOLS,
	CS16_PAGE_BUY_SHOTGUNS,
	CS16_PAGE_BUY_SMGS,
	CS16_PAGE_BUY_RIFLES,
	CS16_PAGE_BUY_MGS,
	CS16_PAGE_BUY_EQUIP,
};

static const int CS16_MENU_MAX_BUTTONS = 14;

struct CS16MenuEntry
{
	const char* label;
	const char* command;
};

class CCS16MenuDialog : public vgui2::Frame
{
	DECLARE_CLASS_SIMPLE( CCS16MenuDialog, vgui2::Frame );

public:
	CCS16MenuDialog( vgui2::Panel* parent );
	~CCS16MenuDialog() override {}

	void OnCommand( const char* command ) override;
	void OnClose() override;
	void PerformLayout() override;

	void OpenPage( CS16MenuPage page, int team );
	void CloseMenu( void );
	bool IsOpen( void ) const { return m_Page != CS16_PAGE_HIDDEN; }

private:
	void BuildPage( void );
	void ActivateButton( int index );
	void AddEntry( int& count, CS16MenuEntry* entries, const char* label, const char* command );

	vgui2::Label* m_pTitle;
	vgui2::Label* m_pHint;
	vgui2::Button* m_pBtn[ CS16_MENU_MAX_BUTTONS ];
	char m_BtnCmd[ CS16_MENU_MAX_BUTTONS ][ 64 ];
	int m_NumBtns;
	CS16MenuPage m_Page;
	int m_Team; // 1 = T, 2 = CT
};

CCS16MenuDialog::CCS16MenuDialog( vgui2::Panel* parent )
	: BaseClass( parent, "CS16Menu", false )
{
	m_NumBtns = 0;
	m_Page = CS16_PAGE_HIDDEN;
	m_Team = 1;

	SetSizeable( false );
	SetBounds( 0, 0, 520, 440 );
	SetTitle( "Counter-Strike", true );

	m_pTitle = new vgui2::Label( this, "CS16MenuTitle", "Counter-Strike" );
	m_pTitle->SetContentAlignment( vgui2::Label::a_center );

	m_pHint = new vgui2::Label( this, "CS16MenuHint", "" );
	m_pHint->SetContentAlignment( vgui2::Label::a_center );

	for( int i = 0; i < CS16_MENU_MAX_BUTTONS; i++ )
	{
		char name[32], command[32];
		snprintf( name, sizeof( name ), "CS16MenuButton%d", i );
		snprintf( command, sizeof( command ), "csbtn %d", i );
		m_pBtn[i] = new vgui2::Button( this, name, "", this, command );
		m_pBtn[i]->SetVisible( false );
		m_BtnCmd[i][0] = 0;
	}

	InvalidateLayout( false, true );
}

void CCS16MenuDialog::AddEntry( int& count, CS16MenuEntry* entries, const char* label, const char* command )
{
	if( count >= CS16_MENU_MAX_BUTTONS )
		return;
	entries[count].label = label;
	entries[count].command = command;
	count++;
}

void CCS16MenuDialog::BuildPage( void )
{
	CS16MenuEntry entries[ CS16_MENU_MAX_BUTTONS ];
	int count = 0;
	const char* title = "Counter-Strike";
	const char* hint = "";
	CS16MenuPage nextPage = m_Page;
	char teamCmd[64];

	switch( m_Page )
	{
	case CS16_PAGE_TEAM:
		title = "SELECT TEAM";
		AddEntry( count, entries, "TERRORIST FORCES", "jointeam 1" );
		AddEntry( count, entries, "COUNTER-TERRORIST FORCES", "jointeam 2" );
		AddEntry( count, entries, "AUTO ASSIGN", "jointeam 5" );
		AddEntry( count, entries, "SPECTATOR", "jointeam 6" );
		AddEntry( count, entries, "CANCEL", "@close" );
		break;

	case CS16_PAGE_CLASS_T:
		title = "SELECT MODEL (TERRORIST)";
		AddEntry( count, entries, "MODEL 1", "joinclass 1" );
		AddEntry( count, entries, "MODEL 2", "joinclass 2" );
		AddEntry( count, entries, "MODEL 3", "joinclass 3" );
		AddEntry( count, entries, "MODEL 4", "joinclass 4" );
		AddEntry( count, entries, "AUTO SELECT", "joinclass 5" );
		AddEntry( count, entries, "CANCEL", "@close" );
		break;

	case CS16_PAGE_CLASS_CT:
		title = "SELECT MODEL (COUNTER-TERRORIST)";
		AddEntry( count, entries, "MODEL 1", "joinclass 1" );
		AddEntry( count, entries, "MODEL 2", "joinclass 2" );
		AddEntry( count, entries, "MODEL 3", "joinclass 3" );
		AddEntry( count, entries, "MODEL 4", "joinclass 4" );
		AddEntry( count, entries, "AUTO SELECT", "joinclass 5" );
		AddEntry( count, entries, "CANCEL", "@close" );
		break;

	case CS16_PAGE_BUY_MAIN:
		title = "BUY MENU";
		hint = ( m_Team == 2 ) ? "COUNTER-TERRORIST" : "TERRORIST";
		AddEntry( count, entries, "1   PISTOLS", "@page 5" );
		AddEntry( count, entries, "2   SHOTGUNS", "@page 6" );
		AddEntry( count, entries, "3   SUB-MACHINE GUNS", "@page 7" );
		AddEntry( count, entries, "4   RIFLES", "@page 8" );
		AddEntry( count, entries, "5   MACHINE GUNS", "@page 9" );
		AddEntry( count, entries, "6   PRIMARY AMMO", "primammo" );
		AddEntry( count, entries, "7   SECONDARY AMMO", "secammo" );
		AddEntry( count, entries, "8   EQUIPMENT", "@page 10" );
		AddEntry( count, entries, "AUTOBUY", "autobuy" );
		AddEntry( count, entries, "REBUY", "rebuy" );
		AddEntry( count, entries, "CANCEL", "@close" );
		break;

	case CS16_PAGE_BUY_PISTOLS:
		title = "BUY PISTOLS";
		AddEntry( count, entries, "GLOCK-18", "glock" );
		AddEntry( count, entries, "USP .45", "usp" );
		AddEntry( count, entries, "P228", "p228" );
		AddEntry( count, entries, "DESERT EAGLE", "deagle" );
		if( m_Team == 2 )
			AddEntry( count, entries, "FIVE-SEVEN", "fiveseven" );
		else
			AddEntry( count, entries, "DUAL ELITES", "elites" );
		AddEntry( count, entries, "BACK", "@page 4" );
		break;

	case CS16_PAGE_BUY_SHOTGUNS:
		title = "BUY SHOTGUNS";
		AddEntry( count, entries, "M3 SUPER 90", "m3" );
		AddEntry( count, entries, "XM1014", "xm1014" );
		AddEntry( count, entries, "BACK", "@page 4" );
		break;

	case CS16_PAGE_BUY_SMGS:
		title = "BUY SUB-MACHINE GUNS";
		if( m_Team == 2 )
			AddEntry( count, entries, "TMP", "tmp" );
		else
			AddEntry( count, entries, "MAC-10", "mac10" );
		AddEntry( count, entries, "MP5 NAVY", "mp5" );
		AddEntry( count, entries, "UMP45", "ump45" );
		AddEntry( count, entries, "P90", "p90" );
		AddEntry( count, entries, "BACK", "@page 4" );
		break;

	case CS16_PAGE_BUY_RIFLES:
		title = "BUY RIFLES";
		if( m_Team == 2 )
		{
			AddEntry( count, entries, "FAMAS", "famas" );
			AddEntry( count, entries, "SCOUT", "scout" );
			AddEntry( count, entries, "M4A1", "m4a1" );
			AddEntry( count, entries, "AUG", "aug" );
			AddEntry( count, entries, "SG 550", "sg550" );
			AddEntry( count, entries, "AWP", "awp" );
		}
		else
		{
			AddEntry( count, entries, "GALIL", "galil" );
			AddEntry( count, entries, "AK-47", "ak47" );
			AddEntry( count, entries, "SCOUT", "scout" );
			AddEntry( count, entries, "SG 552", "sg552" );
			AddEntry( count, entries, "AWP", "awp" );
			AddEntry( count, entries, "G3SG1", "g3sg1" );
		}
		AddEntry( count, entries, "BACK", "@page 4" );
		break;

	case CS16_PAGE_BUY_MGS:
		title = "BUY MACHINE GUNS";
		AddEntry( count, entries, "M249", "m249" );
		AddEntry( count, entries, "BACK", "@page 4" );
		break;

	case CS16_PAGE_BUY_EQUIP:
		title = "BUY EQUIPMENT";
		AddEntry( count, entries, "KEVLAR VEST", "vest" );
		AddEntry( count, entries, "KEVLAR + HELMET", "vesthelm" );
		AddEntry( count, entries, "FLASHBANG", "flash" );
		AddEntry( count, entries, "HE GRENADE", "hegren" );
		AddEntry( count, entries, "SMOKE GRENADE", "sgren" );
		if( m_Team == 2 )
		{
			AddEntry( count, entries, "DEFUSE KIT", "defuser" );
			AddEntry( count, entries, "TACTICAL SHIELD", "shield" );
		}
		AddEntry( count, entries, "NIGHTVISION", "nvgs" );
		AddEntry( count, entries, "BACK", "@page 4" );
		break;

	default:
		break;
	}

	(void)nextPage;
	(void)teamCmd;

	m_pTitle->SetText( title );
	m_pHint->SetText( hint );
	m_NumBtns = count;

	for( int i = 0; i < CS16_MENU_MAX_BUTTONS; i++ )
	{
		if( i < count )
		{
			m_pBtn[i]->SetText( entries[i].label );
			Q_strncpy( m_BtnCmd[i], entries[i].command, sizeof( m_BtnCmd[i] ) - 1 );
			m_BtnCmd[i][sizeof( m_BtnCmd[i] ) - 1] = 0;
			m_pBtn[i]->SetVisible( true );
		}
		else
		{
			m_pBtn[i]->SetVisible( false );
			m_BtnCmd[i][0] = 0;
		}
	}

	InvalidateLayout( true, false );
	PerformLayout();
}

void CCS16MenuDialog::OpenPage( CS16MenuPage page, int team )
{
	if( team == 1 || team == 2 )
		m_Team = team;

	const bool wasHidden = ( m_Page == CS16_PAGE_HIDDEN );
	m_Page = page;
	BuildPage();

	if( wasHidden )
	{
		MoveToCenterOfScreen();
		Activate();
	}
	SetVisible( true );
	MoveToFront();
	g_BaseUISurface.CalculateMouseVisible();
}

void CCS16MenuDialog::CloseMenu( void )
{
	m_Page = CS16_PAGE_HIDDEN;
	SetVisible( false );
	g_BaseUISurface.CalculateMouseVisible();
}

void CCS16MenuDialog::ActivateButton( int index )
{
	if( index < 0 || index >= m_NumBtns )
		return;

	const char* cmd = m_BtnCmd[index];
	if( !cmd || !*cmd )
		return;

	if( !strncmp( cmd, "@page ", 6 ) )
	{
		const int page = atoi( cmd + 6 );
		if( page > CS16_PAGE_BUY_MAIN && page <= CS16_PAGE_BUY_EQUIP )
			OpenPage( (CS16MenuPage)page, m_Team );
		return;
	}

	if( !strcmp( cmd, "@close" ) )
	{
		CloseMenu();
		return;
	}

	Android_Log( 4, "CS16_MENU activate cmd='%s'", cmd );
	char buffer[128];
	snprintf( buffer, sizeof( buffer ), "%s\n", cmd );
	CloseMenu();
	Cbuf_AddText( buffer );
}

void CCS16MenuDialog::OnCommand( const char* command )
{
	if( !strncmp( command, "csbtn ", 6 ) )
	{
		ActivateButton( atoi( command + 6 ) );
		return;
	}
	if( !Q_stricmp( command, "Close" ) )
	{
		CloseMenu();
		return;
	}
	BaseClass::OnCommand( command );
}

void CCS16MenuDialog::OnClose( void )
{
	BaseClass::OnClose();
	CloseMenu();
}

void CCS16MenuDialog::PerformLayout( void )
{
	BaseClass::PerformLayout();

	int wide, tall;
	GetSize( wide, tall );

	const int margin = 16;
	const int topMargin = 44;

	m_pTitle->SetBounds( margin, 30, wide - margin * 2, 24 );
	m_pHint->SetBounds( margin, tall - 26, wide - margin * 2, 20 );

	if( m_NumBtns <= 0 )
		return;

	const int columns = ( m_NumBtns > 7 ) ? 2 : 1;
	const int rows = ( m_NumBtns + columns - 1 ) / columns;
	const int gap = 6;
	const int bottomArea = 30;
	const int btnW = ( wide - margin * 2 - gap * ( columns - 1 ) ) / columns;
	int btnH = ( tall - topMargin - bottomArea - gap * ( rows - 1 ) ) / rows;
	if( btnH > 42 ) btnH = 42;
	if( btnH < 24 ) btnH = 24;

	for( int i = 0; i < m_NumBtns; i++ )
	{
		const int row = i / columns;
		const int col = i % columns;
		const int x = margin + col * ( btnW + gap );
		const int y = topMargin + row * ( btnH + gap );
		m_pBtn[i]->SetBounds( x, y, btnW, btnH );
	}
}

static CCS16MenuDialog* g_pCS16Menu = nullptr;

bool CS16_Menu_IsVisible( void )
{
	return g_pCS16Menu && g_pCS16Menu->IsOpen();
}

static CCS16MenuDialog* CS16_EnsureMenu( void )
{
	if( !g_pCS16Menu )
		g_pCS16Menu = new CCS16MenuDialog( NULL );
	return g_pCS16Menu;
}

static void CS16_Menu_f( void )
{
	Android_Log( 4, "CS16_MENU cmd argc=%d arg1='%s' arg2='%s' gameui=%d", Cmd_Argc(), Cmd_Argc() > 1 ? Cmd_Argv(1) : "", Cmd_Argc() > 2 ? Cmd_Argv(2) : "", VGuiWrap2_IsGameUIVisible() ? 1 : 0 );
	if( Cmd_Argc() < 2 )
	{
		Con_Printf( "usage: cs16_menu <team|class <1|2>|buy <team>|close>\n" );
		return;
	}

	const char* cmd = Cmd_Argv( 1 );

	if( !Q_stricmp( cmd, "close" ) )
	{
		if( g_pCS16Menu )
			g_pCS16Menu->CloseMenu();
		return;
	}

	if( !Q_stricmp( cmd, "team" ) )
	{
		CS16_EnsureMenu()->OpenPage( CS16_PAGE_TEAM, 0 );
		return;
	}

	if( !Q_stricmp( cmd, "class" ) )
	{
		// Counter-Strike always asks for a character model right after a team was
		// chosen. Automatically pick the auto-select model (joinclass 5) so players
		// cannot get stuck in an unassigned/spectator state by dismissing a menu.
		const int team = ( Cmd_Argc() >= 3 ) ? atoi( Cmd_Argv( 2 ) ) : 1;
		Android_Log( 4, "CS16_MENU auto joinclass 5 (team=%d)", team );
		Cbuf_AddText( const_cast<char*>( "joinclass 5\n" ) );
		return;
	}

	if( !Q_stricmp( cmd, "buy" ) )
	{
		int team = ( Cmd_Argc() >= 3 ) ? atoi( Cmd_Argv( 2 ) ) : 1;
		if( team != 1 && team != 2 )
			team = 1;
		CS16_EnsureMenu()->OpenPage( CS16_PAGE_BUY_MAIN, team );
		return;
	}

	// Direct page selection (optional helper): cs16_menu page <n>
	if( !Q_stricmp( cmd, "page" ) && Cmd_Argc() >= 3 )
	{
		int page = atoi( Cmd_Argv( 2 ) );
		if( page > CS16_PAGE_HIDDEN && page <= CS16_PAGE_BUY_EQUIP )
			CS16_EnsureMenu()->OpenPage( (CS16MenuPage)page, 0 );
		return;
	}
}

void CS16_MenuSupp_Init( void )
{
	Cmd_AddCommand( const_cast<char*>( "cs16_menu" ), CS16_Menu_f );
	Android_Log( 4, "CS16_MENU command registered" );
}

void CS16_MenuSupp_Shutdown( void )
{
	// Frame is owned by the VGUI2 panel system; nothing to free here.
	g_pCS16Menu = nullptr;
}
