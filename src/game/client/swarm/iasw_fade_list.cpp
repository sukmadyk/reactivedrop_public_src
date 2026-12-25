#include "cbase.h"
#include "iasw_fade_list.h"
#include "c_func_asw_fade.h"
#include "c_prop_asw_fade.h"
#include "asw_fade_proxy_shared.h"
#include "c_asw_player.h"
#include "c_asw_marine.h"
#include "c_asw_marine_resource.h"
#include "c_asw_game_resource.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

IMPLEMENT_AUTO_LIST( IASW_Fade_List_ );

ConVar asw_fade_duration( "asw_fade_duration", "0.5", FCVAR_NONE, "", true, 0.01f, false, 0 );
ConVar asw_debug_fade( "asw_debug_fade", "0", FCVAR_NONE );
extern ConVar asw_allow_detach;

int IASW_Fade_List::s_iFadeReflectionDepth = 0;

IASW_Fade_List::IASW_Fade_List() : IASW_Fade_List_( true )
{
	for ( int i = 0; i < NELEMS( m_Slots ); i++ )
	{
		m_Slots[i].m_iLastControls = ASWC_TOPDOWN;
		m_Slots[i].m_hLastNPC = NULL;
		m_Slots[i].m_flInterpStart = 0;
		m_Slots[i].m_nAlpha = 255;
		m_Slots[i].m_bFaded = false;
	}
	m_bHasProxies = false;
	m_bCollideWithMarines = true;
	m_fVisibleToMarine = UINT32_MAX;
	m_bSolidWhenInvisible = false;
}

void IASW_Fade_List::DisableFading()
{
	s_iFadeReflectionDepth++;

	if ( s_iFadeReflectionDepth != 1 )
		return;

	FOR_EACH_VEC( IASW_Fade_List_::AutoList(), i )
	{
		IASW_Fade_List *pItem = assert_cast<IASW_Fade_List *>( IASW_Fade_List_::AutoList()[i] );
		C_BaseEntity *pEnt = pItem->GetEntity();

		pItem->m_nSavedAlpha = pEnt->GetRenderAlpha();
		pEnt->SetRenderAlpha( pItem->m_nNormalOpacity );
	}

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	if ( pPlayer && pPlayer->GetASWControls() == ASWC_FIRSTPERSON && !asw_allow_detach.GetBool() )
	{
		C_ASW_Marine *pViewMarine = C_ASW_Marine::GetViewMarine();
		if ( pViewMarine )
		{
			pViewMarine->ForceVisibleFirstPerson( true );
		}
	}
}

void IASW_Fade_List::EnableFading()
{
	s_iFadeReflectionDepth--;

	if ( s_iFadeReflectionDepth != 0 )
		return;

	FOR_EACH_VEC( IASW_Fade_List_::AutoList(), i )
	{
		IASW_Fade_List *pItem = assert_cast<IASW_Fade_List *>( IASW_Fade_List_::AutoList()[i] );
		C_BaseEntity *pEnt = pItem->GetEntity();

		pEnt->SetRenderAlpha( pItem->m_nSavedAlpha );
	}

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	if ( pPlayer && pPlayer->GetASWControls() == ASWC_FIRSTPERSON && !asw_allow_detach.GetBool() )
	{
		C_ASW_Marine *pViewMarine = C_ASW_Marine::GetViewMarine();
		if ( pViewMarine )
		{
			pViewMarine->ForceVisibleFirstPerson( false );
		}
	}
}

void IASW_Fade_List::ApplyForSlot( int nSlot )
{
	Assert( nSlot >= 0 && nSlot < MAX_SPLITSCREEN_PLAYERS );

	FOR_EACH_VEC( IASW_Fade_List_::AutoList(), i )
	{
		IASW_Fade_List *pItem = assert_cast<IASW_Fade_List *>( IASW_Fade_List_::AutoList()[i] );
		pItem->GetEntity()->SetRenderAlpha( pItem->m_Slots[nSlot].m_nAlpha );
	}
}

bool IASW_Fade_List::ShouldFade( C_ASW_Inhabitable_NPC *pNPC )
{
	HACK_GETLOCALPLAYER_GUARD( "need to know who our view NPC is" );

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	if ( !m_bAllowFade || !pNPC || !pPlayer )
	{
		return false;
	}

	if ( pPlayer->GetASWControls() == ASWC_TOPDOWN )
	{
		if ( m_bHasProxies )
		{
			Vector vecEyePosition = pNPC->EyePosition();

			bool bShouldFade = false;

#ifdef DBGFLAG_ASSERT
			bool bAtLeastOneProxy = false;
#endif
			for ( C_BaseEntity *pEnt = GetEntity()->FirstMoveChild(); pEnt; pEnt = pEnt->NextMovePeer() )
			{
				C_Point_ASW_Fade_Proxy *pProxy = dynamic_cast< C_Point_ASW_Fade_Proxy * >( pEnt );
				if ( pProxy )
				{
					if ( pProxy->ShouldFade( vecEyePosition ) )
					{
						if ( !asw_debug_fade.GetBool() )
						{
							return true;
						}

						bShouldFade = true;
					}

#ifdef DBGFLAG_ASSERT
					bAtLeastOneProxy = true;
#endif
				}
			}

			Assert( bAtLeastOneProxy );

			return bShouldFade;
		}

		Vector vecTestOrigin = pNPC->GetAbsOrigin();

		Vector vecFadeOrigin = GetFadeOrigin();
		if ( asw_debug_fade.GetBool() )
		{
			Vector vecTarget = vecFadeOrigin;
			vecTarget.z = vecTestOrigin.z;
			NDebugOverlay::Line( vecFadeOrigin, vecTarget, vecTestOrigin.z < vecFadeOrigin.z ? 0 : 255, vecTestOrigin.z < vecFadeOrigin.z ? 255 : 0, 0, false, 0.01f );
		}

		return vecTestOrigin.z < vecFadeOrigin.z;
	}

	return false;
}

void IASW_Fade_List::OnFadeDataChanged( DataUpdateType_t updateType )
{
	C_BaseEntity *pEnt = GetEntity();

	if ( updateType == DATA_UPDATE_CREATED )
	{
		pEnt->SetNextClientThink( CLIENT_THINK_ALWAYS );
		m_nNormalOpacity = pEnt->GetRenderAlpha();
		for ( int i = 0; i < NELEMS( m_Slots ); i++ )
		{
			m_Slots[i].m_bFaded = false;
			m_Slots[i].m_nAlpha = m_nNormalOpacity;
		}
	}

	if ( pEnt->GetRenderMode() == kRenderNormal )
	{
		pEnt->SetRenderMode( kRenderTransTexture );
	}
}

void IASW_Fade_List::ClientFadeThink()
{
	FOR_EACH_VALID_SPLITSCREEN_PLAYER( i )
	{
		ACTIVE_SPLITSCREEN_PLAYER_GUARD( i );
		ClientFadeThinkForSlot( i );
	}

	// with more local players, ApplyForSlot changes this before each view is drawn
	GetEntity()->SetRenderAlpha( m_Slots[0].m_nAlpha );
}

void IASW_Fade_List::ClientFadeThinkForSlot( int nSlot )
{
	SlotState_t &slot = m_Slots[nSlot];

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	if ( !pPlayer )
	{
		return;
	}

	C_ASW_Inhabitable_NPC *pNPC = pPlayer->GetViewNPC();
	if ( !pNPC )
	{
		return;
	}

	int iMR = -1;
	if ( C_ASW_Marine *pMarine = C_ASW_Marine::AsMarine( pNPC ) )
	{
		if ( C_ASW_Marine_Resource *pMR = pMarine->GetMarineResource() )
		{
			C_ASW_Game_Resource *pGameResource = ASWGameResource();
			Assert( pGameResource );
			if ( pGameResource )
			{
				iMR = pGameResource->GetMarineResourceIndex( pMR );
			}
		}
	}

	bool bVisible = iMR == -1 || ( m_fVisibleToMarine & ( 1u << iMR ) ) != 0;
	bool bFade = !bVisible || ShouldFade( pNPC );
	byte target = bFade ? bVisible ? m_nFadeOpacity : 0 : m_nNormalOpacity;
	byte prev = bFade ? m_nNormalOpacity : m_nFadeOpacity;
	if ( bFade != slot.m_bFaded )
	{
		slot.m_bFaded = bFade;
		slot.m_flInterpStart = gpGlobals->curtime - fabs( ( m_nFadeOpacity != m_nNormalOpacity ) ? asw_fade_duration.GetFloat() * ( slot.m_nAlpha - prev ) / ( m_nFadeOpacity - m_nNormalOpacity ) : asw_fade_duration.GetFloat() );
		slot.m_flInterpStart = MAX( 0, slot.m_flInterpStart );
	}

	if ( !bVisible || pPlayer->GetASWControls() != slot.m_iLastControls || pNPC != slot.m_hLastNPC.Get() || !m_bAllowFade )
	{
		slot.m_iLastControls = pPlayer->GetASWControls();
		slot.m_hLastNPC = pNPC;
		slot.m_flInterpStart = 0;
		slot.m_nAlpha = target;
		return;
	}

	if ( slot.m_flInterpStart + asw_fade_duration.GetFloat() <= gpGlobals->curtime )
	{
		slot.m_nAlpha = target;
	}
	else if ( slot.m_flInterpStart > 0 )
	{
		slot.m_nAlpha = Lerp( ( gpGlobals->curtime - slot.m_flInterpStart ) / asw_fade_duration.GetFloat(), prev, target );
	}
}
