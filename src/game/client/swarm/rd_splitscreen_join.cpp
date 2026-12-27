#include "cbase.h"
#include "rd_splitscreen_join.h"
#include "eiface.h"
#include "fmtstr.h"
#include "ienginevgui.h"
#include "igamesystem.h"
#include "asw_gamerules.h"
#include "asw_input.h"
#include "c_asw_game_resource.h"
#include "c_asw_player.h"
#include "rd_steam_input.h"
#include "matchmaking/imatchframework.h"
#include "gameui/swarm/basemodpanel.h"
#include "rd_loadout.h"
#include "asw_util_shared.h"
#include "vgui/rd_splitscreen_prompt.h"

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

void CRD_SplitScreen_Join::PostInit()
{
	// English is for languages without a translation
	UTIL_RD_AddLocalizeFile( "resource/rd_splitscreen_english.txt", "GAME", true );
	UTIL_RD_AddLocalizeFile( "resource/rd_splitscreen_%language%.txt", "GAME", true );
}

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

	if ( !m_bLocalCoop )
		return;

	// changes when somebody changes ss_splitmode
	ConVarRef ss_verticalsplit( "ss_verticalsplit" );
	if ( ss_verticalsplit.GetBool() )
		ss_verticalsplit.SetValue( 0 );

	RD_UpdateSplitScreenPrompts();

	if ( !engine->IsInGame() || engine->IsDrawingLoadingImage() )
	{
		V_memset( m_bConfirmingLeave, 0, sizeof( m_bConfirmingLeave ) );
		V_memset( m_flLastMarineTime, 0, sizeof( m_flLastMarineTime ) );
		m_bMenuOpen = false;
		return;
	}

	UpdateJoining();
	UpdateMissingPlayers();
	UpdateLatePlayers();
	UpdateMarineTimes();
	UpdateNames();

	if ( m_bWaiting[0] )
	{
		// the first player can go on with the mouse and keyboard
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
		if ( !ASWInput()->ControllerModeActive() )
			StopWaiting( 0 );
	}

	UpdateMenu();

	// OnGameUIActivated and OnControllerLost already did this, but the engine unpauses games with more than one slot when
	// the menu opens or closes, and a controller can also get lost before the mission starts
	bool bWaitingInMission = IsAnyoneWaiting() && ASWGameRules() && ASWGameRules()->GetGameState() == ASW_GS_INGAME;
	if ( ( enginevgui->IsGameUIVisible() || bWaitingInMission ) && !engine->IsPaused() && flNow >= m_flNextPauseTime )
	{
		m_flNextPauseTime = flNow + 0.25;
		engine->ClientCmd_Unrestricted( "setpause nomsg" );
	}
}

void CRD_SplitScreen_Join::UpdateMenu()
{
	bool bMenuOpen = enginevgui->IsGameUIVisible();
	if ( bMenuOpen == m_bMenuOpen )
		return;
	m_bMenuOpen = bMenuOpen;

	for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		// the text about this isn't visible while the menu is open, so only guests who waited before that leave
		if ( bMenuOpen )
			m_bWaitingBeforeMenu[i] = m_bWaiting[i] && !m_bWaiting[0];
		else if ( m_bWaitingBeforeMenu[i] && m_bWaiting[i] && !m_bWaiting[0] )
			RequestLeave( i );
	}
}

bool CRD_SplitScreen_Join::IsAnyoneWaiting() const
{
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		if ( m_bWaiting[i] )
			return true;
	}

	return false;
}

void CRD_SplitScreen_Join::OnLocalCoopStarted()
{
	m_bLocalCoop = true;
	AssignFirstControllers();

	ConVarRef ss_verticalsplit( "ss_verticalsplit" ), sv_pausable( "sv_pausable" );
	m_nOldVerticalSplit = ss_verticalsplit.GetInt();
	m_nOldPausable = sv_pausable.GetInt();
	ss_verticalsplit.SetValue( 0 );	// two players are above each other; ss_splitmode would be saved in config.cfg
	sv_pausable.SetValue( 1 );
}

void CRD_SplitScreen_Join::OnLocalCoopEnded()
{
	m_bLocalCoop = false;
	m_flDisconnectedTime = 0;
	m_hJoining = 0;
	V_memset( m_bWaiting, 0, sizeof( m_bWaiting ) );
	V_memset( m_bConfirmingLeave, 0, sizeof( m_bConfirmingLeave ) );
	V_memset( m_flSlotGoneTime, 0, sizeof( m_flSlotGoneTime ) );
	V_memset( m_bLate, 0, sizeof( m_bLate ) );
	V_memset( m_szSentNames, 0, sizeof( m_szSentNames ) );
	for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		RD_ResetGuestEquip( i );
	}
	RD_UpdateSplitScreenPrompts();
	g_RD_Steam_Input.AssignAllToFirstPlayer();

	ConVarRef( "ss_verticalsplit" ).SetValue( m_nOldVerticalSplit );
	ConVarRef( "sv_pausable" ).SetValue( m_nOldPausable );
}

bool CRD_SplitScreen_Join::CanJoin() const
{
	if ( !m_bLocalCoop || m_hJoining || !engine->IsInGame() || engine->IsDrawingLoadingImage() || engine->IsPaused() || !ASWGameRules() )
		return false;

	if ( ASWGameRules()->GetGameState() != ASW_GS_BRIEFING && ASWGameRules()->GetGameState() != ASW_GS_INGAME )
		return false;

	for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		if ( !IsValidSplitScreenSlot( i ) )
			return true;
	}

	return false;
}

void CRD_SplitScreen_Join::RequestJoin( InputHandle_t hController, float flTimeout )
{
	if ( !CanJoin() )
		return;

	m_hJoining = hController;
	m_flJoinTimeout = Plat_FloatTime() + flTimeout;
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		m_bSlotUsedBeforeJoin[i] = IsValidSplitScreenSlot( i );
	}

	engine->ClientCmd_Unrestricted( "ss_connect" );
}

void CRD_SplitScreen_Join::UpdateJoining()
{
	if ( !m_hJoining )
		return;

	if ( Plat_FloatTime() > m_flJoinTimeout )
	{
		m_hJoining = 0;
		for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
			m_bLate[i] |= !m_bSlotUsedBeforeJoin[i];
		return;
	}

	for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		if ( m_bSlotUsedBeforeJoin[i] || !IsValidSplitScreenSlot( i ) || !C_ASW_Player::GetLocalASWPlayer( i ) )
			continue;

		CRD_Steam_Controller *pController = g_RD_Steam_Input.FindController( m_hJoining );
		m_hJoining = 0;
		m_bLate[i] = false;
		if ( pController && pController->m_bConnected )
			g_RD_Steam_Input.AssignController( pController->m_hController, i );
		else
			OnControllerLost( i );
		return;
	}
}

void CRD_SplitScreen_Join::UpdateLatePlayers()
{
	for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		if ( !m_bLate[i] || !IsValidSplitScreenSlot( i ) || !C_ASW_Player::GetLocalASWPlayer( i ) )
			continue;

		m_bLate[i] = false;
		if ( !g_RD_Steam_Input.HasController( i ) )
			OnControllerLost( i );
	}
}

void CRD_SplitScreen_Join::RequestLeave( int nSlot )
{
	if ( !m_bLocalCoop || nSlot < 1 || nSlot >= MAX_SPLITSCREEN_PLAYERS || !IsValidSplitScreenSlot( nSlot ) )
		return;

	OnGuestGone( nSlot );
	m_bLate[nSlot] = false;
	engine->ClientCmd_Unrestricted( CFmtStr( "ss_disconnect %d", nSlot ) );
}

void CRD_SplitScreen_Join::OnGuestGone( int nSlot )
{
	SetConfirmingLeave( nSlot, false );
	FreeControllers( nSlot );
	StopWaiting( nSlot );
	RD_ResetGuestEquip( nSlot );
	m_szSentNames[nSlot][0] = '\0';
}

void RD_GetGuestName( const char *pszFirstName, int nSlot, char *pszName, int nNameSize )
{
	CFmtStr strSuffix( " (%d)", nSlot + 1 );
	V_strncpy( pszName, pszFirstName, nNameSize );
	int nLength = MIN( V_strlen( pszName ), nNameSize - 1 - strSuffix.Length() );
	while ( nLength > 0 && ( pszName[nLength] & 0xC0 ) == 0x80 )
		nLength--;	// not in the middle of a character
	pszName[nLength] = '\0';
	UTIL_MakeNameCommandSafe( pszName );
	V_strncat( pszName, strSuffix, nNameSize );
}

void CRD_SplitScreen_Join::UpdateNames()
{
	C_ASW_Player *pFirstPlayer = C_ASW_Player::GetLocalASWPlayer( 0 );
	if ( !pFirstPlayer || Plat_FloatTime() < m_flNextNameTime )
		return;
	m_flNextNameTime = Plat_FloatTime() + 0.5;

	// GetPlayerName() can have a number from rd_add_index_to_name, which the server adds to the name of the guest too
	player_info_t firstInfo;
	if ( !engine->GetPlayerInfo( pFirstPlayer->entindex(), &firstInfo ) )
		return;

	for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		C_ASW_Player *pPlayer = IsValidSplitScreenSlot( i ) ? C_ASW_Player::GetLocalASWPlayer( i ) : NULL;
		if ( !pPlayer )
			continue;

		char szName[MAX_PLAYER_NAME_LENGTH];
		RD_GetGuestName( firstInfo.name, i, szName, sizeof( szName ) );

		player_info_t info;
		if ( !engine->GetPlayerInfo( pPlayer->entindex(), &info ) || !V_strcmp( info.name, szName ) )
			continue;

		// the server can refuse a name
		if ( V_strcmp( m_szSentNames[i], szName ) )
		{
			V_strncpy( m_szSentNames[i], szName, sizeof( m_szSentNames[i] ) );
			m_nNameAttempts[i] = 0;
		}
		else if ( m_nNameAttempts[i] >= 5 )
		{
			continue;
		}
		m_nNameAttempts[i]++;
		engine->ClientCmd_Unrestricted( CFmtStr( "cmd%d name \"%s\"", i + 1, szName ) );
	}
}

void CRD_SplitScreen_Join::FreeControllers( int nSlot )
{
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
	{
		if ( g_RD_Steam_Input.m_Controllers[i]->m_SplitScreenPlayerIndex == nSlot )
			g_RD_Steam_Input.AssignController( g_RD_Steam_Input.m_Controllers[i]->m_hController, -1 );
		if ( g_RD_Steam_Input.m_Controllers[i]->m_nLostSlot == nSlot )
			g_RD_Steam_Input.m_Controllers[i]->m_nLostSlot = -1;
	}
}

void CRD_SplitScreen_Join::UpdateMissingPlayers()
{
	// players who left in any other way, for example because the server kicked them
	for ( int i = 1; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		if ( IsValidSplitScreenSlot( i ) )
		{
			m_flSlotGoneTime[i] = 0;
		}
		else if ( m_flSlotGoneTime[i] == 0 )
		{
			// guests come back a moment after the first player when the map changes
			m_flSlotGoneTime[i] = Plat_FloatTime() + 5;
		}
		else if ( Plat_FloatTime() > m_flSlotGoneTime[i] )
		{
			// they could still come back, and would need a controller
			if ( m_bWaiting[i] || g_RD_Steam_Input.HasController( i ) )
				m_bLate[i] = true;
			OnGuestGone( i );
		}
	}
}

void CRD_SplitScreen_Join::OnGuestMenuButton( int nSlot )
{
	// pressing it again means staying
	SetConfirmingLeave( nSlot, !m_bConfirmingLeave[nSlot] );
}

void CRD_SplitScreen_Join::SetConfirmingLeave( int nSlot, bool bConfirming )
{
	m_bConfirmingLeave[nSlot] = bConfirming;
	RD_UpdateSplitScreenPrompts();
}

void CRD_SplitScreen_Join::UpdateMarineTimes()
{
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		C_ASW_Player *pPlayer = IsValidSplitScreenSlot( i ) ? C_ASW_Player::GetLocalASWPlayer( i ) : NULL;
		if ( !pPlayer )
			m_flLastMarineTime[i] = 0;
		else if ( pPlayer->GetNPC() )
			m_flLastMarineTime[i] = gpGlobals->curtime;
	}
}

bool CRD_SplitScreen_Join::CanTakeBot( int nSlot ) const
{
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( nSlot );
	if ( !pPlayer || pPlayer->GetNPC() )
		return false;

	return m_flLastMarineTime[nSlot] == 0 || gpGlobals->curtime > m_flLastMarineTime[nSlot] + 6;
}

void CRD_SplitScreen_Join::OnFreeControllerButton( InputHandle_t hController )
{
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		if ( m_bWaiting[i] )
		{
			g_RD_Steam_Input.AssignController( hController, i );
			StopWaiting( i );
			return;
		}
	}

	RequestJoin( hController );
}

void CRD_SplitScreen_Join::AssignFirstControllers()
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );

	InputHandle_t hFirst = ASWInput()->ControllerModeActive() ? g_RD_Steam_Input.m_hLastControllerWithEvent : 0;
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
	{
		InputHandle_t hController = g_RD_Steam_Input.m_Controllers[i]->m_hController;
		g_RD_Steam_Input.AssignController( hController, hController == hFirst ? 0 : -1 );
	}
}

void CRD_SplitScreen_Join::OnControllerLost( int nSlot )
{
	m_bWaiting[nSlot] = true;

	if ( ASWGameRules() && ASWGameRules()->GetGameState() == ASW_GS_INGAME && !engine->IsPaused() )
		engine->ClientCmd_Unrestricted( "setpause nomsg" );
}

bool CRD_SplitScreen_Join::IsWaitingForController( int nSlot ) const
{
	return m_bWaiting[nSlot];
}

void CRD_SplitScreen_Join::StopWaiting( int nSlot )
{
	if ( !m_bWaiting[nSlot] )
		return;

	m_bWaiting[nSlot] = false;
	if ( IsAnyoneWaiting() )
		return;

	// the menu of the first player keeps the game paused
	if ( engine->IsPaused() && !enginevgui->IsGameUIVisible() )
		engine->ClientCmd_Unrestricted( "unpause nomsg" );
}
#endif
