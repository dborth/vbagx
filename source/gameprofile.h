/****************************************************************************
 * gameprofile.h
 *
 * What is known about the game that was loaded, and the controller settings
 * that follow from it. They last as long as the game does: loading a game sets
 * them all again.
 ***************************************************************************/
#pragma once

#include <stdint.h>
#include "menu/playerspanel.h"

//!Hardware on the cartridge itself
enum : uint8_t
{
	HW_RUMBLE = 1,
	HW_SOLAR = 2,	//!< light sensor
	HW_TILT = 4,	//!< accelerometer
	HW_GYRO = 8
};

struct GameProfile
{
	int players = 0;		//!< how many the game takes; 0 when the game is not known
	uint8_t hardware = 0;	//!< HW_* flags
};

//!Call when a game has been loaded
void GameProfile_Load();

//!What is known about the loaded game
const GameProfile& GameProfile_Get();

//!The places the game has with the current setup, for the footer and the Players panel
PlayersSetup GameProfile_PlayersSetup();

//!Does what the notice of GameProfile_PlayersSetup() offers
void GameProfile_ApplyAction();
