#include "cbase.h"
#include "rd_splitscreen.h"
#include "vgui/controller_focus.h"
#include <vgui/IPanel.h>
#include <vgui_controls/Controls.h>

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

bool RD_IsCursorOver( vgui::Panel *pPanel )
{
	int nSlot = RD_GetPanelSplitScreenSlot( pPanel->GetVPanel() );
	if ( nSlot == 0 )
		return pPanel->IsCursorOver();

	const CControllerFocus *pFocus = GetControllerFocus( nSlot );
	return pFocus->m_bHasCursor && CControllerFocus::IsPanelReallyVisible( pPanel ) && pPanel->IsWithin( pFocus->m_nCursorX, pFocus->m_nCursorY );
}
