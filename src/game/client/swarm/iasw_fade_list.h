#ifndef _INCLUDED_IASW_FADE_LIST_H
#define _INCLUDED_IASW_FADE_LIST_H
#ifdef _WIN32
#pragma once
#endif

#include "util_shared.h"
#include "asw_player_shared.h"
#include "asw_shareddefs.h"

DECLARE_AUTO_LIST( IASW_Fade_List_ );

class C_ASW_Inhabitable_NPC;

class IASW_Fade_List : public IASW_Fade_List_
{
public:
	static int s_iFadeReflectionDepth;

	IASW_Fade_List();

	byte m_nSavedAlpha;

	static void DisableFading();
	static void EnableFading();
	// before drawing the view of a split-screen player
	static void ApplyForSlot( int nSlot );

	bool ShouldFade( C_ASW_Inhabitable_NPC *pNPC );

	byte m_nNormalOpacity;
	byte m_nFadeOpacity;
	bool m_bAllowFade;
	bool m_bHasProxies;

	// split-screen players can be on different sides of the same ceiling
	struct SlotState_t
	{
		ASW_Controls_t m_iLastControls;
		CHandle<C_ASW_Inhabitable_NPC> m_hLastNPC;
		float m_flInterpStart;
		byte m_nAlpha;
		bool m_bFaded;
	};
	SlotState_t m_Slots[MAX_SPLITSCREEN_PLAYERS];

	ASSERT_INVARIANT( ASW_MAX_MARINE_RESOURCES <= 32 );
	bool m_bCollideWithMarines;
	bool m_bSolidWhenInvisible;
	uint32_t m_fVisibleToMarine;

	void OnFadeDataChanged( DataUpdateType_t updateType );
	void ClientFadeThink();
	void ClientFadeThinkForSlot( int nSlot );
	virtual Vector GetFadeOrigin() = 0;
};

#define IMPLEMENT_ASW_FADE_LIST( vecFadeOrigin ) \
	IMPLEMENT_AUTO_LIST_GET(); \
	virtual void OnDataChanged( DataUpdateType_t updateType ) override { BaseClass::OnDataChanged( updateType ); OnFadeDataChanged( updateType ); } \
	virtual void ClientThink() override { BaseClass::ClientThink(); ClientFadeThink(); } \
	virtual Vector GetFadeOrigin() override { return vecFadeOrigin; }

#endif	// _INCLUDED_IASW_FADE_LIST_H
