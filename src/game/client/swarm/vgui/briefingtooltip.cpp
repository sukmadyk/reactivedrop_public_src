#include "cbase.h"
#include "rd_splitscreen.h"
#include "BriefingTooltip.h"
#include "MultiFontRichText.h"
#include "controller_focus.h"

// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

using namespace vgui;

CBriefingTooltipHandle g_hBriefingTooltip;

BriefingTooltip::BriefingTooltip( Panel *parent, const char *panelName ) :
	Panel( parent, panelName )
{
	m_pTooltipPanel = NULL;
	m_pMainLabel = new MultiFontRichText( this, "BriefingTooltipMainLabel" );
	m_pSubLabel = new MultiFontRichText( this, "BriefingTooltipSubLabel" );
	m_iTooltipX = m_iTooltipY = 0;
	m_bTooltipsEnabled = true;
	m_bTooltipIgnoresCursor = false;
	m_iTooltipAlignment = vgui::Label::a_south;
}

BriefingTooltip::~BriefingTooltip()
{
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		if ( g_hBriefingTooltip.m_hTooltips[i].Get() == this )
			g_hBriefingTooltip.m_hTooltips[i] = NULL;
	}
}

void BriefingTooltip::OnThink()
{
	RD_SPLITSCREEN_PANEL_GUARD();
	BaseClass::OnThink();

	if ( !m_pTooltipPanel.Get() || ( !m_bTooltipIgnoresCursor && !RD_IsCursorOver( m_pTooltipPanel.Get() ) ) || !m_bTooltipsEnabled || !m_pTooltipPanel->IsFullyVisible() )
	{
		SetVisible( false );
		m_pTooltipPanel = NULL;
	}
	else
	{
		InvalidateLayout( true );
	}
}

void BriefingTooltip::ApplySchemeSettings( IScheme *pScheme )
{
	RD_SPLITSCREEN_PANEL_GUARD();
	BaseClass::ApplySchemeSettings( pScheme );

	SetZPos( 200 );
	m_MainFont = pScheme->GetFont( "DefaultMedium", IsProportional() );
	m_SubFont = pScheme->GetFont( "Default", IsProportional() );
	SetBgColor( pScheme->GetColor( "Black", Color( 0, 0, 0, 255 ) ) );
	SetBorder( pScheme->GetBorder( "ASWBriefingButtonBorder" ) );
	SetPaintBorderEnabled( true );
	SetPaintBackgroundType( 2 );

	m_pMainLabel->SetFgColor( pScheme->GetColor( "White", Color( 255, 255, 255, 255 ) ) );
	m_pMainLabel->SetZPos( 201 );
	m_pMainLabel->SetFont( m_MainFont );
	m_pMainLabel->SetMouseInputEnabled( false );
	m_pMainLabel->SetDrawTextOnly();
	m_pSubLabel->SetFgColor( pScheme->GetColor( "LightBlue", Color( 128, 128, 128, 255 ) ) );
	m_pSubLabel->SetZPos( 201 );
	m_pSubLabel->SetFont( m_SubFont );
	m_pSubLabel->SetMouseInputEnabled( false );
	m_pSubLabel->SetDrawTextOnly();
	SetMouseInputEnabled( false );
}

void BriefingTooltip::SetTooltip( vgui::Panel *pPanel, const char *szMainText, const char *szSubText,
	int iTooltipX, int iTooltipY, vgui::Label::Alignment iAlignment, bool bZbalermorna )
{
	if ( !pPanel || !m_bTooltipsEnabled )
		return;

	if ( m_pTooltipPanel.Get() != pPanel )
	{
		//CLocalPlayerFilter filter;
		//C_BaseEntity::EmitSound( filter, -1 /*SOUND_FROM_LOCAL_PLAYER*/, "ASWInterface.TooltipBox" );
	}

	MoveToFront();
	m_pTooltipPanel = pPanel;
	if ( bZbalermorna )
	{
		m_pMainLabel->SetText( "" );
		m_pMainLabel->InsertZbalermornaString( szMainText );
		m_pSubLabel->SetText( "" );
		m_pSubLabel->InsertZbalermornaString( szSubText );
	}
	else
	{
		m_pMainLabel->SetText( szMainText );
		m_pSubLabel->SetText( szSubText );
	}
	m_pMainLabel->InvalidateLayout( true );
	m_pSubLabel->InvalidateLayout( true );
	m_iTooltipX = iTooltipX;
	m_iTooltipY = iTooltipY;
	m_iTooltipAlignment = iAlignment;
	SetVisible( true );
	InvalidateLayout( true );
}

void BriefingTooltip::SetTooltip( vgui::Panel *pPanel, const wchar_t *szMainText, const wchar_t *szSubText,
	int iTooltipX, int iTooltipY, vgui::Label::Alignment iAlignment )
{
	if ( !pPanel || !m_bTooltipsEnabled )
		return;

	if ( m_pTooltipPanel.Get() != pPanel )
	{
		//CLocalPlayerFilter filter;
		//C_BaseEntity::EmitSound( filter, -1 /*SOUND_FROM_LOCAL_PLAYER*/, "ASWInterface.TooltipBox" );
	}

	MoveToFront();
	m_pTooltipPanel = pPanel;
	m_pMainLabel->SetText( szMainText );
	m_pSubLabel->SetText( szSubText );
	m_pMainLabel->InvalidateLayout( true );
	m_pSubLabel->InvalidateLayout( true );
	m_iTooltipX = iTooltipX;
	m_iTooltipY = iTooltipY;
	m_iTooltipAlignment = iAlignment;
	SetVisible( true );
	InvalidateLayout( true );
}

void BriefingTooltip::PerformLayout()
{
	RD_SPLITSCREEN_PANEL_GUARD();
	BaseClass::PerformLayout();

	int mainwide, maintall, subwide, subtall;
	int border = ScreenWidth() * 0.01;

	// set max size for the text to the screen size so it only wraps on hard line breaks
	GetHudSize( mainwide, maintall );
	m_pMainLabel->SetSize( mainwide - border * 2, maintall - border * 2 );
	m_pSubLabel->SetSize( mainwide - border * 2, maintall - border * 2 );

	m_pMainLabel->GetContentSize( mainwide, maintall );
	m_pSubLabel->GetContentSize( subwide, subtall );
	m_pMainLabel->SetBounds( border, border, mainwide, maintall );
	m_pSubLabel->SetBounds( border, maintall + border, subwide, subtall );

	int wide = ( mainwide > subwide ) ? mainwide : subwide;
	int tall = maintall + subtall + ( border * 2 );
	wide += border * 2;
	SetSize( wide, tall );

	int x, y;
	switch ( m_iTooltipAlignment )
	{
	case vgui::Label::a_northwest:
	case vgui::Label::a_west:
	case vgui::Label::a_southwest:
		x = m_iTooltipX;
		break;
	case vgui::Label::a_north:
	case vgui::Label::a_center:
	case vgui::Label::a_south:
	default:
		x = m_iTooltipX - wide * 0.5f;
		break;
	case vgui::Label::a_northeast:
	case vgui::Label::a_east:
	case vgui::Label::a_southeast:
		x = m_iTooltipX - wide;
		break;
	}
	switch ( m_iTooltipAlignment )
	{
	case vgui::Label::a_northwest:
	case vgui::Label::a_north:
	case vgui::Label::a_northeast:
		y = m_iTooltipY;
		break;
	case vgui::Label::a_west:
	case vgui::Label::a_center:
	case vgui::Label::a_east:
		y = m_iTooltipY - tall * 0.5f;
		break;
	case vgui::Label::a_southwest:
	case vgui::Label::a_south:
	case vgui::Label::a_southeast:
	default:
		y = m_iTooltipY - tall;
		break;
	}

	if ( x < border )
		x = border;
	if ( y < border )
		y = border;

	if ( x + wide > ScreenWidth() - border )
		x = ScreenWidth() - wide - border;

	SetPos( x, y );
}

void BriefingTooltip::EnsureParent( Panel *parent )
{
	vgui::DHANDLE<BriefingTooltip> &hTooltip = g_hBriefingTooltip.m_hTooltips[RD_GetPanelSplitScreenSlot( parent->GetVPanel() )];
	if ( !hTooltip )
	{
		hTooltip = new BriefingTooltip( parent, "BriefingTooltip" );
		hTooltip->SetScheme( RD_LoadSwarmScheme( parent ) );
	}
	else if ( hTooltip->GetParent() != parent )
	{
		hTooltip->SetParent( parent );
	}
}

void BriefingTooltip::Free( Panel *pOwner )
{
	// Panels call this when they are deleted. If their window is deleted with them, it isn't in any player's part of the screen
	// anymore, so the slot of the panel can't tell whose tooltip this is.
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		vgui::DHANDLE<BriefingTooltip> &hTooltip = g_hBriefingTooltip.m_hTooltips[i];
		if ( !hTooltip )
			continue;

		Panel *pAbout = hTooltip->GetTooltipPanel();
		if ( !hTooltip->HasParent( pOwner->GetVPanel() ) && pAbout != pOwner && !( pAbout && pAbout->HasParent( pOwner->GetVPanel() ) ) )
			continue;

		hTooltip->SetVisible( false );
		hTooltip->MarkForDeletion();
		hTooltip = NULL;
	}
}
