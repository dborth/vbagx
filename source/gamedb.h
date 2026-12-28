/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * gamedb.h
 *
 * How many people a Super Game Boy game is for, by ROM CRC32. (GBA hardware
 * is in gbaoverrides.h; GB hardware is in the cartridge header.)
 ***************************************************************************/

#pragma once
#include <stdint.h>

//!2 or 4 for a listed game, otherwise 0
int GameDbSgbPlayers(uint32_t crc);
