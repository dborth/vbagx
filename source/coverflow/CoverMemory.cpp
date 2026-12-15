/****************************************************************************
 * Visual Boy Advance GX
 *
 * CoverMemory.cpp
 ***************************************************************************/
#include "CoverMemory.h"

#include <cstdlib>

#include "../drivers/Platform.h"
#include "../drivers/VideoDriver.h"
#include "../drivers/TexturePool.h"
#include "../drivers/Logger.h"
#include "../memmanager.h"

namespace
{
#if defined(HW_RVL) || defined(HW_DOL)
	// The menu's heap (MenuMemory::heapSpace): the covers are allocated from it like any other menu memory, so
	// nothing outside MenuMemory is used. It is destroyed when a game starts: Release() runs before that.
	class PoolMemory : public TexturePoolMemory
	{
		public:
			void * allocate(size_t bytes) override { return memspace_malloc((uint32_t)bytes); }
			void deallocate(void * block) override { memspace_free(block); }
			const char * name() const override { return "the menu heap"; }
	};
#endif
	// (Wii U has no pool: its renderer says so in DoAcquire(), before one would be needed)

#if defined(HW_RVL) || defined(HW_DOL)
	PoolMemory poolMemory;
#endif
	TexturePool pool;
	bool acquired = false;
	CoverMemory::Plan currentPlan;

	const int MAX_LISTENERS = 4;
	struct Listener { CoverMemory::ReleaseListener fn; void * context; };
	Listener listeners[MAX_LISTENERS];
	int listenerCount = 0;

	bool DoAcquire()
	{
		ImageRenderer * renderer = platform && platform->getVideo() ? platform->getVideo()->getImageRenderer() : nullptr;
		if(!renderer)
			return false;

		CoverMemory::Plan plan;
		plan.coverWidth = COVERFLOW_COVER_W;
		plan.coverHeight = COVERFLOW_COVER_H;

		if(!renderer->supportsTexturePool(TextureFormat::RGB565))
		{
			// Wii U: plain RGBA8 textures, no budget
			plan.cacheCapacity = COVERFLOW_UNPOOLED_CACHE;
			currentPlan = plan;
			LOG_INFO("[coverflow] no texture pool on this platform; cache of %d covers", plan.cacheCapacity);
			return true;
		}

#if defined(HW_RVL) || defined(HW_DOL)
		const size_t slotBytes = renderer->textureBytes(COVERFLOW_COVER_W, COVERFLOW_COVER_H, TextureFormat::RGB565);
		int slots = CoverMemory::PlanSlots(COVERFLOW_POOL_BYTES, slotBytes, COVERFLOW_MIN_SLOTS, COVERFLOW_MAX_SLOTS);

		// If the block does not fit, ask for a smaller one before giving up
		while(slots >= COVERFLOW_MIN_SLOTS && !pool.reserve(poolMemory, TextureFormat::RGB565, COVERFLOW_COVER_W, COVERFLOW_COVER_H, slotBytes, slots))
		{
			LOG_WARN("[coverflow] %d x %u bytes from %s did not fit", slots, (unsigned)slotBytes, poolMemory.name());
			slots = slots * 3 / 4;
		}
		if(!pool.isReserved())
		{
			LOG_WARN("[coverflow] not enough memory for the cover views; staying with the list");
			return false;
		}

		renderer->setTexturePool(&pool);
		plan.pool = &pool;
		plan.cacheCapacity = pool.slotCount();
		currentPlan = plan;
		LOG_INFO("[coverflow] %d covers, %u KiB from %s", pool.slotCount(), (unsigned)(pool.blockBytes() / 1024), poolMemory.name());
		return true;
#else
		return false;	// a renderer that offers a pool, on a platform with no memory to give it one
#endif
	}
}

namespace CoverMemory
{
	bool Acquire(Plan * plan)
	{
		if(!acquired)
			acquired = DoAcquire();
		if(plan)
			*plan = acquired ? currentPlan : Plan();
		return acquired;
	}

	void Release()
	{
		if(!acquired)
			return;

		// Listeners first: the cache must drop its textures while the block still exists.
		// Backwards, so a listener that removes itself (RemoveReleaseListener() moves the last one into its place)
		// does not make the loop skip another.
		for(int i = listenerCount - 1; i >= 0; i--)
			listeners[i].fn(listeners[i].context);

		if(pool.isReserved())
		{
			LOG_INFO("[coverflow] released: at most %d of %d covers were in use", pool.highWater(), pool.slotCount());
			if(platform && platform->getVideo() && platform->getVideo()->getImageRenderer())
				platform->getVideo()->getImageRenderer()->setTexturePool(nullptr);
			const int leaked = pool.destroy();
			if(leaked)
				LOG_ERROR("[coverflow] %d cover textures were still in use when the pool was freed", leaked);
		}
		currentPlan = Plan();
		acquired = false;
	}

	bool IsAcquired() { return acquired; }

	bool AddReleaseListener(ReleaseListener listener, void * context)
	{
		for(int i = 0; i < listenerCount; i++)
			if(listeners[i].fn == listener && listeners[i].context == context)
				return true;
		if(listenerCount >= MAX_LISTENERS)
			return false;
		listeners[listenerCount++] = { listener, context };
		return true;
	}

	void RemoveReleaseListener(ReleaseListener listener, void * context)
	{
		for(int i = 0; i < listenerCount; i++)
		{
			if(listeners[i].fn == listener && listeners[i].context == context)
			{
				listeners[i] = listeners[--listenerCount];
				return;
			}
		}
	}

	Stats GetStats()
	{
		Stats s;
		s.acquired = acquired;
		if(pool.isReserved())
		{
			s.backing = pool.memoryName();
			s.blockBytes = pool.blockBytes();
			s.slots = pool.slotCount();
			s.slotsInUse = pool.inUse();
			s.highWater = pool.highWater();
		}
		return s;
	}
}
