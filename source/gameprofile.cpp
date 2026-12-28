/****************************************************************************
 * gameprofile.cpp
 *
 * See gameprofile.h. Only Super Game Boy games can use more than one
 * controller: GBA and GBC multiplayer needs a link cable, which is not emulated.
 ***************************************************************************/
#include <algorithm>

#include "vbagx.h"
#include "vbasupport.h"
#include "playerseats.h"
#include "gameprofile.h"
#include "vba/gb/gb.h"
#include "vba/gb/gbGlobals.h"
#include "vba/gb/gbSGB.h"

static GameProfile profile;

//!Looks the game up. There is no list yet: every game is unknown
static GameProfile Lookup()
{
	return GameProfile();
}

void GameProfile_Load()
{
	profile = Lookup();
	PlayerSeats::Reset();
}

PlayersSetup GameProfile_PlayersSetup()
{
	const bool gb = cartridgeType == CARTRIDGE_GB;
	const int most = gb && gbSgbMode ? 4 : 1;
	PlayersSetup setup;
	setup.places = profile.players > 0 ? std::min(profile.players, most) : most;
	// a Super Game Boy game being run as something else
	if(profile.players > 1 && gb && !gbSgbMode && gbRom && gbRom[0x146] == 0x03)
	{
		setup.notice = "More players need Super Game Boy mode. Unsaved progress is lost.";
		setup.action = "Switch and reset";
	}
	return setup;
}

void GameProfile_ApplyAction()
{
	gbEmulatorType = 2; // Super Game Boy, until the next game is loaded
	emulator.emuReset();
}
