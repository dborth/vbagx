/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * SdlEmulatorAudio.cpp
 ***************************************************************************/
#include <string.h>
#include "SdlEmulatorAudio.h"
#include "../Platform.h"

// Declared here rather than by including vbagx.h and the core's Globals.h, to keep the core's
// headers out of a driver that includes SDL's
enum class AppRequest { NONE, MENU };
extern AppRequest appRequest;
extern bool turboMode;

namespace
{
	inline bool isForeground() { return platform->getStatus() == Status::Running; }
}

SdlEmulatorAudio::SdlEmulatorAudio()
{
	memset(ring, 0, sizeof(ring));
	memset(staging, 0, sizeof(staging));
}

SdlEmulatorAudio::~SdlEmulatorAudio() {}

void SdlEmulatorAudio::init() {}

void SdlEmulatorAudio::resetAudio()
{
	// Called when loading a new game - wipe any stale buffered audio so playback
	// doesn't open with leftovers from whatever was running before.
	MutexLock guard(lock);
	memset(ring, 0, sizeof(ring));
	writtenTotal = 0;
	readTotal = 0;
	playing = false;
	primed = false;
	rateState = RATE_STATE_NEUTRAL;
}

void SdlEmulatorAudio::startAudio()
{
	MutexLock guard(lock);
	enabled = true;
}

void SdlEmulatorAudio::stopAudio()
{
	MutexLock guard(lock);
	enabled = false;
	playing = false;
	primed = false;
}

int SdlEmulatorAudio::getUnplayed()
{
	MutexLock guard(lock);
	if(!primed)
		return -1;
	return (int)((writtenTotal - readTotal) / COMMIT_FRAMES);
}

bool SdlEmulatorAudio::canWrite()
{
	if(appRequest == AppRequest::MENU)
	{
		stopAudio();
		return false;
	}

	MutexLock guard(lock);
	return (writtenTotal - readTotal) < MAX_QUEUED_FRAMES;
}

double SdlEmulatorAudio::getDynamicRate()
{
	if(turboMode)
	{
		rateState = RATE_STATE_NEUTRAL;
		return RATE_NEUTRAL;
	}

	uint32_t unplayed;
	{
		MutexLock guard(lock);
		unplayed = (uint32_t)(writtenTotal - readTotal);
	}

	if(rateState == RATE_STATE_DRAINING && unplayed <= HIGH_RELEASE_FRAMES)
		rateState = RATE_STATE_NEUTRAL;
	else if(rateState == RATE_STATE_FILLING && unplayed >= LOW_RELEASE_FRAMES)
		rateState = RATE_STATE_NEUTRAL;

	if(unplayed > HIGH_WATER_FRAMES)
		rateState = RATE_STATE_DRAINING;
	else if(unplayed < LOW_WATER_FRAMES)
		rateState = RATE_STATE_FILLING;

	if(rateState == RATE_STATE_DRAINING)
		return (unplayed >= HIGH_CRITICAL_FRAMES) ? RATE_EMERGENCY_SLOW_DOWN : RATE_SLOW_DOWN;
	if(rateState == RATE_STATE_FILLING)
		return (unplayed <= CRITICAL_FRAMES) ? RATE_EMERGENCY_SPEED_UP : RATE_SPEED_UP;
	return RATE_NEUTRAL;
}

u16* SdlEmulatorAudio::getWriteBuffer()
{
	return reinterpret_cast<u16*>(staging);
}

void SdlEmulatorAudio::commitWrite()
{
	if(!isForeground())
		return;

	MutexLock guard(lock);

	// Never overwrite frames the mixer hasn't taken. The core checks canWrite() first
	if((writtenTotal - readTotal) + COMMIT_FRAMES > RING_FRAMES)
		return;

	// writtenTotal is always a whole number of buffers, so a buffer never wraps
	memcpy(&ring[(size_t)(writtenTotal % RING_FRAMES) * 2], staging, sizeof(staging));
	writtenTotal += COMMIT_FRAMES;

	if(enabled && !playing && (writtenTotal - readTotal) >= START_LEVEL_FRAMES)
	{
		playing = true;
		primed = true;
	}
}

void SdlEmulatorAudio::mixInto(float * mix, int frames)
{
	MutexLock guard(lock);

	if(!enabled || !playing)
		return;

	const uint64_t queued = writtenTotal - readTotal;
	int take = frames;
	if((uint64_t)take > queued)
	{
		// Ran dry: play what there is, and wait for START_LEVEL_FRAMES again rather than
		// stutter through a queue that is refilling a buffer at a time
		take = (int)queued;
		playing = false;
	}

	const float scale = 1.0f / 32768.0f;
	uint32_t pos = (uint32_t)(readTotal % RING_FRAMES);
	for(int i = 0; i < take; i++)
	{
		mix[i * 2 + 0] += ring[(size_t)pos * 2 + 0] * scale;
		mix[i * 2 + 1] += ring[(size_t)pos * 2 + 1] * scale;
		if(++pos == RING_FRAMES)
			pos = 0;
	}
	readTotal += (uint64_t)take;
}
