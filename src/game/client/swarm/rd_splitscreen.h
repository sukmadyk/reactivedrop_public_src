#pragma once

#include <vgui/VGUI.h>

namespace vgui { class Panel; }

// Which split-screen player a window belongs to. 0 for windows outside of the guests' parts of the screen.
int RD_GetPanelSplitScreenSlot( vgui::VPANEL vPanel );

// IsCursorOver for in-game windows. Guests don't have a mouse, their cursor is on the control their controller has selected.
bool RD_IsCursorOver( vgui::Panel *pPanel );

// Think, layout, scheme and command functions of panels run as the first player. This switches to the player who owns the panel.
#define RD_SPLITSCREEN_PANEL_GUARD() ACTIVE_SPLITSCREEN_PLAYER_GUARD_VGUI( RD_GetPanelSplitScreenSlot( GetVPanel() ) )
