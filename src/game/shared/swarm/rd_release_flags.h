#pragma once

//#define RD_DISABLE_ALL_RELEASE_FLAGS
#ifndef RD_DISABLE_ALL_RELEASE_FLAGS

// new campaigns sort at the start of the list until some time has passed,
// after which point they are put in approximate order of difficulty
#define RD_NEW_CAMPAIGN_SPOTLIGHT

// new campaigns
//#define RD_6A_CAMPAIGNS_ADANAXIS
//#define RD__CAMPAIGNS_DEADCITY

// 7th anniversary
#define RD_7A_CHATWHEEL
#define RD_7A_CRAFTING
#define RD_7A_DROPS
//#define RD_7A_ENEMIES
#define RD_7A_LOADOUTS
//#define RD_7A_QUESTS
#define RD_7A_WEAPONS

// features that are not ready for prime time
//#define RD_BONUS_MISSION_ACHIEVEMENTS
//#define RD_FADE_SINGLE_EDICT

// local co-op for up to 4 players on one computer
// (define RD_SPLITSCREEN_DISABLED on the command line to build without it)
#ifndef RD_SPLITSCREEN_DISABLED
#define RD_SPLITSCREEN_ENABLED
#endif

// newer steam api
// this check ensures we can easily switch back to older ones if the feature
// is not ready for release because we find unexpected issues
// (define RD_OLD_STEAMAPI on the command line to build for a game with an older steam_api.dll)
#ifndef RD_OLD_STEAMAPI
#define RD_NEW_STEAMAPI
#endif

#define RD_IS_RELEASE 0
#else
// new campaigns sort at the start of the list until some time has passed,
// after which point they are put in approximate order of difficulty
#define RD_NEW_CAMPAIGN_SPOTLIGHT

// testing in production, starting january 1st 2024
#define RD_7A_DROPS_PRE
// testing in production, starting december 1st 2024
#define RD_7A_DROPS

#define RD_NEW_STEAMAPI

#define RD_IS_RELEASE 1
#endif
