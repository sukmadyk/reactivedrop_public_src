#pragma once

#include "igamesystem.h"

class IMatchSession;

// Starts the mission that was chosen for a session. Local co-op sessions ("game/localcoop" is 1) can't be started
// by the engine, because it gives only one player slot to offline sessions.
void RD_StartSession( IMatchSession *pSession );

#ifdef RD_SPLITSCREEN_ENABLED
// Local co-op: up to 4 players on one computer.
class CRD_SplitScreen_Join : public CAutoGameSystemPerFrame
{
public:
	CRD_SplitScreen_Join() : CAutoGameSystemPerFrame( "CRD_SplitScreen_Join" ) {}

	virtual void Update( float frametime );

private:
	void OnLocalCoopStarted();
	void OnLocalCoopEnded();

	bool m_bLocalCoop = false;
	double m_flDisconnectedTime = 0;
	double m_flNextPauseTime = 0;
	int m_nOldSplitMode = 0;
	int m_nOldPausable = 0;
};
extern CRD_SplitScreen_Join g_RD_SplitScreen_Join;
#endif
