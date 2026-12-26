#include "cbase.h"
#include "rd_splitscreen.h"
#include "vgui/controller_focus.h"
#include <vgui/IPanel.h>
#include <vgui/IScheme.h>
#include <vgui/ISurface.h>
#include <vgui_controls/Controls.h>
#include <vgui_controls/Frame.h>
#include "clientmode_asw.h"
#include "vgui/briefingframe.h"
#include "vgui/nb_main_panel.h"
#include "c_asw_player.h"
#include "c_asw_marine.h"
#include "c_asw_marine_resource.h"
#include "igamesystem.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern vgui::VPANEL VGui_GetSplitScreenRootVPANEL( int nSlot );

int RD_GetPanelSplitScreenSlot( vgui::VPANEL vPanel )
{
	for ( ; vPanel; vPanel = vgui::ipanel()->GetParent( vPanel ) )
	{
		for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
		{
			if ( vPanel == VGui_GetSplitScreenRootVPANEL( i ) )
				return i;
		}
	}

	return 0;
}

int RD_GetLocalSlotForMarineResource( C_ASW_Marine_Resource *pMR )
{
	C_BaseEntity *pMarine = pMR ? pMR->GetMarineEntity() : NULL;
	if ( !pMarine )
		return -1;

	int nWatching = -1;
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		C_ASW_Player *pPlayer = IsValidSplitScreenSlot( i ) ? C_ASW_Player::GetLocalASWPlayer( i ) : NULL;
		if ( !pPlayer || pPlayer->GetViewNPC() != pMarine )
			continue;
		if ( pPlayer->GetNPC() == pMarine )
			return i;
		if ( nWatching == -1 )
			nWatching = i;
	}
	return nWatching;
}

bool RD_IsCursorOver( vgui::Panel *pPanel )
{
	int nSlot = RD_GetPanelSplitScreenSlot( pPanel->GetVPanel() );
	if ( nSlot == 0 )
		return pPanel->IsCursorOver();

	const CControllerFocus *pFocus = GetControllerFocus( nSlot );
	return pFocus->m_bHasCursor && CControllerFocus::IsPanelReallyVisible( pPanel ) && pPanel->IsWithin( pFocus->m_nCursorX, pFocus->m_nCursorY );
}

static vgui::HScheme s_hFullScheme = 0;
static vgui::HScheme s_hSplitScheme = 0;

vgui::HScheme RD_GetSwarmScheme()
{
	return engine->IsSplitScreenActive() && s_hSplitScheme ? s_hSplitScheme : vgui::scheme()->GetScheme( "SwarmSchemeNew" );
}

vgui::HFont RD_GetUseIconFont()
{
	vgui::HScheme hScheme = RD_GetSwarmScheme();
	vgui::IScheme *pScheme = vgui::scheme()->GetIScheme( hScheme ? hScheme : RD_LoadSwarmScheme() );
	return pScheme ? pScheme->GetFont( "DefaultSmall", true ) : vgui::INVALID_FONT;
}

vgui::HScheme RD_LoadSwarmScheme( vgui::Panel *pPanel )
{
	if ( !engine->IsSplitScreenActive() )
		return s_hFullScheme = vgui::scheme()->LoadSchemeFromFile( "resource/SwarmSchemeNew.res", "SwarmSchemeNew" );

	int nSlot = pPanel ? RD_GetPanelSplitScreenSlot( pPanel->GetVPanel() ) : 0;
	if ( nSlot == 0 )
		nSlot = engine->GetActiveSplitScreenPlayerSlot();

	// The engine keeps one copy of a scheme file, sized to the first panel that loads it. All parts have the same height.
	return s_hSplitScheme = vgui::scheme()->LoadSchemeFromFileEx( VGui_GetSplitScreenRootVPANEL( nSlot ), "resource/SwarmSchemeSplit.res", "SwarmSchemeSplit" );
}

// Fonts and sizes with a default value in the code are looked up once in the life of a panel, so they need to be looked up again.
struct PanelDefaultValues : public vgui::Panel
{
	static void Reload( vgui::Panel *pPanel )
	{
		void ( vgui::Panel::*pfnInit )( PanelAnimationMap * ) = &PanelDefaultValues::InternalInitDefaultValues;
		// how the panel looks right now also counts as a value with a default
		int nAlpha = pPanel->GetAlpha();
		bool bVisible = pPanel->IsVisible();
		( pPanel->*pfnInit )( pPanel->GetAnimMap() );
		pPanel->SetAlpha( nAlpha );
		pPanel->SetVisible( bVisible );
	}
};

static void RD_SwapScheme( vgui::Panel *pPanel, vgui::HScheme hFrom, vgui::HScheme hTo )
{
	if ( pPanel->GetScheme() == hFrom )
		pPanel->SetScheme( hTo );

	PanelDefaultValues::Reload( pPanel );

	for ( int i = 0; i < pPanel->GetChildCount(); i++ )
	{
		RD_SwapScheme( pPanel->GetChild( i ), hFrom, hTo );
	}
}

// Fonts and positions of the HUD and of open windows depend on the size of the player's part of the screen.
class CRD_SplitScreenLayout : public CAutoGameSystemPerFrame
{
public:
	CRD_SplitScreenLayout() : CAutoGameSystemPerFrame( "CRD_SplitScreenLayout" ) {}

	void Update( float frametime ) override
	{
		int nPlayers = 0;
		for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
		{
			bool bValid = IsValidSplitScreenSlot( i );
			if ( bValid )
				nPlayers++;
			if ( i > 0 && m_bValid[i] && !bValid )
			{
				ACTIVE_SPLITSCREEN_PLAYER_GUARD_VGUI( i );
				GetClientModeASW()->OnGuestGone();
			}
			m_bValid[i] = bValid;
		}

		if ( nPlayers != m_nPlayers )
		{
			m_nPlayers = nPlayers;
			// the other parts of the game have to react to the change first
			m_flApplyTime = Plat_FloatTime() + 0.3;
		}

		if ( m_flApplyTime == 0 || Plat_FloatTime() < m_flApplyTime || !engine->IsInGame() )
			return;

		m_flApplyTime = 0;
		for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
		{
			if ( IsValidSplitScreenSlot( i ) )
				Apply( i );
		}

		// The engine keeps the letters it already drew when a font changes its size, and would draw them scaled.
		vgui::surface()->ResetFontCaches();
	}

private:
	void Apply( int nSlot )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD_VGUI( nSlot );

		vgui::Panel *pViewport = GetClientMode()->GetViewport();
		if ( !pViewport )
			return;

		vgui::HScheme hNew = RD_LoadSwarmScheme( pViewport );
		vgui::HScheme hOld = engine->IsSplitScreenActive() ? s_hFullScheme : s_hSplitScheme;
		if ( hOld )
			RD_SwapScheme( pViewport, hOld, hNew );

		// Reads HudLayout.res again, with positions from the size of this player's part. Positions inside a panel that
		// count from its bottom or right edge use the size from before the panel is resized, so they need a second pass.
		GetClientMode()->Layout( true );
		GetClientMode()->Layout( true );
		pViewport->InvalidateLayout( false, true );

		// windows that are sized when they are created
		C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( nSlot );
		if ( pPlayer && GetClientModeASW()->m_hBriefingFrame.Get() )
		{
			vgui::DHANDLE<vgui::Frame> hOld = GetClientModeASW()->m_hBriefingFrame;
			GetClientModeASW()->m_hBriefingFrame = NULL;
			pPlayer->LaunchBriefingFrame();
			BriefingFrame *pOld = dynamic_cast<BriefingFrame *>( hOld.Get() );
			BriefingFrame *pNew = dynamic_cast<BriefingFrame *>( GetClientModeASW()->m_hBriefingFrame.Get() );
			if ( pOld && pNew )
				pNew->m_pMainPanel->ReopenSelection( pOld->m_pMainPanel );
			if ( hOld.Get() )
				hOld->MarkForDeletion();
		}
	}

	int m_nPlayers = 1;
	bool m_bValid[MAX_SPLITSCREEN_PLAYERS]{};
	double m_flApplyTime = 0;
};
static CRD_SplitScreenLayout s_SplitScreenLayout;
