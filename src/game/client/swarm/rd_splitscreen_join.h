#pragma once

#include "igamesystem.h"
#include "steam/isteaminput.h"

class IMatchSession;

// Starts the mission that was chosen for a session. Local co-op sessions ("game/localcoop" is 1) can't be started
// by the engine, because it gives only one player slot to offline sessions.
void RD_StartSession( IMatchSession *pSession );

#ifdef RD_SPLITSCREEN_ENABLED
// "name (2)" for the second player, with a shorter name if it doesn't fit. Can be used in a console command.
void RD_GetGuestName( const char *pszFirstName, int nSlot, char *pszName, int nNameSize );

// Local co-op: up to 4 players on one computer.
class CRD_SplitScreen_Join : public CAutoGameSystemPerFrame
{
public:
	CRD_SplitScreen_Join() : CAutoGameSystemPerFrame( "CRD_SplitScreen_Join" ) {}

	virtual void PostInit();
	virtual void Update( float frametime );

	bool IsLocalCoop() const { return m_bLocalCoop; }

	bool CanJoin() const;	// in the briefing or in a mission, with a free slot
	void RequestJoin( InputHandle_t hController, float flTimeout = 10 );
	void RequestLeave( int nSlot );	// guests only

	// Free controllers don't belong to any player. A button connects them to a player who waits for a controller, or adds a player.
	void OnFreeControllerButton( InputHandle_t hController );
	void AssignFirstControllers();

	// The game is paused while a player in a mission waits for a controller. When the first player opens and closes the menu,
	// the game goes on without guests who wait.
	void OnControllerLost( int nSlot );
	bool IsWaitingForController( int nSlot ) const;
	void StopWaiting( int nSlot );

	// The menu button of a guest asks if they want to leave.
	void OnGuestMenuButton( int nSlot );
	void SetConfirmingLeave( int nSlot, bool bConfirming );
	bool IsConfirmingLeave( int nSlot ) const { return m_bConfirmingLeave[nSlot]; }

	// The server lets a player without a marine take over a bot after a few seconds.
	bool CanTakeBot( int nSlot ) const;

private:
	void UpdateJoining();
	void UpdateMissingPlayers();
	void UpdateLatePlayers();
	void UpdateMenu();
	bool IsAnyoneWaiting() const;
	void UpdateMarineTimes();
	void UpdateNames();
	void OnGuestGone( int nSlot );
	void FreeControllers( int nSlot );

	void OnLocalCoopStarted();
	void OnLocalCoopEnded();

	bool m_bLocalCoop = false;
	bool m_bWaiting[MAX_SPLITSCREEN_PLAYERS]{};
	bool m_bConfirmingLeave[MAX_SPLITSCREEN_PLAYERS]{};
	bool m_bMenuOpen = false;
	bool m_bWaitingBeforeMenu[MAX_SPLITSCREEN_PLAYERS]{};
	float m_flLastMarineTime[MAX_SPLITSCREEN_PLAYERS]{};
	double m_flSlotGoneTime[MAX_SPLITSCREEN_PLAYERS]{};
	char m_szSentNames[MAX_SPLITSCREEN_PLAYERS][MAX_PLAYER_NAME_LENGTH]{};
	int m_nNameAttempts[MAX_SPLITSCREEN_PLAYERS]{};
	double m_flNextNameTime = 0;

	InputHandle_t m_hJoining = 0;
	double m_flJoinTimeout = 0;
	bool m_bSlotUsedBeforeJoin[MAX_SPLITSCREEN_PLAYERS]{};
	bool m_bLate[MAX_SPLITSCREEN_PLAYERS]{};	// the game stopped waiting for this guest, and nobody has their controller

	double m_flDisconnectedTime = 0;
	double m_flNextPauseTime = 0;
	int m_nOldVerticalSplit = 0;
	int m_nOldPausable = 0;
};
extern CRD_SplitScreen_Join g_RD_SplitScreen_Join;
#endif
