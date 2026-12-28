/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * gamedb.cpp
 ***************************************************************************/

#include "gamedb.h"

#include <algorithm>
#include <iterator>

#include "gamedb_data.h"

int GameDbSgbPlayers(uint32_t crc)
{
	const uint32_t key = crc & 0xFFFFFF00u;
	const uint32_t * entry = std::lower_bound(std::begin(gameDbEntries), std::end(gameDbEntries), key);

	if(entry == std::end(gameDbEntries) || (*entry & 0xFFFFFF00u) != key)
		return 0;

	return *entry & 0xFF;
}
