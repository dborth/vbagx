/****************************************************************************
 * Visual Boy Advance GX
 *
 * CoverFlowConfig.h
 *
 * Cover size and memory budget for the Cover Flow / Grid game views.
 *
 *   COVERFLOW_POOL_BYTES  Texture memory the views may use (see CoverMemory.h).
 *                       0 means "no pool" (the platform's own allocator).
 *
 * Where the memory comes from, and how much, per platform:
 *   Wii, GameCube
 *            The menu's heap (MenuMemory::heapSpace in memmanager.cpp, one
 *            block of COVERFLOW_MENU_BYTES taken from it with
 *            memspace_malloc()). Nothing else is allocated for the covers:
 *            the block goes back to the heap when the list leaves the cover
 *            views, and CoverMemory::Release() returns it before the menu's
 *            memory is torn down for a game.
 *   Wii U    no budget: no pool, plain RGBA8 textures from the heap, and a
 *            cache of COVERFLOW_UNPOOLED_CACHE covers.
 ***************************************************************************/
#pragma once

//!Largest cover texture, in design-canvas pixels. Every cover is pre-scaled to fit this box
//!while decoding, so a 640x480 source never becomes a 1.2 MB texture. Grid cells are smaller
//!and use the same slots.
#define COVERFLOW_COVER_W 160
#define COVERFLOW_COVER_H 114

#ifndef COVERFLOW_MENU_BYTES
	#define COVERFLOW_MENU_BYTES (2 * 1024 * 1024)
#endif

#ifndef COVERFLOW_POOL_BYTES
	#if defined(HW_RVL) || defined(HW_DOL)
		#define COVERFLOW_POOL_BYTES COVERFLOW_MENU_BYTES
	#else
		#define COVERFLOW_POOL_BYTES 0	// Wii U: no budget
	#endif
#endif

//!Fewest covers that make a usable view (selected + both neighbours + a little prefetch).
//!Below this the feature reports itself unavailable and the list stays in use.
#define COVERFLOW_MIN_SLOTS 9
//!More than this is never useful: the largest view (grid) keeps about 20 covers resident
#define COVERFLOW_MAX_SLOTS 40
//!Covers kept decoded on platforms with no pool (Wii U). Nothing limits the memory there, so this is
//!simply far more than a view shows: scrolling back over covers already seen never decodes them again.
//!(512 covers of 160x114 RGBA8 are 36 MiB, and only as many as were actually seen.)
#define COVERFLOW_UNPOOLED_CACHE 512
