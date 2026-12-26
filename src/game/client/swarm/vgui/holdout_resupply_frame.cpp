#include "cbase.h"
#include "rd_splitscreen.h"
#include "holdout_resupply_frame.h"
#include "vgui_controls/ImagePanel.h"
#include "vgui_controls/Label.h"
#include "vgui_controls/Button.h"
#include "asw_holdout_mode.h"

// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

static vgui::DHANDLE<Holdout_Resupply_Frame> s_hResupplyFrame[MAX_SPLITSCREEN_PLAYERS];

bool Holdout_Resupply_Frame::HasResupplyFrameOpen( int nSlot )
{
	return s_hResupplyFrame[nSlot == -1 ? GET_ACTIVE_SPLITSCREEN_SLOT() : nSlot].Get() != NULL;
}

Holdout_Resupply_Frame::Holdout_Resupply_Frame( vgui::Panel *parent, const char *name ) : vgui::Frame( parent, name )
{	
	m_nOpenSlot = RD_GetPanelSplitScreenSlot( GetVPanel() );
	if ( s_hResupplyFrame[m_nOpenSlot].Get() )
	{
		s_hResupplyFrame[m_nOpenSlot]->MarkForDeletion();
	}

	s_hResupplyFrame[m_nOpenSlot] = this;
	SetScheme( RD_LoadSwarmScheme() );
	SetSize( ScreenWidth() + 1, ScreenHeight() + 1 );
	SetTitle( "Resupply", true );
	SetMoveable( false );
	SetSizeable( false );
	SetMenuButtonVisible( false );
	SetMaximizeButtonVisible( false );
	SetMinimizeToSysTrayButtonVisible( false );
	SetCloseButtonVisible( false );
	SetTitleBarVisible( false );

	m_pBackground = new vgui::EditablePanel( this, "Background" );
	m_pTitleLabel = new vgui::Label( this, "TitleLabel", "" );
	m_pCountdownLabel = new vgui::Label( this, "CountdownLabel", "" );
	m_pCountdownTimeLabel = new vgui::Label( this, "CountdownTimeLabel", "" );
	m_pOkayButton = new vgui::Button( this, "OkayButton", "", this, "okay_button" );

	RequestFocus();
	SetVisible(true);
	SetEnabled(true);
	// ASWTODO: this causes an assert, but without it, F1 doesn't work
	SetKeyBoardInputEnabled(false);
	SetZPos( 200 );
}

Holdout_Resupply_Frame::~Holdout_Resupply_Frame()
{
	if ( s_hResupplyFrame[m_nOpenSlot].Get() == this )
	{
		s_hResupplyFrame[m_nOpenSlot] = NULL;
	}
}

void Holdout_Resupply_Frame::PerformLayout()
{
	RD_SPLITSCREEN_PANEL_GUARD();
	SetSize( ScreenWidth() + 1, ScreenHeight() + 1 );
	SetPos( 0,0 );

	BaseClass::PerformLayout();
}

void Holdout_Resupply_Frame::ApplySchemeSettings( vgui::IScheme *pScheme )
{
	RD_SPLITSCREEN_PANEL_GUARD();
	BaseClass::ApplySchemeSettings( pScheme );

	LoadControlSettings( "resource/UI/HoldoutResupplyFrame.res" );
}

void Holdout_Resupply_Frame::OnThink()
{
	RD_SPLITSCREEN_PANEL_GUARD();
	BaseClass::OnThink();

	if ( !ASWHoldoutMode() )
		return;

	float flTimeLeft = ASWHoldoutMode()->GetResupplyEndTime() - gpGlobals->curtime;
	flTimeLeft = MAX( 0, flTimeLeft );

	wchar_t wzValue[15];
	V_snwprintf( wzValue, ARRAYSIZE( wzValue ), L"%d", (int) flTimeLeft );

	m_pCountdownTimeLabel->SetText( wzValue );
}

void Holdout_Resupply_Frame::OnCommand( const char* command )
{
	RD_SPLITSCREEN_PANEL_GUARD();
	if ( !Q_strcmp( command, "okay_button" ) )
	{
		CLocalPlayerFilter filter;
		C_BaseEntity::EmitSound( filter, -1 /*SOUND_FROM_LOCAL_PLAYER*/, "ASWInterface.Button3" );

		MarkForDeletion();
	}
}