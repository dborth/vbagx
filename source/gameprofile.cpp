/****************************************************************************
 * gameprofile.cpp
 *
 * See gameprofile.h. Only Super Game Boy games can use more than one
 * controller: GBA and GBC multiplayer needs a link cable, which is not emulated.
 ***************************************************************************/
#include <algorithm>
#include <zlib.h>

#include "vbagx.h"
#include "vbasupport.h"
#include "playerseats.h"
#include "gameprofile.h"
#include "gamedb.h"
#include "vba/gb/gb.h"
#include "vba/gb/gbGlobals.h"
#include "vba/gb/gbSGB.h"

static GameProfile profile;

//!Rumble and tilt, from the cartridge type in a Game Boy header
static uint8_t GbHardware(uint8_t type)
{
	if(type >= 0x1C && type <= 0x1E)
		return HW_RUMBLE; // MBC5 with a motor
	if(type == 0x22)
		return HW_TILT | HW_RUMBLE; // MBC7
	return 0;
}

static GameProfile Lookup()
{
	GameProfile game;

	if(cartridgeType == CARTRIDGE_GB && gbRom && gbRomSize > 0x14F)
	{
		// only a Super Game Boy game can have more than one player
		game.players = GameDbSgbPlayers(crc32(crc32(0, NULL, 0), gbRom, gbRomSize));
		game.hardware = GbHardware(gbRom[0x147]);
	}
	else if(cartridgeType == CARTRIDGE_GBA)
	{
		game.players = 1; // multiplayer needs a link cable
		game.hardware = gbaHardware;
	}
	return game;
}

void GameProfile_Load()
{
	profile = Lookup();
	PlayerSeats::Reset();
}

const GameProfile& GameProfile_Get() { return profile; }

PlayersSetup GameProfile_PlayersSetup()
{
	const bool gb = cartridgeType == CARTRIDGE_GB;
	PlayersSetup setup;
	setup.places = 1;
	if(gb && gbSgbMode)
	{
		// the list's count, or more if the running game has asked for more
		const int asked = gbSgbFourPlayers ? 4 : gbSgbMultiplayer ? 2 : 1;
		setup.places = std::max(profile.players, asked);
	}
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
