#pragma once

#include <vgui/VGUI.h>
#include <vgui/IScheme.h>

namespace vgui { class Panel; }
class C_ASW_Marine_Resource;

// Which split-screen player a window belongs to. 0 for windows outside of the guests' parts of the screen.
int RD_GetPanelSplitScreenSlot( vgui::VPANEL vPanel );

// Which local player is playing (or at least watching) this marine. -1 when nobody is.
int RD_GetLocalSlotForMarineResource( C_ASW_Marine_Resource *pMR );

// IsCursorOver for in-game windows. Guests don't have a mouse, their cursor is on the control their controller has selected.
bool RD_IsCursorOver( vgui::Panel *pPanel );

// SwarmSchemeNew, or SwarmSchemeSplit sized to a player's part of the screen. pPanel can be NULL to use the active player.
vgui::HScheme RD_LoadSwarmScheme( vgui::Panel *pPanel = NULL );
// The same scheme without loading it. Loading a scheme again resizes its fonts to the screen size of the moment.
vgui::HScheme RD_GetSwarmScheme();
// The font for numbers in the use icon. It changes with the size of the players' parts, so nobody should keep it.
vgui::HFont RD_GetUseIconFont();

// Things that are the same for the whole team (objectives, the talking commander, boss bars, waves) are on the screen once,
// in the first player's part. Health, ammo, the minimap and windows belong to each player.
inline bool RD_ShowsSharedHud() { return GET_ACTIVE_SPLITSCREEN_SLOT() == 0; }

// Think, layout, scheme and command functions of panels run as the first player. This switches to the player who owns the panel.
#define RD_SPLITSCREEN_PANEL_GUARD() ACTIVE_SPLITSCREEN_PLAYER_GUARD_VGUI( RD_GetPanelSplitScreenSlot( GetVPanel() ) )
