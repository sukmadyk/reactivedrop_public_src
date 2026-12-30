#include "cbase.h"
#ifdef CLIENT_DLL
#include "hudelement.h"
#endif
#include "rd_splitscreen_test.h"

#ifdef RD_SPLITSCREEN_ENABLED

#include "igamesystem.h"
#include "in_buttons.h"
#include "asw_gamerules.h"
#include "asw_shareddefs.h"

#ifdef CLIENT_DLL
#include "asw_input.h"
#include "c_asw_game_resource.h"
#include "c_asw_marine.h"
#include "c_asw_marine_resource.h"
#include "c_asw_player.h"
#include "rd_steam_input.h"
#include "vgui_int.h"
#include "iasw_client_aim_target.h"
#include "rd_splitscreen.h"
#include "vgui/controller_focus.h"
#include "clientmode_shared.h"
#include "clientmode_asw.h"
#include "asw_briefing.h"
#include "vgui/asw_vgui_info_message.h"
#include "vgui/missioncompleteframe.h"
#include "vgui/asw_vgui_hack_wire_tile.h"
#include "asw_hudelement.h"
#include "vgui/asw_hud_use_area.h"
#include "vgui/asw_hud_use_icon.h"
#include "vgui_bindpanel.h"
#include "hud_locator_target.h"
#include "vgui/asw_vgui_stylin_cam.h"
#include "c_asw_hack_wire_tile.h"
#include "engine/IEngineSound.h"
#include "engine/SndInfo.h"
#include "filesystem.h"
#include <vgui_controls/ImagePanel.h>
#include <vgui_controls/Frame.h>
#include <vgui/IInput.h>
#include <vgui/ISurface.h>
#include <vgui/IScheme.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Label.h>
#include "rd_splitscreen_join.h"
#include "rd_loadout.h"
#include "vgui/rd_splitscreen_prompt.h"
#include <vgui/ILocalize.h>
#include "gameui/swarm/basemodpanel.h"
#include "matchmaking/imatchframework.h"
#include "iasw_fade_list.h"
#include "vgui/missioncompletepanel.h"
#include "vgui/campaignframe.h"
#include "vgui/campaignpanel.h"
#include "vgui/nb_button.h"
#include "vgui/briefingframe.h"
#include "vgui/briefingtooltip.h"
#include "vgui/nb_main_panel.h"
#include "vgui/nb_select_marine_panel.h"
#include "vgui/nb_lobby_row.h"
#include "vgui/tabbedgriddetails.h"
#include "rd_collections.h"
#include "vgui/forcereadypanel.h"
#include "c_gameinstructor.h"
#include "c_baselesson.h"
#include "hud_basechat.h"
#include "client_class.h"
#include "vgui/asw_mission_chooser_frame.h"
#include <vgui/IInputInternal.h>
#include <vgui/IVGui.h>
#include "c_rumble.h"
#include "c_asw_alien.h"
#include "rumble_shared.h"
#else
#include "asw_inhabitable_npc.h"
#include "asw_player.h"
#include "asw_button_area.h"
#include "asw_computer_area.h"
#include "asw_marine.h"
#include "asw_marine_resource.h"
#include "world.h"
#include "rd_inventory_command.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef CLIENT_DLL
#define SS_DLL_NAME "client"
#else
#define SS_DLL_NAME "server"
#endif

RD_SplitScreenCheck_t *RD_SplitScreenCheck_t::s_pFirst = NULL;

RD_SplitScreenCheck_t::RD_SplitScreenCheck_t( const char *szName, int iGameState, void ( *pfnSetup )(), float flDelay, bool ( *pfnVerify )( CFmtStr &strReason ) )
	: m_szName( szName ), m_iGameState( iGameState ), m_pfnSetup( pfnSetup ), m_flDelay( flDelay ), m_pfnVerify( pfnVerify ), m_pNext( s_pFirst )
{
	s_pFirst = this;
}

RD_SplitScreenCheck_t *RD_SplitScreenCheck_t::Find( const char *szName )
{
	for ( RD_SplitScreenCheck_t *pCheck = s_pFirst; pCheck; pCheck = pCheck->m_pNext )
	{
		if ( !V_stricmp( pCheck->m_szName, szName ) )
			return pCheck;
	}

	return NULL;
}

// Runs one check at a time. Uses real time, so checks also work while the game is paused.
class CRD_SplitScreenCheckRunner
{
public:
	bool IsRunning() const { return m_pCheck != NULL; }

	bool Start( const char *szName )
	{
		m_pCheck = RD_SplitScreenCheck_t::Find( szName );
		if ( !m_pCheck || !m_pCheck->m_pfnVerify )
		{
			Msg( "[SS-NONE] " SS_DLL_NAME " %s\n", szName );
			m_pCheck = NULL;
			return false;
		}

		if ( m_pCheck->m_pfnSetup )
			m_pCheck->m_pfnSetup();
		m_flVerifyTime = Plat_FloatTime() + m_pCheck->m_flDelay;
		return true;
	}

	// for checks that know when they have seen everything
	void EndWait() { m_flVerifyTime = 0; }

	// returns true when a check ends
	bool Think()
	{
		if ( !m_pCheck || Plat_FloatTime() < m_flVerifyTime )
			return false;

		CFmtStr strReason;
		if ( !m_pCheck->m_pfnVerify( strReason ) )
			Msg( "[SS-FAIL] " SS_DLL_NAME " %s: %s\n", m_pCheck->m_szName, strReason.Access() );
		else if ( !V_strncmp( strReason.Access(), "SKIPPED", 7 ) )
			Msg( "[SS-SKIP] " SS_DLL_NAME " %s: %s\n", m_pCheck->m_szName, strReason.Access() );
		else
			Msg( "[SS-PASS] " SS_DLL_NAME " %s\n", m_pCheck->m_szName );
#ifdef CLIENT_DLL
		// for looking at what the players saw
		engine->ClientCmd_Unrestricted( CFmtStr( "jpeg ss_%s", m_pCheck->m_szName ) );
#endif
		m_pCheck = NULL;
		return true;
	}

private:
	RD_SplitScreenCheck_t *m_pCheck = NULL;
	double m_flVerifyTime = 0;
};

static CRD_SplitScreenCheckRunner s_Runner;

#ifdef CLIENT_DLL

//-----------------------------------------------------------------------------
// Helpers for checks
//-----------------------------------------------------------------------------
struct QueuedCommand_t
{
	double m_flTime;
	CUtlString m_strCommand;
};
static CUtlVector<QueuedCommand_t> s_QueuedCommands;

void RD_SplitScreenTest_QueueCommand( float flDelay, const char *pszCommand )
{
	QueuedCommand_t &queued = s_QueuedCommands[s_QueuedCommands.AddToTail()];
	queued.m_flTime = Plat_FloatTime() + flDelay;
	queued.m_strCommand = pszCommand;
}

static bool s_bFakeAxes[MAX_SPLITSCREEN_PLAYERS];
static float s_flFakeAxes[MAX_SPLITSCREEN_PLAYERS][4];

void RD_SplitScreenTest_SetFakeAxes( int nSlot, float flMoveX, float flMoveY, float flLookX, float flLookY )
{
	s_bFakeAxes[nSlot] = true;
	s_flFakeAxes[nSlot][0] = clamp( flMoveX, -1.0f, 1.0f );
	s_flFakeAxes[nSlot][1] = clamp( flMoveY, -1.0f, 1.0f );
	s_flFakeAxes[nSlot][2] = clamp( flLookX, -1.0f, 1.0f );
	s_flFakeAxes[nSlot][3] = clamp( flLookY, -1.0f, 1.0f );

	ACTIVE_SPLITSCREEN_PLAYER_GUARD( nSlot );
	ASWInput()->EngageControllerMode();
}

void RD_SplitScreenTest_ClearFakeAxes()
{
	V_memset( s_bFakeAxes, 0, sizeof( s_bFakeAxes ) );
}

bool RD_SplitScreenTest_GetFakeAxes( int nSlot, float *flMoveX, float *flMoveY, float *flLookX, float *flLookY )
{
	if ( nSlot < 0 || nSlot >= MAX_SPLITSCREEN_PLAYERS || !s_bFakeAxes[nSlot] )
		return false;

	*flMoveX = s_flFakeAxes[nSlot][0];
	*flMoveY = s_flFakeAxes[nSlot][1];
	*flLookX = s_flFakeAxes[nSlot][2];
	*flLookY = s_flFakeAxes[nSlot][3];
	return true;
}

static int s_nOriginalFov;	// before other local players joined
static int s_nFovBeforeTest;	// before the test changed it
static int s_nOriginalSplitMode, s_nOriginalPausable;	// before local co-op

// A controller of the second player that Steam Input and the engine report at the same time, like a real one.
static const InputHandle_t s_hFakePad = 0xF00D;
static bool s_bFakeEnginePad;

bool RD_SplitScreenTest_GetFakeEngineAxis( int nJoystick, float &flValue )
{
	if ( !s_bFakeEnginePad || nJoystick != 0 )
		return false;

	flValue = 32000.0f;
	return true;
}

// stays set until the game exits
static bool s_bBlockProgress;

bool RD_SplitScreenTest_BlocksProgress()
{
	// the command line covers the time before the first test command
	return s_bBlockProgress || CommandLine()->CheckParm( "-rd_ss_nosave" );
}

static bool s_bLogInput;
static CUtlVector<CUtlString> s_LoggedInput;

void RD_SplitScreenTest_LogInput( int nSlot, const char *szInput )
{
	if ( !s_bLogInput )
		return;

	CUtlString strInput = CFmtStr( "player %d: %s", nSlot + 1, szInput ).Access();
	if ( s_LoggedInput.Find( strInput ) != s_LoggedInput.InvalidIndex() )
		return;

	s_LoggedInput.AddToTail( strInput );
	Msg( "[SS-INPUT] %s\n", strInput.Get() );
}

// height of the picture of the button in the second player's tip
static CUtlString s_strTipButton;
static int s_nTipButtonTall;

void RD_SplitScreenTest_LogGlyph( int nSlot, const char *szKey, int nTall )
{
	if ( nSlot == 1 && !V_strcmp( szKey, s_strTipButton ) )
		s_nTipButtonTall = nTall;
}

static CRD_Steam_Controller *FindFakePad()
{
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
	{
		if ( g_RD_Steam_Input.m_Controllers[i]->m_hController == s_hFakePad )
			return g_RD_Steam_Input.m_Controllers[i];
	}
	return NULL;
}

static void AddFakePad( int nSlot )
{
	CRD_Steam_Controller *pPad = new CRD_Steam_Controller( s_hFakePad );
	pPad->OnConnected();
	pPad->m_SplitScreenPlayerIndex = nSlot;
	g_RD_Steam_Input.m_Controllers.AddToTail( pPad );
	s_bFakeEnginePad = true;
}

static void RemoveFakePad()
{
	s_bFakeEnginePad = false;
	if ( CRD_Steam_Controller *pPad = FindFakePad() )
	{
		g_RD_Steam_Input.m_Controllers.FindAndRemove( pPad );
		delete pPad;
	}
}

void RD_SplitScreenTest_PressPad( InputHandle_t hController, const char *szBind, bool bPressed )
{
	CRD_Steam_Controller *pPad = g_RD_Steam_Input.FindController( hController );
	if ( !pPad )
		return;

	for ( CRD_Steam_Input_Bind *pBind = CRD_Steam_Input_Bind::s_pBinds; pBind; pBind = pBind->m_pNext )
	{
		if ( V_strcmp( pBind->m_szBind, szBind ) )
			continue;

		// without Steam Input, all of the actions have the same handle
		InputDigitalActionHandle_t hAction = pBind->m_hAction;
		pBind->m_hAction = s_hFakePad;
		pPad->m_bJustChangedActionSet = false;	// Steam never confirms the action set of a simulated controller, and the menu button waits for it
		pPad->OnDigitalAction( s_hFakePad, bPressed );
		pBind->m_hAction = hAction;
		return;
	}
	Warning( "no action for %s\n", szBind );
}

static void RD_SplitScreenTest_PressFakePad( const char *szBind, bool bPressed )
{
	RD_SplitScreenTest_PressPad( s_hFakePad, szBind, bPressed );
}

// Controllers that join and leave. They only exist in the game, so nothing depends on what is connected to the computer.
static const InputHandle_t s_hTestPads[] = { 1001, 1002, 1003, 1004 };

static CRD_Steam_Controller *AddTestPad( InputHandle_t hPad, int nSlot )
{
	CRD_Steam_Controller *pPad = g_RD_Steam_Input.FindOrAddController( hPad );
	if ( !pPad->m_bConnected )
		pPad->OnConnected();
	g_RD_Steam_Input.AssignController( hPad, nSlot );
	return pPad;
}

static int GetPadSlot( InputHandle_t hPad )
{
	CRD_Steam_Controller *pPad = g_RD_Steam_Input.FindController( hPad );
	return pPad ? pPad->m_SplitScreenPlayerIndex : -2;
}

static void RemoveTestPads()
{
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		g_RD_SplitScreen_Join.StopWaiting( i );
		g_RD_SplitScreen_Join.SetConfirmingLeave( i, false );
	}

	for ( int i = 0; i < NELEMS( s_hTestPads ); i++ )
	{
		CRD_Steam_Controller *pPad = g_RD_Steam_Input.FindController( s_hTestPads[i] );
		if ( !pPad )
			continue;
		g_RD_Steam_Input.m_Controllers.FindAndRemove( pPad );
		delete pPad;
	}
}

extern kbutton_t in_attack, in_walk;
static bool s_bWalkBeforeClick;

CON_COMMAND_F( rd_ss_test_press, "<controller> <0 or 1> <bind>: press or release a button of a simulated controller", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	RD_SplitScreenTest_PressPad( V_atoi( args[1] ), args[3], V_atoi( args[2] ) != 0 );
}

CON_COMMAND_F( rd_ss_test_pad, "<controller> <player 1-4, 0 for nobody>: simulate a controller, or give the connected one to a player when the controller is 0", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	if ( V_atoi( args[1] ) == 0 )
	{
		FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
		{
			CRD_Steam_Controller *pPad = g_RD_Steam_Input.m_Controllers[i];
			if ( pPad->m_bConnected && pPad->m_hController != s_hFakePad && pPad->m_hController > 1004 )
			{
				g_RD_Steam_Input.AssignController( pPad->m_hController, V_atoi( args[2] ) - 1 );
				return;
			}
		}
		Warning( "no controller is connected\n" );
		return;
	}

	AddTestPad( V_atoi( args[1] ), V_atoi( args[2] ) - 1 );
}

static void ClickTestPad( float flDelay, InputHandle_t hPad, const char *szBind )
{
	RD_SplitScreenTest_QueueCommand( flDelay, CFmtStr( "rd_ss_test_press %d 1 \"%s\"", int( hPad ), szBind ) );
	RD_SplitScreenTest_QueueCommand( flDelay + 0.2f, CFmtStr( "rd_ss_test_press %d 0 \"%s\"", int( hPad ), szBind ) );
}

CON_COMMAND_F( rd_ss_test_leave, "<player 2-4>: ask a guest to leave", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	s_bWalkBeforeClick = in_walk.GetPerUser( 0 ).state & 1;
	g_RD_SplitScreen_Join.RequestLeave( V_atoi( args[1] ) - 1 );
}

static bool s_bFakeMouse;
static int s_nFakeMouseX, s_nFakeMouseY;

bool RD_SplitScreenTest_GetFakeMouse( int &x, int &y )
{
	if ( s_bFakeMouse )
	{
		x = s_nFakeMouseX;
		y = s_nFakeMouseY;
	}
	return s_bFakeMouse;
}

bool RD_SplitScreenTest_MoveFakeMouse( int x, int y )
{
	s_nFakeMouseX = x;
	s_nFakeMouseY = y;
	return s_bFakeMouse;
}

// tips like the ones of the game instructor, one for each of the first two players
static int s_hTips[2] = { -1, -1 };
static double s_flTipsEnd;

const char *RD_SplitScreenTest_GetMenuProgress();

static int CountLocalPlayers()
{
	int nPlayers = 0;
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		if ( IsValidSplitScreenSlot( i ) && C_ASW_Player::GetLocalASWPlayer( i ) )
			nPlayers++;
	}

	return nPlayers;
}

//-----------------------------------------------------------------------------
// Gets the game to the state that a list of checks needs, runs them, and quits
//-----------------------------------------------------------------------------
class CRD_SplitScreenAutoTest : public CAutoGameSystemPerFrame
{
public:
	CRD_SplitScreenAutoTest() : CAutoGameSystemPerFrame( "CRD_SplitScreenAutoTest" ) {}

	void Start( int nPlayers, const CCommand &args, int iFirstCheck )
	{
		s_bBlockProgress = true;
		m_Checks.Purge();
		for ( int i = iFirstCheck; i < args.ArgC(); i++ )
			m_Checks.AddToTail( args[i] );

		// checks in the briefing have to come before the mission starts
		int nBriefing = 0;
		FOR_EACH_VEC( m_Checks, i )
		{
			RD_SplitScreenCheck_t *pCheck = RD_SplitScreenCheck_t::Find( m_Checks[i] );
			if ( !pCheck || pCheck->m_iGameState != ASW_GS_BRIEFING )
				continue;
			CUtlString strCheck = m_Checks[i];
			m_Checks.Remove( i );
			m_Checks.InsertBefore( nBriefing++, strCheck );
		}
		m_nPlayers = clamp( nPlayers, 1, MAX_SPLITSCREEN_PLAYERS );
		m_iCheck = 0;
		m_bStayInBriefing = false;
		m_bServerDone = true;
		m_flGiveUpTime = Plat_FloatTime() + 150;
		SetPhase( PHASE_LOAD, 0 );
	}

	void Play( int nPlayers, bool bStayInBriefing, bool bFromMenu )
	{
		Start( nPlayers, CCommand(), 0 );
		m_bStayInBriefing = bStayInBriefing;
		m_bFromMenu = bFromMenu;
	}

	// waits for the main menu
	void StartSession( const char *szCampaign, const char *szMission, bool bLocalCoop )
	{
		m_strCampaign = szCampaign;
		m_strMission = szMission;
		m_bLocalCoop = bLocalCoop;
		m_flStartSessionTime = Plat_FloatTime() + 2;
	}

	void ServerDone() { m_bServerDone = true; }

	virtual void Update( float frametime )
	{
		double flNow = Plat_FloatTime();
		for ( int i = 0; i < s_QueuedCommands.Count(); i++ )
		{
			if ( flNow < s_QueuedCommands[i].m_flTime )
				continue;
			CUtlString strCommand = s_QueuedCommands[i].m_strCommand;
			s_QueuedCommands.Remove( i-- );
			engine->ClientCmd_Unrestricted( strCommand );
		}

		// tips disappear when nobody updates them
		for ( int i = 0; i < NELEMS( s_hTips ) && flNow < s_flTipsEnd; i++ )
		{
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
			CLocatorTarget *pTip = Locator_GetTargetFromHandle( s_hTips[i] );
			C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( i );
			if ( !pTip || !pPlayer || !pPlayer->GetNPC() )
				continue;
			pTip->m_vecOrigin = pPlayer->GetNPC()->EyePosition() + Vector( 0, 0, 30 );
			pTip->Update();
		}

		// a simulated controller stays in use even if somebody touches the real mouse or keyboard during the check
		for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
		{
			if ( !s_bFakeAxes[i] || !IsValidSplitScreenSlot( i ) )
				continue;
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
			ASWInput()->SetControllerModeMouse( true );
			ASWInput()->SetControllerModeKeyboard( true );
		}

		if ( m_bFromMenu )
			KeepMenuGamesSafe();

		bool bCheckEnded = s_Runner.Think();

		// after the last check, the game doesn't have to be running anymore
		if ( bCheckEnded && m_iPhase == PHASE_CHECK_RUNNING && !engine->IsInGame() )
		{
			Finish();
			return;
		}

		if ( !BaseModUI::CBaseModPanel::GetSingletonPtr() || BaseModUI::CBaseModPanel::GetSingleton().GetActiveWindowType() == BaseModUI::WT_NONE || engine->IsConnected() )
			m_flStartSessionTime = MAX( m_flStartSessionTime, flNow + 2 );
		else if ( !m_strMission.IsEmpty() && flNow >= m_flStartSessionTime )
			CreateSession();

		if ( m_iPhase == PHASE_NONE || flNow < m_flNextThink )
			return;

		if ( flNow > m_flGiveUpTime && !( m_bFromMenu && m_iPhase == PHASE_LOAD ) )
		{
			Msg( "[SS-FAIL] client %s: timed out in phase %d with %d local players, game state %d%s\n", m_iCheck < m_Checks.Count() ? m_Checks[m_iCheck].Get() : "", m_iPhase, CountLocalPlayers(), ASWGameRules() ? ASWGameRules()->GetGameState() : -1, RD_SplitScreenTest_GetMenuProgress() );
			Finish();
			return;
		}

		m_flNextThink = flNow + 0.2;
		RunPhase();
	}

private:
	enum Phase_t
	{
		PHASE_NONE,
		PHASE_LOAD,
		PHASE_PLAYERS,
		PHASE_SELECT,
		PHASE_READY,
		PHASE_START,
		PHASE_CHECK,
		PHASE_CHECK_RUNNING,
	};

	void SetPhase( Phase_t iPhase, float flDelay )
	{
		m_iPhase = iPhase;
		m_flNextThink = Plat_FloatTime() + flDelay;
	}

	void CreateSession()
	{
		KeyValues *pSettings = KeyValues::FromString( "settings", " system { network offline } game { mode campaign difficulty normal } members { numSlots #int#4 } " );
		KeyValues::AutoDelete autodelete( pSettings );
		pSettings->SetString( "game/campaign", m_strCampaign );
		pSettings->SetString( "game/mission", m_strMission );
		if ( m_bLocalCoop )
			pSettings->SetInt( "game/localcoop", 1 );
		m_strMission = "";
		ConVarRef( "ss_splitmode" ).SetValue( 0 );	// an older test could have left it on
		s_nOriginalSplitMode = 0;
		s_nOriginalPausable = ConVarRef( "sv_pausable" ).GetInt();

		g_pMatchFramework->CreateSession( pSettings );
		if ( IMatchSession *pSession = g_pMatchFramework->GetMatchSession() )
			RD_StartSession( pSession );
		// starting a session turns cheats off
		ConVarRef( "sv_cheats" ).SetValue( 1 );
	}

	// Without cheats and -rd_ss_nosave, the mission could write to the Steam account. The engine doesn't allow cheats
	// in sessions that it starts itself, so checks in those have to stay in the briefing.
	bool IsAccountSafe()
	{
		if ( !CommandLine()->CheckParm( "-rd_ss_nosave" ) )
			return false;
		if ( ConVarRef( "sv_cheats" ).GetBool() )
			return true;
		FOR_EACH_VEC( m_Checks, i )
		{
			RD_SplitScreenCheck_t *pCheck = RD_SplitScreenCheck_t::Find( m_Checks[i] );
			if ( !pCheck || pCheck->m_iGameState != ASW_GS_BRIEFING )
				return false;
		}
		return m_Checks.Count() > 0 && !m_bLocalCoop;
	}

	// for games that somebody starts from the main menu by hand
	void KeepMenuGamesSafe()
	{
		ConVarRef sv_cheats( "sv_cheats" );
		if ( sv_cheats.GetBool() && CommandLine()->CheckParm( "-rd_ss_nosave" ) )
			return;

		// starting a session turns cheats off
		if ( !engine->IsConnected() )
		{
			sv_cheats.SetValue( 1 );
		}
		else if ( engine->IsInGame() )
		{
			Warning( "[SS-UNSAFE] This game could write to the Steam account. Going back to the main menu.\n" );
			engine->ClientCmd_Unrestricted( "disconnect" );
		}
	}

	void Finish()
	{
		Msg( "[SS-DONE]\n" );
		m_iPhase = PHASE_NONE;
		engine->ClientCmd_Unrestricted( "quit" );
	}

	void RunPhase()
	{
		if ( m_iPhase == PHASE_LOAD )
		{
			if ( engine->IsInGame() && ASWGameRules() && ASWGameResource() && ASWGameRules()->GetGameState() == ASW_GS_BRIEFING && C_ASW_Player::GetLocalASWPlayer( 0 ) )
			{
				if ( !IsAccountSafe() )
				{
					if ( m_bFromMenu )
						return;	// KeepMenuGamesSafe goes back to the main menu
					FOR_EACH_VEC( m_Checks, i )
						Msg( "[SS-FAIL] client %s: this game could write to the Steam account (maxclients %d, sv_cheats %d)\n", m_Checks[i].Get(), gpGlobals->maxClients, ConVarRef( "sv_cheats" ).GetInt() );
					Finish();
					return;
				}
				Msg( "[SS-INFO] maxclients %d, local co-op %d, sv_cheats %d, nosave %d\n", gpGlobals->maxClients, ASWGameResource()->IsLocalCoopGame() ? 1 : 0, ConVarRef( "sv_cheats" ).GetInt(), RD_SplitScreenTest_BlocksProgress() ? 1 : 0 );
				if ( !ASWGameResource()->IsLocalCoopGame() )
					engine->ClientCmd_Unrestricted( "rd_ss_allow_guests 1" );
				// a value that nothing in the game sets on its own
				extern ConVar fov_desired;
				s_nFovBeforeTest = fov_desired.GetInt();
				if ( m_nPlayers > 1 && m_Checks.Count() )
					fov_desired.SetValue( 60 );
				s_nOriginalFov = fov_desired.GetInt();
				m_flGiveUpTime = MAX( m_flGiveUpTime, Plat_FloatTime() + 90 );
				SetPhase( PHASE_PLAYERS, 1 );
			}
			return;
		}

		if ( !engine->IsInGame() || !ASWGameRules() || !ASWGameResource() )
			return;

		switch ( m_iPhase )
		{
		case PHASE_PLAYERS:
		{
			int nPlayers = CountLocalPlayers();
			if ( nPlayers == m_nPlayers )
			{
				if ( !ASWGameResource()->IsLocalCoopGame() )
					engine->ClientCmd_Unrestricted( "ss_splitmode 1" );
				SetPhase( m_Checks.Count() || m_bStayInBriefing ? PHASE_CHECK : PHASE_SELECT, 1 );
				break;
			}

			if ( nPlayers < m_nPlayers )
				engine->ClientCmd_Unrestricted( "ss_connect" );
			else
				engine->ClientCmd_Unrestricted( CFmtStr( "ss_disconnect %d", nPlayers - 1 ) );
			m_flNextThink = Plat_FloatTime() + 1.5;
			break;
		}
		case PHASE_SELECT:
		{
			// The default map can't be started without a tech, so the first player is one.
			static const int s_iProfiles[] = { 3, 1, 0, 2 };
			COMPILE_TIME_ASSERT( NELEMS( s_iProfiles ) == MAX_SPLITSCREEN_PLAYERS );

			// Earlier checks can give the tech to another player, or leave the team without one.
			bool bHasTech = false;
			for ( int i = 0; i < ASWGameResource()->GetMaxMarineResources(); i++ )
			{
				C_ASW_Marine_Resource *pMR = ASWGameResource()->GetMarineResource( i );
				bHasTech = bHasTech || ( pMR && pMR->GetProfileIndex() == s_iProfiles[0] );
			}

			bool bAllSelected = true;
			for ( int i = 0; i < m_nPlayers; i++ )
			{
				C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( i );
				if ( !pPlayer || ( ASWGameResource()->GetNumMarines( pPlayer ) > 0 && ( i > 0 || bHasTech ) ) )
					continue;

				bAllSelected = false;
				ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
				pPlayer->RosterSelectMarine( s_iProfiles[i] );
				if ( ASWGameResource()->IsLocalCoopGame() && m_nPlayers == 1 )
				{
					// bots for players who join later
					pPlayer->RosterSelectMarine( s_iProfiles[1] );
					pPlayer->RosterSelectMarine( s_iProfiles[2] );
				}
			}

			SetPhase( bAllSelected ? PHASE_READY : PHASE_SELECT, 1 );
			break;
		}
		case PHASE_READY:
		{
			for ( int i = 1; i < m_nPlayers; i++ )
			{
				ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
				C_ASW_Player::GetLocalASWPlayer( i )->StartReady();
			}
			SetPhase( PHASE_START, 1 );
			break;
		}
		case PHASE_START:
		{
			if ( ASWGameRules()->GetGameState() == ASW_GS_BRIEFING )
			{
				ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
				C_ASW_Player::GetLocalASWPlayer( 0 )->StartReady();
				m_flNextThink = Plat_FloatTime() + 3;
				break;
			}

			bool bAllSpawned = ASWGameRules()->GetGameState() == ASW_GS_INGAME;
			for ( int i = 0; i < m_nPlayers; i++ )
			{
				C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( i );
				bAllSpawned = bAllSpawned && pPlayer && pPlayer->GetNPC();
			}

			if ( bAllSpawned )
			{
				engine->ClientCmd_Unrestricted( "god 1" );
				SetPhase( PHASE_CHECK, 2 );
			}
			break;
		}
		case PHASE_CHECK:
		{
			if ( m_iCheck >= m_Checks.Count() )
			{
				if ( m_Checks.Count() )
				{
					Finish();
					break;
				}

				// rd_ss_play: Outside of local co-op, controllers can't choose their player, so give them to the last players.
				int nControllers = 0;
				FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
					nControllers += g_RD_Steam_Input.m_Controllers[i]->m_bConnected ? 1 : 0;
				int iPlayer = MAX( m_nPlayers - nControllers, 0 );
				FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
				{
					if ( g_RD_Steam_Input.m_Controllers[i]->m_bConnected && !ASWGameResource()->IsLocalCoopGame() )
						g_RD_Steam_Input.m_Controllers[i]->m_SplitScreenPlayerIndex = MIN( iPlayer++, m_nPlayers - 1 );
				}
				m_iPhase = PHASE_NONE;
				engine->ClientCmd_Unrestricted( "rd_ss_status" );
				Msg( "[SS-READY]\n" );
				s_bLogInput = true;
				break;
			}

			if ( CountLocalPlayers() != m_nPlayers )
			{
				// the last check let somebody join or leave
				SetPhase( PHASE_PLAYERS, 0 );
				break;
			}

			const RD_SplitScreenCheck_t *pNext = RD_SplitScreenCheck_t::Find( m_Checks[m_iCheck] );
			if ( pNext && pNext->m_iGameState == ASW_GS_INGAME && ASWGameRules()->GetGameState() == ASW_GS_BRIEFING )
			{
				SetPhase( PHASE_SELECT, 0 );
				break;
			}

			m_bServerDone = false;
			m_flGiveUpTime = Plat_FloatTime() + 90;
			s_Runner.Start( m_Checks[m_iCheck] );
			if ( ConVarRef( "sv_cheats" ).GetBool() )
			{
				engine->ClientCmd_Unrestricted( CFmtStr( "rd_ss_check_sv %s", m_Checks[m_iCheck].Get() ) );
			}
			else
			{
				Msg( "[SS-NONE] server %s\n", m_Checks[m_iCheck].Get() );
				m_bServerDone = true;
			}
			SetPhase( PHASE_CHECK_RUNNING, 0 );
			break;
		}
		case PHASE_CHECK_RUNNING:
			if ( !s_Runner.IsRunning() && m_bServerDone )
			{
				// the server needs to get the released buttons before the next check starts
				RD_SplitScreenTest_ClearFakeAxes();
				s_bFakeMouse = false;
				RemoveFakePad();
				RemoveTestPads();
				if ( engine->IsPaused() )
					engine->ClientCmd_Unrestricted( "gameui_hide;unpause" );
				m_iCheck++;
				SetPhase( PHASE_CHECK, 0.5 );
			}
			break;
		}
	}

	CUtlVector<CUtlString> m_Checks;
	int m_nPlayers = 1;
	bool m_bStayInBriefing = false;
	bool m_bFromMenu = false;
	int m_iCheck = 0;
	bool m_bServerDone = true;
	Phase_t m_iPhase = PHASE_NONE;
	double m_flNextThink = 0;
	double m_flGiveUpTime = 0;
	CUtlString m_strCampaign, m_strMission;
	bool m_bLocalCoop = false;
	double m_flStartSessionTime = 0;
};
static CRD_SplitScreenAutoTest s_AutoTest;

//-----------------------------------------------------------------------------
// Console commands
//-----------------------------------------------------------------------------
CON_COMMAND_F( rd_ss_autotest, "<players 1-4> <check> [more checks]: prepare the game for the checks, run them, and quit", FCVAR_CHEAT )
{
	if ( args.ArgC() < 3 )
	{
		Msg( "Usage: rd_ss_autotest <players 1-4> <check> [more checks]\n" );
		return;
	}

	s_AutoTest.Start( V_atoi( args[1] ), args, 2 );
}

CON_COMMAND_F( rd_ss_play, "<players 1-4> [briefing or menu]: start the mission, or only its briefing, with local players and leave it running, for trying controllers by hand. With menu, wait until somebody starts a game from the main menu.", FCVAR_CHEAT )
{
	if ( args.ArgC() < 2 )
	{
		Msg( "Usage: rd_ss_play <players 1-4> [briefing or menu]\n" );
		return;
	}

	bool bMenu = args.ArgC() > 2 && !V_stricmp( args[2], "menu" );
	s_AutoTest.Play( V_atoi( args[1] ), args.ArgC() > 2 && !V_stricmp( args[2], "briefing" ) || bMenu, bMenu );
}

CON_COMMAND_F( rd_ss_start_session, "<campaign> <mission> [offline]: wait for the main menu and start a local co-op session, or a session for one player", FCVAR_CHEAT )
{
	if ( args.ArgC() < 3 )
	{
		Msg( "Usage: rd_ss_start_session <campaign> <mission> [offline]\n" );
		return;
	}

	s_AutoTest.StartSession( args[1], args[2], args.ArgC() < 4 || V_stricmp( args[3], "offline" ) );
}

CON_COMMAND_F( rd_ss_queue, "<seconds> <command>: run a console command later", FCVAR_CHEAT )
{
	if ( args.ArgC() == 3 )
		RD_SplitScreenTest_QueueCommand( V_atof( args[1] ), args[2] );
}

CON_COMMAND_F( rd_ss_server_done, "Used by rd_ss_autotest", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	s_AutoTest.ServerDone();
}

CON_COMMAND_F( rd_ss_check, "<check>: run a split-screen check in the current game (client part)", FCVAR_CHEAT )
{
	if ( args.ArgC() < 2 )
	{
		for ( RD_SplitScreenCheck_t *pCheck = RD_SplitScreenCheck_t::s_pFirst; pCheck; pCheck = pCheck->m_pNext )
			Msg( "%s\n", pCheck->m_szName );
		return;
	}

	s_bBlockProgress = true;
	s_Runner.Start( args[1] );
}

CON_COMMAND_F( rd_ss_fake_axes, "<player 1-4> <moveX> <moveY> <lookX> <lookY>: simulate controller sticks (-1 to 1, positive Y is up). Without values, stop simulating.", FCVAR_CHEAT )
{
	int nSlot = V_atoi( args[1] ) - 1;
	if ( args.ArgC() < 2 || nSlot < 0 || nSlot >= MAX_SPLITSCREEN_PLAYERS )
	{
		Msg( "Usage: rd_ss_fake_axes <player 1-4> <moveX> <moveY> <lookX> <lookY>\n" );
		return;
	}

	if ( args.ArgC() < 6 )
		s_bFakeAxes[nSlot] = false;
	else if ( IsValidSplitScreenSlot( nSlot ) )
		RD_SplitScreenTest_SetFakeAxes( nSlot, V_atof( args[2] ), V_atof( args[3] ), V_atof( args[4] ), V_atof( args[5] ) );
}

CON_COMMAND_F( rd_ss_status, "Show the state of each local player", FCVAR_CHEAT )
{
	Msg( "map=%s state=%d paused=%d\n", engine->GetLevelName(), ASWGameRules() ? ASWGameRules()->GetGameState() : -1, engine->IsPaused() ? 1 : 0 );
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
	{
		Msg( "controller %d: connected=%d player=%d\n", i, g_RD_Steam_Input.m_Controllers[i]->m_bConnected ? 1 : 0, g_RD_Steam_Input.m_Controllers[i]->m_SplitScreenPlayerIndex + 1 );
	}

	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
	{
		C_ASW_Player *pPlayer = IsValidSplitScreenSlot( i ) ? C_ASW_Player::GetLocalASWPlayer( i ) : NULL;
		if ( !pPlayer )
			continue;

		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		int x, y, w, h;
		VGui_GetHudBounds( i, x, y, w, h );
		C_ASW_Inhabitable_NPC *pNPC = pPlayer->GetNPC();
		Msg( "player %d: entindex=%d name=\"%s\" saves=%d view=%d,%d %dx%d controllermode=%d fakeaxes=%d npc=%d yaw=%.1f\n", i + 1, pPlayer->entindex(), pPlayer->GetPlayerName(),
			pPlayer->ShouldSaveProgress() ? 1 : 0, x, y, w, h, ASWInput()->ControllerModeActive() ? 1 : 0, s_bFakeAxes[i] ? 1 : 0, pNPC ? pNPC->entindex() : -1, pNPC ? pNPC->EyeAngles().y : 0.0f );
	}
}

#else // CLIENT_DLL

class CRD_SplitScreenServerChecks : public CAutoGameSystemPerFrame
{
public:
	CRD_SplitScreenServerChecks() : CAutoGameSystemPerFrame( "CRD_SplitScreenServerChecks" ) {}

	virtual void FrameUpdatePreEntityThink()
	{
		if ( s_Runner.Think() )
			engine->ServerCommand( "rd_ss_server_done\n" );
	}
};
static CRD_SplitScreenServerChecks s_ServerChecks;

// checks started with +map
static ConVar rd_ss_allow_guests( "rd_ss_allow_guests", "0", FCVAR_CHEAT, "Let split-screen players join games other than local co-op" );

bool RD_SplitScreenTest_AllowsGuests()
{
	return rd_ss_allow_guests.GetBool();
}

CON_COMMAND_F( rd_ss_check_sv, "<check>: run a split-screen check in the current game (server part)", FCVAR_CHEAT )
{
	if ( args.ArgC() >= 2 && !s_Runner.Start( args[1] ) )
		engine->ServerCommand( "rd_ss_server_done\n" );
}

#endif // CLIENT_DLL

//-----------------------------------------------------------------------------
// selftest_pass, selftest_fail: is the test script able to tell the difference?
//-----------------------------------------------------------------------------
static bool SelfTestPass( CFmtStr &strReason )
{
	return true;
}
RD_SPLITSCREEN_CHECK( selftest_pass, ASW_GS_BRIEFING, NULL, 0.5f, &SelfTestPass );

static bool SelfTestFail( CFmtStr &strReason )
{
	strReason.sprintf( "this check always fails" );
	return false;
}
RD_SPLITSCREEN_CHECK( selftest_fail, ASW_GS_BRIEFING, NULL, 0.5f, &SelfTestFail );

//-----------------------------------------------------------------------------
// guestdata: only the first player can write to the Steam account. This only asks for the decision and never writes.
//-----------------------------------------------------------------------------
static bool VerifyGuestData( CFmtStr &strReason )
{
#ifdef CLIENT_DLL
	CASW_Player *pPlayer0 = CASW_Player::GetLocalASWPlayer( 0 );
	CASW_Player *pPlayer1 = CASW_Player::GetLocalASWPlayer( 1 );
#else
	CASW_Player *pPlayer0 = ToASW_Player( UTIL_PlayerByIndex( 1 ) );
	CASW_Player *pPlayer1 = ToASW_Player( UTIL_PlayerByIndex( 2 ) );
#endif
	if ( !pPlayer0 || !pPlayer1 )
	{
		strReason.sprintf( "expected 2 players" );
		return false;
	}

	bool bSave0 = pPlayer0->ShouldSaveProgress();
	bool bSave1 = pPlayer1->ShouldSaveProgress();
	strReason.sprintf( "slot 0 saves=%d (expected 1), slot 1 saves=%d (expected 0)", bSave0 ? 1 : 0, bSave1 ? 1 : 0 );
#ifdef CLIENT_DLL
	// all slots have the same file for the hints that were shown
	const char *szFile = "save/game_instructor_counts.txt", *szMark = "nobody wrote to this file";
	CUtlBuffer before, mark, after;
	bool bHadFile = g_pFullFileSystem->ReadFile( szFile, "MOD", before );
	mark.Put( szMark, V_strlen( szMark ) );
	g_pFullFileSystem->WriteFile( szFile, "MOD", mark );
	bool bWantedToWrite = false;
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
		C_GameInstructor &instructor = GetGameInstructor();
		static const char *const s_szLessons[] = { "Killed By Infestation", "Extinguish", "Friendly Fire" };
		for ( int i = 0; i < NELEMS( s_szLessons ); i++ )
		{
			CBaseLesson *pLesson = const_cast<CBaseLesson *>( instructor.GetLesson( s_szLessons[i] ) );
			if ( !pLesson )
				continue;

			// a hint that was already shown often enough wouldn't cause a write
			int nOldCount = pLesson->GetDisplayCount();
			pLesson->SetDisplayCount( 0 );
			instructor.MarkDisplayed( s_szLessons[i] );
			bWantedToWrite |= pLesson->GetDisplayCount() == 1;
			pLesson->SetDisplayCount( nOldCount );
		}
		instructor.WriteSaveData();
	}
	g_pFullFileSystem->ReadFile( szFile, "MOD", after );
	bool bSame = mark.TellPut() == after.TellPut() && !V_memcmp( mark.Base(), after.Base(), mark.TellPut() );
	if ( bHadFile )
		g_pFullFileSystem->WriteFile( szFile, "MOD", before );
	else
		g_pFullFileSystem->RemoveFile( szFile, "MOD" );
	strReason.AppendFormat( ", player 2 had hints to save=%d (expected 1), changed the saved hints=%d (expected 0)", bWantedToWrite ? 1 : 0, bSame ? 0 : 1 );
	bSave0 &= bWantedToWrite;
	bSave1 |= !bSame;
#endif
	return bSave0 && !bSave1;
}
RD_SPLITSCREEN_CHECK( guestdata, ASW_GS_BRIEFING, NULL, 0.5f, &VerifyGuestData );

#ifdef CLIENT_DLL
//-----------------------------------------------------------------------------
// aim: every player aims in a different direction at the same time. The angles of the player decide where the weapon shoots;
// the marine's own angles sway by up to 30 degrees when the marine stands still.
//-----------------------------------------------------------------------------
static void SetupAim()
{
	RD_SplitScreenTest_SetFakeAxes( 0, 0, 0, 0, 1 );
	RD_SplitScreenTest_SetFakeAxes( 1, 0, 0, 1, 0 );
	RD_SplitScreenTest_SetFakeAxes( 2, 0, 0, 0, -1 );
	RD_SplitScreenTest_SetFakeAxes( 3, 0, 0, -1, 0 );
}

static bool VerifyAim( CFmtStr &strReason )
{
	const float flOffset[4] = { 0.0f, -90.0f, 180.0f, 90.0f };
	float flYaw[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	bool bPass = true;
	for ( int n = 0; n < 4; n++ )
	{
		C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( n );
		C_ASW_Inhabitable_NPC *pNPC = pPlayer ? pPlayer->GetNPC() : NULL;
		if ( !pNPC )
		{
			strReason.sprintf( "player %d has no marine", n + 1 );
			return false;
		}
		flYaw[n] = pPlayer->EyeAngles().y;
		bPass &= fabsf( AngleDiff( flYaw[n], flYaw[0] + flOffset[n] ) ) <= 10.0f;
	}

	strReason.sprintf( "yaw %.1f %.1f %.1f %.1f, expected +0 -90 +180 +90 from the first", flYaw[0], flYaw[1], flYaw[2], flYaw[3] );
	for ( int n = 0; n < 4; n++ )
	{
		const ASWPerUserInput_t &user = ASWInput()->GetASWPerUser( n );
		C_ASW_Inhabitable_NPC *pNPC = C_ASW_Player::GetLocalASWPlayer( n )->GetNPC();
		strReason.AppendFormat( "; player %d: controller=%d stick=%.1f,%.1f wanted=%.1f buttons=%x speed=%.0f", n + 1, user.m_bControllerModeMouse ? 1 : 0, user.m_fJoypadYaw, user.m_fJoypadPitch,
			user.m_fJoypadFacingYaw, C_ASW_Player::GetLocalASWPlayer( n )->m_nButtons, pNPC->GetAbsVelocity().Length() );
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( aim, ASW_GS_INGAME, &SetupAim, 2.0f, &VerifyAim );

//-----------------------------------------------------------------------------
// view: only the second player rotates the camera, every cursor stays in its part of the screen, and the field of view doesn't change
//-----------------------------------------------------------------------------
static void SetupView()
{
	SetupAim();
	engine->ClientCmd_Unrestricted( "cmd2 rotatecameraleft" );
}

static bool VerifyView( CFmtStr &strReason )
{
	extern ConVar fov_desired;

	bool bPass = true;
	float flCameraYaw[4];
	for ( int n = 0; n < 4; n++ )
	{
		if ( !IsValidSplitScreenSlot( n ) )
		{
			strReason.sprintf( "expected 4 players" );
			return false;
		}

		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		int x, y, bx, by, bw, bh;
		VGui_GetHudBounds( n, bx, by, bw, bh );
		ASWInput()->GetSimulatedFullscreenMousePos( &x, &y );
		flCameraYaw[n] = ASWInput()->ASW_GetCameraYaw();
		bPass &= x >= bx && x < bx + bw && y >= by && y < by + bh;
		strReason.AppendFormat( "player %d: camera %.1f, cursor %d,%d in %d,%d %dx%d; ", n + 1, flCameraYaw[n], x, y, bx, by, bw, bh );
	}
	bPass &= fabsf( AngleDiff( flCameraYaw[1], flCameraYaw[0] ) ) == 90.0f;
	bPass &= flCameraYaw[2] == flCameraYaw[0] && flCameraYaw[3] == flCameraYaw[0];

	bPass &= fov_desired.GetInt() == s_nOriginalFov;
	strReason.AppendFormat( "fov_desired %d, before %d", fov_desired.GetInt(), s_nOriginalFov );
	return bPass;
}
RD_SPLITSCREEN_CHECK( view, ASW_GS_INGAME, &SetupView, 2.0f, &VerifyView );

//-----------------------------------------------------------------------------
// mouse, mouse_split: the first player's marine faces the cursor, which is up and to the right of the center of the player's part of the screen
//-----------------------------------------------------------------------------
static int s_nMouseX, s_nMouseY;

static void SetupMouse()
{
	int x, y, w, h;
	VGui_GetHudBounds( 0, x, y, w, h );
	s_nMouseX = x + w / 2 + h / 4;
	s_nMouseY = y + h / 2 - h / 4;

	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	s_bFakeMouse = true;
	ASWInput()->SetControllerModeMouse( false );
	ASWInput()->SetFullscreenMousePos( s_nMouseX, s_nMouseY );
}

static bool VerifyMouse( CFmtStr &strReason )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( 0 );
	C_ASW_Inhabitable_NPC *pNPC = pPlayer ? pPlayer->GetNPC() : NULL;
	if ( !pNPC )
	{
		strReason.sprintf( "no marine" );
		return false;
	}

	int x, y;
	ASWInput()->GetFullscreenMousePos( &x, &y );

	// The camera follows the cursor, so the marine isn't in the center. Compare directions on the screen.
	Vector vecForward, vecMarine, vecAhead;
	AngleVectors( QAngle( 0, pPlayer->EyeAngles().y, 0 ), &vecForward );
	Vector vecGun = pNPC->GetRenderOrigin() + Vector( 0, 0, 45 );
	ASWInput()->WorldToScreen( vecGun, vecMarine );
	ASWInput()->WorldToScreen( vecGun + vecForward * 50.0f, vecAhead );
	float flAngle = RAD2DEG( atan2f( vecMarine.y - vecAhead.y, vecAhead.x - vecMarine.x ) );
	float flExpected = RAD2DEG( atan2f( vecMarine.y - y, x - vecMarine.x ) );
	strReason.sprintf( "angle on the screen %.1f, expected %.1f, marine at %.0f,%.0f, mouse at %d,%d, expected %d,%d, controller mode %d %d, camera fixed %d, focus %d", flAngle, flExpected, vecMarine.x, vecMarine.y, x, y, s_nMouseX, s_nMouseY,
		ASWInput()->GetASWPerUser().m_bControllerModeMouse ? 1 : 0, ASWInput()->GetASWPerUser().m_bControllerModeKeyboard ? 1 : 0, ASWInput()->GetASWPerUser().m_bCameraFixed ? 1 : 0, engine->IsActiveApp() ? 1 : 0 );
	return x == s_nMouseX && y == s_nMouseY && fabsf( AngleDiff( flAngle, flExpected ) ) <= 8.0f;
}
RD_SPLITSCREEN_CHECK( mouse, ASW_GS_INGAME, &SetupMouse, 1.5f, &VerifyMouse );
RD_SPLITSCREEN_CHECK( mouse_split, ASW_GS_INGAME, &SetupMouse, 1.5f, &VerifyMouse );

//-----------------------------------------------------------------------------
// gamepad: the second player's controller doesn't do anything to the first player, who uses the mouse and has controllers disabled
//-----------------------------------------------------------------------------
static const char *const s_szHeldButtons[] = { "+attack", "+attack2", "+secondary", "+alt1", "+grenade1", "+reload", "+jump", "+use", "+walk" };
static float s_flCameraYawBefore[2];
static bool s_bEngineButtonIgnored;

static void SetupGamepad()
{
	SetupMouse();
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
		g_RD_Steam_Input.m_Controllers[i]->m_SplitScreenPlayerIndex = 1;
	AddFakePad( 1 );

	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		ASWInput()->SetControllerModeMouse( false );
		ASWInput()->SetControllerModeKeyboard( false );
		s_flCameraYawBefore[n] = ASWInput()->ASW_GetCameraYaw();
	}

	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
		s_bEngineButtonIgnored = ASWInput()->KeyEvent( 1, KEY_XBUTTON_RTRIGGER, "+attack" ) == 0;
		ASWInput()->KeyEvent( 0, KEY_XBUTTON_B, "+alt1" );
	}

	for ( int i = 0; i < NELEMS( s_szHeldButtons ); i++ )
		RD_SplitScreenTest_PressFakePad( s_szHeldButtons[i], true );
	RD_SplitScreenTest_PressFakePad( "rotatecameraleft", true );
	FindFakePad()->OnAnalogAction( g_RD_Steam_Input.m_AnalogActions.Look, k_EInputSourceMode_JoystickMove, 1.0f, 0.0f );
}

static bool VerifyGamepad( CFmtStr &strReason )
{
	const int nExpectedButtons[2] = { 0, IN_ATTACK | IN_ATTACK2 | IN_ALT1 | IN_GRENADE1 | IN_RELOAD | IN_JUMP | IN_USE | IN_WALK };
	bool bPass = s_bEngineButtonIgnored;
	strReason.sprintf( "engine button %s", s_bEngineButtonIgnored ? "ignored" : "NOT IGNORED" );
	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		const ASWPerUserInput_t &user = ASWInput()->GetASWPerUser( n );
		int nButtons = C_ASW_Player::GetLocalASWPlayer( n )->m_nButtons;
		float flTurned = AngleDiff( ASWInput()->ASW_GetCameraYaw(), s_flCameraYawBefore[n] );
		float flForward, flSide, flPitch, flYaw;
		bool bAbsoluteYaw, bAbsolutePitch;
		ASWInput()->JoyStickSampleAxes( flForward, flSide, flPitch, flYaw, bAbsoluteYaw, bAbsolutePitch );

		bPass &= nButtons == nExpectedButtons[n];
		bPass &= user.m_bControllerModeMouse == ( n == 1 ) && user.m_bControllerModeKeyboard == ( n == 1 );
		bPass &= fabsf( flTurned ) == ( n == 1 ? 90.0f : 0.0f );
		bPass &= flForward == 0.0f && flSide == 0.0f && flPitch == 0.0f && flYaw == 0.0f;
		bPass &= ASWInput()->JoyStickActive() == ( n == 1 );
		strReason.AppendFormat( "; player %d: buttons %x, controller mode %d %d, camera turned %.0f, engine stick %.1f %.1f %.1f %.1f, sticks enabled %d", n + 1, nButtons,
			user.m_bControllerModeMouse ? 1 : 0, user.m_bControllerModeKeyboard ? 1 : 0, flTurned, flSide, flForward, flYaw, flPitch, ASWInput()->JoyStickActive() ? 1 : 0 );
	}

	for ( int i = 0; i < NELEMS( s_szHeldButtons ); i++ )
		RD_SplitScreenTest_PressFakePad( s_szHeldButtons[i], false );
	return bPass;
}
RD_SPLITSCREEN_CHECK( gamepad, ASW_GS_INGAME, &SetupGamepad, 1.0f, &VerifyGamepad );
#endif

//-----------------------------------------------------------------------------
// autoaim: every player's autoaim finds an egg that is a bit to the side of where the stick points
//-----------------------------------------------------------------------------
static const float s_flAutoaimStickYaw[4] = { 90.0f, 0.0f, -90.0f, 180.0f };	// see SetupAim; the camera is at 90
#ifdef CLIENT_DLL
static bool VerifyAutoaim( CFmtStr &strReason )
{
	bool bPass = true;
	for ( int n = 0; n < 4; n++ )
	{
		C_ASW_Player *pPlayer = IsValidSplitScreenSlot( n ) ? C_ASW_Player::GetLocalASWPlayer( n ) : NULL;
		C_ASW_Inhabitable_NPC *pNPC = pPlayer ? pPlayer->GetNPC() : NULL;
		if ( !pNPC )
		{
			strReason.sprintf( "player %d has no marine", n + 1 );
			return false;
		}

		int nEggs = 0;
		float flClosest = 180.0f;
		FOR_EACH_VEC( IASW_Client_Aim_Target::AutoList(), i )
		{
			IASW_Client_Aim_Target *pTarget = static_cast<IASW_Client_Aim_Target *>( IASW_Client_Aim_Target::AutoList()[i] );
			if ( !pTarget->GetEntity() || pTarget->GetEntity()->Classify() != CLASS_ASW_EGG )
				continue;
			nEggs++;
			float flEggYaw = UTIL_VecToYaw( pTarget->GetEntity()->WorldSpaceCenter() - pNPC->GetAbsOrigin() );
			flClosest = MIN( flClosest, fabsf( AngleDiff( pPlayer->EyeAngles().y, flEggYaw ) ) );
		}
		bPass &= nEggs == 4 && flClosest <= 3.0f && fabsf( AngleDiff( pPlayer->EyeAngles().y, s_flAutoaimStickYaw[n] ) ) >= 5.0f;
		strReason.AppendFormat( "player %d: stick %.0f, yaw %.1f, %.1f from the closest of %d eggs; ", n + 1, s_flAutoaimStickYaw[n], pPlayer->EyeAngles().y, flClosest, nEggs );
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( autoaim, ASW_GS_INGAME, &SetupAim, 2.0f, &VerifyAutoaim );
#else
static void SetupAutoaim()
{
	for ( int n = 0; n < 4; n++ )
	{
		CASW_Player *pPlayer = ToASW_Player( UTIL_PlayerByIndex( n + 1 ) );
		CBaseEntity *pNPC = pPlayer ? pPlayer->GetNPC() : NULL;
		CBaseEntity *pEgg = pNPC ? CreateEntityByName( "asw_egg" ) : NULL;
		if ( !pEgg )
			continue;

		Vector vecDirection;
		AngleVectors( QAngle( 0, s_flAutoaimStickYaw[n] + 12.0f, 0 ), &vecDirection );
		pEgg->SetAbsOrigin( pNPC->GetAbsOrigin() + vecDirection * 100.0f + Vector( 0, 0, 10 ) );
		DispatchSpawn( pEgg );
		pEgg->SetMoveType( MOVETYPE_NONE );
	}
}

static bool VerifyAutoaim( CFmtStr &strReason )
{
	return true;	// the client checks the result
}
RD_SPLITSCREEN_CHECK( autoaim, ASW_GS_INGAME, &SetupAutoaim, 0.5f, &VerifyAutoaim );
#endif

#endif // RD_SPLITSCREEN_ENABLED

#if defined( RD_SPLITSCREEN_ENABLED ) && defined( CLIENT_DLL )
//-----------------------------------------------------------------------------
// focus: every player moves their own controller focus, and the guest doesn't move the mouse
//-----------------------------------------------------------------------------
static vgui::DHANDLE<vgui::Button> s_hFocusButton[2][2];

static void SetupFocus()
{
	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD_VGUI( n );
		for ( int i = 0; i < 2; i++ )
		{
			vgui::Button *pButton = new vgui::Button( GetClientMode()->GetViewport(), "FocusCheckButton", "check" );
			pButton->SetBounds( 100, 100 + i * 60, 100, 30 );
			pButton->SetVisible( true );
			GetControllerFocus()->AddToFocusList( pButton );
			s_hFocusButton[n][i] = pButton;
		}
	}

}

static bool VerifyFocus( CFmtStr &strReason )
{
	vgui::Button *pButton[2][2];
	for ( int n = 0; n < 2; n++ )
	{
		for ( int i = 0; i < 2; i++ )
		{
			pButton[n][i] = s_hFocusButton[n][i].Get();
			if ( !pButton[n][i] )
			{
				strReason.sprintf( "the buttons are gone" );
				return false;
			}
		}
	}

	// screen positions of the buttons are only known after they have been drawn once
	int x, y, xAfter, yAfter;
	GetControllerFocus( 0 )->SetFocusPanel( pButton[0][0] );
	vgui::input()->GetCursorPos( x, y );
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
		CControllerFocus *pFocus = GetControllerFocus();
		pFocus->SetControllerMode( true );
		pFocus->SetFocusPanel( pButton[1][0] );
		pFocus->OnControllerButtonPressed( pFocus->m_KeyNum[CControllerFocus::JF_KEY_DOWN] );
		pFocus->OnControllerButtonReleased( pFocus->m_KeyNum[CControllerFocus::JF_KEY_DOWN] );
	}
	vgui::input()->GetCursorPos( xAfter, yAfter );

	bool bFirst = GetControllerFocus( 0 )->GetFocusPanel() == pButton[0][0];
	bool bSecond = GetControllerFocus( 1 )->GetFocusPanel() == pButton[1][1];
	bool bOver = RD_IsCursorOver( pButton[1][1] ) && !RD_IsCursorOver( pButton[1][0] );
	bool bMouse = x == xAfter && y == yAfter;
	strReason.sprintf( "player 1 focus %d, player 2 focus %d, player 2 cursor %d, mouse %d,%d -> %d,%d", bFirst, bSecond, bOver, x, y, xAfter, yAfter );

	for ( int n = 0; n < 2; n++ )
	{
		for ( int i = 0; i < 2; i++ )
		{
			GetControllerFocus()->RemoveFromFocusList( pButton[n][i] );
			pButton[n][i]->MarkForDeletion();
		}
	}
	return bFirst && bSecond && bOver && bMouse;
}
RD_SPLITSCREEN_CHECK( focus, ASW_GS_BRIEFING, &SetupFocus, 0.5f, &VerifyFocus );
#endif

#if defined( RD_SPLITSCREEN_ENABLED ) && defined( CLIENT_DLL )
//-----------------------------------------------------------------------------
// briefing: every player has a briefing window and selects their own marine
//-----------------------------------------------------------------------------
static void SetupBriefing()
{
	for ( int n = 0; n < 4; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		Briefing( n )->SelectMarine( 0, n, -1 );
	}
}

static bool VerifyBriefing( CFmtStr &strReason )
{
	bool bPass = true;
	for ( int n = 0; n < 4; n++ )
	{
		C_ASW_Player *pPlayer = IsValidSplitScreenSlot( n ) ? C_ASW_Player::GetLocalASWPlayer( n ) : NULL;
		if ( !pPlayer )
		{
			strReason.sprintf( "expected 4 players" );
			return false;
		}

		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		vgui::Frame *pFrame = GetClientModeASW()->m_hBriefingFrame.Get();
		int nSlot = pFrame ? RD_GetPanelSplitScreenSlot( pFrame->GetVPanel() ) : -1;
		C_ASW_Marine_Resource *pMR = ASWGameResource()->GetFirstMarineResourceForPlayer( pPlayer );
		int nProfile = pMR ? pMR->GetProfileIndex() : -1;
		int x = -1, y = -1, bx, by, bw, bh;
		VGui_GetHudBounds( n, bx, by, bw, bh );
		if ( pFrame )
			pFrame->GetPos( x, y );
		bPass &= pFrame && pFrame->IsVisible() && nSlot == n && nProfile == n && x == bx && y == by;

		int w = 0, h = 0;
		if ( pFrame )
			pFrame->GetSize( w, h );
		strReason.AppendFormat( "player %d: window of player %d at %d,%d %dx%d, marine %d; ", n + 1, nSlot + 1, x, y, w, h, nProfile );
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( briefing, ASW_GS_BRIEFING, &SetupBriefing, 3.0f, &VerifyBriefing );
#endif

#if defined( RD_SPLITSCREEN_ENABLED ) && defined( CLIENT_DLL )
//-----------------------------------------------------------------------------
// layout, layout_hud: windows and the HUD stay in their player's part of the screen, with smaller fonts
//-----------------------------------------------------------------------------
static void CheckInside( vgui::Panel *pPanel, int bx, int by, int bw, int bh, CUtlString &strOutside, int &nOutside )
{
	for ( int i = 0; i < pPanel->GetChildCount(); i++ )
	{
		vgui::Panel *pChild = pPanel->GetChild( i );
		if ( !pChild->IsVisible() || pChild->GetAlpha() == 0 )
			continue;
		CHudElement *pHudElement = dynamic_cast<CHudElement *>( pChild );
		if ( pHudElement && !pHudElement->ShouldDraw() )
			continue;
		// icons above objects in the world wait in the corner until they are needed
		if ( !V_strcmp( pPanel->GetName(), "LocatorPanel" ) )
			continue;

		int x = 0, y = 0, w, h;
		pChild->LocalToScreen( x, y );
		pChild->GetSize( w, h );
		if ( dynamic_cast<CHudElement *>( pPanel ) )
		{
			// parts of a HUD element are cut off by the element, the same as on a full screen
			int px = 0, py = 0, pw, ph;
			pPanel->LocalToScreen( px, py );
			pPanel->GetSize( pw, ph );
			w = MIN( x + w, px + pw ) - MAX( x, px );
			h = MIN( y + h, py + ph ) - MAX( y, py );
			x = MAX( x, px );
			y = MAX( y, py );
		}
		// Overlays span the whole part and more, by design.
		bool bSpansX = x <= bx && x + w >= bx + bw, bSpansY = y <= by && y + h >= by + bh;
		// labels are often much bigger than their text
		bool bLabel = dynamic_cast<vgui::Label *>( pChild ) != NULL;
		bool bOutX = !bSpansX && ( x < bx - 2 || ( bLabel ? x > bx + bw : x + w > bx + bw + 4 ) );
		bool bOutY = !bSpansY && ( y < by - 2 || ( bLabel ? y > by + bh : y + h > by + bh + 4 ) );
		if ( w > 0 && h > 0 && ( bOutX || bOutY ) )
		{
			if ( ++nOutside <= 8 )
				strOutside += CFmtStr( " %s/%s(%d,%d %dx%d)", pPanel->GetName(), pChild->GetName(), x - bx, y - by, w, h ).Access();
			continue;	// children of a panel that is outside would only repeat the same problem
		}
		CheckInside( pChild, bx, by, bw, bh, strOutside, nOutside );
	}
}

static int GetFontTall( vgui::HScheme hScheme )
{
	return vgui::surface()->GetFontTall( vgui::scheme()->GetIScheme( hScheme )->GetFont( "DefaultMedium", true ) );
}

static bool VerifyLayoutOfPlayers( CFmtStr &strReason, int nPlayers, bool bBriefing )
{
	bool bPass = true;
	int nFullTall = GetFontTall( vgui::scheme()->LoadSchemeFromFile( "resource/SwarmSchemeNew.res", "SwarmSchemeNew" ) );
	for ( int n = 0; n < nPlayers; n++ )
	{
		if ( !IsValidSplitScreenSlot( n ) )
		{
			strReason.sprintf( "expected %d players", nPlayers );
			return false;
		}

		int bx, by, bw, bh;
		VGui_GetHudBounds( n, bx, by, bw, bh );

		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		vgui::Panel *pRoot = bBriefing ? static_cast<vgui::Panel *>( GetClientModeASW()->m_hBriefingFrame.Get() ) : GetClientMode()->GetViewport();
		if ( !pRoot )
		{
			strReason.sprintf( "player %d has no window", n + 1 );
			return false;
		}

		CUtlString strOutside;
		int nOutside = 0;
		CheckInside( pRoot, bx, by, bw, bh, strOutside, nOutside );
		vgui::Panel *pHud = bBriefing ? pRoot : GetClientMode()->GetViewport()->FindChildByName( "ASW_Hud_Master" );
		int nTall = pHud ? GetFontTall( pHud->GetScheme() ) : 0;
		bPass &= nOutside == 0 && nTall <= 0.6f * nFullTall && nTall >= 8;
		strReason.AppendFormat( "player %d: font %d of %d, %d outside:%s; ", n + 1, nTall, nFullTall, nOutside, strOutside.Get() );
	}
	return bPass;
}

static bool VerifyLayout( CFmtStr &strReason )
{
	return VerifyLayoutOfPlayers( strReason, 2, true );
}
RD_SPLITSCREEN_CHECK( layout, ASW_GS_BRIEFING, NULL, 3.0f, &VerifyLayout );

static bool VerifyLayoutHud( CFmtStr &strReason )
{
	return VerifyLayoutOfPlayers( strReason, 4, false );
}
RD_SPLITSCREEN_CHECK( layout_hud, ASW_GS_INGAME, NULL, 3.0f, &VerifyLayoutHud );
//-----------------------------------------------------------------------------
// windows: a window only stops the player who has it open
//-----------------------------------------------------------------------------
static Vector s_vecWindowsBefore;

static void SetupWindows()
{
	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD_VGUI( n );
		CASW_VGUI_Info_Message *pWindow = new CASW_VGUI_Info_Message( GetClientMode()->GetViewport(), "InfoMessageWindow", NULL );
		pWindow->SetScheme( RD_LoadSwarmScheme() );
		pWindow->InvalidateLayout( true );
	}

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( 2 );
	if ( pPlayer && pPlayer->GetNPC() )
		s_vecWindowsBefore = pPlayer->GetNPC()->GetAbsOrigin();
	RD_SplitScreenTest_SetFakeAxes( 2, -1, 0, 0, 0 );
}

static bool VerifyWindows( CFmtStr &strReason )
{
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( 2 );
	if ( !pPlayer || !pPlayer->GetNPC() )
	{
		strReason.sprintf( "player 3 has no marine" );
		return false;
	}

	bool bOpen[3];
	for ( int n = 0; n < 3; n++ )
		bOpen[n] = CASW_VGUI_Info_Message::HasInfoMessageOpen( n );
	float flMoved = pPlayer->GetNPC()->GetAbsOrigin().DistTo( s_vecWindowsBefore );
	strReason.sprintf( "open %d %d %d, player 3 moved %.0f", bOpen[0], bOpen[1], bOpen[2], flMoved );
	return bOpen[0] && bOpen[1] && !bOpen[2] && flMoved > 50.0f;
}
RD_SPLITSCREEN_CHECK( windows, ASW_GS_INGAME, &SetupWindows, 2.0f, &VerifyWindows );

//-----------------------------------------------------------------------------
// sticks: when the layout of a controller has no button for it, pressing the sticks crouches, stands up again, and turns the camera
//-----------------------------------------------------------------------------
static bool s_bCrouchedAfterPress[2];

static void ClickFakePad( const char *szBind )
{
	RD_SplitScreenTest_PressFakePad( szBind, true );
	RD_SplitScreenTest_PressFakePad( szBind, false );
}

CON_COMMAND_F( rd_ss_test_stand_up, "press the left stick of the second player's simulated controller again", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	for ( int n = 0; n < 2; n++ )
		s_bCrouchedAfterPress[n] = ( C_ASW_Player::GetLocalASWPlayer( n )->m_nButtons & IN_WALK ) != 0;
	ClickFakePad( "asw_OrderMarinesHold" );
}

static void SetupSticks()
{
	if ( !FindFakePad() )
		AddFakePad( 1 );

	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		s_flCameraYawBefore[n] = ASWInput()->ASW_GetCameraYaw();
	}

	// what the official layout has on the sticks
	ClickFakePad( "asw_OrderMarinesHold" );
	ClickFakePad( "asw_OrderMarinesFollow" );
	RD_SplitScreenTest_QueueCommand( 0.7f, "rd_ss_test_stand_up" );
}

static bool VerifySticks( CFmtStr &strReason )
{
	bool bPass = true;
	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		bool bCrouched = ( C_ASW_Player::GetLocalASWPlayer( n )->m_nButtons & IN_WALK ) != 0;
		float flTurned = AngleDiff( ASWInput()->ASW_GetCameraYaw(), s_flCameraYawBefore[n] );
		bPass &= s_bCrouchedAfterPress[n] == ( n == 1 ) && !bCrouched && fabsf( flTurned ) == ( n == 1 ? 90.0f : 0.0f );
		strReason.AppendFormat( "player %d: crouched %d, then %d, camera turned %.0f; ", n + 1, s_bCrouchedAfterPress[n] ? 1 : 0, bCrouched ? 1 : 0, flTurned );
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( sticks, ASW_GS_INGAME, &SetupSticks, 1.5f, &VerifySticks );

//-----------------------------------------------------------------------------
// hints: things to use and tips name a key to the first player and a button to the second one, who has a controller
//-----------------------------------------------------------------------------
static CBindPanel *GetUseHint( int nSlot )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( nSlot );
	CASWHudUseArea *pUseArea = GET_HUDELEMENT( CASWHudUseArea );
	return pUseArea ? pUseArea->m_pUseIcon->m_pBindPanel : NULL;
}

#define SS_NO_LAYOUT "SKIPPED, no controller is connected, or the game is not in front: Steam gives the layout only to the window in front"

static void SetupHints()
{
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
		g_RD_Steam_Input.m_Controllers[i]->m_SplitScreenPlayerIndex = 1;

	const char *pszTipButton = g_RD_Steam_Input.Key_LookupBindingEx( "rotatecameraright", 1, 0, 1 );
	s_strTipButton = pszTipButton ? pszTipButton : "";
	s_nTipButtonTall = 0;

	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		ASWInput()->SetControllerModeMouse( n == 1 );
		ASWInput()->SetControllerModeKeyboard( n == 1 );
		if ( CBindPanel *pHint = GetUseHint( n ) )
			pHint->SetBind( "+use" );

		s_hTips[n] = Locator_AddTarget();
		if ( CLocatorTarget *pTip = Locator_GetTargetFromHandle( s_hTips[n] ) )
		{
			pTip->SetCaptionText( "#asw_instructor_rotate_camera", "" );
			pTip->SetBinding( "rotatecameraright" );
			pTip->SetOnscreenIconTextureName( "use_binding" );
			pTip->SetOffscreenIconTextureName( "use_binding" );
			pTip->SetVisible( true );
		}
	}
	s_flTipsEnd = Plat_FloatTime() + 4.0;
}

static bool VerifyHints( CFmtStr &strReason )
{
	bool bPass = true;
	if ( !s_strTipButton.IsEmpty() )
	{
		bPass = s_nTipButtonTall > 0;
		strReason.AppendFormat( "picture in the tip: %d px; ", s_nTipButtonTall );
	}

	for ( int n = 0; n < 2; n++ )
	{
		CBindPanel *pHint = GetUseHint( n );
		if ( !pHint )
		{
			strReason.sprintf( "player %d has no hint", n + 1 );
			return false;
		}

		{
			// that's how VGUI calls it
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
			pHint->OnThink();
		}

		const char *pszKey = g_RD_Steam_Input.Key_LookupBindingEx( "use", n, 0, n == 1 );
		CUtlString strExpected = pszKey ? pszKey : "?";
		bPass &= !V_strcmp( pHint->GetKey(), strExpected ) && pHint->IsControllerButton() == g_RD_Steam_Input.IsOriginPlaceholderString( strExpected );
		strReason.AppendFormat( "player %d: shows \"%s\" as a %s, expected \"%s\"; ", n + 1, pHint->GetKey(), pHint->IsControllerButton() ? "button" : "key", strExpected.Get() );

		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		char szTexture[64];
		CLocatorTarget *pTip = Locator_GetTargetFromHandle( s_hTips[n] );
		CUtlString strTip = pTip ? pTip->UseBindingImage( szTexture, sizeof( szTexture ) ) : "no tip";
		pszKey = g_RD_Steam_Input.Key_LookupBindingEx( "rotatecameraright", n, 0, n == 1 );
		strExpected = pszKey ? pszKey : "#GameUI_Icons_NONE";
		bPass &= strTip == strExpected;
		strReason.AppendFormat( "tip \"%s\", expected \"%s\"; ", strTip.Get(), strExpected.Get() );
	}

	if ( bPass && s_strTipButton.IsEmpty() )
		strReason.sprintf( SS_NO_LAYOUT );
	return bPass;
}
RD_SPLITSCREEN_CHECK( hints, ASW_GS_INGAME, &SetupHints, 2.5f, &VerifyHints );

//-----------------------------------------------------------------------------
// pad_layout: the connected controller has a button for everything a player needs. Skipped when there is none.
//-----------------------------------------------------------------------------
static bool VerifyPadLayout( CFmtStr &strReason )
{
	static const char *const s_szActions[] = { "+attack", "+attack2", "+alt1", "+grenade1", "+reload", "+jump", "+use", "+walk", "ASW_InvLast", "rotatecameraright",
		"+mouse_menu", "+mouse_menu ASW_SelectMarine", "+mouse_menu ASW_UseExtra1", "+mouse_menu ASW_UseExtra2", "ingamebriefing", "gameui_activate" };

	bool bConnected = false;
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
		bConnected |= g_RD_Steam_Input.m_Controllers[i]->m_bConnected && g_RD_Steam_Input.m_Controllers[i]->m_hController != s_hFakePad;
	if ( !bConnected )
	{
		strReason.sprintf( "SKIPPED, no controller is connected" );
		return true;
	}

	int nButtons = 0;
	strReason.sprintf( "no button for" );
	for ( int i = 0; i < NELEMS( s_szActions ); i++ )
	{
		const char *pszKey = g_RD_Steam_Input.Key_LookupBindingEx( s_szActions[i], 1, 0, 1 );
		const char *pszName = pszKey ? g_RD_Steam_Input.NameForOrigin( pszKey ) : NULL;
		Msg( "  %s: %s\n", s_szActions[i], pszName ? pszName : "-" );
		if ( pszName )
			nButtons++;
		else
			strReason.AppendFormat( " %s", s_szActions[i] );
	}

	if ( !nButtons )
		strReason.sprintf( SS_NO_LAYOUT );
	return !nButtons || nButtons == NELEMS( s_szActions );
}
RD_SPLITSCREEN_CHECK( pad_layout, ASW_GS_INGAME, &SetupHints, 1.0f, &VerifyPadLayout );

//-----------------------------------------------------------------------------
// hacking: the second player hacks in their own part of the screen and their controller turns the tiles
//-----------------------------------------------------------------------------
static int s_nTileRotations = -1;

static CASW_VGUI_Hack_Wire_Tile *GetHackWindow( int nSlot )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( nSlot );
	return dynamic_cast<CASW_VGUI_Hack_Wire_Tile *>( GetClientMode()->GetPanelFromViewport( "WireTileContainer/HackWireTile" ) );
}

static int GetTileRotations( C_ASW_Hack_Wire_Tile *pHack )
{
	int nRotations = 0;
	for ( int x = 0; pHack && x < pHack->m_iNumColumns; x++ )
		nRotations = nRotations * 4 + pHack->GetTileRotation( 1, x );
	return nRotations;
}

CON_COMMAND_F( rd_ss_test_turn_tiles, "turn the first row of tiles in the hacking window of the second player", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	CASW_VGUI_Hack_Wire_Tile *pWindow = GetHackWindow( 1 );
	if ( !pWindow || !pWindow->m_hHack )
		return;

	s_nTileRotations = GetTileRotations( pWindow->m_hHack );
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
	CControllerFocus *pFocus = GetControllerFocus();
	pFocus->SetControllerMode( true );
	// some of the tiles are locked
	for ( int x = 0; x < pWindow->m_hHack->m_iNumColumns; x++ )
	{
		pFocus->SetFocusPanel( pWindow->m_pTile[0][x][0], false );
		pFocus->OnControllerButtonPressed( pFocus->m_KeyNum[CControllerFocus::JF_KEY_CONFIRM] );
		pFocus->OnControllerButtonReleased( pFocus->m_KeyNum[CControllerFocus::JF_KEY_CONFIRM] );
	}
}

static void SetupHacking()
{
	s_nTileRotations = -1;
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_turn_tiles" );
}

static bool VerifyHacking( CFmtStr &strReason )
{
	bool bFixed[2];
	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		bFixed[n] = ASWInput()->GetASWPerUser().m_bCameraFixed;
	}

	CASW_VGUI_Hack_Wire_Tile *pWindow = GetHackWindow( 1 );
	int nAfter = pWindow ? GetTileRotations( pWindow->m_hHack ) : -1;
	strReason.sprintf( "windows %d %d, fixed cameras %d %d, tiles %d -> %d", GetHackWindow( 0 ) != NULL, pWindow != NULL, bFixed[0], bFixed[1], s_nTileRotations, nAfter );
	return !GetHackWindow( 0 ) && pWindow && !bFixed[0] && bFixed[1] && s_nTileRotations != -1 && s_nTileRotations != nAfter;
}
RD_SPLITSCREEN_CHECK( hacking, ASW_GS_INGAME, &SetupHacking, 2.5f, &VerifyHacking );

//-----------------------------------------------------------------------------
// hackboth: two players hack at the same time, and the first one goes on when the guest stops
//-----------------------------------------------------------------------------
static CUtlString s_strHackBoth;
static bool s_bHackBoth;
static int s_nFirstRotations;

CON_COMMAND_F( rd_ss_test_hackboth, "<before or after>: remember the hacking windows of the first two players", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	CASW_VGUI_Hack_Wire_Tile *pWindows[2] = { GetHackWindow( 0 ), GetHackWindow( 1 ) };
	bool bBoth = pWindows[0] && pWindows[1] && pWindows[0]->m_hHack && pWindows[1]->m_hHack;
	if ( !V_strcmp( args[1], "before" ) )
	{
		s_nFirstRotations = bBoth ? GetTileRotations( pWindows[0]->m_hHack ) : -1;
		return;
	}

	int nFirst = bBoth ? GetTileRotations( pWindows[0]->m_hHack ) : -1;
	int nGuest = bBoth ? GetTileRotations( pWindows[1]->m_hHack ) : -1;
	bool bOwn = bBoth && pWindows[0]->m_hHack != pWindows[1]->m_hHack;
	s_bHackBoth = bOwn && nFirst == s_nFirstRotations && s_nTileRotations != -1 && nGuest != s_nTileRotations;
	s_strHackBoth = CFmtStr( "windows %d %d, own hacks %d, tiles of player 1 %d -> %d, player 2 %d -> %d", pWindows[0] != NULL, pWindows[1] != NULL, bOwn ? 1 : 0, s_nFirstRotations, nFirst, s_nTileRotations, nGuest );
}

static void SetupHackBoth()
{
	s_nTileRotations = -1;
	s_bHackBoth = false;
	s_strHackBoth = "";
	RD_SplitScreenTest_QueueCommand( 1.4f, "rd_ss_test_hackboth before" );
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_turn_tiles" );
	RD_SplitScreenTest_QueueCommand( 2.3f, "rd_ss_test_hackboth after" );
	RD_SplitScreenTest_QueueCommand( 2.4f, "jpeg ss_hackboth_windows" );
}

static bool VerifyHackBoth( CFmtStr &strReason )
{
	bool bFixed[2];
	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		bFixed[n] = ASWInput()->GetASWPerUser().m_bCameraFixed;
	}
	strReason.sprintf( "%s; after the guest stopped: windows %d %d, fixed cameras %d %d", s_strHackBoth.Get(), GetHackWindow( 0 ) != NULL, GetHackWindow( 1 ) != NULL, bFixed[0], bFixed[1] );
	return s_bHackBoth && GetHackWindow( 0 ) && !GetHackWindow( 1 ) && bFixed[0] && !bFixed[1];
}
RD_SPLITSCREEN_CHECK( hackboth, ASW_GS_INGAME, &SetupHackBoth, 4.5f, &VerifyHackBoth );

//-----------------------------------------------------------------------------
// sounds: what everybody hears is played once for the whole computer
//-----------------------------------------------------------------------------
static void SetupSounds()
{
	// a sound that every player's copy of a window plays
	for ( int n = 0; n < MAX_SPLITSCREEN_PLAYERS; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		CLocalPlayerFilter filter;
		EmitSound_t ep;
		ep.m_nChannel = CHAN_STATIC;	// sounds in the other channels replace each other
		ep.m_pSoundName = "weapons/3d/flare/loop.wav";
		C_BaseEntity::EmitSound( filter, SOUND_FROM_WORLD, ep );
	}
}

static bool VerifySounds( CFmtStr &strReason )
{
	CUtlVector<SndInfo_t> sounds;
	enginesound->GetActiveSounds( sounds );

	int nCommander = 0, nObjective = 0, nHorde = 0, nWindow = 0, nRepeated = 0;
	int nGuest[MAX_SPLITSCREEN_PLAYERS] = {};
	bool bAudible = true;
	CUtlVector<CUtlString> names;
	FOR_EACH_VEC( sounds, i )
	{
		char szName[MAX_PATH] = "";
		g_pFullFileSystem->String( sounds[i].m_filenameHandle, szName, sizeof( szName ) );
		V_strlower( szName );
		V_FixSlashes( szName, '/' );
		names.AddToTail( szName );

		nCommander += V_strstr( szName, "vo/command/" ) != NULL;
		nObjective += V_strstr( szName, "objectivecomplete" ) != NULL;
		nHorde += V_strstr( szName, "shockstinger" ) != NULL;
		if ( V_strstr( szName, "flare/loop" ) )
		{
			nWindow += sounds[i].m_nSoundSource == SOUND_FROM_WORLD;
			for ( int n = 2; n < MAX_SPLITSCREEN_PLAYERS; n++ )
			{
				C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( n );
				if ( pPlayer && pPlayer->GetNPC() && pPlayer->GetNPC()->entindex() == sounds[i].m_nSoundSource )
				{
					nGuest[n]++;
					bAudible = bAudible && sounds[i].m_flLastSpatializedVolume > 0;
				}
			}
		}

		// this map starts the engine of its ship twice, even for one player
		int nCopies = V_strstr( szName, "ambient/vehicle/bloodhound" ) ? -1 : 0;
		for ( int j = 0; j < i; j++ )
			nCopies += names[j] == names[i] && sounds[j].m_nSoundSource == sounds[i].m_nSoundSource && sounds[j].m_nChannel == sounds[i].m_nChannel;
		if ( nCopies > 0 )
		{
			Msg( "[SS] repeated sound %s from %d\n", szName, sounds[i].m_nSoundSource );
			nRepeated++;
		}
	}

	int nPortraits = 0;
	for ( int n = 0; n < MAX_SPLITSCREEN_PLAYERS; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		CASW_VGUI_Stylin_Cam *pCam = GET_HUDELEMENT( CASW_VGUI_Stylin_Cam );
		nPortraits += pCam && pCam->IsVisible() && pCam->m_pCommanderImage->GetAlpha() > 0;
	}

	strReason.sprintf( "commander %d, objective %d, horde %d, window %d, near player 3 %d, near player 4 %d, audible %d, other repeated %d, portraits %d",
		nCommander, nObjective, nHorde, nWindow, nGuest[2], nGuest[3], bAudible, nRepeated, nPortraits );
	// the commander may be saying the first line of the mission at the same time; the same line twice counts as repeated
	return nCommander >= 1 && nObjective == 1 && nHorde == 1 && nWindow == 1 && nGuest[2] == 1 && nGuest[3] == 1 && bAudible && !nRepeated && nPortraits == 1;
}
RD_SPLITSCREEN_CHECK( sounds, ASW_GS_INGAME, &SetupSounds, 1.5f, &VerifySounds );

//-----------------------------------------------------------------------------
// results: every player has their own results. The server part ends the mission, so this has to be the last check.
//-----------------------------------------------------------------------------
static bool VerifyResults( CFmtStr &strReason )
{
	bool bPass = true;
	for ( int n = 0; n < 2; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		vgui::Frame *pFrame = GetClientModeASW()->m_hMissionCompleteFrame.Get();
		int nSlot = pFrame ? RD_GetPanelSplitScreenSlot( pFrame->GetVPanel() ) : -1;
		int x = 0, y = 0, bx, by, bw, bh;
		if ( pFrame )
			pFrame->LocalToScreen( x, y );
		VGui_GetHudBounds( n, bx, by, bw, bh );
		bPass &= pFrame && nSlot == n && x == bx && y == by;
		strReason.AppendFormat( "player %d: window of player %d at %d,%d; ", n + 1, nSlot + 1, x, y );

		// each player gets their experience once, so nobody else's window may have given it to them again
		for ( int i = 0; i < 2; i++ )
		{
			bool bAwarded = GetClientModeASW()->HasAwardedExperience( C_ASW_Player::GetLocalASWPlayer( i ) );
			bPass &= bAwarded == ( i == n );
			if ( bAwarded != ( i == n ) )
				strReason.AppendFormat( "experience of player %d %s by the window of player %d; ", i + 1, bAwarded ? "added" : "not added", n + 1 );
		}
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( results, ASW_GS_INGAME, NULL, 10.0f, &VerifyResults );

//-----------------------------------------------------------------------------
// guestpda: messages that a guest finds don't belong to the first player
//-----------------------------------------------------------------------------
static const char *const s_szFoundContent = "cfg/swarmopedia_found.txt";
static CUtlBuffer s_FoundBefore;
static bool s_bHadFoundContent;

static void SetupGuestPDA()
{
	s_FoundBefore.Purge();
	s_bHadFoundContent = g_pFullFileSystem->ReadFile( s_szFoundContent, "MOD", s_FoundBefore );
}

static bool VerifyGuestPDA( CFmtStr &strReason )
{
	CUtlBuffer after;
	bool bHasFile = g_pFullFileSystem->ReadFile( s_szFoundContent, "MOD", after );
	bool bSame = bHasFile == s_bHadFoundContent && after.TellPut() == s_FoundBefore.TellPut() && !V_memcmp( after.Base(), s_FoundBefore.Base(), after.TellPut() );
	strReason.sprintf( "the list of found messages changed" );
	if ( !bSame && s_bHadFoundContent )
		g_pFullFileSystem->WriteFile( s_szFoundContent, "MOD", s_FoundBefore );
	else if ( !bSame )
		g_pFullFileSystem->RemoveFile( s_szFoundContent, "MOD" );
	return bSame;
}
RD_SPLITSCREEN_CHECK( guestpda, ASW_GS_INGAME, &SetupGuestPDA, 5.0f, &VerifyGuestPDA );
#endif

#if defined( RD_SPLITSCREEN_ENABLED ) && defined( GAME_DLL )
static CASW_Marine *GetTestMarine( int nSlot )
{
	CASW_Player *pPlayer = ToASW_Player( UTIL_PlayerByIndex( nSlot + 1 ) );
	return pPlayer ? CASW_Marine::AsMarine( pPlayer->GetNPC() ) : NULL;
}

//-----------------------------------------------------------------------------
// nocommander: a marine whose player left the game can die. The marine isn't in the roster, like the ones that maps place.
//-----------------------------------------------------------------------------
static bool VerifyNoCommander( CFmtStr &strReason )
{
	CASW_Marine *pTestMarine = GetTestMarine( 0 );
	CASW_Marine *pMarine = dynamic_cast<CASW_Marine *>( CreateEntityByName( "asw_marine" ) );
	if ( !pTestMarine || !pMarine )
	{
		strReason = "no marine";
		return false;
	}

	pMarine->SetAbsOrigin( pTestMarine->GetAbsOrigin() + Vector( 0, 0, 100 ) );
	DispatchSpawn( pMarine );
	pMarine->SetInhabited( true );
	bool bInhabited = pMarine->IsInhabited() && !pMarine->GetCommander();
	EHANDLE hMarine = pMarine;
	CTakeDamageInfo info( GetContainingEntity( INDEXENT( 0 ) ), GetContainingEntity( INDEXENT( 0 ) ), 10000.0f, DMG_GENERIC );
	pMarine->Event_Killed( info );
	bool bDead = !hMarine.Get() || !hMarine->IsAlive();
	strReason.sprintf( "inhabited without a player %d, dead %d", bInhabited ? 1 : 0, bDead ? 1 : 0 );
	return bInhabited && bDead;
}
RD_SPLITSCREEN_CHECK( nocommander, ASW_GS_INGAME, NULL, 0.5f, &VerifyNoCommander );

//-----------------------------------------------------------------------------
// farenemies: the client gets the enemies near every local player, also when the players are in different parts of the map
//-----------------------------------------------------------------------------
static EHANDLE s_hFarDrones[MAX_SPLITSCREEN_PLAYERS];

static bool IsInPVSOf( const Vector &vecFrom, const Vector &vecPosition )
{
	byte pvs[MAX_MAP_CLUSTERS / 8];
	engine->GetPVSForCluster( engine->GetClusterForOrigin( vecFrom ), sizeof( pvs ), pvs );
	return engine->CheckOriginInPVS( vecPosition, pvs, sizeof( pvs ) );
}

static void SetupFarEnemies()
{
	CASW_Marine *pFirst = GetTestMarine( 0 );
	for ( int n = 1; n < MAX_SPLITSCREEN_PLAYERS; n++ )
	{
		s_hFarDrones[n] = NULL;
		CASW_Marine *pMarine = GetTestMarine( n );
		if ( !pFirst || !pMarine )
			continue;

		// each guest goes to a place that the first player can't see, away from the other guests
		CBaseEntity *pSpot = NULL;
		while ( ( pSpot = gEntList.FindEntityByClassname( pSpot, "asw_spawner" ) ) != NULL )
		{
			bool bUsable = !IsInPVSOf( pFirst->WorldSpaceCenter(), pSpot->GetAbsOrigin() + Vector( 0, 0, 40 ) );
			for ( int i = 1; i < n && bUsable; i++ )
				bUsable = !GetTestMarine( i ) || GetTestMarine( i )->GetAbsOrigin().DistTo( pSpot->GetAbsOrigin() ) > 600.0f;
			if ( !bUsable )
				continue;

			// there has to be room for both of them
			trace_t tr;
			Vector vecStart = pSpot->GetAbsOrigin() + Vector( 0, 0, 10 );
			UTIL_TraceHull( vecStart, vecStart + Vector( 70, 0, 0 ), Vector( -35, -35, 0 ), Vector( 35, 35, 75 ), MASK_NPCSOLID, NULL, COLLISION_GROUP_NONE, &tr );
			if ( !tr.startsolid && tr.fraction == 1.0f )
				break;
		}
		if ( !pSpot )
			break;

		Vector vecPosition = pSpot->GetAbsOrigin() + Vector( 0, 0, 10 );
		pMarine->Teleport( &vecPosition, NULL, &vec3_origin );
		CBaseEntity *pDrone = CreateEntityByName( "asw_drone" );
		if ( !pDrone )
			continue;
		pDrone->SetAbsOrigin( vecPosition + Vector( 70, 0, 0 ) );
		DispatchSpawn( pDrone );
		pDrone->SetMoveType( MOVETYPE_NONE );
		s_hFarDrones[n] = pDrone;
	}
}

static bool VerifyFarEnemies( CFmtStr &strReason )
{
	int nReady = 0;
	for ( int n = 1; n < MAX_SPLITSCREEN_PLAYERS; n++ )
	{
		CASW_Marine *pMarine = GetTestMarine( n );
		if ( s_hFarDrones[n].Get() && s_hFarDrones[n]->IsAlive() && pMarine )
		{
			nReady++;
			strReason.AppendFormat( "drone %d at %.0f units from player %d, ", s_hFarDrones[n]->entindex(), s_hFarDrones[n]->GetAbsOrigin().DistTo( pMarine->GetAbsOrigin() ), n + 1 );
		}
	}
	strReason.AppendFormat( "%d of 3 drones", nReady );
	Msg( "[SS] farenemies server: %s\n", strReason.Access() );
	return nReady == 3;
}
RD_SPLITSCREEN_CHECK( farenemies, ASW_GS_INGAME, &SetupFarEnemies, 2.5f, &VerifyFarEnemies );

static CASW_Button_Area *s_pHackedButton = NULL;

static CASW_Button_Area *TeleportToButton( CASW_Marine *pMarine, CASW_Button_Area *pExcept = NULL )
{
	CBaseEntity *pEnt = NULL;
	while ( pMarine && ( pEnt = gEntList.FindEntityByClassname( pEnt, "trigger_asw_button_area" ) ) != NULL )
	{
		CASW_Button_Area *pButton = assert_cast<CASW_Button_Area *>( pEnt );
		if ( !pButton->m_bIsLocked || pButton == pExcept )
			continue;

		pButton->m_bNoPower = false;
		pButton->m_bNeedsTech = false;
		Vector vecPosition = pButton->WorldSpaceCenter();
		trace_t tr;
		UTIL_TraceLine( vecPosition, vecPosition - Vector( 0, 0, 200 ), MASK_PLAYERSOLID, pMarine, COLLISION_GROUP_NONE, &tr );
		vecPosition = tr.endpos + Vector( 0, 0, 2 );
		pMarine->Teleport( &vecPosition, NULL, NULL );
		return pButton;
	}
	return NULL;
}

static CHandle<CASW_Computer_Area> s_hUsedComputer;

static void SetupGuestPDA()
{
	CASW_Marine *pMarine = GetTestMarine( 1 );
	CBaseEntity *pEnt = NULL;
	while ( pMarine && ( pEnt = gEntList.FindEntityByClassname( pEnt, "trigger_asw_computer_area" ) ) != NULL )
	{
		CASW_Computer_Area *pComputer = assert_cast<CASW_Computer_Area *>( pEnt );
		if ( pComputer->m_bIsLocked || !pComputer->m_MailFile.Get()[0] )
			continue;

		Vector vecPosition = pComputer->WorldSpaceCenter();
		pMarine->Teleport( &vecPosition, NULL, NULL );
		pComputer->ActivateUseIcon( pMarine, ASW_USE_RELEASE_QUICK );
		s_hUsedComputer = pComputer;
		return;
	}
}

static bool VerifyGuestPDA( CFmtStr &strReason )
{
	CASW_Marine *pMarine = GetTestMarine( 1 );
	bool bUsed = s_hUsedComputer && pMarine && pMarine->m_hUsingEntity.Get() == s_hUsedComputer.Get();
	strReason.sprintf( "computer %d, player 2 doesn't use it", s_hUsedComputer ? 1 : 0 );
	if ( bUsed )
		pMarine->StopUsing();
	return bUsed;
}
RD_SPLITSCREEN_CHECK( guestpda, ASW_GS_INGAME, &SetupGuestPDA, 5.0f, &VerifyGuestPDA );

static void SetupHints()
{
	s_pHackedButton = TeleportToButton( GetTestMarine( 1 ) );
}

static bool VerifyHints( CFmtStr &strReason )
{
	strReason.sprintf( "the second player has nothing to use" );
	return s_pHackedButton != NULL;
}
RD_SPLITSCREEN_CHECK( hints, ASW_GS_INGAME, &SetupHints, 2.5f, &VerifyHints );

static void SetupHacking()
{
	s_pHackedButton = TeleportToButton( GetTestMarine( 1 ) );
	if ( s_pHackedButton )
		s_pHackedButton->ActivateUseIcon( GetTestMarine( 1 ), ASW_USE_RELEASE_QUICK );
}

static bool VerifyHacking( CFmtStr &strReason )
{
	CASW_Marine *pMarine = GetTestMarine( 1 );
	strReason.sprintf( "button %d, player 2 uses %s", s_pHackedButton != NULL, pMarine && pMarine->m_hUsingEntity ? pMarine->m_hUsingEntity->GetClassname() : "nothing" );
	return s_pHackedButton && pMarine && pMarine->m_hUsingEntity.Get() == s_pHackedButton;
}
RD_SPLITSCREEN_CHECK( hacking, ASW_GS_INGAME, &SetupHacking, 2.5f, &VerifyHacking );

static CASW_Button_Area *s_pButtonOfFirst = NULL;

static void SetupHackBoth()
{
	s_pButtonOfFirst = TeleportToButton( GetTestMarine( 0 ) );
	s_pHackedButton = TeleportToButton( GetTestMarine( 1 ), s_pButtonOfFirst );
	if ( !s_pButtonOfFirst || !s_pHackedButton )
		return;
	s_pButtonOfFirst->ActivateUseIcon( GetTestMarine( 0 ), ASW_USE_RELEASE_QUICK );
	s_pHackedButton->ActivateUseIcon( GetTestMarine( 1 ), ASW_USE_RELEASE_QUICK );
}

static bool VerifyHackBoth( CFmtStr &strReason )
{
	CASW_Marine *pMarines[2] = { GetTestMarine( 0 ), GetTestMarine( 1 ) };
	bool bFirst = s_pButtonOfFirst && pMarines[0] && pMarines[0]->m_hUsingEntity.Get() == s_pButtonOfFirst;
	bool bGuest = s_pHackedButton && pMarines[1] && pMarines[1]->m_hUsingEntity.Get() == s_pHackedButton;
	strReason.sprintf( "buttons %d %d, player 1 hacks %d, player 2 hacks %d", s_pButtonOfFirst != NULL, s_pHackedButton != NULL, bFirst ? 1 : 0, bGuest ? 1 : 0 );
	if ( bGuest )
		pMarines[1]->StopUsing();
	return bFirst && bGuest;
}
RD_SPLITSCREEN_CHECK( hackboth, ASW_GS_INGAME, &SetupHackBoth, 3.0f, &VerifyHackBoth );

static void SetupSounds()
{
	ASWGameRules()->BroadcastSound( "Game.ObjectiveComplete" );
	ASWGameRules()->BroadcastSound( "Spawner.Horde" );

	ASWGameRules()->m_bShowCommanderFace = true;
	CBaseEntity *pVoice = NULL, *pEnt = NULL;
	while ( ( pEnt = gEntList.FindEntityByClassname( pEnt, "asw_voiceover_dialogue" ) ) != NULL )
		pVoice = pEnt;
	if ( pVoice )
		pVoice->AcceptInput( "Start", NULL, NULL, variant_t(), 0 );

	// players 3 and 4 hear sounds that are too far from player 1
	CASW_Marine *pFirst = GetTestMarine( 0 );
	CBaseEntity *pFarthest = NULL;
	pEnt = NULL;
	while ( pFirst && ( pEnt = gEntList.FindEntityByClassname( pEnt, "asw_spawner" ) ) != NULL )
	{
		if ( !pFarthest || pEnt->GetAbsOrigin().DistToSqr( pFirst->GetAbsOrigin() ) > pFarthest->GetAbsOrigin().DistToSqr( pFirst->GetAbsOrigin() ) )
			pFarthest = pEnt;
	}
	for ( int n = 2; n < 4 && pFarthest; n++ )
	{
		CASW_Marine *pMarine = GetTestMarine( n );
		if ( !pMarine )
			continue;
		Vector vecPosition = pFarthest->GetAbsOrigin() + Vector( ( n - 2 ) * 40, 0, 10 );
		pMarine->Teleport( &vecPosition, NULL, NULL );
		CPASAttenuationFilter filter( vecPosition, SNDLVL_75dB );
		if ( n == 2 )
			filter.MakeReliable();
		EmitSound_t ep;
		ep.m_nChannel = CHAN_STATIC;
		ep.m_pSoundName = "weapons/3d/flare/loop.wav";
		ep.m_SoundLevel = SNDLVL_75dB;
		CBaseEntity::EmitSound( filter, pMarine->entindex(), ep );
	}
	Msg( "[SS] sounds %.0f units from player 1, commander %s\n", pFarthest && pFirst ? pFarthest->GetAbsOrigin().DistTo( pFirst->GetAbsOrigin() ) : 0.0f, pVoice ? "found" : "missing" );
}

static bool VerifySounds( CFmtStr &strReason )
{
	return true;	// the client listens
}
RD_SPLITSCREEN_CHECK( sounds, ASW_GS_INGAME, &SetupSounds, 1.5f, &VerifySounds );

static void SetupResults()
{
	ASWGameRules()->CheatCompleteMission();
}

static bool VerifyResults( CFmtStr &strReason )
{
	strReason.sprintf( "game state %d", ASWGameRules()->GetGameState() );
	return ASWGameRules()->GetGameState() == ASW_GS_DEBRIEF;
}
RD_SPLITSCREEN_CHECK( results, ASW_GS_INGAME, &SetupResults, 10.0f, &VerifyResults );
#endif

#ifdef RD_SPLITSCREEN_ENABLED
//-----------------------------------------------------------------------------
// session: local co-op has 4 slots, multiplayer rules, and is closed to everybody else
//-----------------------------------------------------------------------------
static bool VerifySession( CFmtStr &strReason )
{
	bool bPass = gpGlobals->maxClients == 4 && ASWGameResource()->IsLocalCoopGame() && !ASWGameResource()->IsOfflineGame();
#ifdef CLIENT_DLL
	static ConVarRef ss_splitmode( "ss_splitmode" );
	strReason.sprintf( "maxclients %d, local co-op %d, offline %d, ss_splitmode %d (before %d), ss_verticalsplit %d", gpGlobals->maxClients, ASWGameResource()->IsLocalCoopGame() ? 1 : 0, ASWGameResource()->IsOfflineGame() ? 1 : 0, ss_splitmode.GetInt(), s_nOriginalSplitMode, ConVarRef( "ss_verticalsplit" ).GetInt() );
	// ss_splitmode is saved in config.cfg
	return bPass && ss_splitmode.GetInt() == s_nOriginalSplitMode && !ConVarRef( "ss_verticalsplit" ).GetBool() && CountLocalPlayers() == 4;
#else
	bool bFirstPlayer = RD_CanClientConnect( "loopback", false, true );
	bool bGuest = RD_CanClientConnect( "0.0.0.0:0", true, true ) && RD_CanClientConnect( "loopback", true, true );
	bool bStranger = RD_CanClientConnect( "192.168.0.50:27005", false, true );
	bool bGuestElsewhere = RD_CanClientConnect( "loopback", true, false );
	bool bOnlineGame = RD_CanClientConnect( "192.168.0.50:27005", false, false ) && RD_CanClientConnect( "loopback", false, false );
	strReason.sprintf( "maxclients %d, local co-op %d, offline %d; can connect: first player %d, guest %d, stranger %d, guest elsewhere %d, players of other games %d", gpGlobals->maxClients, ASWGameResource()->IsLocalCoopGame() ? 1 : 0,
		ASWGameResource()->IsOfflineGame() ? 1 : 0, bFirstPlayer ? 1 : 0, bGuest ? 1 : 0, bStranger ? 1 : 0, bGuestElsewhere ? 1 : 0, bOnlineGame ? 1 : 0 );
	return bPass && bFirstPlayer && bGuest && !bStranger && !bGuestElsewhere && bOnlineGame;
#endif
}
RD_SPLITSCREEN_CHECK( session, ASW_GS_BRIEFING, NULL, 1.0f, &VerifySession );

//-----------------------------------------------------------------------------
// solo: the game for one player stays the same
//-----------------------------------------------------------------------------
static bool VerifySolo( CFmtStr &strReason )
{
	strReason.sprintf( "maxclients %d, local co-op %d, offline %d", gpGlobals->maxClients, ASWGameResource()->IsLocalCoopGame() ? 1 : 0, ASWGameResource()->IsOfflineGame() ? 1 : 0 );
	return gpGlobals->maxClients == 1 && !ASWGameResource()->IsLocalCoopGame() && ASWGameResource()->IsOfflineGame();
}
RD_SPLITSCREEN_CHECK( solo, ASW_GS_BRIEFING, NULL, 1.0f, &VerifySolo );

//-----------------------------------------------------------------------------
// makeroom: the first player has a full squad, and a guest gets the place of the last marine
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static void SetupMakeRoom()
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	for ( int i = 0; i < 4; i++ )
		C_ASW_Player::GetLocalASWPlayer( 0 )->RosterSelectMarine( i );
	RD_SplitScreenTest_QueueCommand( 1.0f, "ss_connect" );
	RD_SplitScreenTest_QueueCommand( 4.0f, "cmd2 cl_selectm 5 -1" );
}
#endif

static bool VerifyMakeRoom( CFmtStr &strReason )
{
#ifdef CLIENT_DLL
	CASW_Player *pPlayer0 = CASW_Player::GetLocalASWPlayer( 0 );
	CASW_Player *pPlayer1 = IsValidSplitScreenSlot( 1 ) ? CASW_Player::GetLocalASWPlayer( 1 ) : NULL;
#else
	CASW_Player *pPlayer0 = ToASW_Player( UTIL_PlayerByIndex( 1 ) );
	CASW_Player *pPlayer1 = ToASW_Player( UTIL_PlayerByIndex( 2 ) );
#endif
	if ( !pPlayer1 )
	{
		strReason.sprintf( "the guest did not join" );
		return false;
	}

	CASW_Marine_Resource *pFirst = ASWGameResource()->GetFirstMarineResourceForPlayer( pPlayer0 );
	CASW_Marine_Resource *pGuest = ASWGameResource()->GetFirstMarineResourceForPlayer( pPlayer1 );
	int nMarines = ASWGameResource()->GetNumMarines( pPlayer0 );
	strReason.sprintf( "player 1 has %d marines and plays %d, the guest plays %d", nMarines, pFirst ? pFirst->GetProfileIndex() : -1, pGuest ? pGuest->GetProfileIndex() : -1 );
	return nMarines == 3 && pFirst && pFirst->GetProfileIndex() == 0 && pGuest && pGuest->GetProfileIndex() == 5;
}
#ifdef CLIENT_DLL
RD_SPLITSCREEN_CHECK( makeroom, ASW_GS_BRIEFING, &SetupMakeRoom, 6.0f, &VerifyMakeRoom );
#else
RD_SPLITSCREEN_CHECK( makeroom, ASW_GS_BRIEFING, NULL, 6.0f, &VerifyMakeRoom );
#endif

//-----------------------------------------------------------------------------
// pause: the menu of the first player pauses local co-op
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static void SetupPause()
{
	engine->ClientCmd_Unrestricted( "cmd1 gameui_activate" );
}

static bool VerifyPause( CFmtStr &strReason )
{
	strReason.sprintf( "the game is not paused" );
	return engine->IsPaused();
}
RD_SPLITSCREEN_CHECK( pause, ASW_GS_INGAME, &SetupPause, 1.5f, &VerifyPause );
#endif

//-----------------------------------------------------------------------------
// scores: nothing goes to the leaderboards, and the server doesn't wait for it
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static bool VerifyScores( CFmtStr &strReason ) { return true; }	// the client only has to stay in the game
RD_SPLITSCREEN_CHECK( scores, ASW_GS_INGAME, NULL, 8.0f, &VerifyScores );
#else
static bool VerifyScores( CFmtStr &strReason )
{
	CASW_Player *pPlayer0 = ToASW_Player( UTIL_PlayerByIndex( 1 ) );
	CASW_Player *pPlayer1 = ToASW_Player( UTIL_PlayerByIndex( 2 ) );
	strReason.sprintf( "ready: player 1 %d, player 2 %d", pPlayer0 && pPlayer0->m_bLeaderboardReady ? 1 : 0, pPlayer1 && pPlayer1->m_bLeaderboardReady ? 1 : 0 );
	return pPlayer0 && pPlayer0->m_bLeaderboardReady && pPlayer1 && pPlayer1->m_bLeaderboardReady;
}
RD_SPLITSCREEN_CHECK( scores, ASW_GS_INGAME, &SetupResults, 8.0f, &VerifyScores );
#endif

#ifdef CLIENT_DLL
static void DescribePads( CFmtStr &strReason )
{
	strReason.AppendFormat( "%d players; controller 1001 player %d, 1002 player %d, 1003 player %d", CountLocalPlayers(), GetPadSlot( 1001 ) + 1, GetPadSlot( 1002 ) + 1, GetPadSlot( 1003 ) + 1 );
}

static bool IsInMission( int nSlot )
{
	C_ASW_Player *pPlayer = IsValidSplitScreenSlot( nSlot ) ? C_ASW_Player::GetLocalASWPlayer( nSlot ) : NULL;
	return pPlayer && pPlayer->GetNPC() && pPlayer->GetNPC()->IsAlive();
}

//-----------------------------------------------------------------------------
// assign: the first player keeps the controller they started the game with, everything else is free
//-----------------------------------------------------------------------------
static bool VerifyAssign( CFmtStr &strReason )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, 0 );
	InputHandle_t hLast = g_RD_Steam_Input.m_hLastControllerWithEvent;
	g_RD_Steam_Input.m_hLastControllerWithEvent = 1002;

	ASWInput()->SetControllerModeMouse( true );
	ASWInput()->SetControllerModeKeyboard( true );
	g_RD_SplitScreen_Join.AssignFirstControllers();
	bool bPass = GetPadSlot( 1001 ) == -1 && GetPadSlot( 1002 ) == 0;
	strReason.sprintf( "with a controller: " );
	DescribePads( strReason );

	ASWInput()->SetControllerModeMouse( false );
	ASWInput()->SetControllerModeKeyboard( false );
	g_RD_SplitScreen_Join.AssignFirstControllers();
	bPass &= GetPadSlot( 1001 ) == -1 && GetPadSlot( 1002 ) == -1;
	strReason.AppendFormat( "; with a mouse: " );
	DescribePads( strReason );

	g_RD_Steam_Input.m_hLastControllerWithEvent = hLast;
	return bPass;
}
RD_SPLITSCREEN_CHECK( assign, ASW_GS_BRIEFING, NULL, 0.5f, &VerifyAssign );

//-----------------------------------------------------------------------------
// join: a button on a free controller adds a player
//-----------------------------------------------------------------------------
static void SetupJoin()
{
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, -1 );
	ClickTestPad( 0.1f, 1002, "+attack" );
}

static bool VerifyJoin( CFmtStr &strReason )
{
	DescribePads( strReason );
	return CountLocalPlayers() == 2 && IsValidSplitScreenSlot( 1 ) && GetPadSlot( 1001 ) == 0 && GetPadSlot( 1002 ) == 1;
}
RD_SPLITSCREEN_CHECK( join, ASW_GS_BRIEFING, &SetupJoin, 4.0f, &VerifyJoin );

//-----------------------------------------------------------------------------
// leave: only the guest leaves
//-----------------------------------------------------------------------------
static void SetupLeave()
{
	AddTestPad( 1002, 1 );
	g_RD_SplitScreen_Join.RequestLeave( 1 );
}

static bool VerifyLeave( CFmtStr &strReason )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	bool bBriefing = engine->IsInGame() && ASWGameRules()->GetGameState() == ASW_GS_BRIEFING && GetClientModeASW()->m_hBriefingFrame.Get();
	strReason.sprintf( "briefing %d, ", bBriefing ? 1 : 0 );
	DescribePads( strReason );
	return bBriefing && CountLocalPlayers() == 1 && !IsValidSplitScreenSlot( 1 ) && GetPadSlot( 1002 ) == -1;
}
RD_SPLITSCREEN_CHECK( leave, ASW_GS_BRIEFING, &SetupLeave, 3.0f, &VerifyLeave );

//-----------------------------------------------------------------------------
// rejoin: the second of three players leaves and returns, the third isn't affected
//-----------------------------------------------------------------------------
static bool s_bThirdPlayerStayed;

CON_COMMAND_F( rd_ss_test_remember_third, "remember if the third player is alone with the first one", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	s_bThirdPlayerStayed = CountLocalPlayers() == 2 && IsValidSplitScreenSlot( 2 ) && GetPadSlot( 1003 ) == 2 && GetPadSlot( 1002 ) == -1;
}

static void SetupRejoin()
{
	s_bThirdPlayerStayed = false;
	AddTestPad( 1002, 1 );
	AddTestPad( 1003, 2 );
	g_RD_SplitScreen_Join.RequestLeave( 1 );
	RD_SplitScreenTest_QueueCommand( 2.5f, "rd_ss_test_remember_third" );
	ClickTestPad( 2.7f, 1002, "+attack" );
}

static bool VerifyRejoin( CFmtStr &strReason )
{
	strReason.sprintf( "third player stayed %d, ", s_bThirdPlayerStayed ? 1 : 0 );
	DescribePads( strReason );
	return s_bThirdPlayerStayed && CountLocalPlayers() == 3 && GetPadSlot( 1002 ) == 1 && GetPadSlot( 1003 ) == 2;
}
RD_SPLITSCREEN_CHECK( rejoin, ASW_GS_BRIEFING, &SetupRejoin, 6.5f, &VerifyRejoin );

//-----------------------------------------------------------------------------
// leavecrouched: the first player crouched with a button that only local co-op has, and can stand up after the last guest leaves
//-----------------------------------------------------------------------------
static void SetupLeaveCrouched()
{
	s_bWalkBeforeClick = false;
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, 1 );
	ClickTestPad( 0.1f, 1001, "asw_OrderMarinesHold" );
	RD_SplitScreenTest_QueueCommand( 0.6f, "rd_ss_test_leave 2" );
	ClickTestPad( 3.0f, 1001, "asw_OrderMarinesHold" );
}

static bool VerifyLeaveCrouched( CFmtStr &strReason )
{
	bool bWalk = in_walk.GetPerUser( 0 ).state & 1;
	strReason.sprintf( "crouched before the guest left %d, after another press %d, ", s_bWalkBeforeClick ? 1 : 0, bWalk ? 1 : 0 );
	DescribePads( strReason );
	return CountLocalPlayers() == 1 && s_bWalkBeforeClick && !bWalk;
}
RD_SPLITSCREEN_CHECK( leavecrouched, ASW_GS_INGAME, &SetupLeaveCrouched, 4.0f, &VerifyLeaveCrouched );

//-----------------------------------------------------------------------------
// joinmission: a player who joins a mission takes over a bot with the fire button
//-----------------------------------------------------------------------------
static void SetupJoinMission()
{
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, -1 );
	ClickTestPad( 0.1f, 1002, "+use" );
	ClickTestPad( 4.0f, 1002, "+attack" );
}

static bool VerifyJoinMission( CFmtStr &strReason )
{
	strReason.sprintf( "marine: player 1 %d, player 2 %d, ", IsInMission( 0 ) ? 1 : 0, IsInMission( 1 ) ? 1 : 0 );
	DescribePads( strReason );
	return CountLocalPlayers() == 2 && GetPadSlot( 1002 ) == 1 && IsInMission( 0 ) && IsInMission( 1 ) && C_ASW_Player::GetLocalASWPlayer( 0 )->GetNPC() != C_ASW_Player::GetLocalASWPlayer( 1 )->GetNPC();
}
RD_SPLITSCREEN_CHECK( joinmission, ASW_GS_INGAME, &SetupJoinMission, 5.5f, &VerifyJoinMission );

//-----------------------------------------------------------------------------
// leavemission: the marine of a guest who left becomes a bot of the first player
//-----------------------------------------------------------------------------
static CHandle<C_ASW_Marine> s_hGuestMarine;

static void SetupLeaveMission()
{
	AddTestPad( 1002, 1 );
	s_hGuestMarine = IsInMission( 1 ) ? C_ASW_Marine::AsMarine( C_ASW_Player::GetLocalASWPlayer( 1 )->GetNPC() ) : NULL;
	g_RD_SplitScreen_Join.RequestLeave( 1 );
}

static bool VerifyLeaveMission( CFmtStr &strReason )
{
	C_ASW_Marine *pMarine = s_hGuestMarine;
	bool bAlive = pMarine && pMarine->IsAlive();
	C_ASW_Marine_Resource *pMR = pMarine ? pMarine->GetMarineResource() : NULL;
	bool bOwned = pMR && pMR->GetCommander() == C_ASW_Player::GetLocalASWPlayer( 0 );
	strReason.sprintf( "marine alive %d, commanded by player 1 %d, ", bAlive ? 1 : 0, bOwned ? 1 : 0 );
	DescribePads( strReason );
	return bAlive && bOwned && CountLocalPlayers() == 1 && GetPadSlot( 1002 ) == -1;
}
RD_SPLITSCREEN_CHECK( leavemission, ASW_GS_INGAME, &SetupLeaveMission, 3.0f, &VerifyLeaveMission );

//-----------------------------------------------------------------------------
// leavehud: the HUD has the same positions as before when a guest leaves again
//-----------------------------------------------------------------------------
class CRD_SplitScreenTest_HudPositions
{
public:
	void Remember( int nSlot )
	{
		m_Names.RemoveAll();
		m_Values.RemoveAll();
		if ( !IsValidSplitScreenSlot( nSlot ) )
			return;

		ACTIVE_SPLITSCREEN_PLAYER_GUARD_VGUI( nSlot );
		vgui::Panel *pViewport = GetClientMode()->GetViewport();
		Add( "viewport", "tall", pViewport->GetTall() );
		for ( int i = 0; i < pViewport->GetChildCount(); i++ )
		{
			vgui::Panel *pPanel = pViewport->GetChild( i );
			if ( !dynamic_cast<CHudElement *>( pPanel ) )
				continue;

			int x, y;
			pPanel->GetPos( x, y );
			Add( pPanel->GetName(), "xpos", x );
			Add( pPanel->GetName(), "wide", pPanel->GetWide() );
			Add( pPanel->GetName(), "bottom", y + pPanel->GetTall() );
			// this one grows up from its bottom edge to fit its text
			if ( V_strcmp( pPanel->GetName(), "ASWHudCounters" ) )
				Add( pPanel->GetName(), "ypos", y );
			for ( PanelAnimationMap *pMap = pPanel->GetAnimMap(); pMap; pMap = pMap->baseMap )
			{
				FOR_EACH_VEC( pMap->entries, j )
				{
					PanelAnimationMapEntry &entry = pMap->entries[j];
					if ( StringHasPrefix( entry.type(), "proportional_" ) && !entry.isarray() )
					{
						void *pValue = entry.m_pfnLookup( pPanel );
						Add( pPanel->GetName(), entry.name(), V_stricmp( entry.type(), "proportional_float" ) ? *static_cast<int *>( pValue ) : *static_cast<float *>( pValue ) );
					}
				}
			}
		}
	}

	int CountDifferences( const CRD_SplitScreenTest_HudPositions &before, CFmtStr &strReason ) const
	{
		int nDifferent = 0;
		FOR_EACH_VEC( m_Names, i )
		{
			if ( i < before.m_Names.Count() && m_Names[i] == before.m_Names[i] && m_Values[i] == before.m_Values[i] )
				continue;
			if ( nDifferent++ < 12 )
				strReason.AppendFormat( "%s %d -> %d, ", m_Names[i].Get(), i < before.m_Values.Count() ? before.m_Values[i] : -1, m_Values[i] );
		}
		return nDifferent;
	}

	int Count() const { return m_Names.Count(); }

private:
	void Add( const char *szPanel, const char *szName, int nValue )
	{
		m_Names.AddToTail( CUtlString( CFmtStr( "%s.%s", szPanel, szName ) ) );
		m_Values.AddToTail( nValue );
	}

	CUtlVector<CUtlString> m_Names;
	CUtlVector<int> m_Values;
};

// 0: alone, 1: two players, 2: two players after the third one left
static CRD_SplitScreenTest_HudPositions s_HudPositions[3][2];
static int s_nPlayersWithHud[3];

CON_COMMAND_F( rd_ss_test_remember_hud, "<0-2>: remember positions in the HUD of the first two players", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	int iStep = clamp( V_atoi( args[1] ), 0, 2 );
	s_nPlayersWithHud[iStep] = CountLocalPlayers();
	for ( int i = 0; i < 2; i++ )
		s_HudPositions[iStep][i].Remember( i );
}

static void SetupLeaveHud()
{
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, -1 );
	AddTestPad( 1003, -1 );
	RD_SplitScreenTest_QueueCommand( 0.1f, "rd_ss_test_remember_hud 0" );
	ClickTestPad( 0.3f, 1002, "+use" );
	RD_SplitScreenTest_QueueCommand( 3.0f, "rd_ss_test_remember_hud 1" );
	ClickTestPad( 3.2f, 1003, "+use" );
	RD_SplitScreenTest_QueueCommand( 6.0f, "rd_ss_test_leave 3" );
	RD_SplitScreenTest_QueueCommand( 8.5f, "rd_ss_test_remember_hud 2" );
	RD_SplitScreenTest_QueueCommand( 8.6f, "jpeg ss_leavehud_two" );
	RD_SplitScreenTest_QueueCommand( 9.0f, "rd_ss_test_leave 2" );
}

static bool VerifyLeaveHud( CFmtStr &strReason )
{
	CRD_SplitScreenTest_HudPositions now;
	now.Remember( 0 );
	strReason.sprintf( "players %d, %d, %d, %d; %d positions; third left: ", s_nPlayersWithHud[0], s_nPlayersWithHud[1], s_nPlayersWithHud[2], CountLocalPlayers(), now.Count() );
	int nDifferent = s_HudPositions[2][0].CountDifferences( s_HudPositions[1][0], strReason );
	strReason.Append( "for player 2: " );
	nDifferent += s_HudPositions[2][1].CountDifferences( s_HudPositions[1][1], strReason );
	strReason.Append( "all left: " );
	nDifferent += now.CountDifferences( s_HudPositions[0][0], strReason );
	return nDifferent == 0 && now.Count() > 50 && s_nPlayersWithHud[0] == 1 && s_nPlayersWithHud[1] == 2 && s_nPlayersWithHud[2] == 2 && CountLocalPlayers() == 1;
}
RD_SPLITSCREEN_CHECK( leavehud, ASW_GS_INGAME, &SetupLeaveHud, 11.5f, &VerifyLeaveHud );

//-----------------------------------------------------------------------------
// lost, reconnect: the game waits for the player whose controller was disconnected
//-----------------------------------------------------------------------------
static void SetupLost()
{
	AddTestPad( 1002, 1 );
	RD_SplitScreenTest_PressPad( 1002, "+attack", true );
	g_RD_Steam_Input.FindController( 1002 )->OnDisconnected();
}

static bool VerifyLost( CFmtStr &strReason )
{
	bool bFiring = in_attack.GetPerUser( 1 ).state & 1;
	strReason.sprintf( "paused %d, waiting: player 1 %d, player 2 %d, still firing %d, ", engine->IsPaused() ? 1 : 0, g_RD_SplitScreen_Join.IsWaitingForController( 0 ) ? 1 : 0, g_RD_SplitScreen_Join.IsWaitingForController( 1 ) ? 1 : 0, bFiring ? 1 : 0 );
	DescribePads( strReason );
	return engine->IsPaused() && !g_RD_SplitScreen_Join.IsWaitingForController( 0 ) && g_RD_SplitScreen_Join.IsWaitingForController( 1 ) && !bFiring && CountLocalPlayers() == 2;
}
RD_SPLITSCREEN_CHECK( lost, ASW_GS_INGAME, &SetupLost, 1.5f, &VerifyLost );

static void SetupReconnect()
{
	SetupLost();
	AddTestPad( 1003, -1 );
	ClickTestPad( 1.5f, 1003, "+attack" );
}

static bool VerifyReconnect( CFmtStr &strReason )
{
	strReason.sprintf( "paused %d, waiting %d, ", engine->IsPaused() ? 1 : 0, g_RD_SplitScreen_Join.IsWaitingForController( 1 ) ? 1 : 0 );
	DescribePads( strReason );
	return CountLocalPlayers() == 2 && GetPadSlot( 1003 ) == 1 && !engine->IsPaused() && !g_RD_SplitScreen_Join.IsWaitingForController( 1 );
}
RD_SPLITSCREEN_CHECK( reconnect, ASW_GS_INGAME, &SetupReconnect, 3.0f, &VerifyReconnect );

//-----------------------------------------------------------------------------
// samepad, firstpad, padlist: a controller that was turned off and on again still belongs to its player
//-----------------------------------------------------------------------------
CON_COMMAND_F( rd_ss_test_pad_power, "<controller> <0 or 1>: turn a simulated controller off or on", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	CRD_Steam_Controller *pPad = g_RD_Steam_Input.FindController( V_atoi( args[1] ) );
	if ( pPad && V_atoi( args[2] ) )
		pPad->OnConnected();
	else if ( pPad )
		pPad->OnDisconnected();
}

static void SetupSamePad()
{
	SetupLost();
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_pad_power 1002 1" );
}

static bool VerifySamePad( CFmtStr &strReason )
{
	strReason.sprintf( "paused %d, waiting %d, ", engine->IsPaused() ? 1 : 0, g_RD_SplitScreen_Join.IsWaitingForController( 1 ) ? 1 : 0 );
	DescribePads( strReason );
	return CountLocalPlayers() == 2 && GetPadSlot( 1002 ) == 1 && !engine->IsPaused() && !g_RD_SplitScreen_Join.IsWaitingForController( 1 );
}
RD_SPLITSCREEN_CHECK( samepad, ASW_GS_INGAME, &SetupSamePad, 3.0f, &VerifySamePad );

CON_COMMAND_F( rd_ss_test_use_mouse, "the first player starts to use the mouse and keyboard", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	ASWInput()->SetControllerModeKeyboard( false );
	ASWInput()->SetControllerModeMouse( false );
}

static void SetupFirstPad()
{
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, 1 );
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
		ASWInput()->EngageControllerMode();
	}
	RD_SplitScreenTest_QueueCommand( 0.5f, "rd_ss_test_pad_power 1001 0" );
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_use_mouse" );
	RD_SplitScreenTest_QueueCommand( 2.5f, "rd_ss_test_pad_power 1001 1" );
	ClickTestPad( 3.0f, 1001, "+use" );
}

static bool VerifyFirstPad( CFmtStr &strReason )
{
	strReason.sprintf( "paused %d, ", engine->IsPaused() ? 1 : 0 );
	DescribePads( strReason );
	return CountLocalPlayers() == 2 && GetPadSlot( 1001 ) == 0 && GetPadSlot( 1002 ) == 1 && !engine->IsPaused();
}
RD_SPLITSCREEN_CHECK( firstpad, ASW_GS_INGAME, &SetupFirstPad, 6.0f, &VerifyFirstPad );

// Steam has a list of connected controllers, in case it doesn't report a change.
static int s_iPadListSlots[3];
static bool s_bPadListNew;
static void SetupPadList()
{
	CRD_Steam_Controller *pPad = AddTestPad( 1002, 1 );
	const InputHandle_t hOld = 1002, hNew = 1003;
	g_RD_Steam_Input.SyncControllers( &hOld, 1 );
	s_iPadListSlots[0] = GetPadSlot( 1002 );
	g_RD_Steam_Input.SyncControllers( NULL, 0 );	// once can be a mistake
	s_iPadListSlots[1] = GetPadSlot( 1002 );
	g_RD_Steam_Input.SyncControllers( NULL, 0 );
	s_iPadListSlots[2] = pPad->m_bConnected ? GetPadSlot( 1002 ) : -1;
	g_RD_Steam_Input.SyncControllers( &hNew, 1 );
	CRD_Steam_Controller *pNew = g_RD_Steam_Input.FindController( 1003 );
	s_bPadListNew = pNew && pNew->m_bConnected;
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
		g_RD_Steam_Input.m_Controllers[i]->m_bSeenBySteam = false;	// the real list doesn't have simulated ones
	ClickTestPad( 1.5f, 1003, "+use" );
}

static bool VerifyPadList( CFmtStr &strReason )
{
	strReason.sprintf( "player of the controller: listed %d, missing once %d, missing twice %d; new controller connected %d, paused %d, ", s_iPadListSlots[0] + 1, s_iPadListSlots[1] + 1, s_iPadListSlots[2] + 1, s_bPadListNew ? 1 : 0, engine->IsPaused() ? 1 : 0 );
	DescribePads( strReason );
	return s_iPadListSlots[0] == 1 && s_iPadListSlots[1] == 1 && s_iPadListSlots[2] == -1 && s_bPadListNew && CountLocalPlayers() == 2 && GetPadSlot( 1003 ) == 1 && !engine->IsPaused();
}
RD_SPLITSCREEN_CHECK( padlist, ASW_GS_INGAME, &SetupPadList, 3.0f, &VerifyPadList );

// lostpadtwice: both the list and an event of Steam report the same change
static void SetupLostPadTwice()
{
	AddTestPad( 1002, 1 );
	const InputHandle_t hPad = 1002;
	g_RD_Steam_Input.SyncControllers( &hPad, 1 );
	g_RD_Steam_Input.SyncControllers( NULL, 0 );
	g_RD_Steam_Input.SyncControllers( NULL, 0 );
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
		g_RD_Steam_Input.m_Controllers[i]->m_bSeenBySteam = false;	// the real list doesn't have simulated ones
	RD_SplitScreenTest_QueueCommand( 0.2f, "rd_ss_test_pad_power 1002 0" );
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_pad_power 1002 1" );
	RD_SplitScreenTest_QueueCommand( 1.7f, "rd_ss_test_pad_power 1002 1" );
}
RD_SPLITSCREEN_CHECK( lostpadtwice, ASW_GS_INGAME, &SetupLostPadTwice, 3.0f, &VerifySamePad );

//-----------------------------------------------------------------------------
// latepad, latereturn: the guest appears after the game stopped waiting for them, and still gets the controller
//-----------------------------------------------------------------------------
static bool s_bLateWaited;

CON_COMMAND_F( rd_ss_test_remember_waiting, "remember if the second player waits for a controller and the game is paused", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	s_bLateWaited = CountLocalPlayers() == 2 && g_RD_SplitScreen_Join.IsWaitingForController( 1 ) && engine->IsPaused();
}

static void SetupLatePad()
{
	s_bLateWaited = false;
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, -1 );
	g_RD_SplitScreen_Join.RequestJoin( 1002, 0 );
	RD_SplitScreenTest_QueueCommand( 3.0f, "rd_ss_test_remember_waiting" );
	ClickTestPad( 3.5f, 1002, "+use" );
}

static bool VerifyLatePad( CFmtStr &strReason )
{
	strReason.sprintf( "waited %d, paused %d, ", s_bLateWaited ? 1 : 0, engine->IsPaused() ? 1 : 0 );
	DescribePads( strReason );
	return s_bLateWaited && !engine->IsPaused() && CountLocalPlayers() == 2 && GetPadSlot( 1002 ) == 1;
}
RD_SPLITSCREEN_CHECK( latepad, ASW_GS_INGAME, &SetupLatePad, 6.0f, &VerifyLatePad );

static void SetupLateReturn()
{
	s_bLateWaited = false;
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, 1 );
	RD_SplitScreenTest_QueueCommand( 0.2f, "ss_disconnect 1" );
	RD_SplitScreenTest_QueueCommand( 7.0f, "ss_connect" );
	RD_SplitScreenTest_QueueCommand( 10.0f, "rd_ss_test_remember_waiting" );
	ClickTestPad( 10.5f, 1002, "+use" );
}
RD_SPLITSCREEN_CHECK( latereturn, ASW_GS_INGAME, &SetupLateReturn, 13.0f, &VerifyLatePad );

//-----------------------------------------------------------------------------
// waitmenu: the game stays paused for a guest without a controller, until the first player opens and closes the menu
//-----------------------------------------------------------------------------
static bool s_bStillWaiting;
static CHandle<C_ASW_Marine> s_hWaitingMarine;

CON_COMMAND_F( rd_ss_test_remember_still, "remember if the game is paused again", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	s_bStillWaiting = CountLocalPlayers() == 2 && g_RD_SplitScreen_Join.IsWaitingForController( 1 ) && engine->IsPaused();
}

static void SetupWaitMenu()
{
	s_bStillWaiting = false;
	s_hWaitingMarine = C_ASW_Marine::AsMarine( C_ASW_Player::GetLocalASWPlayer( 1 )->GetNPC() );
	SetupLost();
	RD_SplitScreenTest_QueueCommand( 1.0f, "unpause nomsg" );
	RD_SplitScreenTest_QueueCommand( 2.0f, "rd_ss_test_remember_still" );
	RD_SplitScreenTest_QueueCommand( 2.2f, "jpeg ss_waitmenu_prompt" );
	RD_SplitScreenTest_QueueCommand( 3.0f, "gameui_activate" );
	RD_SplitScreenTest_QueueCommand( 4.0f, "gameui_hide" );
}

static bool VerifyWaitMenu( CFmtStr &strReason )
{
	C_ASW_Marine *pMarine = s_hWaitingMarine.Get();
	bool bBot = pMarine && pMarine->IsAlive() && !pMarine->IsInhabited();
	strReason.sprintf( "paused again %d, paused after the menu %d, a bot has the marine %d, ", s_bStillWaiting ? 1 : 0, engine->IsPaused() ? 1 : 0, bBot ? 1 : 0 );
	DescribePads( strReason );
	return s_bStillWaiting && !engine->IsPaused() && CountLocalPlayers() == 1 && bBot;
}
RD_SPLITSCREEN_CHECK( waitmenu, ASW_GS_INGAME, &SetupWaitMenu, 7.0f, &VerifyWaitMenu );

// lostinbriefing: the mission waits for a guest who lost the controller before it started
CON_COMMAND_F( rd_ss_test_start_mission, "<select, ready or start>", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	for ( int i = 0; i < 2; i++ )
	{
		C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( i );
		if ( !pPlayer )
			return;

		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		if ( !V_strcmp( args[1], "select" ) )
			pPlayer->RosterSelectMarine( i == 0 ? 3 : 1 );
		else if ( i == ( V_strcmp( args[1], "ready" ) ? 0 : 1 ) )
			pPlayer->StartReady();
	}
}

static void SetupLostInBriefing()
{
	AddTestPad( 1002, 1 );
	g_RD_Steam_Input.FindController( 1002 )->OnDisconnected();
	RD_SplitScreenTest_QueueCommand( 0.5f, "rd_ss_test_start_mission select" );
	RD_SplitScreenTest_QueueCommand( 2.0f, "rd_ss_test_start_mission ready" );
	RD_SplitScreenTest_QueueCommand( 3.0f, "rd_ss_test_start_mission start" );
}

static bool VerifyLostInBriefing( CFmtStr &strReason )
{
	int iState = ASWGameRules() ? ASWGameRules()->GetGameState() : -1;
	strReason.sprintf( "game state %d, paused %d, waiting %d, ", iState, engine->IsPaused() ? 1 : 0, g_RD_SplitScreen_Join.IsWaitingForController( 1 ) ? 1 : 0 );
	DescribePads( strReason );
	return iState == ASW_GS_INGAME && engine->IsPaused() && g_RD_SplitScreen_Join.IsWaitingForController( 1 );
}
RD_SPLITSCREEN_CHECK( lostinbriefing, ASW_GS_BRIEFING, &SetupLostInBriefing, 14.0f, &VerifyLostInBriefing );

//-----------------------------------------------------------------------------
// nextmission: everybody stays when the mission restarts
//-----------------------------------------------------------------------------
static void SetupNextMission()
{
	AddTestPad( 1002, 1 );
	AddTestPad( 1003, 2 );
	engine->ClientCmd_Unrestricted( "asw_restart_mission" );
}

static bool VerifyNextMission( CFmtStr &strReason )
{
	int iState = ASWGameRules() ? ASWGameRules()->GetGameState() : -1;
	strReason.sprintf( "game state %d, ", iState );
	DescribePads( strReason );
	bool bPass = iState == ASW_GS_BRIEFING && CountLocalPlayers() == 3 && GetPadSlot( 1002 ) == 1 && GetPadSlot( 1003 ) == 2;
	for ( int i = 0; i < 3; i++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		bool bBriefing = GetClientModeASW()->m_hBriefingFrame.Get() != NULL;
		strReason.AppendFormat( ", player %d has a briefing %d", i + 1, bBriefing ? 1 : 0 );
		bPass &= bBriefing;
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( nextmission, ASW_GS_INGAME, &SetupNextMission, 10.0f, &VerifyNextMission );

//-----------------------------------------------------------------------------
// afterlocal: the first player ends the game for everybody, and nothing stays changed
//-----------------------------------------------------------------------------
static void SetupAfterLocal()
{
	AddTestPad( 1001, -1 );
	AddTestPad( 1002, 1 );
	engine->ClientCmd_Unrestricted( "disconnect" );
}

static bool VerifyAfterLocal( CFmtStr &strReason )
{
	extern ConVar fov_desired;
	int nSlots = 0;
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; i++ )
		nSlots += IsValidSplitScreenSlot( i ) ? 1 : 0;
	int nSplitMode = ConVarRef( "ss_splitmode" ).GetInt(), nPausable = ConVarRef( "sv_pausable" ).GetInt();
	strReason.sprintf( "connected %d, %d slots, fov %d (before %d), ss_splitmode %d (%d), sv_pausable %d (%d), ", engine->IsConnected() ? 1 : 0, nSlots, fov_desired.GetInt(), s_nFovBeforeTest, nSplitMode, s_nOriginalSplitMode, nPausable, s_nOriginalPausable );
	DescribePads( strReason );
	bool bPads = true;
	FOR_EACH_VEC( g_RD_Steam_Input.m_Controllers, i )
		bPads &= g_RD_Steam_Input.m_Controllers[i]->m_SplitScreenPlayerIndex == 0;
	return !engine->IsConnected() && nSlots == 1 && IsValidSplitScreenSlot( 0 ) && bPads && fov_desired.GetInt() == s_nFovBeforeTest && nSplitMode == s_nOriginalSplitMode && nPausable == s_nOriginalPausable;
}
RD_SPLITSCREEN_CHECK( afterlocal, ASW_GS_BRIEFING, &SetupAfterLocal, 6.0f, &VerifyAfterLocal );

//-----------------------------------------------------------------------------
// prompt_*: what players are told on the screen
//-----------------------------------------------------------------------------
static bool VerifyPrompts( CFmtStr &strReason, const RD_SplitScreenPrompt_t *pExpected, int nPlayers )
{
	bool bPass = CountLocalPlayers() == nPlayers;
	strReason.sprintf( "%d players, prompts", CountLocalPlayers() );
	for ( int i = 0; i < nPlayers; i++ )
	{
		RD_SplitScreenPrompt_t ePrompt = RD_GetSplitScreenPrompt( i );
		strReason.AppendFormat( " %d (expected %d)", ePrompt, pExpected[i] );
		bPass &= ePrompt == pExpected[i];
	}
	return bPass;
}

static void SetupPromptJoin()
{
	AddTestPad( 1001, -1 );
}

static bool VerifyPromptJoin( CFmtStr &strReason )
{
	const RD_SplitScreenPrompt_t Expected[] = { RD_SSP_JOIN };
	bool bPass = VerifyPrompts( strReason, Expected, 1 );
	bool bText = g_pVGuiLocalize->Find( "#rd_ss_join" ) != NULL;
	strReason.AppendFormat( ", text %d", bText ? 1 : 0 );
	return bPass && bText;
}
RD_SPLITSCREEN_CHECK( prompt_join, ASW_GS_BRIEFING, &SetupPromptJoin, 1.5f, &VerifyPromptJoin );

static bool VerifyPromptFull( CFmtStr &strReason )
{
	const RD_SplitScreenPrompt_t Expected[] = { RD_SSP_NONE, RD_SSP_NONE, RD_SSP_NONE, RD_SSP_NONE };
	return VerifyPrompts( strReason, Expected, 4 );
}
RD_SPLITSCREEN_CHECK( prompt_full, ASW_GS_BRIEFING, &SetupPromptJoin, 1.5f, &VerifyPromptFull );

static bool VerifyPromptLost( CFmtStr &strReason )
{
	const RD_SplitScreenPrompt_t Expected[] = { RD_SSP_NONE, RD_SSP_CONTROLLER_LOST };
	return VerifyPrompts( strReason, Expected, 2 );
}
RD_SPLITSCREEN_CHECK( prompt_lost, ASW_GS_INGAME, &SetupLost, 1.5f, &VerifyPromptLost );

// a guest who joins a mission takes over a bot, and the next one has nobody to play as
static void SetupPromptBot()
{
	AddTestPad( 1001, -1 );
	ClickTestPad( 0.1f, 1001, "+use" );
}

static bool VerifyPromptBot( CFmtStr &strReason )
{
	const RD_SplitScreenPrompt_t Expected[] = { RD_SSP_NONE, RD_SSP_TAKE_BOT };
	return VerifyPrompts( strReason, Expected, 2 );
}
RD_SPLITSCREEN_CHECK( prompt_bot, ASW_GS_INGAME, &SetupPromptBot, 4.0f, &VerifyPromptBot );

static bool VerifyPromptNoBot( CFmtStr &strReason )
{
	const RD_SplitScreenPrompt_t Expected[] = { RD_SSP_NONE, RD_SSP_NONE, RD_SSP_NO_BOT };
	return VerifyPrompts( strReason, Expected, 3 );
}
RD_SPLITSCREEN_CHECK( prompt_nobot, ASW_GS_INGAME, &SetupPromptBot, 4.0f, &VerifyPromptNoBot );

// the menu button of a guest asks before leaving, and staying is selected
static void SetupPromptLeave()
{
	AddTestPad( 1002, 1 );
	ClickTestPad( 0.1f, 1002, "gameui_activate" );
}

static bool VerifyPromptLeave( CFmtStr &strReason )
{
	// a real controller could be asking the first player to press a button
	const RD_SplitScreenPrompt_t Expected[] = { RD_GetSplitScreenPrompt( 0 ), RD_SSP_CONFIRM_LEAVE };
	return VerifyPrompts( strReason, Expected, 2 );
}
RD_SPLITSCREEN_CHECK( prompt_leave, ASW_GS_BRIEFING, &SetupPromptLeave, 1.5f, &VerifyPromptLeave );

static bool s_bAsked, s_bStayed;

CON_COMMAND_F( rd_ss_test_remember_question, "remember if the second player was asked about leaving", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	s_bAsked = RD_GetSplitScreenPrompt( 1 ) == RD_SSP_CONFIRM_LEAVE;
}

CON_COMMAND_F( rd_ss_test_remember_stay, "remember if the second player stayed without a prompt", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	s_bStayed = s_bAsked && CountLocalPlayers() == 2 && RD_GetSplitScreenPrompt( 1 ) == RD_SSP_NONE;
}

static void SetupConfirmLeave()
{
	s_bAsked = s_bStayed = false;
	SetupPromptLeave();
	RD_SplitScreenTest_QueueCommand( 0.8f, "rd_ss_test_remember_question" );
	ClickTestPad( 1.0f, 1002, "+rd_menu_confirm" );
	RD_SplitScreenTest_QueueCommand( 1.8f, "rd_ss_test_remember_stay" );
	ClickTestPad( 2.0f, 1002, "gameui_activate" );
	ClickTestPad( 2.8f, 1002, "+rd_menu_left" );
	ClickTestPad( 3.4f, 1002, "+rd_menu_confirm" );
}

static bool VerifyConfirmLeave( CFmtStr &strReason )
{
	strReason.sprintf( "asked %d, stayed after the first question %d, ", s_bAsked ? 1 : 0, s_bStayed ? 1 : 0 );
	DescribePads( strReason );
	return s_bStayed && CountLocalPlayers() == 1 && GetPadSlot( 1002 ) == -1;
}
RD_SPLITSCREEN_CHECK( confirmleave, ASW_GS_INGAME, &SetupConfirmLeave, 6.0f, &VerifyConfirmLeave );

//-----------------------------------------------------------------------------
// padready: the confirm button of a guest presses the ready button once, even when it's held or another player holds theirs
//-----------------------------------------------------------------------------
static bool s_bReadyBefore;
static CUtlString s_strReady;
static bool s_bRepeatStopped;

static bool IsSecondPlayerReady()
{
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( 1 );
	return pPlayer && ASWGameResource() && ASWGameResource()->IsPlayerReady( pPlayer );
}

CON_COMMAND_F( rd_ss_test_ready, "<focus, remember or repeat>", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	if ( !V_strcmp( args[1], "remember" ) )
	{
		s_strReady += IsSecondPlayerReady() ? "1" : "0";
		return;
	}

	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
	CControllerFocus *pFocus = GetControllerFocus( 1 );
	if ( !V_strcmp( args[1], "repeat" ) )
	{
		s_bRepeatStopped = pFocus->m_fNextKeyRepeatTime[CControllerFocus::JF_KEY_CONFIRM] == 0;
		return;
	}

	BriefingFrame *pFrame = dynamic_cast<BriefingFrame *>( GetClientModeASW()->m_hBriefingFrame.Get() );
	pFocus->SetControllerMode( true );
	pFocus->SetFocusPanel( pFrame ? pFrame->m_pMainPanel->m_pReadyButton : NULL );
	GetControllerFocus( 0 )->SetFocusPanel( NULL );
}

static void SetupPadReady()
{
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, 1 );
	s_bReadyBefore = IsSecondPlayerReady();
	s_strReady = "";
	s_bRepeatStopped = false;
	RD_SplitScreenTest_QueueCommand( 0.2f, "rd_ss_test_ready focus" );
	ClickTestPad( 0.5f, 1002, "+rd_menu_confirm" );
	RD_SplitScreenTest_QueueCommand( 1.2f, "rd_ss_test_ready remember" );

	// held for a second
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_press 1002 1 +rd_menu_confirm" );
	for ( int i = 0; i < 12; i++ )
		RD_SplitScreenTest_QueueCommand( 1.8f + i * 0.07f, "rd_ss_test_ready remember" );
	RD_SplitScreenTest_QueueCommand( 2.6f, "rd_ss_test_press 1002 0 +rd_menu_confirm" );

	// both hold it, and the first player is the first one who stops
	RD_SplitScreenTest_QueueCommand( 3.5f, "rd_ss_test_press 1001 1 +rd_menu_confirm" );
	RD_SplitScreenTest_QueueCommand( 3.6f, "rd_ss_test_press 1002 1 +rd_menu_confirm" );
	RD_SplitScreenTest_QueueCommand( 3.7f, "rd_ss_test_press 1001 0 +rd_menu_confirm" );
	RD_SplitScreenTest_QueueCommand( 3.8f, "rd_ss_test_press 1002 0 +rd_menu_confirm" );
	RD_SplitScreenTest_QueueCommand( 4.0f, "rd_ss_test_ready repeat" );
	RD_SplitScreenTest_QueueCommand( 4.1f, "-rd_menu_confirm; cmd2 -rd_menu_confirm" );
}

static bool VerifyPadReady( CFmtStr &strReason )
{
	strReason.sprintf( "ready before %d, after a press and while holding %s, stopped repeating %d", s_bReadyBefore ? 1 : 0, s_strReady.Get(), s_bRepeatStopped ? 1 : 0 );
	if ( IsSecondPlayerReady() )
	{
		// the next check makes them ready again
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
		C_ASW_Player::GetLocalASWPlayer( 1 )->StartReady();
	}
	// the first value is after one press, the others are after another one
	return !s_bReadyBefore && !V_strcmp( s_strReady, "1000000000000" ) && s_bRepeatStopped;
}
RD_SPLITSCREEN_CHECK( padready, ASW_GS_BRIEFING, &SetupPadReady, 4.5f, &VerifyPadReady );

//-----------------------------------------------------------------------------
// keepselection: a player who is choosing a marine keeps the window when another player leaves
//-----------------------------------------------------------------------------
static vgui::DHANDLE<vgui::Frame> s_hOldBriefing;

static void SetupKeepSelection()
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	s_hOldBriefing = GetClientModeASW()->m_hBriefingFrame;
	if ( BriefingFrame *pFrame = dynamic_cast<BriefingFrame *>( s_hOldBriefing.Get() ) )
		pFrame->m_pMainPanel->ChangeMarine( 0 );
	RD_SplitScreenTest_QueueCommand( 0.5f, "rd_ss_test_leave 2" );
	RD_SplitScreenTest_QueueCommand( 3.0f, "jpeg ss_keepselection_window" );
}

static bool VerifyKeepSelection( CFmtStr &strReason )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	BriefingFrame *pFrame = dynamic_cast<BriefingFrame *>( GetClientModeASW()->m_hBriefingFrame.Get() );
	bool bNew = pFrame && !s_hOldBriefing.Get();
	bool bSelecting = pFrame && dynamic_cast<CNB_Select_Marine_Panel *>( pFrame->m_pMainPanel->m_hSubScreen.Get() );
	strReason.sprintf( "%d players, new briefing %d, choosing a marine %d", CountLocalPlayers(), bNew ? 1 : 0, bSelecting ? 1 : 0 );
	if ( bSelecting )
		pFrame->m_pMainPanel->m_hSubScreen->MarkForDeletion();
	return CountLocalPlayers() == 1 && bNew && bSelecting;
}
RD_SPLITSCREEN_CHECK( keepselection, ASW_GS_BRIEFING, &SetupKeepSelection, 3.5f, &VerifyKeepSelection );

//-----------------------------------------------------------------------------
// pickweapon: guests choose their weapons with their controllers while the first player has the same window open
//-----------------------------------------------------------------------------
static int s_iWeaponBefore[MAX_SPLITSCREEN_PLAYERS], s_iWeaponPicked[MAX_SPLITSCREEN_PLAYERS];
static bool s_bWeaponWindow[MAX_SPLITSCREEN_PLAYERS], s_bWeaponWindowAgain[MAX_SPLITSCREEN_PLAYERS], s_bWeaponInfo[MAX_SPLITSCREEN_PLAYERS];

static CNB_Main_Panel *GetBriefingPanel( int nSlot )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( nSlot );
	BriefingFrame *pFrame = dynamic_cast<BriefingFrame *>( GetClientModeASW()->m_hBriefingFrame.Get() );
	return pFrame ? pFrame->m_pMainPanel : NULL;
}

static TabbedGridDetails *GetWeaponWindow( int nSlot )
{
	CNB_Main_Panel *pPanel = GetBriefingPanel( nSlot );
	return pPanel ? dynamic_cast<TabbedGridDetails *>( pPanel->m_hSubScreen.Get() ) : NULL;
}

static CRD_Collection_Entry_Equipment *GetFocusedWeapon( int nSlot )
{
	vgui::Panel *pFocus = GetControllerFocus( nSlot )->GetFocusPanel();
	return pFocus ? dynamic_cast<CRD_Collection_Entry_Equipment *>( pFocus->GetParent() ) : NULL;
}

CON_COMMAND_F( rd_ss_test_weapon, "<first, button, move, remember, info or again>", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	if ( !V_strcmp( args[1], "first" ) )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
		if ( CNB_Main_Panel *pPanel = GetBriefingPanel( 0 ) )
			pPanel->ChangeWeapon( 0, ASW_INVENTORY_SLOT_PRIMARY );
		return;
	}

	for ( int n = 1; n < MAX_SPLITSCREEN_PLAYERS; n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		CNB_Main_Panel *pPanel = GetBriefingPanel( n );
		if ( !pPanel )
			continue;

		CRD_Collection_Entry_Equipment *pEntry = GetFocusedWeapon( n );
		if ( !V_strcmp( args[1], "button" ) )
		{
			if ( s_iWeaponBefore[n] == -1 )
				s_iWeaponBefore[n] = Briefing( n )->GetMarineSelectedWeapon( 0, ASW_INVENTORY_SLOT_PRIMARY );
			GetControllerFocus( n )->SetControllerMode( true );
			GetControllerFocus( n )->SetFocusPanel( pPanel->m_pLobbyRow0->m_pWeaponButton0 );
		}
		else if ( !V_strcmp( args[1], "move" ) )
		{
			// to the previous weapon that this marine can use, the ones at the end are only for some marines
			if ( pEntry && ( pEntry->m_iEquipIndex == s_iWeaponBefore[n] || pEntry->m_pLockedLabel->IsVisible() || pEntry->m_pCantEquipLabel->IsVisible() ) )
				engine->ClientCmd_Unrestricted( CFmtStr( "cmd%d +rd_menu_left; cmd%d -rd_menu_left", n + 1, n + 1 ) );
		}
		else if ( !V_strcmp( args[1], "remember" ) )
		{
			s_bWeaponWindow[n] = GetWeaponWindow( n ) != NULL;
			s_iWeaponPicked[n] = pEntry ? pEntry->m_iEquipIndex : -1;
		}
		else if ( !V_strcmp( args[1], "info" ) )
		{
			s_bWeaponInfo[n] = GetWeaponWindow( n ) != NULL && GetWeaponWindow( n )->m_hOverridePanel.Get();
		}
		else if ( !V_strcmp( args[1], "again" ) )
		{
			s_bWeaponWindowAgain[n] = GetWeaponWindow( n ) != NULL && !GetWeaponWindow( n )->m_hOverridePanel.Get() && pEntry;
		}
	}
}

static void ClickGuestPads( float flDelay, const char *szBind )
{
	for ( int n = 1; n < MAX_SPLITSCREEN_PLAYERS; n++ )
		ClickTestPad( flDelay, 1001 + n, szBind );
}

static void SetupPickWeapon()
{
	for ( int n = 0; n < MAX_SPLITSCREEN_PLAYERS; n++ )
	{
		AddTestPad( 1001 + n, n );
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		Briefing( n )->SelectMarine( 0, n, -1 );
		s_iWeaponBefore[n] = s_iWeaponPicked[n] = -1;
		s_bWeaponWindow[n] = s_bWeaponWindowAgain[n] = s_bWeaponInfo[n] = false;
	}
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_weapon first" );
	RD_SplitScreenTest_QueueCommand( 2.0f, "rd_ss_test_weapon button" );
	ClickGuestPads( 2.2f, "+rd_menu_confirm" );
	for ( int i = 0; i < 20; i++ )
		RD_SplitScreenTest_QueueCommand( 3.0f + i * 0.1f, "rd_ss_test_weapon move" );
	RD_SplitScreenTest_QueueCommand( 5.2f, "rd_ss_test_weapon remember" );
	RD_SplitScreenTest_QueueCommand( 5.3f, "jpeg ss_pickweapon_window" );
	ClickGuestPads( 5.6f, "+rd_menu_confirm" );

	// the second time they look at the details of the weapon and go back without choosing
	RD_SplitScreenTest_QueueCommand( 6.8f, "rd_ss_test_weapon button" );
	ClickGuestPads( 7.0f, "+rd_menu_confirm" );
	ClickGuestPads( 7.8f, "+rd_menu_special_1" );
	RD_SplitScreenTest_QueueCommand( 8.4f, "rd_ss_test_weapon info" );
	RD_SplitScreenTest_QueueCommand( 8.5f, "jpeg ss_pickweapon_info" );
	ClickGuestPads( 8.8f, "+rd_menu_back" );
	RD_SplitScreenTest_QueueCommand( 9.4f, "rd_ss_test_weapon again" );
	ClickGuestPads( 9.6f, "+rd_menu_back" );
}

static bool VerifyPickWeapon( CFmtStr &strReason )
{
	TabbedGridDetails *pFirst = GetWeaponWindow( 0 );
	vgui::VPANEL hKeys = vgui::input()->GetFocus();
	bool bKeys = pFirst && hKeys && vgui::ipanel()->HasParent( hKeys, pFirst->GetVPanel() );
	strReason.sprintf( "player 1 has a window %d with the keyboard %d", pFirst ? 1 : 0, bKeys ? 1 : 0 );
	bool bPass = bKeys;
	for ( int n = 1; n < MAX_SPLITSCREEN_PLAYERS; n++ )
	{
		int iNow = Briefing( n )->GetMarineSelectedWeapon( 0, ASW_INVENTORY_SLOT_PRIMARY );
		bool bClosed = !GetWeaponWindow( n );
		CNB_Main_Panel *pBriefing = GetBriefingPanel( n );
		bool bButton = pBriefing && GetControllerFocus( n )->GetFocusPanel() == pBriefing->m_pLobbyRow0->m_pWeaponButton0;
		strReason.AppendFormat( "; %d: window %d, %d picked %d has %d, info %d back %d closed %d button %d", n + 1, s_bWeaponWindow[n] ? 1 : 0,
			s_iWeaponBefore[n], s_iWeaponPicked[n], iNow, s_bWeaponInfo[n] ? 1 : 0, s_bWeaponWindowAgain[n] ? 1 : 0, bClosed ? 1 : 0, bButton ? 1 : 0 );
		bPass &= s_bWeaponInfo[n] && bButton && s_bWeaponWindow[n] && s_iWeaponPicked[n] != -1 && s_iWeaponPicked[n] != s_iWeaponBefore[n] && s_iWeaponPicked[n] == iNow && s_bWeaponWindowAgain[n] && bClosed;
		if ( CNB_Main_Panel *pPanel = GetBriefingPanel( n ) )
		{
			if ( pPanel->m_hSubScreen.Get() )
				pPanel->m_hSubScreen->MarkForDeletion();
		}
	}
	if ( pFirst )
		pFirst->MarkForDeletion();
	return bPass;
}
RD_SPLITSCREEN_CHECK( pickweapon, ASW_GS_BRIEFING, &SetupPickWeapon, 10.4f, &VerifyPickWeapon );

//-----------------------------------------------------------------------------
// The next checks are about the windows with weapons and missions when something else happens at the same time.
//-----------------------------------------------------------------------------
struct WindowState_t
{
	bool bWindow, bInList, bFocusInside, bFocusOnQuestion, bFocusOnButton;
	int nModal, nMark, nPlayers;
	vgui::Panel *pFocus;	// only for comparing
};
static WindowState_t s_WindowStates[10];

static WindowState_t GetWindowState()
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
	WindowState_t state;
	V_memset( &state, 0, sizeof( state ) );

	CControllerFocus *pController = GetControllerFocus( 1 );
	TabbedGridDetails *pWindow = GetWeaponWindow( 1 );
	CNB_Main_Panel *pPanel = GetBriefingPanel( 1 );
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( 1 );
	state.pFocus = pController->GetFocusPanel();
	state.bWindow = pWindow != NULL;
	state.bFocusInside = pWindow && state.pFocus && state.pFocus->HasParent( pWindow->GetVPanel() );
	state.bFocusOnQuestion = state.pFocus && !V_strcmp( state.pFocus->GetName(), "Stay" );
	state.bFocusOnButton = pPanel && state.pFocus && state.pFocus == pPanel->m_pLobbyRow0->m_pWeaponButton0;
	FOR_EACH_VEC( pController->m_FocusAreas, i )
	{
		if ( pWindow && pController->m_FocusAreas[i].hPanel.Get() == pWindow->m_pBackButton && pController->m_FocusAreas[i].bModal )
			state.bInList = true;
	}
	state.nModal = pController->m_iModal;
	state.nMark = pPlayer ? pPlayer->m_nChangingSlot.Get() : -1;
	state.nPlayers = CountLocalPlayers();
	return state;
}

static void DescribeWindowStates( CFmtStr &strReason, int nStates )
{
	strReason.sprintf( "window/in list/focus inside/on question/on button/modal/mark/players:" );
	for ( int i = 0; i < nStates; i++ )
	{
		const WindowState_t &state = s_WindowStates[i];
		strReason.AppendFormat( " %d%d%d%d%d/%d/%d/%d", state.bWindow ? 1 : 0, state.bInList ? 1 : 0, state.bFocusInside ? 1 : 0,
			state.bFocusOnQuestion ? 1 : 0, state.bFocusOnButton ? 1 : 0, state.nModal, state.nMark, state.nPlayers );
	}
}

// the second player looks at another weapon than the one under the mouse of the first player
static void MoveMouseOverWeapon()
{
	TabbedGridDetails *pWindow = GetWeaponWindow( 1 );
	TGD_Grid *pGrid = pWindow && pWindow->m_hCurrentTab ? pWindow->m_hCurrentTab->m_pGrid : NULL;
	if ( !pGrid || pGrid->m_Entries.Count() < 2 )
		return;

	TGD_Entry *pEntry = pGrid->m_Entries[pGrid->m_Entries[0]->m_pFocusHolder->HasFocus() ? 1 : 0];
	int x = pEntry->GetWide() / 2, y = pEntry->GetTall() / 2;
	pEntry->LocalToScreen( x, y );
	extern vgui::IInputInternal *g_InputInternal;
	g_InputInternal->InternalCursorMoved( x, y );
}

CON_COMMAND_F( rd_ss_test_window, "<open [player], close, remember n, layout, mouse or section>", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	int nSlot = !V_strcmp( args[1], "open" ) && args.ArgC() > 2 ? clamp( atoi( args[2] ) - 1, 0, MAX_SPLITSCREEN_PLAYERS - 1 ) : 1;
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( nSlot );
	CNB_Main_Panel *pPanel = GetBriefingPanel( nSlot );
	TabbedGridDetails *pWindow = GetWeaponWindow( nSlot );
	if ( !V_strcmp( args[1], "open" ) && pPanel )
	{
		if ( nSlot != 0 )
		{
			GetControllerFocus( nSlot )->SetControllerMode( true );
			GetControllerFocus( nSlot )->SetFocusPanel( pPanel->m_pLobbyRow0->m_pWeaponButton0 );
		}
		pPanel->ChangeWeapon( 0, ASW_INVENTORY_SLOT_PRIMARY );
	}
	else if ( !V_strcmp( args[1], "close" ) && pWindow )
	{
		pWindow->MarkForDeletion();
	}
	else if ( !V_strcmp( args[1], "remember" ) )
	{
		s_WindowStates[clamp( atoi( args[2] ), 0, NELEMS( s_WindowStates ) - 1 )] = GetWindowState();
	}
	else if ( !V_strcmp( args[1], "layout" ) && pWindow && pWindow->m_hCurrentTab )
	{
		pWindow->m_hCurrentTab->m_pGrid->InvalidateLayout();
	}
	else if ( !V_strcmp( args[1], "mouse" ) )
	{
		MoveMouseOverWeapon();
	}
	else if ( !V_strcmp( args[1], "section" ) )
	{
		TabbedGridDetails *pMissions = dynamic_cast<TabbedGridDetails *>( BaseModUI::CBaseModPanel::GetSingleton().GetWindow( BaseModUI::WT_MISSIONCHOOSER ) );
		for ( int i = 0; pMissions && i < pMissions->m_Tabs.Count(); i++ )
		{
			TGD_Grid *pGrid = pMissions->m_Tabs[i]->m_pGrid;
			if ( pMissions->m_Tabs[i] == pMissions->m_hCurrentTab.Get() || !pGrid || !pGrid->m_Entries.Count() )
				continue;
			GetControllerFocus( 1 )->SetFocusPanel( pGrid->m_Entries[0]->m_pFocusHolder );
			break;
		}
	}
}

static void SetupWindowCheck()
{
	V_memset( s_WindowStates, 0, sizeof( s_WindowStates ) );
	AddTestPad( 1002, 1 );
	// the ones that these players would get for a mission, so that later checks don't start it with more marines
	static const int s_iProfiles[] = { 3, 1 };
	for ( int n = 0; n < NELEMS( s_iProfiles ); n++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( n );
		Briefing( n )->SelectMarine( 0, s_iProfiles[n], -1 );
	}
}

//-----------------------------------------------------------------------------
// pickmark: closing the window of a guest ends their mark, not the one of the first player, whose mouse doesn't choose for guests
//-----------------------------------------------------------------------------
static void SetupPickMark()
{
	SetupWindowCheck();
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_window open 1" );
	RD_SplitScreenTest_QueueCommand( 1.6f, "rd_ss_test_window open 2" );
	RD_SplitScreenTest_QueueCommand( 2.6f, "rd_ss_test_window remember 0" );
	for ( int i = 0; i < 10; i++ )
		RD_SplitScreenTest_QueueCommand( 2.7f + i * 0.05f, "rd_ss_test_window mouse" );
	RD_SplitScreenTest_QueueCommand( 3.3f, "rd_ss_test_window remember 1" );
	RD_SplitScreenTest_QueueCommand( 3.4f, "rd_ss_test_window close" );
}

static bool VerifyPickMark( CFmtStr &strReason )
{
	s_WindowStates[2] = GetWindowState();
	C_ASW_Player *pFirst = C_ASW_Player::GetLocalASWPlayer( 0 );
	int nFirstMark = pFirst ? pFirst->m_nChangingSlot.Get() : -1;
	bool bSameFocus = s_WindowStates[0].bFocusInside && s_WindowStates[0].pFocus == s_WindowStates[1].pFocus;
	DescribeWindowStates( strReason, 3 );
	strReason.AppendFormat( "; mark of player 1 %d, same weapon with the mouse over another %d", nFirstMark, bSameFocus ? 1 : 0 );
	if ( TabbedGridDetails *pWindow = GetWeaponWindow( 0 ) )
		pWindow->MarkForDeletion();
	return bSameFocus && s_WindowStates[0].nMark == 2 && s_WindowStates[2].nMark == 0 && nFirstMark == 2;
}
RD_SPLITSCREEN_CHECK( pickmark, ASW_GS_BRIEFING, &SetupPickMark, 4.6f, &VerifyPickMark );

//-----------------------------------------------------------------------------
// pickmenu: a window that opens while the menu of the game is open works after the menu closes, and leaves nothing behind
//-----------------------------------------------------------------------------
static void SetupPickMenu()
{
	SetupWindowCheck();
	s_WindowStates[5] = GetWindowState();

	// the window gets its layout while the menu is open
	RD_SplitScreenTest_QueueCommand( 1.0f, "cmd1 gameui_activate" );
	RD_SplitScreenTest_QueueCommand( 2.0f, "rd_ss_test_window open 2" );
	RD_SplitScreenTest_QueueCommand( 3.5f, "gameui_hide;unpause" );
	RD_SplitScreenTest_QueueCommand( 4.5f, "rd_ss_test_window remember 0" );
	ClickTestPad( 4.6f, 1002, "+rd_menu_left" );
	RD_SplitScreenTest_QueueCommand( 5.2f, "rd_ss_test_window remember 1" );
	RD_SplitScreenTest_QueueCommand( 5.3f, "rd_ss_test_window close" );
	RD_SplitScreenTest_QueueCommand( 6.3f, "rd_ss_test_window remember 2" );

	// the menu closes before the window gets its layout
	RD_SplitScreenTest_QueueCommand( 6.5f, "cmd1 gameui_activate" );
	RD_SplitScreenTest_QueueCommand( 7.5f, "rd_ss_test_window open 2;gameui_hide;unpause" );
	RD_SplitScreenTest_QueueCommand( 8.5f, "rd_ss_test_window remember 3" );
	RD_SplitScreenTest_QueueCommand( 8.6f, "rd_ss_test_window close" );
}

static bool VerifyPickMenu( CFmtStr &strReason )
{
	s_WindowStates[4] = GetWindowState();
	DescribeWindowStates( strReason, 6 );
	bool bPass = s_WindowStates[0].pFocus != s_WindowStates[1].pFocus;
	for ( int i = 0; i < 5; i++ )
	{
		const WindowState_t &state = s_WindowStates[i];
		if ( i == 2 || i == 4 )
			bPass &= !state.bWindow && state.nModal == s_WindowStates[5].nModal;
		else
			bPass &= state.bWindow && state.bInList && state.bFocusInside;
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( pickmenu, ASW_GS_BRIEFING, &SetupPickMenu, 9.8f, &VerifyPickMenu );

//-----------------------------------------------------------------------------
// picksection: the window with missions of a guest is in their part of the screen and shows only the section with the selected mission
//-----------------------------------------------------------------------------
static void SetupPickSection()
{
	AddTestPad( 1002, 1 );
	GetControllerFocus( 1 )->SetControllerMode( true );
	RD_SplitScreenTest_QueueCommand( 0.2f, "cmd2 asw_mission_chooser callvote" );
	RD_SplitScreenTest_QueueCommand( 2.0f, "rd_ss_test_window section" );
	RD_SplitScreenTest_QueueCommand( 3.0f, "jpeg ss_picksection_window" );
}

static bool VerifyPickSection( CFmtStr &strReason )
{
	TabbedGridDetails *pMissions = dynamic_cast<TabbedGridDetails *>( BaseModUI::CBaseModPanel::GetSingleton().GetWindow( BaseModUI::WT_MISSIONCHOOSER ) );
	int nSelected = -1, nCurrent = -1, nDetails = 0;
	vgui::Panel *pFocus = GetControllerFocus( 1 )->GetFocusPanel();
	for ( int i = 0; pMissions && i < pMissions->m_Tabs.Count(); i++ )
	{
		TGD_Tab *pTab = pMissions->m_Tabs[i];
		if ( pFocus && pTab->m_pGrid && pFocus->HasParent( pTab->m_pGrid->GetVPanel() ) )
			nSelected = i;
		if ( pTab == pMissions->m_hCurrentTab.Get() )
			nCurrent = i;
		if ( pTab->m_pDetails && pTab->m_pDetails->IsVisible() )
			nDetails++;
	}
	int x = -1, y = -1, nBriefingX = -2, nBriefingY = -2;
	CNB_Main_Panel *pBriefing = GetBriefingPanel( 1 );
	if ( pMissions && pBriefing )
	{
		vgui::ipanel()->GetAbsPos( pMissions->GetVPanel(), x, y );
		vgui::ipanel()->GetAbsPos( pBriefing->GetVPanel(), nBriefingX, nBriefingY );
	}

	strReason.sprintf( "window of player %d, at %d %d, briefing at %d %d, selected section %d, current section %d, visible details %d",
		pMissions ? pMissions->m_nOpenSlot + 1 : 0, x, y, nBriefingX, nBriefingY, nSelected, nCurrent, nDetails );
	engine->ClientCmd_Unrestricted( "cmd2 asw_mission_chooser exit" );
	return pMissions && pMissions->m_nOpenSlot == 1 && x == nBriefingX && y == nBriefingY && nSelected > 0 && nSelected == nCurrent && nDetails == 1;
}
RD_SPLITSCREEN_CHECK( picksection, ASW_GS_BRIEFING, &SetupPickSection, 3.5f, &VerifyPickSection );

//-----------------------------------------------------------------------------
// pickreopen: the window of a guest opens again when others leave, and doesn't take the controller from the question about leaving
//-----------------------------------------------------------------------------
static void SetupPickReopen()
{
	SetupWindowCheck();
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_window open 2" );
	RD_SplitScreenTest_QueueCommand( 2.5f, "rd_ss_test_leave 4" );
	RD_SplitScreenTest_QueueCommand( 5.5f, "rd_ss_test_window remember 0" );
	ClickTestPad( 5.6f, 1002, "+rd_menu_back" );
	RD_SplitScreenTest_QueueCommand( 6.6f, "rd_ss_test_window remember 1" );

	RD_SplitScreenTest_QueueCommand( 6.7f, "rd_ss_test_window open 2" );
	ClickTestPad( 7.7f, 1002, "gameui_activate" );
	RD_SplitScreenTest_QueueCommand( 8.5f, "rd_ss_test_window remember 2" );
	RD_SplitScreenTest_QueueCommand( 8.6f, "rd_ss_test_window layout" );
	RD_SplitScreenTest_QueueCommand( 9.1f, "rd_ss_test_window remember 3" );
	RD_SplitScreenTest_QueueCommand( 9.2f, "rd_ss_test_leave 3" );
	RD_SplitScreenTest_QueueCommand( 12.2f, "rd_ss_test_window remember 4" );
	RD_SplitScreenTest_QueueCommand( 12.3f, "jpeg ss_pickreopen_question" );
	ClickTestPad( 12.6f, 1002, "+rd_menu_confirm" );
	RD_SplitScreenTest_QueueCommand( 13.6f, "rd_ss_test_window remember 5" );
	ClickTestPad( 13.7f, 1002, "+rd_menu_back" );
}

static bool VerifyPickReopen( CFmtStr &strReason )
{
	s_WindowStates[6] = GetWindowState();
	DescribeWindowStates( strReason, 7 );
	const WindowState_t *s = s_WindowStates;
	bool bFirst = s[0].bWindow && s[0].bInList && s[0].bFocusInside && s[0].nMark == 2 && s[0].nPlayers == 3 && !s[1].bWindow && s[1].bFocusOnButton && s[1].nMark == 0;
	bool bQuestion = s[2].bFocusOnQuestion && s[3].bFocusOnQuestion && s[4].bFocusOnQuestion && s[4].bWindow;
	bool bSecond = s[5].bWindow && s[5].bInList && s[5].bFocusInside && s[5].nPlayers == 2 && !s[6].bWindow && s[6].bFocusOnButton;
	strReason.AppendFormat( "; after leaving %d, question %d, after the question %d", bFirst ? 1 : 0, bQuestion ? 1 : 0, bSecond ? 1 : 0 );
	return bFirst && bQuestion && bSecond;
}
RD_SPLITSCREEN_CHECK( pickreopen, ASW_GS_BRIEFING, &SetupPickReopen, 14.8f, &VerifyPickReopen );

//-----------------------------------------------------------------------------
// leavewindows: a guest who left has no windows, and a new one gets them again
//-----------------------------------------------------------------------------
static bool VerifyLeaveWindows( CFmtStr &strReason )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
	bool bWindow = GetClientModeASW()->m_hBriefingFrame.Get() != NULL;
	bool bLaunched = GetClientModeASW()->m_bLaunchedBriefing;
	strReason.sprintf( "%d players, window of player 2 %d, already opened %d", CountLocalPlayers(), bWindow ? 1 : 0, bLaunched ? 1 : 0 );
	return CountLocalPlayers() == 1 && !bWindow && !bLaunched;
}
RD_SPLITSCREEN_CHECK( leavewindows, ASW_GS_BRIEFING, &SetupLeave, 3.0f, &VerifyLeaveWindows );

//-----------------------------------------------------------------------------
// promotion: closing the promotion window of a guest doesn't break the controllers, and guests have no button for it
//-----------------------------------------------------------------------------
static int s_nPromotionScopes[2];
static bool s_bPromotionButtons[2];

CON_COMMAND_F( rd_ss_test_promotion, "<open or close>: the promotion window of the second player", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	CNB_Main_Panel *pPanels[2] = { GetBriefingPanel( 0 ), GetBriefingPanel( 1 ) };
	if ( !pPanels[0] || !pPanels[1] )
		return;

	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
	if ( !V_strcmp( args[1], "open" ) )
	{
		pPanels[1]->ShowPromotionPanel();
		return;
	}

	for ( int i = 0; i < 2; i++ )
	{
		s_nPromotionScopes[i] = GetControllerFocus( i )->m_iModalScope;
		s_bPromotionButtons[i] = pPanels[i]->m_pPromotionButton->IsVisible();
	}
	if ( pPanels[1]->m_hSubScreen.Get() )
		pPanels[1]->m_hSubScreen->OnCommand( "BackButton" );
}

static int s_iOldExperience;

static void SetupPromotion()
{
	s_nPromotionScopes[0] = s_nPromotionScopes[1] = -1;
	// guests have the experience of the first player. This is only in memory, and the first player doesn't accept the promotion.
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( 0 );
	s_iOldExperience = pPlayer->m_iExperience;
	pPlayer->m_iExperience = 100000000;
	RD_SplitScreenTest_QueueCommand( 0.3f, "rd_ss_test_promotion open" );
	RD_SplitScreenTest_QueueCommand( 0.8f, "rd_ss_test_promotion close" );
}

static bool VerifyPromotion( CFmtStr &strReason )
{
	C_ASW_Player::GetLocalASWPlayer( 0 )->m_iExperience = s_iOldExperience;
	int nScopes[2] = { GetControllerFocus( 0 )->m_iModalScope, GetControllerFocus( 1 )->m_iModalScope };
	strReason.sprintf( "scopes with the window %d %d, after it %d %d, buttons %d %d", s_nPromotionScopes[0], s_nPromotionScopes[1], nScopes[0], nScopes[1], s_bPromotionButtons[0] ? 1 : 0, s_bPromotionButtons[1] ? 1 : 0 );
	// the next checks use the same briefing
	GetControllerFocus( 0 )->m_iModalScope = GetControllerFocus( 1 )->m_iModalScope = 0;
	return s_nPromotionScopes[0] == 0 && s_nPromotionScopes[1] == 1 && !nScopes[0] && !nScopes[1] && s_bPromotionButtons[0] && !s_bPromotionButtons[1];
}
RD_SPLITSCREEN_CHECK( promotion, ASW_GS_BRIEFING, &SetupPromotion, 1.5f, &VerifyPromotion );

//-----------------------------------------------------------------------------
// tooltips: every player has their own tooltip
//-----------------------------------------------------------------------------
static bool VerifyTooltips( CFmtStr &strReason )
{
	vgui::Panel *pParents[2];
	for ( int i = 0; i < 2; i++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		pParents[i] = GetClientMode()->GetViewport();
		BriefingTooltip::EnsureParent( pParents[i] );
	}

	bool bOwn[2];
	for ( int i = 0; i < 2; i++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		bOwn[i] = g_hBriefingTooltip.Get() && g_hBriefingTooltip->GetParent() == pParents[i];
	}

	BriefingTooltip::Free( pParents[1] );
	bool bFirstStayed = g_hBriefingTooltip.Get() != NULL;
	BriefingTooltip::Free( pParents[0] );
	strReason.sprintf( "own tooltip: player 1 %d, player 2 %d, player 1 kept it %d", bOwn[0] ? 1 : 0, bOwn[1] ? 1 : 0, bFirstStayed ? 1 : 0 );
	return bOwn[0] && bOwn[1] && bFirstStayed;
}
RD_SPLITSCREEN_CHECK( tooltips, ASW_GS_INGAME, NULL, 0.5f, &VerifyTooltips );

//-----------------------------------------------------------------------------
// resultsleave: when a guest leaves during the results, the first player keeps the tooltip. The server part ends the mission.
//-----------------------------------------------------------------------------
static MissionCompletePanel *GetResultsPanel( int nSlot );
static vgui::DHANDLE<BriefingTooltip> s_hResultTooltips[2];
static bool s_bHadResultTooltips;

CON_COMMAND_F( rd_ss_test_remember_tooltips, "remember the tooltips of the first two players", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	for ( int i = 0; i < 2; i++ )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		s_hResultTooltips[i] = g_hBriefingTooltip.Get();
	}
	s_bHadResultTooltips = GetResultsPanel( 0 ) && GetResultsPanel( 1 ) && s_hResultTooltips[0].Get() && s_hResultTooltips[1].Get();
}

static void SetupResultsLeave()
{
	s_bHadResultTooltips = false;
	RD_SplitScreenTest_QueueCommand( 8.0f, "rd_ss_test_remember_tooltips" );
	RD_SplitScreenTest_QueueCommand( 8.2f, "rd_ss_test_leave 2" );
}

static bool VerifyResultsLeave( CFmtStr &strReason )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	bool bKept = g_hBriefingTooltip.Get() && g_hBriefingTooltip.Get() == s_hResultTooltips[0].Get();
	bool bGuestGone = !s_hResultTooltips[1].Get();
	strReason.sprintf( "%d players, both had a tooltip %d, player 1 kept it %d, the one of player 2 is gone %d", CountLocalPlayers(), s_bHadResultTooltips ? 1 : 0, bKept ? 1 : 0, bGuestGone ? 1 : 0 );
	return CountLocalPlayers() == 1 && s_bHadResultTooltips && bKept && bGuestGone;
}
RD_SPLITSCREEN_CHECK( resultsleave, ASW_GS_INGAME, &SetupResultsLeave, 10.5f, &VerifyResultsLeave );

//-----------------------------------------------------------------------------
// leavesounds: the sounds of the place where a guest was end when they leave, and the others hear theirs
//-----------------------------------------------------------------------------
extern int RD_SplitScreenTest_CountLoops( int nSlot );
static int s_nLoopsBefore[2];

CON_COMMAND_F( rd_ss_test_remember_loops, "remember the number of sounds around the first two players", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	s_nLoopsBefore[0] = RD_SplitScreenTest_CountLoops( 0 );
	s_nLoopsBefore[1] = RD_SplitScreenTest_CountLoops( 1 );
}

static void SetupLeaveSounds()
{
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_remember_loops" );
	RD_SplitScreenTest_QueueCommand( 1.7f, "rd_ss_test_leave 2" );
}

static bool VerifyLeaveSounds( CFmtStr &strReason )
{
	int nLoops[2] = { RD_SplitScreenTest_CountLoops( 0 ), RD_SplitScreenTest_CountLoops( 1 ) };
	strReason.sprintf( "%d players, sounds of player 1 %d -> %d, player 2 %d -> %d", CountLocalPlayers(), s_nLoopsBefore[0], nLoops[0], s_nLoopsBefore[1], nLoops[1] );
	return CountLocalPlayers() == 1 && s_nLoopsBefore[0] > 0 && nLoops[0] == s_nLoopsBefore[0] && s_nLoopsBefore[1] > 0 && nLoops[1] == 0;
}
RD_SPLITSCREEN_CHECK( leavesounds, ASW_GS_INGAME, &SetupLeaveSounds, 3.5f, &VerifyLeaveSounds );

//-----------------------------------------------------------------------------
// aimstep: finding a point on the screen doesn't turn the crosshair of a controller
//-----------------------------------------------------------------------------
static void SetupAimStep()
{
	RD_SplitScreenTest_SetFakeAxes( 1, 0, 0, 0, 1 );
}

static bool VerifyAimStep( CFmtStr &strReason )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
	ASWPerUserInput_t &user = ASWInput()->GetASWPerUser();
	float flOldYaw = user.m_flLastJoypadYaw;
	user.m_flLastJoypadYaw = 200.0f;
	Vector vecScreen;
	for ( int i = 0; i < 20; i++ )
		ASWInput()->WorldToScreen( C_ASW_Player::GetLocalASWPlayer( 1 )->GetAbsOrigin(), vecScreen );
	float flYaw = user.m_flLastJoypadYaw;
	user.m_flLastJoypadYaw = flOldYaw;
	strReason.sprintf( "direction 200 -> %.1f", flYaw );
	return flYaw == 200.0f;
}
RD_SPLITSCREEN_CHECK( aimstep, ASW_GS_INGAME, &SetupAimStep, 0.5f, &VerifyAimStep );

//-----------------------------------------------------------------------------
// nocommander: the server part kills a marine whose player left the game, and the game goes on
//-----------------------------------------------------------------------------
static bool VerifyNoCommander( CFmtStr &strReason )
{
	strReason.sprintf( "in game %d", engine->IsInGame() ? 1 : 0 );
	return engine->IsInGame();
}
RD_SPLITSCREEN_CHECK( nocommander, ASW_GS_INGAME, NULL, 2.0f, &VerifyNoCommander );

//-----------------------------------------------------------------------------
// shiftstep: finding a point on the screen doesn't move the camera shift
//-----------------------------------------------------------------------------
static bool VerifyShiftStep( CFmtStr &strReason )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	ASWPerUserInput_t &user = ASWInput()->GetASWPerUser();
	float flOldShift = user.m_fShiftFraction;
	user.m_fShiftFraction = 0.5f;
	Vector vecScreen;
	for ( int i = 0; i < 20; i++ )
		ASWInput()->WorldToScreen( C_ASW_Player::GetLocalASWPlayer( 0 )->GetAbsOrigin(), vecScreen );
	float flShift = user.m_fShiftFraction;
	user.m_fShiftFraction = flOldShift;
	strReason.sprintf( "shift 0.5 -> %.3f", flShift );
	return flShift == 0.5f;
}
RD_SPLITSCREEN_CHECK( shiftstep, ASW_GS_INGAME, NULL, 0.5f, &VerifyShiftStep );
#endif

//-----------------------------------------------------------------------------
// guests: names, weapons and identity are their own, and weapons of the first player don't change
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static int s_iGuestProfile, s_iOldEquip, s_iNewEquip;
static bool s_bSaveBefore;

static C_ASW_Marine_Resource *GetFirstMarineResource( int nSlot, int *pIndex = NULL )
{
	for ( int i = 0; i < ASWGameResource()->GetMaxMarineResources(); i++ )
	{
		C_ASW_Marine_Resource *pMR = ASWGameResource()->GetMarineResource( i );
		if ( !pMR || pMR->GetCommander() != C_ASW_Player::GetLocalASWPlayer( nSlot ) )
			continue;
		if ( pIndex )
			*pIndex = i;
		return pMR;
	}
	return NULL;
}

// the name in the engine, without the text filter and without the number from rd_add_index_to_name
static CUtlString GetEngineName( int nSlot )
{
	player_info_t info;
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( nSlot );
	return pPlayer && engine->GetPlayerInfo( pPlayer->entindex(), &info ) ? info.name : "";
}

static bool HasGuestName( int nSlot )
{
	char szName[MAX_PLAYER_NAME_LENGTH];
	RD_GetGuestName( GetEngineName( 0 ), nSlot, szName, sizeof( szName ) );
	return !V_strcmp( GetEngineName( nSlot ), szName );
}

static void SetupGuests()
{
	s_iGuestProfile = -1;
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
	C_ASW_Player::GetLocalASWPlayer( 1 )->RosterSelectMarine( 0 );
	RD_SplitScreenTest_QueueCommand( 1.5f, "rd_ss_test_change_weapon" );
}

CON_COMMAND_F( rd_ss_test_change_weapon, "the second player chooses another weapon", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	int iIndex;
	C_ASW_Marine_Resource *pMR = GetFirstMarineResource( 1, &iIndex );
	if ( !pMR )
		return;

	s_iGuestProfile = pMR->GetProfileIndex();
	s_iOldEquip = RD_GetDefaultEquip( 0, s_iGuestProfile, ASW_INVENTORY_SLOT_PRIMARY );
	s_iNewEquip = pMR->m_iWeaponsInSlots[ASW_INVENTORY_SLOT_PRIMARY] == ASW_EQUIP_RIFLE ? ASW_EQUIP_SHOTGUN : ASW_EQUIP_RIFLE;
	s_bSaveBefore = ASWGameRules()->m_bShouldSaveChangedLoadout;
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 1 );
	C_ASW_Player::GetLocalASWPlayer( 1 )->LoadoutSelectEquip( iIndex, ASW_INVENTORY_SLOT_PRIMARY, s_iNewEquip, k_SteamItemInstanceIDInvalid );
}

static bool VerifyGuests( CFmtStr &strReason )
{
	if ( CountLocalPlayers() != 4 || s_iGuestProfile == -1 || !GetFirstMarineResource( 1 ) )
	{
		strReason.sprintf( "%d players, profile %d", CountLocalPlayers(), s_iGuestProfile );
		return false;
	}

	int iFirst = RD_GetDefaultEquip( 0, s_iGuestProfile, ASW_INVENTORY_SLOT_PRIMARY );
	int iGuest = RD_GetDefaultEquip( 1, s_iGuestProfile, ASW_INVENTORY_SLOT_PRIMARY );
	int iOther = RD_GetDefaultEquip( 2, s_iGuestProfile, ASW_INVENTORY_SLOT_PRIMARY );
	int iCarried = GetFirstMarineResource( 1 )->m_iWeaponsInSlots[ASW_INVENTORY_SLOT_PRIMARY];
	bool bSave = ASWGameRules()->m_bShouldSaveChangedLoadout;
	bool bPass = iFirst == s_iOldEquip && iGuest == s_iNewEquip && iOther == s_iOldEquip && iCarried == s_iNewEquip && bSave == s_bSaveBefore;
	strReason.sprintf( "weapon %d -> %d: player 1 %d, player 2 %d (carries %d), player 3 %d, save %d (%d)", s_iOldEquip, s_iNewEquip, iFirst, iGuest, iCarried, iOther, bSave ? 1 : 0, s_bSaveBefore ? 1 : 0 );

	for ( int i = 0; i < 4; i++ )
	{
		C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( i );
		bPass &= pPlayer->GetLevel() == C_ASW_Player::GetLocalASWPlayer( 0 )->GetLevel() && pPlayer->GetExperience() >= 0 && pPlayer->HasFullyJoined();
		if ( i > 0 )
			bPass &= HasGuestName( i );
		strReason.AppendFormat( "; %s, level %d, joined %d", pPlayer->GetPlayerName(), pPlayer->GetLevel(), pPlayer->HasFullyJoined() ? 1 : 0 );
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( guests, ASW_GS_BRIEFING, &SetupGuests, 4.0f, &VerifyGuests );
#else
static bool VerifyGuests( CFmtStr &strReason )
{
	CUtlVector<CUtlString> IDs;
	bool bPass = true;
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CASW_Player *pPlayer = ToASW_Player( UTIL_PlayerByIndex( i ) );
		if ( !pPlayer )
			continue;
		CUtlString strID = pPlayer->GetASWNetworkID();
		bPass &= IDs.Find( strID ) == IDs.InvalidIndex();
		// only what the IDs end with, because the rest is about the user's account
		strReason.AppendFormat( "player %d is %s, ID ends with \"%s\"; ", i, bPass ? "different" : "the same as somebody", strchr( strID.Get(), '#' ) ? strchr( strID.Get(), '#' ) : "" );
		IDs.AddToTail( strID );
	}
	return bPass && IDs.Count() == 4;
}
RD_SPLITSCREEN_CHECK( guests, ASW_GS_BRIEFING, NULL, 4.0f, &VerifyGuests );
#endif

//-----------------------------------------------------------------------------
// guestnames: names with quotes and control characters, long names, and names on a server that adds numbers to them
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static void SetupGuestNames()
{
	engine->ClientCmd_Unrestricted( "rd_add_index_to_name 1" );
}

static bool VerifyGuestNames( CFmtStr &strReason )
{
	engine->ClientCmd_Unrestricted( "rd_add_index_to_name 0" );

	static const char *const s_szNames[][2] =
	{
		{ "Player", "Player (2)" },
		{ "a\"b\nc\x7F" "d", "a'b c d (2)" },
		{ "abcdefghijklmnopqrstuvwxyz12345", "abcdefghijklmnopqrstuvwxyz1 (2)" },
		{ "abcdefghijklmnopqrstuvwxyz\xC4\x8D" "123", "abcdefghijklmnopqrstuvwxyz (2)" },	// the letter doesn't fit whole
	};
	bool bPass = CountLocalPlayers() == 4;
	for ( int i = 0; i < NELEMS( s_szNames ); i++ )
	{
		char szName[MAX_PLAYER_NAME_LENGTH];
		RD_GetGuestName( s_szNames[i][0], 1, szName, sizeof( szName ) );
		if ( !V_strcmp( szName, s_szNames[i][1] ) )
			continue;
		bPass = false;
		strReason.AppendFormat( "\"%s\" (expected \"%s\"); ", szName, s_szNames[i][1] );
	}

	for ( int i = 1; i < 4; i++ )
	{
		bPass &= HasGuestName( i );
		strReason.AppendFormat( "player %d has %s name; ", i + 1, HasGuestName( i ) ? "the right" : "a wrong" );
	}
	return bPass;
}
RD_SPLITSCREEN_CHECK( guestnames, ASW_GS_BRIEFING, &SetupGuestNames, 4.0f, &VerifyGuestNames );
#else
static CUtlString s_strChangedName;

static void SetupGuestNames()
{
	s_strChangedName = "";
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CASW_Player *pPlayer = ToASW_Player( UTIL_PlayerByIndex( i ) );
		if ( !pPlayer || !pPlayer->IsSplitScreenPlayer() )
			continue;

		// the client gives the guest the right name again
		pPlayer->ChangeName( "ss \"a\"\nb" );
		s_strChangedName = pPlayer->GetPlayerName();
		return;
	}
}

static bool VerifyGuestNames( CFmtStr &strReason )
{
	strReason.sprintf( "the changed name is <%s>", s_strChangedName.Get() );
	return V_strstr( s_strChangedName, "ss 'a' b" ) != NULL;
}
RD_SPLITSCREEN_CHECK( guestnames, ASW_GS_BRIEFING, &SetupGuestNames, 4.0f, &VerifyGuestNames );
#endif

//-----------------------------------------------------------------------------
// bounds: an index that no entity can have finds nothing, and the others still find their entity
//-----------------------------------------------------------------------------
static bool IsNetworkIndex( int iEntity )
{
	return iEntity >= 0 && iEntity < MAX_EDICTS;
}

static bool IsEntityIndex( int iEntity )
{
	return iEntity >= 0 && iEntity < NUM_ENT_ENTRIES;
}

#ifdef CLIENT_DLL
static bool VerifyBounds( CFmtStr &strReason )
{
	CClientEntityList &list = ClientEntityList();
	int nEntities = 0, nWrong = 0, nHandles = 0, nNetworkables = 0;
	for ( int i = -4; i < NUM_ENT_ENTRIES + 4; i++ )
	{
		if ( IsNetworkIndex( i ) )
			continue;
		nEntities += !IsEntityIndex( i ) && list.GetBaseEntity( i );
		nHandles += list.GetNetworkableHandle( i ).IsValid();
		nNetworkables += list.GetClientNetworkable( i ) != NULL;
	}

	int nFound = 0, nClientOnly = 0;
	for ( C_BaseEntity *pEnt = list.FirstBaseEntity(); pEnt; pEnt = list.NextBaseEntity( pEnt ) )
	{
		nFound++;
		if ( !IsNetworkIndex( pEnt->entindex() ) )
		{
			// the sound system finds the entity in the same way
			nClientOnly++;
			nWrong += list.GetBaseEntity( pEnt->GetSoundSourceIndex() ) != pEnt;
			continue;
		}
		nWrong += list.GetBaseEntity( pEnt->entindex() ) != pEnt || !list.GetNetworkableHandle( pEnt->entindex() ).IsValid() || !list.GetClientNetworkable( pEnt->entindex() );
	}
	strReason.sprintf( "bad indices found %d entities, %d handles, %d networkables; %d of %d good indices are wrong, %d of them are only on the client", nEntities, nHandles, nNetworkables, nWrong, nFound, nClientOnly );
	return !nEntities && !nHandles && !nNetworkables && !nWrong && nClientOnly > 0 && nFound > nClientOnly;
}
#else
static bool VerifyBounds( CFmtStr &strReason )
{
	int nInstances = 0, nEntities = 0, nHandles = 0;
	for ( int i = -4; i < NUM_ENT_ENTRIES + 4; i++ )
	{
		if ( IsNetworkIndex( i ) )
			continue;
		nInstances += CBaseEntity::Instance( i ) != NULL;
		nEntities += !IsEntityIndex( i ) && gEntList.LookupEntityByNetworkIndex( i );
		nHandles += gEntList.GetNetworkableHandle( i ).IsValid();
	}

	int nFound = 0, nWrong = 0, nWeapons = 0;
	for ( CBaseEntity *pEnt = gEntList.FirstEnt(); pEnt; pEnt = gEntList.NextEnt( pEnt ) )
	{
		if ( CBaseCombatCharacter *pCharacter = pEnt->MyCombatCharacterPointer() )
			nWeapons += pCharacter->GetWeapon( -1 ) || pCharacter->GetWeapon( MAX_WEAPONS );
		if ( !pEnt->edict() )
			continue;
		nFound++;
		nWrong += CBaseEntity::Instance( pEnt->entindex() ) != pEnt || gEntList.LookupEntityByNetworkIndex( pEnt->entindex() ) != pEnt || !gEntList.GetNetworkableHandle( pEnt->entindex() ).IsValid();
	}
	strReason.sprintf( "bad indices found %d instances, %d entities, %d handles, %d weapons; %d of %d good indices are wrong", nInstances, nEntities, nHandles, nWeapons, nWrong, nFound );
	return !nInstances && !nEntities && !nHandles && !nWeapons && !nWrong && nFound > 0 && CBaseEntity::Instance( 0 ) == GetWorldEntity();
}
#endif
RD_SPLITSCREEN_CHECK( bounds, ASW_GS_INGAME, NULL, 2.0f, &VerifyBounds );

//-----------------------------------------------------------------------------
// badcommands: values that only a modified client sends don't get past the server, and a promotion always has an XP scale
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static bool VerifyBadCommands( CFmtStr &strReason )
{
	// this is only in memory
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( 0 );
	int iOldPromotion = pPlayer->m_iPromotion;
	pPlayer->m_iPromotion = ASW_PROMOTION_CAP + 1;
	int iHigh = pPlayer->GetPromotion();
	pPlayer->m_iPromotion = -1;
	int iLow = pPlayer->GetPromotion();
	pPlayer->m_iPromotion = iOldPromotion;

	strReason.sprintf( "promotions %d and -1 are used as %d and %d", ASW_PROMOTION_CAP + 1, iHigh, iLow );
	return iHigh == ASW_PROMOTION_CAP && iLow == 0;
}
#else
static int SendPromotion( CASW_Player *pPlayer, int iPromotion )
{
	KeyValues::AutoDelete pKV{ "XPUpdate" };
	pKV->SetInt( "xp", pPlayer->GetExperience() );
	pKV->SetInt( "pro", iPromotion );
	ASWGameRules()->ClientCommandKeyValues( pPlayer->edict(), pKV );
	return pPlayer->GetPromotion();
}

// is the server ready to receive this many bytes?
static bool AcceptsInventoryCommand( CASW_Player *pPlayer, int nSize )
{
	const int iCommand = INT_MAX;
	int nCommands = pPlayer->m_InventoryCommands.Count();

	KeyValues::AutoDelete pInit{ "InvCmdInit" };
	pInit->SetInt( "e", INVCMD_PLAYER_EQUIPS );
	pInit->SetInt( "p", iCommand );
	pInit->SetInt( "s", nSize );
	for ( int i = 0; i < RD_NUM_STEAM_INVENTORY_EQUIP_SLOTS_PLAYER; i++ )
	{
		KeyValues *pArg = new KeyValues( "a" );
		pArg->SetInt( NULL, -1 );
		pInit->AddSubKey( pArg );
	}
	pPlayer->HandleInventoryCommandInit( pInit );
	bool bAccepted = pPlayer->m_InventoryCommands.Count() > nCommands;

	KeyValues::AutoDelete pAbort{ "InvCmdAbort" };
	pAbort->SetInt( "p", iCommand );
	pPlayer->HandleInventoryCommandAbort( pAbort );
	return bAccepted;
}

static bool VerifyBadCommands( CFmtStr &strReason )
{
	CASW_Player *pPlayer = ToASW_Player( UTIL_PlayerByIndex( 1 ) );

	int iOldPromotion = pPlayer->GetPromotion();
	int iHigh = SendPromotion( pPlayer, ASW_PROMOTION_CAP + 1 );
	int iLow = SendPromotion( pPlayer, -1 );
	int iGood = SendPromotion( pPlayer, ASW_PROMOTION_CAP - 1 );
	SendPromotion( pPlayer, iOldPromotion );
	bool bPromotion = iHigh == ASW_PROMOTION_CAP && iLow == 0 && iGood == ASW_PROMOTION_CAP - 1;

	bool bSmall = AcceptsInventoryCommand( pPlayer, 10000 );
	bool bBig = AcceptsInventoryCommand( pPlayer, 65537 );

	CUtlString strOldName = pPlayer->GetPlayerName();
	pPlayer->SetPlayerName( "a\"b\nc" );
	CUtlString strName = pPlayer->GetPlayerName();
	pPlayer->SetPlayerName( strOldName );

	// the slots after the marines are the objectives, and the last one is empty
	int nMarines = ASWGameResource()->m_iNumMarinesSelected;
	CCommand command;
	command.Tokenize( CFmtStr( "cl_selectm 5 %d", ASW_MAX_MARINE_RESOURCES + ASW_MAX_OBJECTIVES - 1 ) );
	pPlayer->ClientCommand( command );
	int nAdded = ASWGameResource()->m_iNumMarinesSelected - nMarines;

	strReason.sprintf( "promotions %d, -1 and %d became %d, %d and %d; 10000 bytes accepted %d, 65537 bytes accepted %d; the bad slot added %d marines; the name is <%s>",
		ASW_PROMOTION_CAP + 1, ASW_PROMOTION_CAP - 1, iHigh, iLow, iGood, bSmall ? 1 : 0, bBig ? 1 : 0, nAdded, strName.Get() );
	return bPromotion && bSmall && !bBig && !V_strcmp( strName, "a'b c" ) && !nAdded;
}
#endif
RD_SPLITSCREEN_CHECK( badcommands, ASW_GS_BRIEFING, NULL, 1.0f, &VerifyBadCommands );

//-----------------------------------------------------------------------------
// rumble: an effect that finds no free channel is ignored. Without that, the game crashes here.
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static bool VerifyRumble( CFmtStr &strReason )
{
	RumbleEffect( 0, RUMBLE_AR2, 0, RUMBLE_FLAG_LOOP );
	RumbleEffect( 0, RUMBLE_AR2_ALT_FIRE, 0, RUMBLE_FLAG_LOOP );
	RumbleEffect( 0, RUMBLE_JEEP_ENGINE_LOOP, 0, RUMBLE_FLAG_LOOP );
	RumbleEffect( 0, RUMBLE_PISTOL, 0, RUMBLE_FLAG_RANDOM_AMPLITUDE );
	StopAllRumbleEffects( 0 );
	return true;
}
RD_SPLITSCREEN_CHECK( rumble, ASW_GS_BRIEFING, NULL, 1.0f, &VerifyRumble );
#endif

//-----------------------------------------------------------------------------
// fade: a ceiling is only transparent for the player who is under it
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static bool VerifyFade( CFmtStr &strReason )
{
	C_ASW_Player *pPlayers[2] = { C_ASW_Player::GetLocalASWPlayer( 0 ), IsValidSplitScreenSlot( 1 ) ? C_ASW_Player::GetLocalASWPlayer( 1 ) : NULL };
	if ( !pPlayers[0] || !pPlayers[0]->GetViewNPC() || !pPlayers[1] || !pPlayers[1]->GetViewNPC() )
	{
		strReason.sprintf( "somebody has no marine" );
		return false;
	}

	float z1 = pPlayers[0]->GetViewNPC()->GetAbsOrigin().z, z2 = pPlayers[1]->GetViewNPC()->GetAbsOrigin().z;
	FOR_EACH_VEC( IASW_Fade_List_::AutoList(), i )
	{
		IASW_Fade_List *pFade = assert_cast<IASW_Fade_List *>( IASW_Fade_List_::AutoList()[i] );
		float flHeight = pFade->GetFadeOrigin().z;
		if ( !pFade->m_bAllowFade || pFade->m_bHasProxies || pFade->m_nFadeOpacity == pFade->m_nNormalOpacity || z1 >= flHeight || z2 < flHeight )
			continue;

		C_BaseEntity *pCeiling = pFade->GetEntity();
		IASW_Fade_List::ApplyForSlot( 0 );
		int iFirst = pCeiling->GetRenderAlpha();
		IASW_Fade_List::ApplyForSlot( 1 );
		int iSecond = pCeiling->GetRenderAlpha();
		strReason.sprintf( "ceiling at %.0f, player 1 at %.0f sees it with alpha %d (expected %d), player 2 at %.0f with %d (expected %d)", flHeight, z1, iFirst, pFade->m_nFadeOpacity, z2, iSecond, pFade->m_nNormalOpacity );
		return iFirst == pFade->m_nFadeOpacity && iSecond == pFade->m_nNormalOpacity;
	}

	strReason.sprintf( "no ceiling between player 1 at %.0f and player 2 at %.0f", z1, z2 );
	return false;
}
RD_SPLITSCREEN_CHECK( fade, ASW_GS_INGAME, NULL, 2.0f, &VerifyFade );
#else
static void SetupFade()
{
	CBaseEntity *pCeiling = gEntList.FindEntityByClassname( NULL, "func_asw_fade" );
	CASW_Marine *pBelow = GetTestMarine( 0 ), *pAbove = GetTestMarine( 1 );
	if ( !pCeiling || !pBelow || !pAbove )
		return;

	Vector vecMins, vecMaxs, vecCenter = pCeiling->WorldSpaceCenter();
	pCeiling->CollisionProp()->WorldSpaceAABB( &vecMins, &vecMaxs );
	trace_t tr;
	UTIL_TraceLine( Vector( vecCenter.x, vecCenter.y, vecMins.z - 8 ), Vector( vecCenter.x, vecCenter.y, vecMins.z - 500 ), MASK_PLAYERSOLID, pCeiling, COLLISION_GROUP_NONE, &tr );
	Vector vecBelow = tr.endpos + Vector( 0, 0, 2 ), vecAbove( vecCenter.x, vecCenter.y, vecMaxs.z + 64 );
	ConVarRef( "asw_marine_gravity" ).SetValue( 0 );	// the upper marine stays in the air
	pBelow->Teleport( &vecBelow, NULL, &vec3_origin );
	pAbove->Teleport( &vecAbove, NULL, &vec3_origin );
}

static bool VerifyFade( CFmtStr &strReason )
{
	CBaseEntity *pCeiling = gEntList.FindEntityByClassname( NULL, "func_asw_fade" );
	CASW_Marine *pBelow = GetTestMarine( 0 ), *pAbove = GetTestMarine( 1 );
	strReason.sprintf( "ceiling %d at %.0f, marines at %.0f and %.0f", pCeiling != NULL, pCeiling ? pCeiling->GetAbsOrigin().z : 0.0f, pBelow ? pBelow->GetAbsOrigin().z : 0.0f, pAbove ? pAbove->GetAbsOrigin().z : 0.0f );
	return pCeiling && pBelow && pAbove && pBelow->GetAbsOrigin().z < pCeiling->GetAbsOrigin().z && pAbove->GetAbsOrigin().z > pCeiling->GetAbsOrigin().z;
}
RD_SPLITSCREEN_CHECK( fade, ASW_GS_INGAME, &SetupFade, 2.0f, &VerifyFade );

CON_COMMAND_F( rd_ss_teleport_sv, "<player 1-4> <x> <y> <z>: move the marine of a player", FCVAR_CHEAT )
{
	CASW_Marine *pMarine = args.ArgC() == 5 ? GetTestMarine( V_atoi( args[1] ) - 1 ) : NULL;
	if ( !pMarine )
	{
		Msg( "Usage: rd_ss_teleport_sv <player 1-4> <x> <y> <z>\n" );
		return;
	}

	Vector vecPosition( V_atof( args[2] ), V_atof( args[3] ), V_atof( args[4] ) );
	pMarine->Teleport( &vecPosition, NULL, &vec3_origin );
}
#endif

//-----------------------------------------------------------------------------
// sides, sides_join: with three players, there is nothing next to the upper one. The test script looks at the screenshot.
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static bool VerifySides( CFmtStr &strReason )
{
	strReason.sprintf( "%d players", CountLocalPlayers() );
	return CountLocalPlayers() == 3;
}
RD_SPLITSCREEN_CHECK( sides, ASW_GS_BRIEFING, NULL, 2.0f, &VerifySides );

static void SetupSidesJoin()
{
	AddTestPad( 1002, 1 );
	AddTestPad( 1003, -1 );
	ClickTestPad( 0.1f, 1003, "+attack" );
}
RD_SPLITSCREEN_CHECK( sides_join, ASW_GS_INGAME, &SetupSidesJoin, 5.0f, &VerifySides );
#endif

//-----------------------------------------------------------------------------
// campaign: after a finished mission, everybody goes through the results and the campaign map to the next one, by the same
// buttons as real players, and can play it
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static int s_iCampaignStep;
static double s_flCampaignStepTime;
static CUtlString s_strCampaignFirstMap;
static CUtlString s_strCampaignNames[3];
static int s_iCampaignEquip;
static int s_iCampaignCarried;

static const char *const s_szCampaignSteps[] = { "waiting for the results", "results: next", "results: ready", "results: continue", "campaign map: launch", "loading the next mission", "choosing marines", "starting the mission", "done" };

// The first player has a mouse, guests press the confirm button of their controller. False when the button can't be used yet.
static bool PressInWindow( int nSlot, CNB_Button *pButton )
{
	if ( !pButton || !pButton->IsEnabled() || !CControllerFocus::IsPanelReallyVisible( pButton ) || RD_GetPanelSplitScreenSlot( pButton->GetVPanel() ) != nSlot )
		return false;

	if ( nSlot == 0 )
	{
		pButton->DoClick();
		return true;
	}

	ACTIVE_SPLITSCREEN_PLAYER_GUARD( nSlot );
	CControllerFocus *pFocus = GetControllerFocus( nSlot );
	bool bReachable = false;
	FOR_EACH_VEC( pFocus->m_FocusAreas, i )
		bReachable |= pFocus->m_FocusAreas[i].hPanel.Get() == pButton;
	if ( !bReachable )
		return false;

	pFocus->SetControllerMode( true );
	pFocus->SetFocusPanel( pButton );
	pFocus->OnControllerButtonPressed( pFocus->m_KeyNum[CControllerFocus::JF_KEY_CONFIRM] );
	pFocus->OnControllerButtonReleased( pFocus->m_KeyNum[CControllerFocus::JF_KEY_CONFIRM] );
	return true;
}

static MissionCompletePanel *GetResultsPanel( int nSlot )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( nSlot );
	MissionCompleteFrame *pFrame = dynamic_cast<MissionCompleteFrame *>( GetClientModeASW()->m_hMissionCompleteFrame.Get() );
	return pFrame ? pFrame->m_pMissionCompletePanel : NULL;
}

// Does one step and returns true when the next one can start.
static bool DoCampaignStep()
{
	if ( !engine->IsInGame() || !ASWGameRules() || !ASWGameResource() || CountLocalPlayers() != 3 )
		return false;

	switch ( s_iCampaignStep )
	{
	case 0:
		return ASWGameRules()->GetGameState() == ASW_GS_DEBRIEF && GetResultsPanel( 0 ) && GetResultsPanel( 1 ) && GetResultsPanel( 2 );
	case 1:
	{
		bool bAll = true;
		for ( int i = 0; i < 3; i++ )
		{
			if ( !GetResultsPanel( i ) )
				return false;
			if ( !GetResultsPanel( i )->m_bViewedStatsPage )
			{
				bAll = false;
				PressInWindow( i, GetResultsPanel( i )->m_pNextButton );
			}
		}
		return bAll;
	}
	case 2:
	{
		bool bAll = true;
		for ( int i = 1; i < 3; i++ )
		{
			if ( ASWGameResource()->IsPlayerReady( C_ASW_Player::GetLocalASWPlayer( i ) ) )
				continue;
			bAll = false;
			if ( GetResultsPanel( i ) )
				PressInWindow( i, GetResultsPanel( i )->m_pReadyButton );
		}
		if ( bAll )
			engine->ClientCmd_Unrestricted( "jpeg ss_campaign_results" );
		return bAll;
	}
	case 3:
		return GetResultsPanel( 0 ) && PressInWindow( 0, GetResultsPanel( 0 )->m_pContinueButton );
	case 4:
	{
		if ( ASWGameRules()->GetGameState() != ASW_GS_CAMPAIGNMAP )
			return false;
		CampaignPanel *pPanels[3];
		for ( int i = 0; i < 3; i++ )
		{
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
			CampaignFrame *pFrame = dynamic_cast<CampaignFrame *>( GetClientModeASW()->m_hCampaignFrame.Get() );
			pPanels[i] = pFrame ? pFrame->m_pCampaignPanel : NULL;
			if ( !pPanels[i] || pPanels[i]->m_iStage < CampaignPanel::CMP_WAITING )
				return false;
		}
		// one more pass for the screenshot
		static bool s_bPictureTaken;
		s_bPictureTaken = !s_bPictureTaken;
		if ( s_bPictureTaken )
		{
			engine->ClientCmd_Unrestricted( "jpeg ss_campaign_map" );
			return false;
		}
		return PressInWindow( 0, pPanels[0]->m_pLaunchButton );
	}
	case 5:
		return ASWGameRules()->GetGameState() == ASW_GS_BRIEFING && V_stricmp( engine->GetLevelNameShort(), s_strCampaignFirstMap ) && C_ASW_Player::GetLocalASWPlayer( 2 )->HasFullyJoined() && Briefing( 0 );
	case 6:
	{
		static const int s_iProfiles[] = { 3, 0, 1 };
		bool bAll = true;
		for ( int i = 0; i < 3; i++ )
		{
			if ( GetFirstMarineResource( i ) )
				continue;
			bAll = false;
			ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
			C_ASW_Player::GetLocalASWPlayer( i )->RosterSelectMarine( s_iProfiles[i] );
		}
		if ( bAll )
		{
			s_iCampaignCarried = GetFirstMarineResource( 1 )->m_iWeaponsInSlots[ASW_INVENTORY_SLOT_PRIMARY];
			engine->ClientCmd_Unrestricted( "jpeg ss_campaign_briefing" );
		}
		return bAll;
	}
	case 7:
		if ( ASWGameRules()->GetGameState() == ASW_GS_BRIEFING )
		{
			for ( int i = 2; i >= 0; i-- )
			{
				ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
				if ( i == 0 || !ASWGameResource()->IsPlayerReady( C_ASW_Player::GetLocalASWPlayer( i ) ) )
					C_ASW_Player::GetLocalASWPlayer( i )->StartReady();
			}
		}
		return ASWGameRules()->GetGameState() == ASW_GS_INGAME && IsInMission( 0 ) && IsInMission( 1 ) && IsInMission( 2 );
	}
	return false;
}

CON_COMMAND_F( rd_ss_test_campaign_step, "continue the campaign check", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	if ( DoCampaignStep() )
	{
		Msg( "[SS] campaign: %s took %.1f s\n", s_szCampaignSteps[s_iCampaignStep], Plat_FloatTime() - s_flCampaignStepTime );
		s_flCampaignStepTime = Plat_FloatTime();
		s_iCampaignStep++;
	}

	if ( s_iCampaignStep == NELEMS( s_szCampaignSteps ) - 1 )
		s_Runner.EndWait();
	else if ( s_Runner.IsRunning() )
		RD_SplitScreenTest_QueueCommand( 0.5f, "rd_ss_test_campaign_step" );
}

static void SetupCampaign()
{
	AddTestPad( 1002, 1 );
	AddTestPad( 1003, 2 );
	s_iCampaignStep = 0;
	s_flCampaignStepTime = Plat_FloatTime();
	s_iCampaignCarried = -1;
	s_strCampaignFirstMap = engine->GetLevelNameShort();
	for ( int i = 0; i < 3; i++ )
		s_strCampaignNames[i] = C_ASW_Player::GetLocalASWPlayer( i )->GetPlayerName();

	// a weapon that the first player doesn't have
	C_ASW_Marine_Resource *pMR = GetFirstMarineResource( 1 );
	s_iGuestProfile = pMR ? pMR->GetProfileIndex() : 0;
	s_iCampaignEquip = RD_GetDefaultEquip( 0, s_iGuestProfile, ASW_INVENTORY_SLOT_PRIMARY ) == ASW_EQUIP_RIFLE ? ASW_EQUIP_SHOTGUN : ASW_EQUIP_RIFLE;
	RD_SetDefaultEquip( 1, s_iGuestProfile, ASW_INVENTORY_SLOT_PRIMARY, s_iCampaignEquip );
	RD_SplitScreenTest_QueueCommand( 2.0f, "rd_ss_test_campaign_step" );
}

static bool VerifyCampaign( CFmtStr &strReason )
{
	strReason.sprintf( "stopped at \"%s\", state %d, map %s (before %s); ", s_szCampaignSteps[s_iCampaignStep], ASWGameRules() ? ASWGameRules()->GetGameState() : -1, engine->GetLevelNameShort(), s_strCampaignFirstMap.Get() );
	DescribePads( strReason );
	bool bPass = s_iCampaignStep == NELEMS( s_szCampaignSteps ) - 1 && CountLocalPlayers() == 3 && GetPadSlot( 1002 ) == 1 && GetPadSlot( 1003 ) == 2;
	bPass &= !V_stricmp( engine->GetLevelNameShort(), "asi-jac1-landingbay_02" ) && ASWGameResource() && ASWGameResource()->IsLocalCoopGame();
	for ( int i = 0; i < 3; i++ )
	{
		C_ASW_Player *pPlayer = IsValidSplitScreenSlot( i ) ? C_ASW_Player::GetLocalASWPlayer( i ) : NULL;
		bPass &= pPlayer && !V_strcmp( pPlayer->GetPlayerName(), s_strCampaignNames[i] );
		strReason.AppendFormat( "; %s (%s)", pPlayer ? pPlayer->GetPlayerName() : "nobody", s_strCampaignNames[i].Get() );
	}
	int iEquip = RD_GetDefaultEquip( 1, s_iGuestProfile, ASW_INVENTORY_SLOT_PRIMARY );
	strReason.AppendFormat( "; weapon of player 2: chosen %d, remembered %d, carried %d", s_iCampaignEquip, iEquip, s_iCampaignCarried );
	return bPass && iEquip == s_iCampaignEquip && s_iCampaignCarried == s_iCampaignEquip;
}
RD_SPLITSCREEN_CHECK( campaign, ASW_GS_INGAME, &SetupCampaign, 80.0f, &VerifyCampaign );

//-----------------------------------------------------------------------------
// forceready: the first player restarts the mission from the results with a controller, when the guest isn't ready
//-----------------------------------------------------------------------------
static bool s_bForceOpened[2], s_bForceCanceled;

CON_COMMAND_F( rd_ss_test_force, "<open, check or left>", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	CControllerFocus *pFocus = GetControllerFocus( 0 );
	if ( !V_strcmp( args[1], "open" ) && GetResultsPanel( 0 ) )
	{
		GetResultsPanel( 0 )->OnCommand( "Restart" );
		s_bForceOpened[s_bForceCanceled ? 1 : 0] = g_hPopupDialog.Get() != NULL;
	}
	else if ( !V_strcmp( args[1], "check" ) )
	{
		s_bForceCanceled = s_bForceOpened[0] && !g_hPopupDialog.Get();
	}
	else if ( !V_strcmp( args[1], "left" ) )
	{
		pFocus->OnControllerButtonPressed( pFocus->m_KeyNum[CControllerFocus::JF_KEY_LEFT] );
		pFocus->OnControllerButtonReleased( pFocus->m_KeyNum[CControllerFocus::JF_KEY_LEFT] );
	}
}

static void SetupForceReady()
{
	AddTestPad( 1001, 0 );
	AddTestPad( 1002, 1 );
	s_bForceOpened[0] = s_bForceOpened[1] = s_bForceCanceled = false;
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
		ASWInput()->EngageControllerMode();
	}
	RD_SplitScreenTest_QueueCommand( 7.0f, "rd_ss_test_force open" );
	ClickTestPad( 8.0f, 1001, "+rd_menu_confirm" );	// "wait" is chosen first
	RD_SplitScreenTest_QueueCommand( 9.0f, "rd_ss_test_force check" );
	RD_SplitScreenTest_QueueCommand( 9.5f, "rd_ss_test_force open" );
	RD_SplitScreenTest_QueueCommand( 10.5f, "rd_ss_test_force left" );
	RD_SplitScreenTest_QueueCommand( 11.0f, "jpeg ss_forceready_window" );
	ClickTestPad( 11.5f, 1001, "+rd_menu_confirm" );
}

static bool VerifyForceReady( CFmtStr &strReason )
{
	int iState = ASWGameRules() ? ASWGameRules()->GetGameState() : -1;
	vgui::Panel *pPanel = GetControllerFocus( 0 )->GetFocusPanel();
	strReason.sprintf( "window opened %d, closed by the first button %d, opened again %d, still open %d, game state %d, chosen %s", s_bForceOpened[0] ? 1 : 0, s_bForceCanceled ? 1 : 0, s_bForceOpened[1] ? 1 : 0, g_hPopupDialog.Get() ? 1 : 0, iState, pPanel ? pPanel->GetName() : "nothing" );
	return s_bForceOpened[0] && s_bForceCanceled && s_bForceOpened[1] && !g_hPopupDialog.Get() && iState == ASW_GS_BRIEFING;
}
RD_SPLITSCREEN_CHECK( forceready, ASW_GS_INGAME, &SetupForceReady, 22.0f, &VerifyForceReady );
#else
RD_SPLITSCREEN_CHECK( campaign, ASW_GS_INGAME, &SetupResults, 1.0f, &VerifyResults );
RD_SPLITSCREEN_CHECK( resultsleave, ASW_GS_INGAME, &SetupResults, 1.0f, &VerifyResults );

static void SetupForceReady()
{
	ASWGameRules()->m_fBriefingStartedTime = gpGlobals->curtime - 60.0f;	// the button works 30 seconds after the briefing
	SetupResults();
}

static bool VerifyForceReady( CFmtStr &strReason )
{
	return true;
}
RD_SPLITSCREEN_CHECK( forceready, ASW_GS_INGAME, &SetupForceReady, 22.0f, &VerifyForceReady );
#endif
//-----------------------------------------------------------------------------
// menu_mouse, menu_pad, menu_legacy: starts local co-op like a player does, from the button in the main menu to the briefing
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
extern vgui::IInputInternal *g_InputInternal;

static int s_iMenuStep = -1;
static int s_nMenuWait;	// steps are repeated until they work, but not all the time
static bool s_bMenuPad, s_bMenuLegacy;
static CUtlString s_strMenuProblems;

static const char *const s_szMenuSteps[] = { "waiting for the main menu", "main menu", "campaign", "mission", "settings", "loading", "done" };

static vgui::Panel *GetMenuWindow( BaseModUI::WINDOW_TYPE iWindow )
{
	vgui::Panel *pWindow = BaseModUI::CBaseModPanel::GetSingleton().GetWindow( iWindow );
	return pWindow && pWindow->IsVisible() ? pWindow : NULL;
}

static void PressMenuPad( const char *szBind )
{
	g_RD_Steam_Input.m_hLastControllerWithEvent = 1001;	// Steam does this for a real controller
	RD_SplitScreenTest_PressPad( 1001, szBind, true );
	RD_SplitScreenTest_PressPad( 1001, szBind, false );
}

// Moves the mouse of VGUI, not the one of the computer. The click comes in a later call, when VGUI knows what is under the mouse.
static void ClickInMenu( vgui::Panel *pPanel )
{
	int x = pPanel->GetWide() / 2, y = pPanel->GetTall() / 2;
	pPanel->LocalToScreen( x, y );
	g_InputInternal->InternalCursorMoved( x, y );
	if ( vgui::input()->GetMouseOver() != pPanel->GetVPanel() )
		return;

	g_InputInternal->SetMouseCodeState( MOUSE_LEFT, vgui::BUTTON_PRESSED );
	g_InputInternal->InternalMousePressed( MOUSE_LEFT );
	g_InputInternal->SetMouseCodeState( MOUSE_LEFT, vgui::BUTTON_RELEASED );
	g_InputInternal->InternalMouseReleased( MOUSE_LEFT );
}

static void CheckMainMenuButton( vgui::Panel *pMenu, vgui::Panel *pButton )
{
	int x, y, w, t;
	pButton->GetBounds( x, y, w, t );
	for ( int i = 0; i < pMenu->GetChildCount(); i++ )
	{
		vgui::Panel *pOther = pMenu->GetChild( i );
		if ( pOther == pButton || !pOther->IsVisible() || !dynamic_cast<vgui::Button *>( pOther ) )
			continue;
		int x2, y2, w2, t2;
		pOther->GetBounds( x2, y2, w2, t2 );
		if ( x < x2 + w2 && x2 < x + w && y < y2 + t2 && y2 < y + t )
			s_strMenuProblems += CFmtStr( "the button overlaps %s; ", pOther->GetName() ).Access();
	}

	int nTextWide, nTextTall;
	assert_cast<vgui::Label *>( pButton )->GetContentSize( nTextWide, nTextTall );
	if ( nTextWide > w )
		s_strMenuProblems += CFmtStr( "the text is %d wide, the button %d; ", nTextWide, w ).Access();

	// there and back
	vgui::Panel *pBefore = pMenu->FindChildByName( s_bMenuLegacy ? "BtnMultiplayer" : "BtnSingleplayer" );
	vgui::Panel *pAfter = pMenu->FindChildByName( s_bMenuLegacy ? "BtnTraining" : "BtnHoIAFTimer" );
	bool bNavigation = pBefore && pAfter;
	if ( bNavigation && s_bMenuLegacy )
		bNavigation = pBefore->GetNavDown() == pButton && pButton->GetNavUp() == pBefore && pButton->GetNavDown() == pAfter && pAfter->GetNavUp() == pButton;
	else if ( bNavigation )
		bNavigation = pBefore->GetNavRight() == pButton && pButton->GetNavLeft() == pBefore && pButton->GetNavRight() == pAfter && pButton->GetNavUp() && pButton->GetNavDown();
	if ( !bNavigation )
		s_strMenuProblems += "wrong navigation; ";
}

static void UseChooserEntry( CASW_Mission_Chooser_Frame *pFrame, const char *szCampaign, const char *szMission )
{
	FOR_EACH_VEC( pFrame->m_Tabs, i )
	{
		CASW_Mission_Chooser_Tab *pTab = assert_cast<CASW_Mission_Chooser_Tab *>( pFrame->m_Tabs[i] );
		if ( pTab->m_ChooserType != ASW_CHOOSER_TYPE::CAMPAIGN || !pTab->m_pGrid )
			continue;

		int iWanted = -1, iFocused = -1;
		FOR_EACH_VEC( pTab->m_pGrid->m_Entries, j )
		{
			CASW_Mission_Chooser_Entry *pEntry = assert_cast<CASW_Mission_Chooser_Entry *>( pTab->m_pGrid->m_Entries[j] );
			if ( iWanted == -1 && !V_stricmp( pEntry->m_szCampaign, szCampaign ) && !V_stricmp( pEntry->m_szMission, szMission ) )
				iWanted = j;
			if ( pEntry->m_pFocusHolder->HasFocus() )
				iFocused = j;
		}
		if ( iWanted == -1 )
			return;

		if ( !s_bMenuPad )
			ClickInMenu( pTab->m_pGrid->m_Entries[iWanted]->m_pFocusHolder );
		else if ( iFocused == iWanted )
			PressMenuPad( "+rd_menu_confirm" );
		else
			PressMenuPad( iFocused == -1 ? "+rd_menu_down" : iFocused < iWanted ? "+rd_menu_right" : "+rd_menu_left" );
		return;
	}
}

static bool DoMenuStep()
{
	using namespace BaseModUI;

	vgui::Panel *pMenu = GetMenuWindow( WT_MAINMENU );
	CASW_Mission_Chooser_Frame *pChooser = dynamic_cast<CASW_Mission_Chooser_Frame *>( GetMenuWindow( WT_MISSIONCHOOSER ) );
	switch ( s_iMenuStep )
	{
	case 0:
		if ( !pMenu || engine->IsConnected() || engine->IsDrawingLoadingImage() || CBaseModPanel::GetSingleton().GetActiveWindowType() != WT_MAINMENU )
		{
			s_nMenuWait = 8;	// the menu slides in
			return false;
		}
		return --s_nMenuWait <= 0;
	case 1:
	{
		if ( pChooser )
			return true;
		vgui::Panel *pButton = pMenu ? pMenu->FindChildByName( "BtnLocalCoop" ) : NULL;
		if ( !pButton || !pButton->IsVisible() )
		{
			s_strMenuProblems = "there is no button for local co-op in the main menu; ";
			return false;
		}
		if ( s_nMenuWait <= 0 )
		{
			// once
			CheckMainMenuButton( pMenu, pButton );
			if ( s_bMenuPad )
			{
				AddTestPad( 1001, 0 );
				pMenu->NavigateToChild( pMenu->FindChildByName( s_bMenuLegacy ? "BtnMultiplayer" : "BtnSingleplayer" ) );
			}
			else
			{
				int x = pButton->GetWide() / 2, y = pButton->GetTall() / 2;
				pButton->LocalToScreen( x, y );
				g_InputInternal->InternalCursorMoved( x, y );
			}
			engine->ClientCmd_Unrestricted( "jpeg ss_menu_main" );
			s_nMenuWait = 1;
			return false;
		}
		if ( s_nMenuWait == 1 )
		{
			if ( s_bMenuPad )
				PressMenuPad( s_bMenuLegacy ? "+rd_menu_down" : "+rd_menu_right" );
			s_nMenuWait = 2;
			return false;
		}
		if ( s_nMenuWait++ == 3 )
			engine->ClientCmd_Unrestricted( "jpeg ss_menu_button" );
		if ( s_nMenuWait < 6 )
			return false;
		if ( !s_bMenuPad )
			ClickInMenu( pButton );
		else if ( pButton->HasFocus() )
			PressMenuPad( "+rd_menu_confirm" );
		return false;
	}
	case 2:
		if ( !pChooser )
			return false;
		if ( pChooser->m_bViewingCampaign )
			return true;
		if ( pChooser->m_HostType != ASW_HOST_TYPE::LOCALCOOP )
			s_strMenuProblems = "the mission chooser is for another type of game; ";
		if ( pChooser->SelectTab( ASW_CHOOSER_TYPE::DEATHMATCH ) )
			s_strMenuProblems = "the mission chooser offers deathmatch; ";
		if ( s_nMenuWait++ == 2 )
			engine->ClientCmd_Unrestricted( "jpeg ss_menu_chooser" );
		if ( s_nMenuWait > 3 )
			UseChooserEntry( pChooser, "jacob", "" );
		return false;
	case 3:
		if ( GetMenuWindow( WT_GAMESETTINGS ) )
			return true;
		if ( pChooser && s_nMenuWait++ > 1 )
			UseChooserEntry( pChooser, "jacob", "asi-jac1-landingbay_01" );
		return false;
	case 4:
	{
		vgui::Panel *pSettings = GetMenuWindow( WT_GAMESETTINGS );
		if ( !pSettings )
			return true;
		if ( s_nMenuWait++ == 2 )
			engine->ClientCmd_Unrestricted( "jpeg ss_menu_settings" );
		if ( s_nMenuWait < 5 )
			return false;
		if ( s_bMenuPad )
			PressMenuPad( "+rd_menu_special_1" );
		else if ( vgui::Panel *pStart = pSettings->FindChildByName( "BtnStart", true ) )
			ClickInMenu( pStart );
		return false;
	}
	case 5:
		// starting a session turns cheats off
		if ( !engine->IsConnected() )
			ConVarRef( "sv_cheats" ).SetValue( 1 );
		return engine->IsInGame() && ASWGameRules() && ASWGameResource();
	}
	return false;
}

CON_COMMAND_F( rd_ss_test_menu, "<mouse, pad or legacy>: start local co-op from the main menu", FCVAR_CHEAT | FCVAR_HIDDEN )
{
	if ( args.ArgC() > 1 )
	{
		s_iMenuStep = 0;
		s_nMenuWait = 8;
		s_strMenuProblems = "";
		s_bMenuLegacy = !V_strcmp( args[1], "legacy" );
		s_bMenuPad = s_bMenuLegacy || !V_strcmp( args[1], "pad" );
		ConVarRef( "rd_legacy_ui" ).SetValue( s_bMenuLegacy ? "2010" : "" );
	}

	if ( DoMenuStep() )
	{
		Msg( "[SS] menu: finished \"%s\"\n", s_szMenuSteps[s_iMenuStep] );
		s_iMenuStep++;
		s_nMenuWait = 0;
	}

	if ( s_iMenuStep != NELEMS( s_szMenuSteps ) - 1 )
		RD_SplitScreenTest_QueueCommand( 0.25f, "rd_ss_test_menu" );
}

static bool VerifyMenu( CFmtStr &strReason )
{
	ConVarRef( "rd_legacy_ui" ).SetValue( "" );	// saved in the settings

	ACTIVE_SPLITSCREEN_PLAYER_GUARD( 0 );
	bool bPad = ASWInput()->ControllerModeActive();
	strReason.sprintf( "%slocal co-op %d, %d players, player 1 uses a %s (expected %s), their controller belongs to player %d", s_strMenuProblems.Get(), ASWGameResource()->IsLocalCoopGame() ? 1 : 0,
		CountLocalPlayers(), bPad ? "controller" : "mouse", s_bMenuPad ? "controller" : "mouse", GetPadSlot( 1001 ) + 1 );
	return s_strMenuProblems.IsEmpty() && ASWGameResource()->IsLocalCoopGame() && CountLocalPlayers() == 1 && bPad == s_bMenuPad && ( !s_bMenuPad || GetPadSlot( 1001 ) == 0 )
		&& !V_stricmp( engine->GetLevelNameShort(), "asi-jac1-landingbay_01" );
}
RD_SPLITSCREEN_CHECK( menu_mouse, ASW_GS_BRIEFING, NULL, 2.0f, &VerifyMenu );
RD_SPLITSCREEN_CHECK( menu_pad, ASW_GS_BRIEFING, NULL, 2.0f, &VerifyMenu );
RD_SPLITSCREEN_CHECK( menu_legacy, ASW_GS_BRIEFING, NULL, 2.0f, &VerifyMenu );

// for the timeout, because the check doesn't start without a game
const char *RD_SplitScreenTest_GetMenuProgress()
{
	static CUtlString s_strProgress;
	s_strProgress = s_iMenuStep < 0 ? "" : CFmtStr( ", menu stopped at \"%s\", %s", s_szMenuSteps[s_iMenuStep], s_strMenuProblems.Get() ).Access();
	return s_strProgress;
}
#endif
//-----------------------------------------------------------------------------
// perf1, perf2, perf4: time of a frame at the start of the mission and in a fight. Only run when asked for by name.
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
class CRD_SplitScreenFrameTimes : public CAutoGameSystemPerFrame
{
public:
	CRD_SplitScreenFrameTimes() : CAutoGameSystemPerFrame( "CRD_SplitScreenFrameTimes" ) {}

	void Start( const char *szName, float flDuration )
	{
		m_strName = szName;
		m_Times.RemoveAll();
		m_bActive = true;
		m_flLast = Plat_FloatTime();
		m_flEnd = m_flLast + flDuration;
	}

	virtual void Update( float frametime )
	{
		if ( m_flEnd == 0 )
			return;

		double flNow = Plat_FloatTime();
		m_Times.AddToTail( ( flNow - m_flLast ) * 1000.0 );
		m_flLast = flNow;
		m_bActive &= engine->IsActiveApp();
		if ( flNow < m_flEnd )
			return;

		m_flEnd = 0;
		m_Times.Sort( []( const float *a, const float *b ) { return *a < *b ? -1 : *a > *b ? 1 : 0; } );
		m_flMedian = m_Times[m_Times.Count() / 2];
		m_flWorstMedian = MAX( m_flWorstMedian, m_flMedian );
		int nWide, nTall;
		engine->GetScreenSize( nWide, nTall );
		Msg( "[SS] frames, %d players, %s, %dx%d: median %.1f ms (%.0f FPS), slowest 1%% over %.1f ms%s\n", CountLocalPlayers(), m_strName.Get(), nWide, nTall,
			m_flMedian, 1000.0f / m_flMedian, m_Times[m_Times.Count() * 99 / 100], m_bActive ? "" : ", window not in front" );
	}

	CUtlString m_strName;
	CUtlVector<float> m_Times;
	bool m_bActive = true;
	double m_flLast = 0, m_flEnd = 0;
	float m_flMedian = 0, m_flWorstMedian = 0;
};
static CRD_SplitScreenFrameTimes s_FrameTimes;

CON_COMMAND_F( rd_ss_frames, "<name> <seconds>: measure the time of frames", FCVAR_CHEAT )
{
	s_FrameTimes.Start( args[1], V_atof( args[2] ) );
}

static const char *const s_szPerfConVars[] = { "mat_vsync", "fps_max", "fps_max_splitscreen" };
static CUtlString s_strPerfValues[NELEMS( s_szPerfConVars )];

static void SetupPerf()
{
	for ( int i = 0; i < NELEMS( s_szPerfConVars ); i++ )
	{
		ConVarRef var( s_szPerfConVars[i] );
		s_strPerfValues[i] = var.GetString();
		var.SetValue( 0 );
	}

	s_FrameTimes.m_flWorstMedian = 0;
	RD_SplitScreenTest_QueueCommand( 3.0f, "rd_ss_frames start 4" );
	for ( int i = 0; i < 8; i++ )
		RD_SplitScreenTest_QueueCommand( 7.5f + 0.1f * i, "npc_create asw_drone" );
	RD_SplitScreenTest_QueueCommand( 8.3f, "+attack" );
	for ( int i = 2; i <= CountLocalPlayers(); i++ )
		RD_SplitScreenTest_QueueCommand( 8.3f, CFmtStr( "cmd%d +attack", i ) );
	RD_SplitScreenTest_QueueCommand( 8.4f, "rd_ss_frames fight 4" );
}

static bool VerifyPerf( CFmtStr &strReason )
{
	for ( int i = 0; i < NELEMS( s_szPerfConVars ); i++ )
		ConVarRef( s_szPerfConVars[i] ).SetValue( s_strPerfValues[i] );

	if ( !s_FrameTimes.m_bActive )
	{
		// the engine waits 50 ms in each frame then
		strReason.sprintf( "SKIPPED, the window of the game has to be in front" );
		return true;
	}
	strReason.sprintf( "%.1f ms", s_FrameTimes.m_flWorstMedian );
	return s_FrameTimes.m_flWorstMedian > 0 && s_FrameTimes.m_flWorstMedian <= 1000.0f / 60.0f;
}
RD_SPLITSCREEN_CHECK( perf1, ASW_GS_INGAME, &SetupPerf, 13.0f, &VerifyPerf );
RD_SPLITSCREEN_CHECK( perf2, ASW_GS_INGAME, &SetupPerf, 13.0f, &VerifyPerf );
RD_SPLITSCREEN_CHECK( perf4, ASW_GS_INGAME, &SetupPerf, 13.0f, &VerifyPerf );
#endif
//-----------------------------------------------------------------------------
// multiplayer: in a game for more players that isn't local co-op, controllers belong to the first player and nobody can join them
//-----------------------------------------------------------------------------
#ifdef CLIENT_DLL
static void SetupMultiplayer()
{
	engine->ClientCmd_Unrestricted( "rd_ss_allow_guests 0" );
	// like a controller that the player connects during the game
	CRD_Steam_Controller *pPad = g_RD_Steam_Input.FindOrAddController( 1002 );
	if ( !pPad->m_bConnected )
		pPad->OnConnected();
	ClickTestPad( 0.5f, 1002, "+attack" );
	RD_SplitScreenTest_QueueCommand( 1.0f, "ss_connect" );

	if ( IGameEvent *pEvent = gameeventmanager->CreateEvent( "player_changename" ) )
	{
		pEvent->SetInt( "userid", 1 );
		pEvent->SetString( "oldname", "ss_old_name" );
		pEvent->SetString( "newname", "ss_new_name" );
		gameeventmanager->FireEventClientSide( pEvent );
	}
}

// Other builds of the game can only play with this one when the network tables are the same.
static bool IsNetworkTableChanged()
{
	for ( ClientClass *pClass = g_pClientClassHead; pClass; pClass = pClass->m_pNext )
	{
		if ( V_strcmp( pClass->GetName(), "CASW_Game_Resource" ) )
			continue;
		for ( int i = 0; i < pClass->m_pRecvTable->GetNumProps(); i++ )
		{
			if ( V_stristr( pClass->m_pRecvTable->GetProp( i )->GetName(), "localcoop" ) )
				return true;
		}
		return false;
	}
	return true;
}

static bool VerifyMultiplayer( CFmtStr &strReason )
{
	strReason.sprintf( "%d places, local co-op %d, %d local players, the controller belongs to player %d", gpGlobals->maxClients, g_RD_SplitScreen_Join.IsLocalCoop() ? 1 : 0, CountLocalPlayers(), GetPadSlot( 1002 ) + 1 );
	char szChat[4096] = "";
	if ( CBaseHudChat *pChat = CBaseHudChat::GetHudChat() )
		pChat->GetChatHistory()->GetText( 0, szChat, sizeof( szChat ) );
	int nLines = 0;
	for ( const char *szLine = szChat; ( szLine = V_strstr( szLine, "ss_old_name" ) ) != NULL; szLine++ )
		nLines++;
	strReason.AppendFormat( ", changed name is %d times in the chat, network tables %s", nLines, IsNetworkTableChanged() ? "changed" : "the same" );
	return nLines == 1 && !IsNetworkTableChanged() && gpGlobals->maxClients > 1 && engine->IsInGame() && !g_RD_SplitScreen_Join.IsLocalCoop() && CountLocalPlayers() == 1 && !IsValidSplitScreenSlot( 1 ) && GetPadSlot( 1002 ) == 0;
}
RD_SPLITSCREEN_CHECK( multiplayer, ASW_GS_BRIEFING, &SetupMultiplayer, 6.0f, &VerifyMultiplayer );
#endif
#endif

#if defined( RD_SPLITSCREEN_ENABLED ) && defined( CLIENT_DLL )
static bool VerifyFarEnemies( CFmtStr &strReason )
{
	bool bAll = true;
	for ( int n = 1; n < MAX_SPLITSCREEN_PLAYERS; n++ )
	{
		C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer( n );
		C_ASW_Inhabitable_NPC *pNPC = pPlayer ? pPlayer->GetNPC() : NULL;
		int nNear = 0;
		for ( int i = 0; pNPC && i <= ClientEntityList().GetHighestEntityIndex(); i++ )
		{
			C_ASW_Alien *pAlien = dynamic_cast<C_ASW_Alien *>( C_BaseEntity::Instance( i ) );
			if ( pAlien && !pAlien->IsDormant() && pAlien->GetAbsOrigin().DistTo( pNPC->GetAbsOrigin() ) < 250.0f )
				nNear++;
		}
		strReason.AppendFormat( "%splayer %d has %d enemies nearby", n > 1 ? ", " : "", n + 1, nNear );
		bAll = bAll && nNear > 0;
	}
	Msg( "[SS] farenemies client: %s\n", strReason.Access() );
	return bAll;
}
RD_SPLITSCREEN_CHECK( farenemies, ASW_GS_INGAME, NULL, 2.3f, &VerifyFarEnemies );
#endif
