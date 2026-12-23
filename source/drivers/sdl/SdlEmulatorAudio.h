/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * SdlEmulatorAudio.h
 *
 * EmulatorAudioDriver implementation for Linux: the VBA core's stereo audio
 * goes into a ring buffer that SdlAudioDriver's mixer reads.
 ***************************************************************************/
#pragma once
#include <stdint.h>
#include "../EmulatorAudioDriver.h"
#include "../Mutex.h"

//! Linux in-game emulator audio path - the fast path the VBA core feeds every emulated frame.
//!
//! The core mixes one COMMIT_FRAMES-frame buffer of interleaved 48 kHz stereo at a time
//! (getWriteBuffer()), which commitWrite() copies into the ring. SdlAudioDriver's mixer, on SDL's
//! audio thread, takes it out again with mixInto(). The queue depth is exact: it is what has been
//! written less what has been read. The core keeps it in a safe band by following getDynamicRate(),
//! with the same ring size and watermarks as the consoles.
//!\ingroup grp_sdl
class SdlEmulatorAudio : public EmulatorAudioDriver
{
	public:
		SdlEmulatorAudio();
		~SdlEmulatorAudio() override;

		void init() override;
		void resetAudio() override;
		int getUnplayed() override;
		double getDynamicRate() override;
		bool canWrite() override;
		u16* getWriteBuffer() override;
		void commitWrite() override;

		//! Emulation is running: playback starts as soon as enough is queued (commitWrite())
		void startAudio();
		void stopAudio();

		//! Audio thread: adds up to `frames` queued frames to a stereo (interleaved) float mix buffer, scaled
		//! to +-1.0. Stops playing, and waits for the queue to refill, if it would run dry.
		void mixInto(float * mix, int frames);

		static constexpr uint32_t COMMIT_FRAMES = 800;
		//! The ring, a whole number of buffers so that a buffer never wraps
		static constexpr uint32_t RING_FRAMES = 16 * COMMIT_FRAMES;

	private:
		static constexpr uint32_t MAX_QUEUED_FRAMES = 12 * COMMIT_FRAMES;    // 4-buffer safety zone
		static constexpr uint32_t HIGH_WATER_FRAMES = 8 * COMMIT_FRAMES;
		static constexpr uint32_t HIGH_RELEASE_FRAMES = 6 * COMMIT_FRAMES;
		static constexpr uint32_t LOW_RELEASE_FRAMES = 6 * COMMIT_FRAMES;
		static constexpr uint32_t LOW_WATER_FRAMES = 4 * COMMIT_FRAMES;
		static constexpr uint32_t CRITICAL_FRAMES = 1 * COMMIT_FRAMES;
		static constexpr uint32_t HIGH_CRITICAL_FRAMES = 11 * COMMIT_FRAMES;
		static constexpr uint32_t START_LEVEL_FRAMES = 6 * COMMIT_FRAMES;    // buffered before (re)starting playback

		static constexpr double RATE_SLOW_DOWN = 1.005;
		static constexpr double RATE_SPEED_UP = 0.995;
		static constexpr double RATE_EMERGENCY_SLOW_DOWN = 1.015;
		static constexpr double RATE_EMERGENCY_SPEED_UP = 0.985;
		static constexpr double RATE_NEUTRAL = 1.0;
		enum RateState { RATE_STATE_NEUTRAL, RATE_STATE_DRAINING, RATE_STATE_FILLING };

		Mutex lock;                      //!< guards the ring and its counters: emulation and audio threads
		int16_t ring[RING_FRAMES * 2];
		uint64_t writtenTotal = 0;       //!< frames written since resetAudio()
		uint64_t readTotal = 0;          //!< frames the mixer has taken since then
		bool playing = false;            //!< the mixer is draining the ring
		bool enabled = false;            //!< emulation is running: playback may run
		bool primed = false;             //!< playback has started since the last reset

		// Only touched by the emulation thread
		RateState rateState = RATE_STATE_NEUTRAL;
		int16_t staging[COMMIT_FRAMES * 2];
};
