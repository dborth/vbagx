/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * NxEmulatorAudio.h
 *
 * EmulatorAudioDriver implementation for the Switch: the VBA core's stereo
 * audio goes into a looping ring buffer played by one stereo audren voice.
 ***************************************************************************/
#pragma once
#include <stdint.h>
#include "../EmulatorAudioDriver.h"

class Mutex;

//! Switch in-game emulator audio path - the fast path the VBA core feeds every emulated frame.
//!
//! The core mixes one COMMIT_FRAMES-frame buffer of interleaved stereo at a time (getWriteBuffer()),
//! which commitWrite() copies into a looping ring played by a stereo audren voice. How much is
//! queued is the number of frames written less the number audren reports it has played, so it
//! follows the audio clock, not the CPU's.
//! NxAudioDriver gives this class its renderer, voice and ring memory (attach()) and calls
//! onFrame() from its audio thread once per renderer frame.
//!\ingroup grp_nx
class NxEmulatorAudio : public EmulatorAudioDriver
{
	public:
		NxEmulatorAudio();
		~NxEmulatorAudio() override;

		//! Called by NxAudioDriver before init(): the renderer's driver (an opaque LibnxAudioDriver),
		//! the lock that guards it, the audren voice to use and the page-aligned memory for the ring
		//! (RING_FRAMES interleaved stereo frames, in the audio memory pool)
		void attach(void * audrvDriver, Mutex * audrvLock, int voiceId, int16_t * ringMemory);
		void init() override;
		void resetAudio() override;
		int getUnplayed() override;
		double getDynamicRate() override;
		bool canWrite() override;
		u16* getWriteBuffer() override;
		void commitWrite() override;

		void stopAudio();
		void startVoice();
		//! Releases the voice
		void shutdown();
		//! Audio thread, once per renderer frame (5 ms), with the audio lock held: retires what has
		//! been played and stops the voice if the queue is about to run dry.
		void onFrame();

		//! Frames in one buffer the core hands over
		static constexpr uint32_t COMMIT_FRAMES = 800;
		//! The ring, a whole number of buffers so that a buffer never wraps. The bytes it takes
		//! are a multiple of audren's page size only through NxAudioDriver's rounding
		static constexpr uint32_t RING_FRAMES = 16 * COMMIT_FRAMES;
		static constexpr uint32_t RING_BYTES = RING_FRAMES * 2 * sizeof(int16_t);

	private:
		bool prepareVoice();   // audio lock held
		void applyPlayed();    // audio lock held
		uint32_t queuedFrames();  // audio lock held

		void * driver = nullptr;
		Mutex * lock = nullptr;
		int voiceId = -1;
		int16_t * ring = nullptr;
		bool ready = false;

		static constexpr uint32_t MAX_QUEUED_FRAMES = 12 * COMMIT_FRAMES;    // 4-buffer safety zone
		static constexpr uint32_t HIGH_WATER_FRAMES = 8 * COMMIT_FRAMES;
		static constexpr uint32_t HIGH_RELEASE_FRAMES = 6 * COMMIT_FRAMES;
		static constexpr uint32_t LOW_RELEASE_FRAMES = 6 * COMMIT_FRAMES;
		static constexpr uint32_t LOW_WATER_FRAMES = 4 * COMMIT_FRAMES;
		static constexpr uint32_t CRITICAL_FRAMES = 1 * COMMIT_FRAMES;
		static constexpr uint32_t HIGH_CRITICAL_FRAMES = 11 * COMMIT_FRAMES;
		static constexpr uint32_t START_LEVEL_FRAMES = 6 * COMMIT_FRAMES;    // buffered before (re)starting the voice
		static constexpr uint32_t MIN_QUEUED_FRAMES = 720;                   // three renderer frames: below this, stop rather than starve

		static constexpr double RATE_SLOW_DOWN = 1.005;
		static constexpr double RATE_SPEED_UP = 0.995;
		static constexpr double RATE_EMERGENCY_SLOW_DOWN = 1.015;
		static constexpr double RATE_EMERGENCY_SPEED_UP = 0.985;
		static constexpr double RATE_NEUTRAL = 1.0;
		enum RateState { RATE_STATE_NEUTRAL, RATE_STATE_DRAINING, RATE_STATE_FILLING };

		// All guarded by the audio lock
		uint32_t writePos = 0;           // next ring frame to write
		uint64_t writtenTotal = 0;       // frames written since resetAudio()
		uint64_t playedTotal = 0;        // frames audren has played since then
		uint32_t lastPlayedCount = 0;    // audren's own count at the last look
		bool resyncPlayed = true;        // the voice was (re)started: take the next count as the new base
		bool voiceRunning = false;       // the voice is playing (not paused)
		bool enabled = false;            // emulation is running: the voice may run
		bool primed = false;             // the voice has been started since the last reset

		// Only touched by the emulation thread
		RateState rateState = RATE_STATE_NEUTRAL;
		alignas(64) int16_t staging[COMMIT_FRAMES * 2];
};
