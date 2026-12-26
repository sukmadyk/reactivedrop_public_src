#pragma once

#ifdef RD_SPLITSCREEN_ENABLED
enum RD_SplitScreenPrompt_t
{
	RD_SSP_NONE,
	RD_SSP_JOIN,
	RD_SSP_TAKE_BOT,
	RD_SSP_NO_BOT,
	RD_SSP_CONTROLLER_LOST,
	RD_SSP_CONFIRM_LEAVE,
};

// What a local co-op player is told to do in their part of the screen.
RD_SplitScreenPrompt_t RD_GetSplitScreenPrompt( int nSlot );

// Shows and hides the prompts of all local players. Called every frame of a local co-op game.
void RD_UpdateSplitScreenPrompts();
#endif
