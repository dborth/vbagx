# Game database

VBA GX keeps what it knows about particular games in two places:

- `source/gbaoverrides.h`, edited by hand: GBA save type, clock, mirroring, flash size and the
  hardware on the cartridge, by game ID or CRC32.
- `source/gamedb_data.h`, generated: the Game Boy games that take more than one controller on a
  Super Game Boy, by CRC32.

The generated file is committed: builds need neither Python nor a network. To change it, edit
`sgb_players.txt`, then regenerate:

    git clone https://github.com/libretro/libretro-database.git
    git -C libretro-database checkout 59bfa1229898683cb3014219ec8130b62157c429
    tools/gamedb/generate.py libretro-database
    make -C test/unit

ROM CRCs come from [libretro-database](https://github.com/libretro/libretro-database), licensed
CC BY-SA 4.0.
