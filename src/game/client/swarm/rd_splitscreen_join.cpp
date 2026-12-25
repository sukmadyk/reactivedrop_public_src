#include "cbase.h"
#include "rd_splitscreen_join.h"
#include "eiface.h"
#include "ienginevgui.h"
#include "igamesystem.h"
#include "c_asw_game_resource.h"
#include "matchmaking/imatchframework.h"
#include "gameui/swarm/basemodpanel.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern const char *COM_GetModDirectory( void );

void RD_StartSession( IMatchSession *pSession )
{
#ifdef RD_SPLITSCREEN_ENABLED
	KeyValues *pSettings = pSession->GetSessionSettings();
	if ( pSettings && pSettings->GetInt( "game/localcoop" ) )
	{
		// The server DLL does the same as for other sessions: applies the settings, creates a saved campaign, and starts the map.
		IServerGameDLL *pServerDLL = ( IServerGameDLL * )g_pMatchFramework->GetMatchExtensions()->GetRegisteredExtensionInterface( INTERFACEVERSION_SERVERGAMEDLL );
		if ( !pServerDLL )
			return;

		KeyValues *pServerSettings = pSettings->MakeCopy();
		KeyValues::AutoDelete autodelete( pServerSettings );
		pServerSettings->SetName( COM_GetModDirectory() );
		pServerDLL->ApplyGameSettings( pServerSettings );

		// The map starts in the next frame, as if it was started from the console. The session isn't needed anymore,
		// and the windows that show its settings can't stay open without it.
		BaseModUI::CBaseModPanel::GetSingleton().CloseAllWindows();
		g_pMatchFramework->CloseSession();
		return;
	}
#endif

	pSession->Command( KeyValues::AutoDeleteInline( new KeyValues( "Start" ) ) );
}

#ifdef RD_SPLITSCREEN_ENABLED
CRD_SplitScreen_Join g_RD_SplitScreen_Join;

void CRD_SplitScreen_Join::Update( float frametime )
{
	double flNow = Plat_FloatTime();
	if ( ASWGameResource() )
	{
		m_flDisconnectedTime = 0;
		if ( ASWGameResource()->IsLocalCoopGame() != m_bLocalCoop )
			m_bLocalCoop ? OnLocalCoopEnded() : OnLocalCoopStarted();
	}
	else if ( m_bLocalCoop && !engine->IsConnected() && !engine->IsDrawingLoadingImage() )
	{
		// the client is also disconnected for a moment when the map changes
		if ( m_flDisconnectedTime == 0 )
			m_flDisconnectedTime = flNow;
		else if ( flNow > m_flDisconnectedTime + 1.0 )
			OnLocalCoopEnded();
	}
	else
	{
		m_flDisconnectedTime = 0;
	}

	if ( !m_bLocalCoop || !engine->IsInGame() || engine->IsDrawingLoadingImage() )
		return;

	// OnGameUIActivated already did this, but the engine unpauses games with more than one slot after it
	if ( enginevgui->IsGameUIVisible() && !engine->IsPaused() && flNow >= m_flNextPauseTime )
	{
		m_flNextPauseTime = flNow + 0.25;
		engine->ClientCmd_Unrestricted( "setpause nomsg" );
	}
}

void CRD_SplitScreen_Join::OnLocalCoopStarted()
{
	m_bLocalCoop = true;

	ConVarRef ss_splitmode( "ss_splitmode" ), sv_pausable( "sv_pausable" );
	m_nOldSplitMode = ss_splitmode.GetInt();
	m_nOldPausable = sv_pausable.GetInt();
	ss_splitmode.SetValue( 1 );	// two players are above each other
	sv_pausable.SetValue( 1 );
}

void CRD_SplitScreen_Join::OnLocalCoopEnded()
{
	m_bLocalCoop = false;
	m_flDisconnectedTime = 0;

	ConVarRef( "ss_splitmode" ).SetValue( m_nOldSplitMode );
	ConVarRef( "sv_pausable" ).SetValue( m_nOldPausable );
}
#endif
