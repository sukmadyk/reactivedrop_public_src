#pragma once

#include "steam/isteaminput.h"

namespace vgui
{
	class IImage;
}

class CRD_Steam_Controller;
class C_ASW_Player;

// CRD_Steam_Input: game system that handles communication with the Steam Input API.
class CRD_Steam_Input final : public CAutoGameSystemPerFrame
{
public:
	CRD_Steam_Input();

	void PostInit() override;
	void Shutdown() override;
	void Update( float frametime ) override;

	CRD_Steam_Controller *FindController( InputHandle_t hController ) const;
	CRD_Steam_Controller *FindOrAddController( InputHandle_t hController );
	int GetJoystickCount();
	bool HasController( int nSlot ) const;
	// Connects and disconnects controllers if Steam didn't report it.
	void SyncControllers( const InputHandle_t *pConnected, int nConnected );
	void AssignController( InputHandle_t hController, int nSlot );	// -1 is a free controller, see CRD_SplitScreen_Join
	void AssignAllToFirstPlayer();
	// In split-screen, controllers belong to players by their Steam Input assignment. The engine reads the same
	// controllers through XInput (even after EnableJoystickInput( false )) and would give them to the first player.
	bool ShouldIgnoreEngineJoysticks() const;
	const char *Key_LookupBindingEx( const char *pBinding, int iUserId = -1, int iStartCount = 0, int iAllowJoystick = -1 );
	bool IsSteamInputBind( const char *szBinding );
	static const char *OriginPlaceholderString( EInputActionOrigin eOrigin );
	static EInputActionOrigin OriginFromPlaceholderString( const char *szKey );
	static bool IsOriginPlaceholderString( const char *szKey );
	static const char *NameForOrigin( EInputActionOrigin eOrigin );
	static const char *NameForOrigin( const char *szKey );
	vgui::HTexture GlyphForOrigin( EInputActionOrigin eOrigin );
	vgui::IImage *GlyphImageForOrigin( EInputActionOrigin eOrigin );
	void DrawLegacyControllerGlyph( const char *szKey, int x, int y, int iCenterX, int iCenterY, vgui::HFont hFont, int nSlot = GET_ACTIVE_SPLITSCREEN_SLOT(), Color color = Color{ 255, 255, 255, 255 } );
	bool GetGameAxes( int nSlot, float *flMoveX, float *flMoveY, float *flLookX, float *flLookY );
	bool GetMenuNavigateOffset( int nSlot, float *flMenuNavigateX, float *flMenuNavigateY );
	InputActionSetHandle_t DetermineActionSet( CUtlVector<InputActionSetHandle_t> *pLayers, int nSlot = GET_ACTIVE_SPLITSCREEN_SLOT() );
	void SetRumble( float fLeftMotor, float fRightMotor, int userId = INVALID_USER_ID );
	void StopRumble( int userId = INVALID_USER_ID );

	STEAM_CALLBACK( CRD_Steam_Input, OnSteamInputDeviceConnected, SteamInputDeviceConnected_t );
	STEAM_CALLBACK( CRD_Steam_Input, OnSteamInputDeviceDisconnected, SteamInputDeviceDisconnected_t );
	STEAM_CALLBACK( CRD_Steam_Input, OnSteamInputConfigurationLoaded, SteamInputConfigurationLoaded_t );
	static void OnActionEvent( SteamInputActionEvent_t *pEvent );

	bool m_bInitialized;
	CUtlVectorAutoPurge<CRD_Steam_Controller *> m_Controllers;
	CUtlMap<EInputActionOrigin, vgui::IImage *> m_GlyphTextures;
	struct
	{
		InputActionSetHandle_t InGame;
		InputActionSetHandle_t Menus;
	} m_ActionSets;
	struct
	{
		InputActionSetHandle_t InGameMenus;
	} m_ActionSetLayers;
	struct
	{
		InputAnalogActionHandle_t Move;
		InputAnalogActionHandle_t Look;
		InputAnalogActionHandle_t MenuNavigate;
	} m_AnalogActions;
	double m_flNextSyncTime{};
	InputHandle_t m_hLastControllerWithEvent{};
	float m_flLastInputTime{};
};

class CRD_Steam_Input_Bind;

// CRD_Steam_Controller: a gamepad/controller accessed via the Steam Input API. not necessarily a Steam controller.
class CRD_Steam_Controller final
{
public:
	CRD_Steam_Controller( InputHandle_t hController );
	~CRD_Steam_Controller();

	void OnConnected();
	void OnDisconnected();
	void OnConfigurationLoaded( SteamInputConfigurationLoaded_t *pParam );
	void OnFrame( ISteamInput *pSteamInput );
	void OnDigitalAction( InputDigitalActionHandle_t hAction, bool bState );
	void OnAnalogAction( InputAnalogActionHandle_t hAction, EInputSourceMode mode, float x, float y );

	bool HasButton( const char *szBind ) const;
	// What a button that has pBind in the layout does. In split-screen, some buttons do something else if the layout leaves it out.
	const char *GetBindOfButton( const CRD_Steam_Input_Bind *pBind ) const;
	// Lets go of everything this controller holds down for its player.
	void ReleaseButtons();

	const InputHandle_t m_hController;
	bool m_bConnected;
	bool m_bJustChangedActionSet;
	bool m_bSeenBySteam;	// false for simulated controllers
	int m_nMissingFromSteam;
	int m_nLostSlot;	// the player who had this controller when it was disconnected, or -1
	bool m_bForceActionSet;
	int m_SplitScreenPlayerIndex;
	Color m_LastPlayerColor;

private:
	CUtlVector<const char *> m_HeldBinds;
};

class CRD_Steam_Input_Bind final
{
public:
	CRD_Steam_Input_Bind( const char *szActionName, const char *szBind, const char *szForceActionSet, bool bIgnoreOnActionSetChange = false );

private:
	const char *m_szActionName;
	const char *m_szBind;
	const char *m_szForceActionSet;
	InputDigitalActionHandle_t m_hAction;
	InputActionSetHandle_t m_hForceActionSet;
	bool m_bIgnoreOnActionSetChange;

	CRD_Steam_Input_Bind *m_pNext;
	static CRD_Steam_Input_Bind *s_pBinds;
	static CRD_Steam_Input_Bind *s_pLastBind;

	friend class CRD_Steam_Input;
	friend class CRD_Steam_Controller;
#ifdef RD_SPLITSCREEN_ENABLED
	friend void RD_SplitScreenTest_PressPad( InputHandle_t hController, const char *szBind, bool bPressed );
#endif
};

#define RD_STEAM_INPUT_BIND( ActionName, ... ) CRD_Steam_Input_Bind SteamInputBind_##ActionName( #ActionName, __VA_ARGS__ )

extern CRD_Steam_Input g_RD_Steam_Input;
