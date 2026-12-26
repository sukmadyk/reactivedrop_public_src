#pragma once

// Split-screen checks that run inside the game. utils/splitscreen_test.ps1 starts them.
// Only compiled with RD_SPLITSCREEN_ENABLED, and the commands need sv_cheats.

#ifdef RD_SPLITSCREEN_ENABLED

#include "tier1/fmtstr.h"

struct RD_SplitScreenCheck_t
{
	RD_SplitScreenCheck_t( const char *szName, int iGameState, void ( *pfnSetup )(), float flDelay, bool ( *pfnVerify )( CFmtStr &strReason ) );

	const char *m_szName;
	int m_iGameState;							// ASW_GS_BRIEFING or ASW_GS_INGAME
	void ( *m_pfnSetup )();						// can be NULL
	float m_flDelay;							// seconds between setup and verify
	bool ( *m_pfnVerify )( CFmtStr &strReason );	// NULL if there is nothing to verify in this DLL
	RD_SplitScreenCheck_t *m_pNext;

	static RD_SplitScreenCheck_t *s_pFirst;
	static RD_SplitScreenCheck_t *Find( const char *szName );
};

// Every check needs to be registered in the client. Checks that also verify something on the server are registered there too.
#define RD_SPLITSCREEN_CHECK( name, state, setup, delay, verify ) \
	static RD_SplitScreenCheck_t s_SplitScreenCheck_##name( #name, state, setup, delay, verify )

#ifdef CLIENT_DLL
// Runs a console command later, for setups that have multiple steps.
void RD_SplitScreenTest_QueueCommand( float flDelay, const char *pszCommand );

// Simulated sticks, in the same units as Steam Input: -1 to 1, positive Y is up.
void RD_SplitScreenTest_SetFakeAxes( int nSlot, float flMoveX, float flMoveY, float flLookX, float flLookY );
void RD_SplitScreenTest_ClearFakeAxes();
bool RD_SplitScreenTest_GetFakeAxes( int nSlot, float *flMoveX, float *flMoveY, float *flLookX, float *flLookY );

// Simulated mouse, so that checks don't depend on the real one, which somebody may be using.
bool RD_SplitScreenTest_GetFakeMouse( int &x, int &y );
bool RD_SplitScreenTest_MoveFakeMouse( int x, int y );	// returns false if the mouse isn't simulated

// Simulated stick of the first controller as the engine sees it, without Steam Input.
bool RD_SplitScreenTest_GetFakeEngineAxis( int nJoystick, float &flValue );

// After rd_ss_play, prints each kind of controller input that a player gets, once.
void RD_SplitScreenTest_LogInput( int nSlot, const char *szInput );
void RD_SplitScreenTest_LogGlyph( int nSlot, const char *szKey, int nTall );

// Test runs must not write anything to the Steam account or the medal store, not even for the first player.
bool RD_SplitScreenTest_BlocksProgress();
#else
inline bool RD_SplitScreenTest_BlocksProgress() { return false; }	// shared code, the server has nothing to block

// Checks that are started with +map need guests outside of local co-op.
bool RD_SplitScreenTest_AllowsGuests();
#endif

#elif defined( CLIENT_DLL )

inline bool RD_SplitScreenTest_GetFakeAxes( int nSlot, float *flMoveX, float *flMoveY, float *flLookX, float *flLookY ) { return false; }
inline bool RD_SplitScreenTest_GetFakeMouse( int &x, int &y ) { return false; }
inline bool RD_SplitScreenTest_MoveFakeMouse( int x, int y ) { return false; }
inline bool RD_SplitScreenTest_GetFakeEngineAxis( int nJoystick, float &flValue ) { return false; }
inline void RD_SplitScreenTest_LogInput( int nSlot, const char *szInput ) {}
inline void RD_SplitScreenTest_LogGlyph( int nSlot, const char *szKey, int nTall ) {}
inline bool RD_SplitScreenTest_BlocksProgress() { return false; }

#else

inline bool RD_SplitScreenTest_BlocksProgress() { return false; }
inline bool RD_SplitScreenTest_AllowsGuests() { return false; }

#endif
