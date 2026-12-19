/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * NxEmulatorAudio.cpp
 ***************************************************************************/
#include "NxSwitch.h"
#include <string.h>
#include "NxEmulatorAudio.h"
#include "../Platform.h"
#include "../Mutex.h"
// Declared here rather than by including vbagx.h and the core's Globals.h, to keep the core's
// headers out of a file that includes libnx
enum class AppRequest { NONE, MENU };
extern AppRequest appRequest;
extern bool turboMode;

namespace
{
	inline bool isForeground() { return platform->getStatus() == Status::Running; }
}

NxEmulatorAudio::NxEmulatorAudio()
{
	memset(staging, 0, sizeof(staging));
}

NxEmulatorAudio::~NxEmulatorAudio()
{
	shutdown();
}

void NxEmulatorAudio::attach(void * audrvDriver, Mutex * audrvLock, int voice, int16_t * ringMemory)
{
	driver = audrvDriver;
	lock = audrvLock;
	voiceId = voice;
	ring = ringMemory;
}

void NxEmulatorAudio::init()
{
	if(!driver || !lock || !ring)
		return;

	MutexLock guard(*lock);
	ready = prepareVoice();
}

// (Re)creates the voice, with the ring as one looping wave buffer, left paused: it is unpaused
// when enough is queued, and paused again if the queue runs dry. Pausing rather than stopping
// keeps the play position, so the ring's read position is always the write position less what
// is queued. It must not play before then: nothing counts those samples, and the read position
// would stay ahead of where we think it is until the voice is made again.
bool NxEmulatorAudio::prepareVoice()
{
	LibnxAudioDriver * d = static_cast<LibnxAudioDriver *>(driver);

	// Two interleaved channels: left and right
	if(!audrvVoiceInit(d, voiceId, 2, PcmFormat_Int16, 48000))
		return false;

	audrvVoiceSetDestinationMix(d, voiceId, AUDREN_FINAL_MIX_ID);
	audrvVoiceSetMixFactor(d, voiceId, 1.0f, 0, 0);
	audrvVoiceSetMixFactor(d, voiceId, 0.0f, 0, 1);
	audrvVoiceSetMixFactor(d, voiceId, 0.0f, 1, 0);
	audrvVoiceSetMixFactor(d, voiceId, 1.0f, 1, 1);
	audrvVoiceSetVolume(d, voiceId, 1.0f);

	static AudioDriverWaveBuf waveBuf;
	memset(&waveBuf, 0, sizeof(waveBuf));
	waveBuf.data_raw = ring;
	waveBuf.size = (u64)RING_BYTES;
	waveBuf.start_sample_offset = 0;
	waveBuf.end_sample_offset = RING_FRAMES;
	waveBuf.is_looping = true;

	if(!audrvVoiceAddWaveBuf(d, voiceId, &waveBuf))
		return false;

	// Not audrvVoiceStart(): that is audrvVoiceSetPaused(false)
	audrvVoiceSetPaused(d, voiceId, true);

	voiceRunning = false;
	resyncPlayed = true;
	return true;
}

void NxEmulatorAudio::shutdown()
{
	if(!ready || !driver || !lock)
		return;

	MutexLock guard(*lock);
	audrvVoiceDrop(static_cast<LibnxAudioDriver *>(driver), voiceId);
	ready = false;
	voiceRunning = false;
}

void NxEmulatorAudio::resetAudio()
{
	// Called when loading a new game - wipe any stale buffered audio so playback
	// doesn't open with leftovers from whatever was running before.
	if(!ready)
		return;

	MutexLock guard(*lock);

	memset(ring, 0, RING_BYTES);
	armDCacheFlush(ring, RING_BYTES);

	writePos = 0;
	writtenTotal = 0;
	playedTotal = 0;
	primed = false;
	rateState = RATE_STATE_NEUTRAL;

	// The ring is played from the start again
	ready = prepareVoice();
}

void NxEmulatorAudio::stopAudio()
{
	if(!ready)
		return;

	MutexLock guard(*lock);
	enabled = false;
	audrvVoiceSetPaused(static_cast<LibnxAudioDriver *>(driver), voiceId, true);
	voiceRunning = false;
	primed = false;
}

void NxEmulatorAudio::startVoice()
{
	if(!ready)
		return;

	// Emulation is running: the voice starts as soon as enough is queued (commitWrite())
	MutexLock guard(*lock);
	enabled = true;
}

// Brings playedTotal up to what audren says it has played. Audio lock held.
void NxEmulatorAudio::applyPlayed()
{
	const u32 count = audrvVoiceGetPlayedSampleCount(static_cast<LibnxAudioDriver *>(driver), voiceId);

	if(resyncPlayed)
	{
		// The count restarts from zero when the voice is made again, and audren shows that a frame later
		lastPlayedCount = count;
		resyncPlayed = false;
		return;
	}

	playedTotal += (u32)(count - lastPlayedCount); // unsigned: wraps correctly
	lastPlayedCount = count;
}

// Frames written and not yet played. Audio lock held.
uint32_t NxEmulatorAudio::queuedFrames()
{
	// audren got past the last frame written (it ran dry before the pause took effect):
	// carry on writing from where it is now
	if(playedTotal > writtenTotal)
	{
		writtenTotal = playedTotal;
		writePos = (uint32_t)(playedTotal % RING_FRAMES);
	}

	const uint64_t queued = writtenTotal - playedTotal;
	return (queued > RING_FRAMES) ? RING_FRAMES : (uint32_t)queued;
}

int NxEmulatorAudio::getUnplayed()
{
	if(!ready)
		return -1;

	MutexLock guard(*lock);
	if(!primed)
		return -1;
	return (int)(queuedFrames() / COMMIT_FRAMES);
}

bool NxEmulatorAudio::canWrite()
{
	if(appRequest == AppRequest::MENU)
	{
		stopAudio();
		return false;
	}

	if(!ready)
		return false;

	MutexLock guard(*lock);
	return queuedFrames() < MAX_QUEUED_FRAMES;
}

double NxEmulatorAudio::getDynamicRate()
{
	if(turboMode || !ready)
	{
		rateState = RATE_STATE_NEUTRAL;
		return RATE_NEUTRAL;
	}

	uint32_t unplayed;
	{
		MutexLock guard(*lock);
		unplayed = queuedFrames();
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

u16* NxEmulatorAudio::getWriteBuffer()
{
	return reinterpret_cast<u16*>(staging);
}

void NxEmulatorAudio::commitWrite()
{
	if(!ready || !isForeground())
		return;

	MutexLock guard(*lock);

	// Never overwrite frames audren hasn't played yet. The core checks canWrite() first, but
	// the queue can have grown since
	if(queuedFrames() + COMMIT_FRAMES > RING_FRAMES)
		return;

	// The ring is a whole number of buffers and writePos always sits on a buffer boundary,
	// so a buffer never wraps
	int16_t * dst = &ring[(size_t)writePos * 2];
	memcpy(dst, staging, sizeof(staging));
	armDCacheFlush(dst, sizeof(staging));

	writePos = (writePos + COMMIT_FRAMES) % RING_FRAMES;
	writtenTotal += COMMIT_FRAMES;

	if(enabled && !voiceRunning && (writtenTotal - playedTotal) >= START_LEVEL_FRAMES)
	{
		audrvVoiceSetPaused(static_cast<LibnxAudioDriver *>(driver), voiceId, false);
		voiceRunning = true;
		primed = true;
	}
}

void NxEmulatorAudio::onFrame()
{
	if(!ready)
		return;

	LibnxAudioDriver * d = static_cast<LibnxAudioDriver *>(driver);

	if(voiceRunning)
		applyPlayed();

	if(!voiceRunning)
		return;

	if(!isForeground())
	{
		// Lost the foreground - stop driving the voice rather than playing in the background
		audrvVoiceSetPaused(d, voiceId, true);
		voiceRunning = false;
		return;
	}

	const uint64_t queued = (writtenTotal > playedTotal) ? (writtenTotal - playedTotal) : 0;
	if(queued < MIN_QUEUED_FRAMES)
	{
		// Starving - pause outright rather than let audren loop over stale ring content.
		// commitWrite() unpauses it again once START_LEVEL_FRAMES is buffered back up.
		audrvVoiceSetPaused(d, voiceId, true);
		voiceRunning = false;
	}
}
