// Host test for source/gamedb.cpp: make -C test/unit
#include <assert.h>
#include <stdio.h>

#include "../../source/gamedb.cpp"

int main()
{
	const size_t count = std::end(gameDbEntries) - std::begin(gameDbEntries);

	for(size_t i = 0; i < count; i++)
	{
		assert((gameDbEntries[i] & 0xFF) == 2 || (gameDbEntries[i] & 0xFF) == 4);
		assert(i == 0 || (gameDbEntries[i - 1] >> 8) < (gameDbEntries[i] >> 8));
	}

	assert(GameDbSgbPlayers(0xC775F488) == 2); // Street Fighter II (Japan) (SGB Enhanced)
	assert(GameDbSgbPlayers(0x927B57A1) == 4); // Wario Blast Featuring Bomberman! (USA, Europe) (SGB Enhanced)
	assert(GameDbSgbPlayers(0x63F9407D) == 0); // Tetris (Japan) (En)
	assert(GameDbSgbPlayers(0xAC793B54) == 2); // Killer Instinct (USA, Europe) (SGB Enhanced)
	assert(GameDbSgbPlayers(0x00000000) == 0);
	assert(GameDbSgbPlayers(0xFFFFFFFF) == 0);

	printf("gamedb: %u entries OK\n", (unsigned)count);
	return 0;
}
