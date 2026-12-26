#include "cbase.h"
#include "rd_splitscreen_prompt.h"
#include "asw_gamerules.h"
#include "asw_input.h"
#include "c_asw_game_resource.h"
#include "c_asw_marine.h"
#include "c_asw_marine_resource.h"
#include "c_asw_player.h"
#include "controller_focus.h"
#include "iclientmode.h"
#include "ienginevgui.h"
#include "ImageButton.h"
#include "rd_splitscreen.h"
#include "rd_splitscreen_join.h"
#include "rd_steam_input.h"
#include "vgui_bindpanel.h"
#include <vgui/ILocalize.h>
#include <vgui/ISurface.h>
#include <vgui_controls/EditablePanel.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef RD_SPLITSCREEN_ENABLED
static bool HasFreeController()
{
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
	{
		if ( g_RD_Steam_Input.m_Controllers[i]->m_bConnected && g_RD_Steam_Input.m_Controllers[i]->m_SplitScreenPlayerIndex == -1 )
			return true;
	}

	return false;
}

// The server takes any marine that nobody plays as.
static bool HasFreeBot()
{
	for ( int i = 0; i < ASWGameResource()->GetMaxMarineResources(); i++ )
	{
		C_ASW_Marine_Resource *pMR = ASWGameResource()->GetMarineResource( i );
		C_ASW_Marine *pMarine = pMR ? pMR->GetMarineEntity() : NULL;
		if ( pMarine && pMarine->IsAlive() && !pMarine->IsInhabited() )
			return true;
	}

	return false;
}

RD_SplitScreenPrompt_t RD_GetSplitScreenPrompt( int nSlot )
{
	if ( !g_RD_SplitScreen_Join.IsLocalCoop() || !engine->IsInGame() || engine->IsDrawingLoadingImage() || enginevgui->IsGameUIVisible() )
		return RD_SSP_NONE;
	if ( !ASWGameRules() || !ASWGameResource() || !IsValidSplitScreenSlot( nSlot ) )
		return RD_SSP_NONE;

	if ( g_RD_SplitScreen_Join.IsWaitingForController( nSlot ) )
		return RD_SSP_CONTROLLER_LOST;

	if ( g_RD_SplitScreen_Join.IsConfirmingLeave( nSlot ) )
		return RD_SSP_CONFIRM_LEAVE;

	if ( nSlot == 0 )
	{
		bool bBriefing = ASWGameRules()->GetGameState() == ASW_GS_BRIEFING;
		return bBriefing && HasFreeController() && g_RD_SplitScreen_Join.CanJoin() ? RD_SSP_JOIN : RD_SSP_NONE;
	}

	if ( ASWGameRules()->GetGameState() == ASW_GS_INGAME && g_RD_SplitScreen_Join.CanTakeBot( nSlot ) )
		return HasFreeBot() ? RD_SSP_TAKE_BOT : RD_SSP_NO_BOT;

	return RD_SSP_NONE;
}

//-----------------------------------------------------------------------------
// The panel of one player. %s1 in a text is a picture of the button that shoots.
//-----------------------------------------------------------------------------
class CRD_SplitScreen_Prompt : public vgui::EditablePanel
{
	DECLARE_CLASS_SIMPLE( CRD_SplitScreen_Prompt, vgui::EditablePanel );
public:
	CRD_SplitScreen_Prompt( vgui::Panel *pParent, int nSlot );
	virtual ~CRD_SplitScreen_Prompt();

	virtual void ApplySchemeSettings( vgui::IScheme *pScheme );
	virtual void OnThink();
	virtual void OnCommand( const char *szCommand );
	void OnButtonOfController( ButtonCode_t code );
	virtual void Paint();

	void SetPrompt( RD_SplitScreenPrompt_t ePrompt );

private:
	struct Word_t
	{
		wchar_t wszText[64];	// empty for the button
		int x, y, nWide;
		bool bNewLine;
	};

	static const char *GetToken( RD_SplitScreenPrompt_t ePrompt );
	void AddWords( const wchar_t *wszText );
	void LayoutWords( int nMaxWide, int nTop, int &nWide, int &nBottom );
	void ShowButtons( bool bShow );

	int m_nSlot;
	RD_SplitScreenPrompt_t m_ePrompt;
	CUtlVector<Word_t> m_Words;
	vgui::HFont m_hFont;
	double m_flNextFrontTime;
	CBindPanel *m_pBind;
	ImageButton *m_pLeave;
	ImageButton *m_pStay;
	bool m_bButtons;
	bool m_bSelectStay;
	vgui::PHandle m_hOldFocus;
};

// Guests move between controls with a stick. Here, the directional pad works too. The prompt has no keyboard input,
// so that it can't take it from the first player, and the usual functions for keys don't get called without it.
class CRD_SplitScreen_Prompt_Button : public ImageButton
{
	DECLARE_CLASS_SIMPLE( CRD_SplitScreen_Prompt_Button, ImageButton );
public:
	CRD_SplitScreen_Prompt_Button( CRD_SplitScreen_Prompt *pParent, const char *szName, const char *szText ) : BaseClass( pParent, szName, szText ), m_pPrompt( pParent ) {}

	virtual void OnMessage( const KeyValues *pParams, vgui::VPANEL hFromPanel )
	{
		if ( !V_strcmp( pParams->GetName(), "KeyCodePressed" ) )
			m_pPrompt->OnButtonOfController( ButtonCode_t( const_cast<KeyValues *>( pParams )->GetInt( "code" ) ) );
		BaseClass::OnMessage( pParams, hFromPanel );
	}

private:
	CRD_SplitScreen_Prompt *m_pPrompt;
};

CRD_SplitScreen_Prompt::CRD_SplitScreen_Prompt( vgui::Panel *pParent, int nSlot ) : BaseClass( pParent, "RD_SplitScreenPrompt" )
{
	m_nSlot = nSlot;
	m_ePrompt = RD_SSP_NONE;
	m_hFont = vgui::INVALID_FONT;
	m_flNextFrontTime = 0;
	m_bButtons = false;
	m_bSelectStay = false;

	SetScheme( RD_LoadSwarmScheme( this ) );

	// The briefing is a popup, and has to be under the prompt.
	MakePopup( false, true );
	SetMouseInputEnabled( false );
	SetKeyBoardInputEnabled( false );
	SetVisible( false );

	m_pBind = new CBindPanel( this, "Bind" );
	m_pBind->SetVisible( false );

	m_pLeave = new CRD_SplitScreen_Prompt_Button( this, "Leave", "#rd_ss_leave_yes" );
	m_pStay = new CRD_SplitScreen_Prompt_Button( this, "Stay", "#rd_ss_leave_no" );
	m_pLeave->AddActionSignalTarget( this );
	m_pStay->AddActionSignalTarget( this );
	m_pLeave->SetCommand( new KeyValues( "Command", "command", "Leave" ) );
	m_pStay->SetCommand( new KeyValues( "Command", "command", "Stay" ) );
	m_pLeave->SetVisible( false );
	m_pStay->SetVisible( false );
}

CRD_SplitScreen_Prompt::~CRD_SplitScreen_Prompt()
{
	ShowButtons( false );
}

void CRD_SplitScreen_Prompt::ApplySchemeSettings( vgui::IScheme *pScheme )
{
	RD_SPLITSCREEN_PANEL_GUARD();
	BaseClass::ApplySchemeSettings( pScheme );

	m_hFont = pScheme->GetFont( "DefaultMedium", IsProportional() );
	SetPaintBackgroundEnabled( true );
	SetPaintBackgroundType( 2 );
	SetBgColor( Color( 8, 16, 32, 224 ) );

	ImageButton *pButtons[] = { m_pLeave, m_pStay };
	for ( int i = 0; i < NELEMS( pButtons ); i++ )
	{
		pButtons[i]->SetPaintBackgroundEnabled( true );
		pButtons[i]->SetPaintBackgroundType( 2 );
		pButtons[i]->SetContentAlignment( vgui::Label::a_center );
		pButtons[i]->SetBorders( "TitleButtonBorder", "TitleButtonBorder" );
	}
}

const char *CRD_SplitScreen_Prompt::GetToken( RD_SplitScreenPrompt_t ePrompt )
{
	switch ( ePrompt )
	{
	case RD_SSP_JOIN:
		return "#rd_ss_join";
	case RD_SSP_TAKE_BOT:
		return "#rd_ss_take_bot";
	case RD_SSP_NO_BOT:
		return "#rd_ss_no_bot";
	case RD_SSP_CONTROLLER_LOST:
		return "#rd_ss_controller_lost";
	case RD_SSP_CONFIRM_LEAVE:
		return "#rd_ss_leave";
	default:
		return NULL;
	}
}

void CRD_SplitScreen_Prompt::SetPrompt( RD_SplitScreenPrompt_t ePrompt )
{
	if ( m_ePrompt == ePrompt )
		return;

	m_ePrompt = ePrompt;
	m_flNextFrontTime = 0;
	const char *szToken = GetToken( ePrompt );
	m_Words.RemoveAll();
	AddWords( szToken ? g_pVGuiLocalize->Find( szToken ) : NULL );
	if ( ePrompt == RD_SSP_CONTROLLER_LOST && m_nSlot > 0 )
		AddWords( g_pVGuiLocalize->Find( "#rd_ss_go_on" ) );
	m_pBind->SetVisible( ePrompt == RD_SSP_TAKE_BOT );
	if ( ePrompt == RD_SSP_TAKE_BOT )
		m_pBind->SetBind( "+attack", m_nSlot );
	ShowButtons( ePrompt == RD_SSP_CONFIRM_LEAVE );
	SetVisible( ePrompt != RD_SSP_NONE );
}

void CRD_SplitScreen_Prompt::AddWords( const wchar_t *wszText )
{
	bool bNewLine = m_Words.Count() > 0;
	while ( wszText && *wszText )
	{
		const wchar_t *pEnd = wszText;
		while ( *pEnd && *pEnd != L' ' )
			pEnd++;

		if ( pEnd != wszText )
		{
			Word_t &word = m_Words[m_Words.AddToTail()];
			V_memset( &word, 0, sizeof( word ) );
			word.bNewLine = bNewLine;
			bNewLine = false;
			int nLength = MIN( int( pEnd - wszText ), NELEMS( word.wszText ) - 1 );
			if ( nLength != 3 || wcsncmp( wszText, L"%s1", 3 ) )
				V_memcpy( word.wszText, wszText, nLength * sizeof( wchar_t ) );
		}

		wszText = *pEnd ? pEnd + 1 : pEnd;
	}
}

void CRD_SplitScreen_Prompt::LayoutWords( int nMaxWide, int nTop, int &nWide, int &nBottom )
{
	int nSpace = vgui::surface()->GetCharacterWidth( m_hFont, L' ' );
	int nFontTall = vgui::surface()->GetFontTall( m_hFont );
	int nLineTall = m_pBind->IsVisible() ? MAX( nFontTall, m_pBind->GetTall() ) : nFontTall;

	// widths, and lines that fit
	CUtlVector<int> LineStart, LineWide;
	nWide = 0;
	FOR_EACH_VEC( m_Words, i )
	{
		Word_t &word = m_Words[i];
		int nTall = 0;
		if ( word.wszText[0] )
			vgui::surface()->GetTextSize( m_hFont, word.wszText, word.nWide, nTall );
		else
			word.nWide = m_pBind->GetWide();

		int iLine = LineStart.Count() - 1;
		if ( iLine < 0 || word.bNewLine || LineWide[iLine] + nSpace + word.nWide > nMaxWide )
		{
			LineStart.AddToTail( i );
			iLine = LineWide.AddToTail( word.nWide );
		}
		else
		{
			LineWide[iLine] += nSpace + word.nWide;
		}
		nWide = MAX( nWide, LineWide[iLine] );
	}

	FOR_EACH_VEC( LineStart, iLine )
	{
		int x = ( nWide - LineWide[iLine] ) / 2;
		int iEnd = iLine + 1 < LineStart.Count() ? LineStart[iLine + 1] : m_Words.Count();
		for ( int i = LineStart[iLine]; i < iEnd; i++ )
		{
			Word_t &word = m_Words[i];
			word.x = x;
			word.y = nTop + iLine * nLineTall + ( nLineTall - ( word.wszText[0] ? nFontTall : m_pBind->GetTall() ) ) / 2;
			x += word.nWide + nSpace;
		}
	}
	nBottom = nTop + LineStart.Count() * nLineTall;
}

void CRD_SplitScreen_Prompt::OnThink()
{
	BaseClass::OnThink();
	if ( m_ePrompt == RD_SSP_NONE || m_hFont == vgui::INVALID_FONT )
		return;

	RD_SPLITSCREEN_PANEL_GUARD();

	// windows that open later would cover it
	if ( Plat_FloatTime() >= m_flNextFrontTime )
	{
		m_flNextFrontTime = Plat_FloatTime() + 0.5;
		MoveToFront();
	}

	int nPadding = vgui::surface()->GetFontTall( m_hFont ) * 2 / 3;
	int nWide, nBottom;
	LayoutWords( ScreenWidth() * 0.8f, nPadding, nWide, nBottom );

	if ( m_bButtons )
	{
		int nButtonTall = vgui::surface()->GetFontTall( m_hFont ) * 3 / 2;
		int nButtonWide = nButtonTall * 5;
		nWide = MAX( nWide, nButtonWide * 2 + nPadding );
		int x = nPadding + nWide / 2;
		m_pLeave->SetBounds( x - nPadding / 2 - nButtonWide, nBottom + nPadding, nButtonWide, nButtonTall );
		m_pStay->SetBounds( x + nPadding / 2, nBottom + nPadding, nButtonWide, nButtonTall );
		nBottom += nPadding + nButtonTall;

		Color white( 255, 255, 255, 255 ), black( 0, 0, 0, 255 ), blue( 19, 40, 80, 255 );
		ImageButton *pButtons[] = { m_pLeave, m_pStay };
		for ( int i = 0; i < NELEMS( pButtons ); i++ )
		{
			bool bSelected = GetControllerFocus( m_nSlot )->GetFocusPanel() == pButtons[i];
			pButtons[i]->SetFont( m_hFont );
			pButtons[i]->SetColors( white, white, bSelected ? black : white, white, bSelected ? black : white );
			pButtons[i]->SetBgColor( bSelected ? white : blue );
		}
	}

	// the button of the text
	FOR_EACH_VEC( m_Words, i )
	{
		if ( !m_Words[i].wszText[0] )
			m_pBind->SetPos( m_Words[i].x + nPadding, m_Words[i].y );
	}

	// questions are in the middle, hints are under the middle, where they don't cover the player, and left of the briefing's text
	SetSize( nWide + nPadding * 2, nBottom + nPadding );
	bool bQuestion = m_ePrompt == RD_SSP_CONTROLLER_LOST || m_ePrompt == RD_SSP_CONFIRM_LEAVE;
	int x = m_ePrompt == RD_SSP_JOIN ? ScreenWidth() * 0.53f - GetWide() : ( ScreenWidth() - GetWide() ) / 2;
	SetPos( x, ScreenHeight() * ( bQuestion ? 0.5f : 0.75f ) - GetTall() / 2 );

	if ( m_bButtons && m_bSelectStay )
	{
		m_bSelectStay = false;
		GetControllerFocus( m_nSlot )->SetFocusPanel( m_pStay );
	}
}

void CRD_SplitScreen_Prompt::Paint()
{
	int nPadding = vgui::surface()->GetFontTall( m_hFont ) * 2 / 3;
	vgui::surface()->DrawSetTextFont( m_hFont );
	vgui::surface()->DrawSetTextColor( 255, 255, 255, 255 );
	FOR_EACH_VEC( m_Words, i )
	{
		vgui::surface()->DrawSetTextPos( m_Words[i].x + nPadding, m_Words[i].y );
		vgui::surface()->DrawPrintText( m_Words[i].wszText, V_wcslen( m_Words[i].wszText ) );
	}
}

void CRD_SplitScreen_Prompt::ShowButtons( bool bShow )
{
	if ( m_bButtons == bShow )
		return;

	m_bButtons = bShow;
	m_pLeave->SetVisible( bShow );
	m_pStay->SetVisible( bShow );

	ACTIVE_SPLITSCREEN_PLAYER_GUARD( m_nSlot );
	CControllerFocus *pFocus = GetControllerFocus( m_nSlot );
	if ( bShow )
	{
		// other windows of the player don't react until they decide
		m_hOldFocus = pFocus->GetFocusPanel();
		pFocus->PushModal();
		pFocus->AddToFocusList( m_pLeave, false, true );
		pFocus->AddToFocusList( m_pStay, false, true );
		m_bSelectStay = true;	// after the buttons get their places
	}
	else
	{
		pFocus->PopModal();
		if ( m_hOldFocus.Get() )
			pFocus->SetFocusPanel( m_hOldFocus.Get() );
	}
}

void CRD_SplitScreen_Prompt::OnCommand( const char *szCommand )
{
	if ( !V_stricmp( szCommand, "Leave" ) )
		g_RD_SplitScreen_Join.RequestLeave( m_nSlot );
	else if ( !V_stricmp( szCommand, "Stay" ) )
		g_RD_SplitScreen_Join.SetConfirmingLeave( m_nSlot, false );
	else
		BaseClass::OnCommand( szCommand );
}

void CRD_SplitScreen_Prompt::OnButtonOfController( ButtonCode_t code )
{
	if ( m_bButtons && ( code == KEY_XBUTTON_LEFT || code == KEY_XBUTTON_RIGHT ) )
		GetControllerFocus( m_nSlot )->SetFocusPanel( code == KEY_XBUTTON_LEFT ? m_pLeave : m_pStay );
}

static vgui::DHANDLE<CRD_SplitScreen_Prompt> s_hPrompts[MAX_SPLITSCREEN_PLAYERS];

void RD_UpdateSplitScreenPrompts()
{
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		RD_SplitScreenPrompt_t ePrompt = RD_GetSplitScreenPrompt( i );
		if ( !s_hPrompts[i].Get() )
		{
			if ( ePrompt == RD_SSP_NONE )
				continue;

			ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
			s_hPrompts[i] = new CRD_SplitScreen_Prompt( GetClientMode()->GetViewport(), i );
		}

		s_hPrompts[i]->SetPrompt( ePrompt );
	}
}
#endif
