/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2008-2026
 *
 * vbasupport.cpp
 *
 * VBA support code
 ***************************************************************************/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <sys/stat.h>
#include <errno.h>

#include "vbagx.h"
#include "vbasupport.h"
#include "savemode.h"
#include "memmanager.h"
#include "fileop.h"
#include "filebrowser.h"
#include "drivers/EmulatorAudioDriver.h"
#include "drivers/EmulatorVideoDriver.h"
#include "input.h"
#include "playerseats.h"
#include "cheatmgr.h"
#include "gameinput.h"
#include "video.h"
#include "menu/menu.h"
#include "utils/decompress.h"
#include "gamesettings.h"
#include "gbaoverrides.h"
#include "gameborder.h"
#include "preferences.h"
#include "drivers/Time.h"
#include "drivers/InputController.h"
#include "drivers/InputData.h"

#ifdef HW_DOL
#include "drivers/ogc/gamecube/vm/vm.h"
#include "drivers/ogc/gamecube/vm/vmpager.h"
#endif

#include "vba/Util.h"
extern "C" {
#include "vba/common/memgzio.h"
}
#include "vba/common/Port.h"
#include "vba/common/Patch.h"
#include "vba/gba/Flash.h"
#include "vba/gba/RTC.h"
#include "vba/gba/Sound.h"
#include "vba/gba/GBA.h"
#include "vba/gba/JIT.h"
#include "vba/gb/gb.h"
#include "vba/gb/gbGlobals.h"
#include "vba/gb/gbCheats.h"
#include "vba/gb/gbSound.h"

#include "goomba/goombarom.h"
#include "goomba/goombasav.h"

#define THREAD_SLEEP			50
#define USEC_PER_SEC			1000000
#define FRAME_PERIOD_NS			16742706 // GB/GBC/GBA hardware frame time: 280896 cycles @ 16.777216 MHz (~59.7275 Hz)
#define MAX_FRAME_SKIP			2		// non-turbo consecutive-skip cap (== old MAX_FRAME_SKIP)
#define TURBO_MAX_FRAME_SKIP	9		// turbo consecutive-skip cap
#define MAX_PACE_DEBT_NS		(FRAME_PERIOD_NS * 2) // cap on banked "behind schedule" debt after a pause/loadstate.
#define PACE_SKIP_LAG_NS		(FRAME_PERIOD_NS / 2) // schedule lag at which wall-clock alone asks for a frame drop (timed pacing)

// -- Weighted skip-pressure model --
// Mirrors OgcEmulatorAudio.cpp's UNPLAYED_LOW_RELEASE/UNPLAYED_LOW_WATER breakpoints,
// but kept as its own constants: this is pacing policy deciding whether to
// drop a render, not DRC policy deciding a sample rate, and the two are
// allowed to diverge even though they agree today.
#define AUDIO_DEFICIT_SWEET_SPOT	6		// unplayed >= this: no pressure to skip for audio's sake
#define AUDIO_DEFICIT_LOW_WATER		4		// below this the deficit curve steepens (mirrors the DRC's own emergency tier)
#define SKIP_AUDIO_WEIGHT			0.35f	// audio alone, even at unplayed==0, never quite reaches SKIP_PRESSURE_THRESHOLD
#define SKIP_WALL_WEIGHT			1.0f	// wall-clock alone, fully at the skip cap, always crosses it on its own
#define SKIP_PRESSURE_THRESHOLD		1.0f

static int timerstyle = 0;

// Timed pacing (timerstyle 1) state: how far the emulated game is behind the
// real GBA clock (negative never persists: being ahead is slept off). Accumulated
// from EVERY frame's real elapsed time, rendered or not, so time lost blocking
// on the display's VSync inside presentFrame() is counted.
static int64_t paceLagNs = 0;
static Ticks lastPaceTime = 0;

// -- Render decision --
// Read directly by GBA.cpp: this single flag gates both this frame's
// systemDrawScreen() call and -- until the next VCOUNT==160 -- the
// following frame's per-scanline CPURenderLine_Wii() calls
bool frameToRender = true;
static int skippedFrames = 0;

// FPS display
static int renderFrameCount = 0;
static int coreFrameCount = 0;
static float renderFPS = 0.0f;
static float coreFPS = 0.0f;
static Ticks lastFPS = 0;

// Frame timing
static Ticks lastRenderFrameTime = 0;

static Ticks start;
int cartridgeType = CARTRIDGE_NONE;
int GBAROMSize = 0;
uint32_t RomIdCode;
uint8_t gbaHardware = 0; // HW_* on the loaded GBA cartridge
char RomTitle[17];

int SunBars = 3;
bool TiltSideways = false;

int systemSaveUpdateCounter = SYSTEM_SAVE_NOT_UPDATED;

int emulating = 0;
int systemRedShift = 0;
int systemBlueShift = 0;
int systemGreenShift = 0;
uint16_t systemGbPalette[24];
uint16_t systemColorMap16[0x10000];

void StopColorizing();

struct EmulatedSystem emulator =
{
	nullptr,
	nullptr,
	nullptr,
	nullptr,
	nullptr,
	nullptr,
	false,
	0
};

uint32_t systemGetClock(void)
{
    const Ticks now = SystemTime::now();
    return SystemTime::diffMillisecs(start, now);
}

void systemGbBorderOn() {}

/* *****************************************************************************
 * Frame pacing, frameskip, & FPS instrumentation
 *****************************************************************************/

/*
 * Clears all pacing/frameskip/FPS state. Called whenever returning from the menu
 */
void systemResetPacer()
{
	platform->getVideo()->setFrameTimer(0);

	if(platform->getVideo()->getRefreshRate() == 60) // Video mode matches ROM timing - use vblanks
		timerstyle = 0;
	else // use timing windows with usleep
		timerstyle = 1;

	frameToRender   = true;
	skippedFrames   = 0;
	paceLagNs       = 0;
	lastPaceTime    = SystemTime::now();

	coreFrameCount = 0;
	coreFPS = 0.0f;

	renderFrameCount = 0;
	renderFPS        = 0.0f;
	lastRenderFrameTime = SystemTime::now();
	lastFPS = SystemTime::now();
}

float systemGetRenderFPS(void) { return renderFPS; }
float systemGetCoreFPS(void)    { return coreFPS; }

static inline float clampf(float v, float lo, float hi)
{
	return (v < lo) ? lo : (v > hi) ? hi : v;
}

// 0..1: how urgently audio needs this frame's CPU time, from the raw
// unplayed-buffer count. Zero at/above the sweet spot; ramps gently
// through [LOW_WATER, SWEET_SPOT) -- the same zone the DRC's own 0.5%
// nudge covers -- then steepens below LOW_WATER, the same zone the DRC's
// emergency tier watches. Two-segment piecewise-linear rather than a
// single curve so each segment's slope can be tuned independently later.
static float AudioDeficit(int unplayed)
{
	if (unplayed < 0) return 0.0f; // DMA not primed yet -- audio has no opinion

	if (unplayed >= AUDIO_DEFICIT_SWEET_SPOT)
		return 0.0f;

	if (unplayed >= AUDIO_DEFICIT_LOW_WATER)
		return 0.5f * (float)(AUDIO_DEFICIT_SWEET_SPOT - unplayed)
		            / (float)(AUDIO_DEFICIT_SWEET_SPOT - AUDIO_DEFICIT_LOW_WATER);

	return 0.5f + 0.5f * (float)(AUDIO_DEFICIT_LOW_WATER - unplayed)
	                    / (float)AUDIO_DEFICIT_LOW_WATER;
}

// Blend audio urgency and wall-clock urgency into one skip/no-skip call.
// By design, neither alone is normally enough to cross the line -- an
// isolated audio dip with no wall lag, or mild wall lag with a healthy
// buffer, both fall through -- but either a severe reading on one side, or
// moderate corroboration from both, does. This replaces the old
// unconditional "needsFeeding" veto that could fire on any dip below the
// sweet spot regardless of schedule state, which is what let a fast JIT
// core's skip bursts push the ring well past its target band.
static bool SkipPressureCrossed(float audioDeficit, float wallDeficit)
{
	float pressure = (SKIP_AUDIO_WEIGHT * audioDeficit) + (SKIP_WALL_WEIGHT * wallDeficit);
	return pressure >= SKIP_PRESSURE_THRESHOLD;
}

/*
 * Called once per emulated GBA frame (VCOUNT==160), BEFORE the render-or-
 * skip decision is acted on in GBA.cpp. Sets frameToRender for this frame.
 */
void systemFrame()
{
	coreFrameCount++;

	const bool isGB = (cartridgeType == CARTRIDGE_GB);

	// GB/GBC: on a 60Hz output the display's VSync is the throttle (as always),
	// and turbo uses the core's own skip counter. Only timed pacing (50Hz
	// output) needs a decision here; GB.cpp acts on frameToRender.
	if(isGB && (timerstyle == 0 || turboMode)) {
		frameToRender = true;
		skippedFrames = 0;
		return;
	}

	if (turboMode)
	{
		// Turbo: no real-time throttle at all -- run flat out. Frameskip's
		// only job here is to avoid spending presentFrame()/VSync time on
		// frames nobody's watching; it does not bound the audio backlog
		// (Sound.cpp's own overflow-drop policy in flush_samples() does
		// that, independently, by design -- see OgcEmulatorAudio.cpp's getDynamicRate()).
		if (skippedFrames < TURBO_MAX_FRAME_SKIP)
		{
			skippedFrames++;
			frameToRender = false;
		}
		else
		{
			skippedFrames = 0;
			frameToRender = true;
		}

		// Keep the non-turbo clocks sane for whenever turbo lets go, so we
		// don't inherit stale debt/VBlank-count and read as "behind" the
		// instant turbo turns off.
		platform->getVideo()->setFrameTimer(0);
		return;
	}

	// Non-turbo: we ALWAYS pace to true GBA hardware time (~59.7275Hz),
	// regardless of the user's frameskip preference. "Frameskip off" only
	// answers "may a frame's render be dropped to catch up" -- it must
	// never mean "let a fast JIT core run ahead of real GBA time." Those
	// used to be the same flag; a JIT-fast core with frameskip disabled
	// could run unthrottled (e.g. ~180fps) because the old code skipped
	// pacing entirely rather than just skipping the *render-drop* option.
	// (The GB core can only drop one frame at a time - see framesToSkip in GB.cpp.)
	int skipFrms = isGB ? 1 : MAX_FRAME_SKIP;

	// Audio urgency, as a continuous 0..1 reading rather than two booleans
	float audioDeficit = AudioDeficit(platform->getAudio()->getEmulatorAudio()->getUnplayed());

	if (timerstyle == 0)
	{
		// V-sync-driven pacing. presentFrame() blocks on the real hardware
		// VSync whenever we render, so a fast JIT core is automatically
		// capped at the display's own refresh rate the instant every
		// frame renders -- no separate software throttle is needed here.
		// This naturally satisfies "never exceed true GBA rate" for
		// scenario 2 without any extra code.
		uint32_t pendingFrames = platform->getVideo()->getFrameTimer();

		// SKIP PRESSURE: blend how far behind real vblanks we are with
		// how urgently audio needs this frame's CPU time
		float wallDeficit = clampf((float)pendingFrames / (float)skipFrms, 0.0f, 1.0f);
		bool behindSchedule = SkipPressureCrossed(audioDeficit, wallDeficit);

		if (pendingFrames > static_cast<uint32_t>(skipFrms))
		{
			platform->getVideo()->limitFrameTimer(skipFrms);
			pendingFrames = skipFrms;
		}

		if (EmuSettings.gbaFrameSkip && behindSchedule && (skippedFrames < skipFrms))
		{
			skippedFrames++;
			frameToRender = false;
			PROFILER_INC(framesSkippedTotal);
			PROFILER_INC(consecutiveSkips);
		}
		else
		{
			// If we were behind but either can't or won't drop a render,
			// forgive the VBlank debt rather than let it sit at max and
			// bias the next frame's decision toward skipping anyway
			if (behindSchedule)
				platform->getVideo()->setFrameTimer(EmuSettings.gbaFrameSkip ? 1 : 0);

			skippedFrames = 0;
			frameToRender = true;
			PROFILER_COMMIT_FRAMESKIP();
		}

		platform->getVideo()->consumeFrameTick();
	}
	else
	{
		// Time-driven pacing, used when the display refresh (50Hz PAL) does not
		// match the ROM's ~59.73Hz. Nothing here can rely on VSync: every rendered
		// frame blocks in presentFrame() until the next 50Hz vblank, so at most 50
		// frames/s can be PRESENTED. To still run at full game speed, emulation must
		// be paced against a fixed real-time schedule and ~1 render in 6 dropped.
		//
		// The schedule is tracked as accumulated lag: every call adds the real time
		// the last emulated frame took (including any VSync block inside the draw)
		// and subtracts one hardware frame period. It must NOT be measured from
		// the end of the last render: that re-anchors the clock after each VSync
		// wait, hides the lost time, and the pacer never sees it is behind.
		Ticks now = SystemTime::now();
		paceLagNs += (int64_t)SystemTime::diffMicrosecs(lastPaceTime, now) * 1000 - FRAME_PERIOD_NS;
		lastPaceTime = now;

		if (paceLagNs < 0)
		{
			// Ahead of schedule -- LWP-safe micro-sleep loop. Any overshoot
			// stays in paceLagNs so the long-term rate is exact.
			while (paceLagNs < 0)
			{
				usleep(THREAD_SLEEP);
				now = SystemTime::now();
				paceLagNs += (int64_t)SystemTime::diffMicrosecs(lastPaceTime, now) * 1000;
				lastPaceTime = now;
			}
			skippedFrames = 0;
			frameToRender = true;
			PROFILER_COMMIT_FRAMESKIP();
		}
		else
		{
			// Behind (or exactly on) schedule. Forgive anything beyond the cap
			// (long stall: loadstate, save, etc.) rather than skip for ages.
			if (paceLagNs > MAX_PACE_DEBT_NS)
				paceLagNs = MAX_PACE_DEBT_NS;

			// SKIP PRESSURE: blend schedule lag with audio urgency
			float wallDeficit = clampf((float)paceLagNs / (float)PACE_SKIP_LAG_NS, 0.0f, 1.0f);
			bool behindSchedule = SkipPressureCrossed(audioDeficit, wallDeficit);

			if (EmuSettings.gbaFrameSkip && behindSchedule && (skippedFrames < skipFrms))
			{
				skippedFrames++;
				frameToRender = false;
				PROFILER_INC(framesSkippedTotal);
				PROFILER_INC(consecutiveSkips);
			}
			else
			{
				// Also covers "not behind enough yet": frameToRender must be
				// re-armed, or a skip would stick until the cap forced a render
				skippedFrames = 0;
				frameToRender = true;
				PROFILER_COMMIT_FRAMESKIP();
			}
		}
	}
}

/****************************************************************************
* System
****************************************************************************/

void systemGbPrint(uint8_t *,int,int,int, int) {}

static char lastSystemMessage[128];

void systemMessage(int, const char *msg, ...) {
    va_list args;
    va_start(args, msg);
    vsnprintf(lastSystemMessage, sizeof(lastSystemMessage), msg, args);
    va_end(args);
}

// The size of the .sav read into the save memory since this game started (0: none). A game on automatic save type
// does not say what kind of save it has until it first uses the save hardware, after the BIOS and its own start-up;
// until then this is the only way to know the save memory holds a real save, and how big it is
static int batteryLoadedSize = 0;

bool MemCPUReadBatteryFile(char * membuffer, int size)
{
	systemSaveUpdateCounter = SYSTEM_SAVE_NOT_UPDATED;
	batteryLoadedSize = size;

	if(size == 512 || size == 0x2000)
	{
		memcpy(eepromData, membuffer, size);
	}
	else
	{
		if(size == 0x20000)
		{
			memcpy(flashSaveMemory, membuffer, 0x20000);
			flashSetSize(0x20000);
		}
		else
		{
			memcpy(flashSaveMemory, membuffer, 0x10000);
			flashSetSize(0x10000);
		}
	}
	return true;
}

extern int gbaSaveType;

int MemCPUWriteBatteryFile(char * membuffer)
{
	int result = 0;
	if(gbaSaveType == 0)
	{
		if(eepromInUse)
			gbaSaveType = 3;
		else
			switch(saveType)
			{
			case 1:
				gbaSaveType = 1;
				break;
			case 2:
				gbaSaveType = 2;
				break;
			}
	}

	if((gbaSaveType) && (gbaSaveType!=5))
	{
		// only save if Flash/Sram in use or EEprom in use
		if(gbaSaveType != 3)
		{
			if(gbaSaveType == 2)
			{
				memcpy(membuffer, flashSaveMemory, flashSize);
				result = flashSize;
			}
			else
			{
				memcpy(membuffer, flashSaveMemory, 0x10000);
				result = 0x10000;
			}
		}
		else
		{
			memcpy(membuffer, eepromData, eepromSize);
			result = eepromSize;
		}
	}
	else if(gbaSaveType == 0 && batteryLoadedSize > 0)
	{
		// The game has not touched its save hardware yet (it is still in the BIOS or starting up), so the save memory
		// is still exactly the .sav that was loaded: write that back, sized the way it was read
		if(batteryLoadedSize == 512 || batteryLoadedSize == 0x2000)
		{
			memcpy(membuffer, eepromData, batteryLoadedSize);
			result = batteryLoadedSize;
		}
		else
		{
			result = (batteryLoadedSize == 0x20000) ? 0x20000 : 0x10000;
			memcpy(membuffer, flashSaveMemory, result);
		}
	}
	return result;
}

/****************************************************************************
* The snapshot this game was started from, or last saved to or loaded from:
* the saves screen points at it, and offers to update it
****************************************************************************/

static char playingFrom[MAXPATHLEN] = "";

const char * GetPlayingFrom()
{
	return playingFrom;
}

void ClearPlayingFrom()
{
	playingFrom[0] = 0;
}

static void SetPlayingFrom(const char * filepath)
{
	snprintf(playingFrom, sizeof(playingFrom), "%s", filepath);
}

/****************************************************************************
* GameHasBatterySave
* Whether this game has a battery save (a .sav) of its own to write. Decided
* the way MemCPUWriteBatteryFile / MemgbWriteBatteryFile decide whether there
* is anything to write, but without writing it.
****************************************************************************/

extern int gbBattery;

// Whether the GBA ROM carries one of the save library's markers ("SRAM_V", "FLASH1M_V", "EEPROM_V"...), found while it
// was loaded. A game on automatic save type only shows what kind of save it has once it first touches the save hardware
// (after the BIOS and the game's own start-up), but the marker is in the ROM from the start.
static bool romHasSaveMarker = false;

static const struct { const char * text; int length; } saveMarkers[] = {
	{ "EEPROM_V", 8 }, { "SRAM_V", 6 }, { "SRAM_F_V", 8 }, { "FLASH_V", 7 }, { "FLASH512_V", 10 }, { "FLASH1M_V", 9 }
};

// Looks for a marker in the words of rom[from, to): the libraries keep them word aligned. Reads up to 10 bytes past `to`
// (the ROM goes on there); `size` is the end of the ROM
static bool FindSaveMarker(const uint8_t * data, int from, int to, int size)
{
	for(int at = from & ~3; at < to; at += 4)
	{
		const uint8_t c = data[at];
		if(c != 'E' && c != 'S' && c != 'F')
			continue;
		for(size_t m = 0; m < sizeof(saveMarkers) / sizeof(saveMarkers[0]); m++)
			if(at + saveMarkers[m].length <= size && memcmp(data + at, saveMarkers[m].text, (size_t)saveMarkers[m].length) == 0)
				return true;
	}
	return false;
}

bool GameHasBatterySave()
{
	if(cartridgeType == CARTRIDGE_GB)
		return gbBattery != 0;

	int type = gbaSaveType;

	if(type == 0)
	{
		if(eepromInUse)
			type = 3;
		else if(saveType == 1 || saveType == 2)
			type = saveType;
	}
	if(type == 0)
		return romHasSaveMarker || batteryLoadedSize > 0;	// not told yet by the game: what the ROM says, or the .sav that was loaded
	return type != 5;
}

bool BatterySavePending()
{
	if(cartridgeType == CARTRIDGE_GB || !GameHasBatterySave())
		return false;

	// it has a save, but nothing is in the save memory yet: no .sav was loaded and the game has not started using it
	return gbaSaveType == 0 && !eepromInUse && saveType == 0 && batteryLoadedSize == 0;
}

/****************************************************************************
* LoadBatteryOrState
* Load Battery/State file into memory
* action = FILE_SRAM - Load battery
* action = FILE_STATE - Load state
****************************************************************************/

bool LoadBatteryOrState(char * filepath, int action, bool silent)
{
	bool result = false;
	int offset = 0;
	int device;
		
	if(!FindDevice(filepath, &device))
		return 0;

	AllocSaveBuffer();

	// load the file into savebuffer
	offset = LoadFile(filepath, silent);
			
	if (cartridgeType == CARTRIDGE_GB && goomba_is_sram(savebuffer)) {
		void* cleaned = goomba_cleanup(savebuffer);
		if (cleaned == nullptr) {
			ErrorPrompt(goomba_last_error());
			offset = 0;
		} else {
			if (cleaned != savebuffer) {
				memcpy(savebuffer, cleaned, GOOMBA_COLOR_SRAM_SIZE);
				free(cleaned);
			}
			stateheader* sh = stateheader_for(savebuffer, RomTitle);
			if (sh == nullptr) {
				ErrorPrompt(goomba_last_error());
				offset = 0;
			} else {
				goomba_size_t outsize;
				void* gbc_sram = goomba_extract(savebuffer, sh, &outsize);
				if (gbc_sram == nullptr) {
					ErrorPrompt(goomba_last_error());
					offset = 0;
				} else {
					memcpy(savebuffer, gbc_sram, outsize);
					offset = outsize;
					free(gbc_sram);
				}
			}
		}
	}
	// load savebuffer into VBA memory
	if (offset > 0)
	{
		if(action == FILE_SRAM)
		{
			if(cartridgeType == CARTRIDGE_GB)
				result = MemgbReadBatteryFile((char *)savebuffer, offset);
			else
				result = MemCPUReadBatteryFile((char *)savebuffer, offset);
		}
		else
		{
			result = emulator.emuReadMemState((char *)savebuffer, offset);
			if(result)
				SetPlayingFrom(filepath);
		}

		if(result)
			MarkLiveStateChanged();
	}

	FreeSaveBuffer();

	if(!silent && !result)
	{
		if(offset == 0)
		{
			if(action == FILE_SRAM)
				ErrorPrompt ("Cartridge Save not found");
			else
				ErrorPrompt ("Snapshot not found");
		}
		else
		{
			if(action == FILE_SRAM)
				ErrorPrompt ("Invalid Cartridge Save");
			else
				ErrorPrompt ("Invalid Snapshot");
		}
	}
	return result;
}

// Loads the game's Cartridge Save ("<name>.sav", action FILE_SRAM) or Auto Snapshot ("<name> Auto.sgm", action FILE_STATE)
bool LoadBatteryOrStateAuto(int action, bool silent)
{
	char filepath[MAXPATHLEN];

	if(!MakeFilePath(filepath, action, ROMFilename, 0))
		return false;

	return LoadBatteryOrState(filepath, action, silent);
}

/****************************************************************************
* SaveBatteryOrState
* Save Battery/State file into memory
* action = 0 - Save battery
* action = 1 - Save state
****************************************************************************/

// Serializes the current game's battery (FILE_SRAM) or state into buffer, which
// has to be SAVEBUFFERSIZE bytes.
// \return size of the data written, or 0
static int SerializeBatteryOrState(int action, unsigned char * buffer)
{
	int datasize = 0;

	if(action == FILE_SRAM)
	{
		if(cartridgeType == CARTRIDGE_GB)
			datasize = MemgbWriteBatteryFile((char *)buffer);
		else
			datasize = MemCPUWriteBatteryFile((char *)buffer);
	}
	else
	{
		if(emulator.emuWriteMemState((char *)buffer, SAVEBUFFERSIZE))
			datasize = memgzDataSize((char *)buffer) + 8;
	}
	return datasize;
}

// A Game Boy battery save may have to go into an existing Goomba save file
// rather than replace it. Merges the battery in the savebuffer (datasize bytes)
// into that file if that is what's there.
// The caller holds the savebuffer (AllocSaveBuffer).
// \return the size of the data in the savebuffer to write, or 0 if it can't be saved
static int MergeIntoGoombaSave(char * filepath, const char * romTitle, int datasize)
{
	const char* generic_goomba_error = "Cannot save Cartridge Save in Goomba format (did not load correctly.)";
	// check for goomba sram format
	char* old_sram = (char*)malloc(GOOMBA_COLOR_SRAM_SIZE);
	size_t br = LoadFile(old_sram, filepath, GOOMBA_COLOR_SRAM_SIZE, GOOMBA_COLOR_SRAM_SIZE, true);
	if (br >= GOOMBA_COLOR_SRAM_SIZE && goomba_is_sram(old_sram)) {
		void* cleaned = goomba_cleanup(old_sram);
		if (cleaned == nullptr) {
			ErrorPrompt(generic_goomba_error);
			datasize = 0;
		} else {
			if (cleaned != old_sram) {
				free(old_sram);
				old_sram = (char*)cleaned;
			}
			stateheader* sh = stateheader_for(old_sram, romTitle);
			if (sh == nullptr) {
				// Game probably doesn't use SRAM
				datasize = 0;
			} else {
				void* new_sram = goomba_new_sav(old_sram, sh, savebuffer, datasize);
				if (new_sram == nullptr) {
					ErrorPrompt(goomba_last_error());
					datasize = 0;
				} else {
					memcpy(savebuffer, new_sram, GOOMBA_COLOR_SRAM_SIZE);
					datasize = GOOMBA_COLOR_SRAM_SIZE;
					free(new_sram);
				}
			}
		}
	}
	free(old_sram);
	return datasize;
}

// Writes datasize bytes of battery/state data to filepath
static bool WriteBatteryOrStateData(char * filepath, char * data, int datasize, bool silent)
{
	bool result = false;

	if(datasize > 0)
	{
		if(SaveFile(data, filepath, datasize, silent) > 0)
		{
			if(!silent)
				InfoPrompt ("Save successful");
			result = true;
		}
	}
	else
	{
		if(!silent)
			InfoPrompt("No data to save!");
	}
	return result;
}

bool SaveBatteryOrState(char * filepath, int action, bool silent)
{
	bool result = false;
	int datasize = 0; // we need the actual size of the data written
	int device;
	
	if(!FindDevice(filepath, &device))
		return 0;

	if(action == FILE_STATE && gameScreenPng.size > 0)
	{
		char screenpath[1024];
		StripExt(screenpath, filepath);
		strcat(screenpath, ".png");
		SaveFile((char *)gameScreenPng.buffer, screenpath, gameScreenPng.size, silent);
	}

	AllocSaveBuffer();

	// put VBA memory into savebuffer, sets datasize to size of memory written
	datasize = SerializeBatteryOrState(action, savebuffer);

	if(action == FILE_SRAM && cartridgeType == CARTRIDGE_GB)
		datasize = MergeIntoGoombaSave(filepath, RomTitle, datasize);

	// write savebuffer into file
	result = WriteBatteryOrStateData(filepath, (char *)savebuffer, datasize, silent);

	FreeSaveBuffer();

	if(result && action == FILE_STATE)
		SetPlayingFrom(filepath);

	return result;
}

/****************************************************************************
* Deferred auto-save
*
* SnapshotBatteryOrStateAuto() copies everything that is needed (the data,
* where it goes, and what the write depends on) so it can be called from the
* main thread at the moment the game is left. WriteBatteryOrStateSnapshot()
* then does the slow part - the device I/O - and can run whenever, on any
* thread, even after another game has been loaded.
****************************************************************************/
struct BatteryOrStateSnapshot
{
	char path[MAXPATHLEN];
	int action;
	bool gb; // Game Boy (not Advance) battery: may need merging into a Goomba save
	char romTitle[sizeof(RomTitle)];
	unsigned char * data;
	int size;
	unsigned char * png; // state only: copy of the screenshot
	int pngSize;
};

BatteryOrStateSnapshot * SnapshotBatteryOrStateAuto(int action, bool withScreenshot)
{
	BatteryOrStateSnapshot * snapshot = (BatteryOrStateSnapshot *)calloc(1, sizeof(BatteryOrStateSnapshot));

	if(!snapshot)
		return nullptr;

	snapshot->action = action;
	snapshot->gb = (cartridgeType == CARTRIDGE_GB);
	snprintf(snapshot->romTitle, sizeof(snapshot->romTitle), "%s", RomTitle);

	if(!MakeFilePath(snapshot->path, action, ROMFilename, 0))
	{
		FreeBatteryOrStateSnapshot(snapshot);
		return nullptr;
	}

	// serialize into the savebuffer, and keep only what was actually used
	AllocSaveBuffer();

	int datasize = SerializeBatteryOrState(action, savebuffer);

	if(datasize > 0)
	{
		snapshot->data = (unsigned char *)malloc(datasize);

		if(snapshot->data)
		{
			memcpy(snapshot->data, savebuffer, datasize);
			snapshot->size = datasize;
		}
	}

	FreeSaveBuffer();

	if(!snapshot->data)
	{
		FreeBatteryOrStateSnapshot(snapshot);
		return nullptr;
	}

	if(action == FILE_STATE && withScreenshot && gameScreenPng.size > 0 && gameScreenPng.buffer)
	{
		snapshot->png = (unsigned char *)malloc(gameScreenPng.size);

		if(snapshot->png)
		{
			memcpy(snapshot->png, gameScreenPng.buffer, gameScreenPng.size);
			snapshot->pngSize = gameScreenPng.size;
		}
	}

	return snapshot;
}

bool WriteBatteryOrStateSnapshot(BatteryOrStateSnapshot * snapshot, bool silent)
{
	int device;

	if(!snapshot || !snapshot->data || !FindDevice(snapshot->path, &device))
		return false;

	if(snapshot->png)
	{
		char screenpath[1024];
		StripExt(screenpath, snapshot->path);
		strcat(screenpath, ".png");
		SaveFile((char *)snapshot->png, screenpath, snapshot->pngSize, silent);
	}

	if(snapshot->action == FILE_SRAM && snapshot->gb)
	{
		// may be merged into an existing Goomba save, which is done in the savebuffer
		AllocSaveBuffer();
		memcpy(savebuffer, snapshot->data, snapshot->size);
		int datasize = MergeIntoGoombaSave(snapshot->path, snapshot->romTitle, snapshot->size);
		bool result = WriteBatteryOrStateData(snapshot->path, (char *)savebuffer, datasize, silent);
		FreeSaveBuffer();
		return result;
	}

	return WriteBatteryOrStateData(snapshot->path, (char *)snapshot->data, snapshot->size, silent);
}

void FreeBatteryOrStateSnapshot(BatteryOrStateSnapshot * snapshot)
{
	if(!snapshot)
		return;

	free(snapshot->png);
	free(snapshot->data);
	free(snapshot);
}

bool SaveBatteryOrStateAuto(int action, bool silent)
{
	char filepath[1024];

	if(!MakeFilePath(filepath, action, ROMFilename, 0))
		return false;

	return SaveBatteryOrState(filepath, action, silent);
}
/****************************************************************************
 * Save Screenshot / Preview image
 ***************************************************************************/

bool SavePreviewImg(char * filepath, bool silent)
{
	int device;
	
	if(!FindDevice(filepath, &device))
		return false;

	if(gameScreenPng.size > 0)
	{
		char screenpath[1024];
		strcpy(screenpath, filepath);
		screenpath[strlen(screenpath)] = 0;
		strcat(screenpath, ".png");
		SaveFile((char *)gameScreenPng.buffer, screenpath, gameScreenPng.size, silent);
	}

	if(!silent)
		InfoPrompt ("Save successful");
	return true;
}

/****************************************************************************
* systemReadJoypads
****************************************************************************/
bool systemReadJoypads()
{
	platform->getInput()->update();
	return true;
}

uint32_t systemReadJoypad(int which)
{
	if(which == -1) which = 0; // default joypad
	return GetJoy(which);
}

/****************************************************************************
* Motion/Tilt sensor
* Used for games like:
* - Yoshi's Universal Gravitation
* - Kirby's Tilt-N-Tumble
* - Wario Ware Twisted!
*
****************************************************************************/
static int sensorX = 2047;
static int sensorY = 2047;
static int sensorWario = 0x6C0;
static uint8_t sensorDarkness = 0xE8; // total darkness (including daylight on rainy days)
bool CalibrateWario = false;

// Frames since the game last read a motion sensor. A driver whose sensors cost power runs them only for a game
// that reads them (InputDriver::requestMotion()); most games never do
static const int SENSOR_IDLE_LIMIT = 120;
static int sensorIdleFrames = SENSOR_IDLE_LIMIT;

int systemGetSensorX()
{
	sensorIdleFrames = 0;
	return sensorX;
}

int systemGetSensorY()
{
	sensorIdleFrames = 0;
	return sensorY;
}

int systemGetSensorZ()
{
	sensorIdleFrames = 0;
	if (CalibrateWario) return 0x6C0;
	else return sensorWario;
}

uint8_t systemGetSensorDarkness()
{
	return sensorDarkness;
}

// The first controller's accelerometer state: a Wiimote's, or a Switch controller's. The Switch driver reports
// its readings in the frame of a Wiimote held sideways and flat, whichever way the controller is held, so they
// are read as a sideways Wiimote's whatever the game says
struct ControllerMotion { float gforceX, gforceY, pitch, roll; bool sideways; };

static ControllerMotion GetControllerMotion()
{
	ControllerMotion m = { 0.0f, 0.0f, 0.0f, 0.0f, false };

	const int first = PlayerSeats::ChannelFor(0); // the tilt sensor is Player 1's
	if (first < 0 || !controller[first])
		return m;

	const InputPadData& data = controller[first]->getPadData();

	int hw = -1;
	if (data.hw_connected[INPUT_HW_WIIMOTE])
		hw = INPUT_HW_WIIMOTE;
	else
	{
		static const int sidewaysProfiles[] = { INPUT_HW_SWITCH_PRO, INPUT_HW_SWITCH_JOYCONS, INPUT_HW_SWITCH_JOYCON_L, INPUT_HW_SWITCH_JOYCON_R, INPUT_HW_GAMEPAD };
		for (int profile : sidewaysProfiles)
		{
			if (data.hw_connected[profile])
			{
				hw = profile;
				m.sideways = true;
				break;
			}
		}
	}

	if (hw < 0)
		return m;

	m.gforceX = data.hw_gforceX[hw];
	m.gforceY = data.hw_gforceY[hw];
	m.pitch   = data.hw_pitch[hw];
	m.roll    = data.hw_roll[hw];
	return m;
}

void systemUpdateSolarSensor()
{
	uint8_t sun = 0x0; //sun = 0xE8 - 0xE8 (case 0 and default)

	switch (SunBars)
	{
		case 1:
			sun = 0xE8 -  0xE0;
			break;
		case 2:
			sun = 0xE8 -  0xDA;
			break;
		case 3:
			sun = 0xE8 -  0xD0;
			break;
		case 4:
			sun = 0xE8 -  0xC8;
			break;
		case 5:
			sun = 0xE8 -  0xC0;
			break;
		case 6:
			sun = 0xE8 -  0xB0;
			break;
		case 7:
			sun = 0xE8 -  0xA0;
			break;
		case 8:
			sun = 0xE8 -  0x88;
			break;
		case 9:
			sun = 0xE8 -  0x70;
			break;
		case 10:
			sun = 0xE8 -  0x50;
			break;
		default:
			break;
	}

	struct tm *newtime;
	time_t long_time;

	// regardless of the weather, there should be no sun at night time!
	time(&long_time); // Get time as long integer.
	newtime = localtime(&long_time); // Convert to local time.
	if (newtime->tm_hour > 21 || newtime->tm_hour < 5)
	{
		sun = 0; // total darkness, 9pm - 5am
	}
	else if (newtime->tm_hour > 20 || newtime->tm_hour < 6)
	{
		sun /= 9; // almost total darkness 8pm-9pm, 5am-6am
	}
	else if (newtime->tm_hour > 18 || newtime->tm_hour < 7)
	{
		sun >>= 1;
	}

	// pointing the Gun Del Sol at the ground blocks the sun light,
	// because sometimes you need the shade.
	// This is a Wiimote's pitch when it is pointed. A Switch controller's pitch is the angle it is tilted like a
	// steering wheel (see GetControllerMotion), so it has no shade to give
	ControllerMotion motion = GetControllerMotion();
	float f = 1.0f;
	if (!motion.sideways && motion.pitch > 0)
	{
		f = 1.0f - (motion.pitch/85.0f);
		if (f < 0)
			f = 0;
	}
	sun = int(float(int(sun)) * f);
	sensorDarkness = 0xE8 - sun;
}

static inline float absf(float f) {
	return __builtin_fabsf(f);
}

void systemUpdateMotionSensor()
{
	ControllerMotion data = GetControllerMotion();

	// Only a game that reads the sensors needs them running
	if (sensorIdleFrames < SENSOR_IDLE_LIMIT)
	{
		sensorIdleFrames++;
		platform->getInput()->requestMotion();
	}
	static float OldTiltAngle, OldAvg;
	static bool WasFlat = false;
	float DeltaAngle = 0;

	if (TiltSideways || data.sideways)
	{
		sensorY = 2047+(data.gforceX*50);
		sensorX = 2047+(data.gforceY*50);
		TiltAngle = ((-data.pitch) + OldTiltAngle)*0.5f;
		OldTiltAngle = -data.pitch;
	}
	else
	{
		sensorX = 2047-(data.gforceX*50);
		sensorY = 2047+(data.gforceY*50);
		TiltAngle = ((data.roll) + OldTiltAngle)*0.5f;
		OldTiltAngle = data.roll;
	}
	DeltaAngle = TiltAngle - OldAvg;
	if (DeltaAngle > 180.0f)
		DeltaAngle -= 360.0f;
	else if (DeltaAngle < -180.0f)
		DeltaAngle += 360.0f;
	OldAvg = TiltAngle;

	if(absf(TiltAngle) < 3.0f)
	{
		WasFlat = true;
		TiltAngle = 0;
	}
	else
	{
		if (WasFlat) TiltAngle *= 0.5f;
		WasFlat = false;
	}

	sensorWario = 0x6C0+DeltaAngle*11;

	systemUpdateSolarSensor();
}

/****************************************************************************
* systemDrawScreen
****************************************************************************/
static int srcWidth = 0;
static int srcHeight = 0;

void systemDrawScreen()
{
	// Capture an SGB game's own border (does nothing unless one is wanted)
	sgbBorderExtractor.processFrame((const uint16_t*)pix, srcWidth, srcHeight);

	platform->getVideo()->getEmulatorVideo()->presentFrame(srcWidth, srcHeight);

	renderFrameCount++;
	if (renderFrameCount >= 60)
	{
		uint32_t elapsedUs = SystemTime::diffMicrosecs(lastFPS, SystemTime::now());
		if (elapsedUs > 0) {
			renderFPS = ((float)renderFrameCount * (float)USEC_PER_SEC) / (float)elapsedUs;
			coreFPS    = ((float)coreFrameCount * (float)USEC_PER_SEC) / (float)elapsedUs;
		}
		lastFPS = SystemTime::now();
		renderFrameCount = 0;
		coreFrameCount = 0;
		PROFILER_LOG_FPS(coreFPS, renderFPS);
	}

	lastRenderFrameTime = SystemTime::now();
	PROFILER_MARK_FRAME();
}

static bool ValidGameId(uint32_t id)
{
	if (id == 0)
		return false;
	for (unsigned i = 1u; i <= 4u; ++i)
	{
		uint8_t b = id & 0xFF;
		id >>= 8;
		if (!(b >= 'A' && b <= 'Z') && !(b >= '0' && b <= '9'))
			return false;
	}
	return true;
}

bool IsGameboyGame()
{
	if(cartridgeType == CARTRIDGE_GB && !gbCgbMode && !gbSgbMode)
		return true;
	return false;
}

bool IsGBAGame()
{
	if(cartridgeType == CARTRIDGE_GBA)
		return true;
	return false;
}

static void gbApplyPerImagePreferences()
{
	// Only works for some GB Colour roms
	uint8_t Colour = gbRom[0x143];
	if (Colour == 0x80 || Colour == 0xC0)
	{
		RomIdCode = gbRom[0x13f] | (gbRom[0x140] << 8) | (gbRom[0x141] << 16)
				| (gbRom[0x142] << 24);
		if (!ValidGameId(RomIdCode))
			RomIdCode = 0;
	}
	else
		RomIdCode = 0;
	// Otherwise we need to make up our own code
	RomTitle[15] = '\0';
	RomTitle[16] = '\0';
	if (gbRom[0x143] < 0x7F && gbRom[0x143] > 0x20)
		strncpy(RomTitle, (const char *) &gbRom[0x134], 16);
	else
		strncpy(RomTitle, (const char *) &gbRom[0x134], 15);

	if (RomIdCode == 0)
	{
		if (strcmp(RomTitle, "ZELDA") == 0)
			RomIdCode = LINKSAWAKENING;
		else if (strcmp(RomTitle, "MORTAL KOMBAT") == 0)
			RomIdCode = MK1;
		else if (strcmp(RomTitle, "MORTALKOMBATI&II") == 0)
			RomIdCode = MK12;
		else if (strcmp(RomTitle, "MORTAL KOMBAT II") == 0)
			RomIdCode = MK2;
		else if (strcmp(RomTitle, "MORTAL KOMBAT 3") == 0)
			RomIdCode = MK3;
		else if (strcmp(RomTitle, "MORTAL KOMBAT 4") == 0)
			RomIdCode = MK4;
		else if (strcmp(RomTitle, "SUPER MARIOLAND") == 0)
			RomIdCode = MARIOLAND1;
		else if (strcmp(RomTitle, "MARIOLAND2") == 0)
			RomIdCode = MARIOLAND2;
		else if (strcmp(RomTitle, "METROID2") == 0)
			RomIdCode = METROID2;
		else if (strcmp(RomTitle, "MARBLE MADNESS") == 0)
			RomIdCode = MARBLEMADNESS;
		else if (strcmp(RomTitle, "TMNT FOOT CLAN") == 0)
			RomIdCode = TMNT1;
		else if (strcmp(RomTitle, "TMNT BACK FROM") == 0 || strcmp(RomTitle, "TMNT 2") == 0)
			RomIdCode = TMNT2;
		else if (strcmp(RomTitle, "TMNT3") == 0)
			RomIdCode = TMNT3;
		else if (strcmp(RomTitle, "CASTLEVANIA ADVE") == 0)
			RomIdCode = CVADVENTURE;
		else if (strcmp(RomTitle, "CASTLEVANIA2 BEL") == 0)
			RomIdCode = CVBELMONT;
		else if (strcmp(RomTitle, "CASTLEVANIA") == 0 || strcmp(RomTitle, "CV3 GER") == 0)
			RomIdCode = CVLEGENDS;
		else if (strcmp(RomTitle, "STAR WARS") == 0)
			RomIdCode = SWEP4;
		else if (strcmp(RomTitle, "EMPIRE STRIKES") == 0)
			RomIdCode = SWEP5;
		else if (strcmp(RomTitle, "SRJ DMG") == 0)
			RomIdCode = SWEP6;
		else if (strcmp(RomTitle, "KID DRACULA") == 0)
			RomIdCode = KIDDRACULA;
	}
	// look for matching palettes if a monochrome gameboy game
	// (or if a Super Gameboy game, but the palette will be ignored later in that case)
	if ((Colour != 0x80) && (Colour != 0xC0))
	{
		if (EmuSettings.colorize && strcmp(RomTitle, "MEGAMAN") != 0)
			SetPalette(RomTitle);
		else
			StopColorizing();
	}
}

void ResetTiltAndCursor() {
	sensorIdleFrames = SENSOR_IDLE_LIMIT;
	TiltScreen = false;
	TiltSideways = false;
	CursorVisible = false;
}

/****************************************************************************
 * ApplyPerImagePreferences
 * Apply game specific settings, originally from vba-over.ini
 ***************************************************************************/

static void ApplyPerImagePreferences()
{
	batteryLoadedSize = 0;	// a new game: no .sav has been read for it yet

	RomIdCode = rom[0xac] | (rom[0xad] << 8) | (rom[0xae] << 16) | (rom[0xaf] << 24);
	RomTitle[0] = '\0';

	char gameId[5];
	gameId[0] = rom[0xac];
	gameId[1] = rom[0xad];
	gameId[2] = rom[0xae];
	gameId[3] = rom[0xaf];
	gameId[4] = '\0';

	int profileIndex = -1;
	gbaHardware = 0;

	// 1. Lookup by CRC32
	// the CRC and the search for the save library's marker in one pass over the ROM (a second pass would page the whole
	// ROM through the VM again on GameCube)
	uint32_t currentCrc = crc32(0, NULL, 0);
	romHasSaveMarker = false;
	for(int at = 0; at < GBAROMSize; at += 0x10000)
	{
		const int len = (GBAROMSize - at < 0x10000) ? GBAROMSize - at : 0x10000;
		currentCrc = crc32(currentCrc, rom + at, len);
		if(!romHasSaveMarker)
			romHasSaveMarker = FindSaveMarker(rom, at, at + len, GBAROMSize);
	}
	for(uint16_t i = 0; i < CRC_COUNT; ++i)
	{
		if(crcTable[i].crc32 == currentCrc)
		{
			profileIndex = crcTable[i].profileIndex;
			break;
		}
	}

	// 2. Lookup by Game ID if CRC match was not found
	if(profileIndex == -1)
	{
		for(uint16_t i = 0; i < GAME_ID_COUNT; ++i)
		{
			if(strncmp(gameIdTable[i].gameId, gameId, 4) == 0)
			{
				profileIndex = gameIdTable[i].profileIndex;
				break;
			}
		}
	}

	// 3. Apply profile settings if a match was discovered
	if(profileIndex >= 0 && profileIndex < PROFILE_COUNT)
	{
		const OverrideProfile& profile = overrideProfiles[profileIndex];

		if (profile.saveType != -1)
			cpuSaveType = profile.saveType;

		if (profile.rtcEnabled != -1)
			rtcEnable(profile.rtcEnabled);

		if (profile.mirroringEnabled != -1)
			mirroringEnable = profile.mirroringEnabled;

		if (profile.flashSize != -1)
			flashSetSize(profile.flashSize);

		gbaHardware = profile.hardware;
	}
	else
	{
		// fallback logic / heuristics

		// Pokémon mainline games (Ruby, Sapphire, Emerald, FireRed, LeafGreen)
		if ((gameId[0] == 'A' || gameId[0] == 'B') &&
		    (gameId[1] == 'P' || gameId[1] == 'A') &&
		    (gameId[2] == 'E' || gameId[2] == 'R' || gameId[2] == 'S' || gameId[2] == 'D' || gameId[2] == 'X'))
		{
			cpuSaveType = 3; // FLASH
			flashSetSize(131072);
			rtcEnable(true);
		}
		// Super Mario Advance 4 (Super Mario Bros 3)
		else if (!strncmp(gameId, "AX4", 3))
		{
			cpuSaveType = 3; // FLASH
			flashSetSize(131072);
		}
		// Mother 3
		else if (!strncmp(gameId, "A3U", 3))
		{
			cpuSaveType = 3; // FLASH
			flashSetSize(131072);
		}
		else
		{
			// General Publisher / Sensor checking
			switch (gameId[0])
			{
				case 'F': // Classic NES / Famicom Mini
					cpuSaveType = 1; // EEPROM
					mirroringEnable = true;
					break;
				case 'K': // Accelerometers (Yoshi Topsy-Turvy, Koro Koro Puzzle)
					cpuSaveType = 4; // EEPROM + sensor
					gbaHardware = HW_TILT;
					break;
				case 'R': // WarioWare Twisted
				case 'V': // Drill Dozer
					cpuSaveType = 2; // SRAM
					gbaHardware = gameId[0] == 'R' ? HW_RUMBLE | HW_GYRO : HW_RUMBLE;
					break;
				case 'U': // Boktai solar sensor and clock
					cpuSaveType = 1; // EEPROM
					rtcEnable(true);
					gbaHardware = HW_SOLAR;
					break;
			}
		}
	}

	if (gbaHardware & HW_RUMBLE)
		rtcEnableWarioRumble(true); // also enables the RTC, for the GPIO port
}

void LoadPatch()
{
	int patchsize = 0;
	int patchtype = 0;

	AllocSaveBuffer ();

	static const char * const patchExt[2] = { ".ips", ".ups" };
	char patchpath[sizeof(browser.dir) + sizeof(ROMFilename) + 4];

	for(; patchtype<2; patchtype++)
	{
		snprintf(patchpath, sizeof(patchpath), "%s%s%s", browser.dir, ROMFilename, patchExt[patchtype]);
		patchsize = LoadFile(patchpath, SILENT);

		if(patchsize)
			break;
	}

	if(patchsize > 0)
	{
		ShowAction("Loading patch...");
		// create memory file
		MFILE * mf = memfopen((char *)savebuffer, patchsize);

		if(cartridgeType == CARTRIDGE_GB)
		{
			if(patchtype == 0)
				patchApplyIPS(mf, &gbRom, &gbRomSize);
			else
				patchApplyUPS(mf, &gbRom, &gbRomSize);
		}
		else
		{
			if(patchtype == 0)
				patchApplyIPS(mf, &rom, &GBAROMSize);
			else
				patchApplyUPS(mf, &rom, &GBAROMSize);
		}

		memfclose(mf); // close memory file
	}

	FreeSaveBuffer ();
}

static void ResetGameBorder() {
	gameBorder.clear();
	sgbBorderExtractor.reset(false, false);
}

void InitGameDimensionsAndBorder() {
	gameBorder.clear();

	if(EmuSettings.sgbBorder == SGBBORDER_FROMPNG) {
		int bw = 0, bh = 0;
		const char* fallback = (cartridgeType == CARTRIDGE_GBA) ? "defaultgba" : "default";
		uint8_t* borderPixels = BorderManager::load(nullptr, fallback, bw, bh);

		if (borderPixels) {
			gameBorder.setBorder(borderPixels, bw, bh);
		}
	}

	bool wantSgbCapture = (cartridgeType == CARTRIDGE_GB) && gbSgbMode && (EmuSettings.sgbBorder == SGBBORDER_FROMGAME);
	sgbBorderExtractor.reset(wantSgbCapture, gameBorder.hasBorder());

	if(cartridgeType == CARTRIDGE_GBA) {
		srcWidth = 240;
		srcHeight = 160;
	}
	else {
		gbBorderOn = (EmuSettings.sgbBorder == SGBBORDER_FROMGAME);

		if(gbBorderOn)
		{
			srcWidth = 256;
			srcHeight = 224;
			gbBorderLineSkip = 256;
			gbBorderColumnSkip = 48;
			gbBorderRowSkip = 40;
		}
		else
		{
			srcWidth = 160;
			srcHeight = 144;
			gbBorderLineSkip = 160;
			gbBorderColumnSkip = 0;
			gbBorderRowSkip = 0;
		}
	}

	if (gameBorder.hasBorder()) {
		platform->getVideo()->getEmulatorVideo()->renderInit(gameBorder.getWidth(), gameBorder.getHeight());
	} else {
		platform->getVideo()->getEmulatorVideo()->renderInit(srcWidth, srcHeight);
	}
}

static bool utilIsZipFile(const char* file)
{
  if(strlen(file) > 4)
    {
      const char * p = strrchr(file,'.');
      if(p != nullptr)
        {
          if(strcasecmp(p, ".zip") == 0)
            return true;
        }
	}
	return false;
}

#ifdef HW_DOL
// Returns the size loaded
int LoadROMToVM(const char* filepath) {
	int size = 0;
	char zipbuffer[2048];
	int retry = 1;
	int device;

	if(!FindDevice((char*)filepath, &device))
	{
		ErrorPrompt("Device not found!");
		return 0;
	}

	HaltParseThread();
	VMPager_CloseFile();

	while(retry) {
		if(!ChangeInterface(device, NOTSILENT))
			break;

		FILE * fp = fopen(filepath, "rb");
		if(!fp) {
			retry = ErrorPromptRetry("Error opening file!");
			continue;
		}

		if (utilIsZipFile(filepath)) {
			size_t readsize = fread(zipbuffer, 1, 32, fp);
			if(readsize < 32 || !IsZipFile(zipbuffer)) {
				platform->getFileSystem()->invalidateStorageDevice(device);
				retry = ErrorPromptRetry("Error reading file!");
				fclose(fp);
				fp = nullptr;
				continue;
			}

			const char * zipError = nullptr;
			VMPager_StartPreload();
			size = UnZipBuffer(fp, (unsigned char*)romPtr, ARAM_SIZE, &zipError);

			if (size > 0) {
				uint32_t pages = (size + 4095) / 4096;
				VMPager_CommitPageRange(0, pages);
			} else {
				size = 0;
			}
			retry = 0; // a bad ZIP won't get better by trying again
			fclose(fp);
			fp = nullptr;
			VMPager_EndPreload();

			if (size == 0)
				ErrorPrompt(zipError ? zipError : "Error extracting ZIP file!");
		} else {
			fseeko(fp, 0, SEEK_END);
			size = ftello(fp);
			fseeko(fp, 0, SEEK_SET);

			if (size == 0) {
				platform->getFileSystem()->invalidateStorageDevice(device);
				retry = ErrorPromptRetry("Error reading file!");
				fclose(fp);
				fp = nullptr;
				continue;
			}

			if (size > MAX_GBA_ROM_SIZE) {
				ErrorPrompt("Unsupported file size!");
				fclose(fp);
				fp = nullptr;
				CancelAction();
				return 0;
			}

			VMPager_StartPreload();

			uint32_t preload_size = (size > ARAM_SIZE) ? ARAM_SIZE : size;
			ShowProgress("Loading...", 0, preload_size);

			size_t offset = 0;
			uint8_t* chunk_buf = (uint8_t*)memspace_malloc(65536);

			if (!chunk_buf) {
				fclose(fp);
				fp = nullptr;
				VMPager_EndPreload();
				ErrorPrompt("Out of memory!");
				size = 0;
				retry = 0;
				continue;
			}

			size_t readsize;

			while(offset < preload_size) {
				size_t to_read = preload_size - offset;
				if(to_read > 65536) to_read = 65536;

				readsize = fread(chunk_buf, 1, to_read, fp);
				if(readsize <= 0) break;

				memcpy(romPtr + offset, chunk_buf, readsize);

				uint32_t start_page = offset / 4096;
				uint32_t end_page = (offset + readsize - 1) / 4096;
				VMPager_CommitPageRange(start_page, end_page + 1);

				offset += readsize;
				ShowProgress("Loading...", offset, preload_size);
			}

			memspace_free(chunk_buf);

			if (offset == (size_t)size) {
				// <= 16MB file. Everything is in ARAM. We don't need file access so nothing more to do.
				fclose(fp);
				fp = nullptr;
				VMPager_EndPreload();
				retry = 0;
			} else if (offset == preload_size) {
				// > 16MB file (size > offset, but we loaded 16MB). Preload finished, but more data remains - so we pass a file handle
				FILE* vm_file = fp;
				fp = nullptr; // isolate the handle exclusively for the VM Pager (it will be responsible to close it)
				VMPager_EndPreloadWithFile(vm_file, size, filepath);
				retry = 0;
			} else {
				fclose(fp);
				fp = nullptr;
				VMPager_EndPreload();
				retry = ErrorPromptRetry("Error reading uncompressed ROM data!");
			}
		}
	}

	CancelAction();

	return size;
}
#endif

bool LoadGBROM()
{
	gbRom = romPtr;
	bios = (uint8_t *)calloc(1,0x100);
	systemSaveUpdateCounter = SYSTEM_SAVE_NOT_UPDATED;

	if(!inSz)
	{
		char filepath[1024];

		if(!MakeFilePath(filepath, FILE_ROM))
			return false;

		#ifdef HW_DOL
		gbRomSize = LoadROMToVM(filepath);
		#else
		gbRomSize = LoadFile ((char *)gbRom, filepath, 0, (1024*1024*8), NOTSILENT);
		#endif
	}
	else
	{
		gbRomSize = LoadSzFile(szpath, (unsigned char *)gbRom);
	}

	if(gbRomSize <= 0)
		return false;

	const void* firstRom = gb_first_rom(gbRom, gbRomSize);
	const void* secondRom = gb_next_rom(gbRom, gbRomSize, firstRom);
	if (firstRom != nullptr && firstRom != gbRom) {
		char msgbuf[32];
		char gb_title_buffer[16];
		const void* gbRomPtr;
		for (gbRomPtr = firstRom; gbRomPtr != nullptr; gbRomPtr = gb_next_rom(gbRom, gbRomSize, gbRomPtr)) {
			gb_get_title(gbRomPtr, gb_title_buffer);
			sprintf(msgbuf, "Load %s?", gb_title_buffer);
			if (secondRom == nullptr || YesNoPrompt(msgbuf, true)) {
				gbRomSize = gb_rom_size(gbRomPtr);
				memmove(gbRom, gbRomPtr, gbRomSize);
				break;
			}
		}
		if (gbRomPtr == nullptr) {
			InfoPrompt("No more ROMs found in the file.");
			return false;
		}
	}

	if(!gbUpdateSizes()) {
		ErrorPrompt(lastSystemMessage);
		return false;
	}
	return true;
}

static void GBAROMCleanup()
{
	if(vram != nullptr) free(vram);
	if(paletteRAM != nullptr) free(paletteRAM);
	if(internalRAM != nullptr) free(internalRAM);
	if(workRAM != nullptr) free(workRAM);
	if(bios != nullptr) free(bios);
	if(pix != nullptr) free(pix);
	if(oam != nullptr) free(oam);
	if(ioMem != nullptr) free(ioMem);
	vram = nullptr;
	paletteRAM = nullptr;
	internalRAM = nullptr;
	workRAM = nullptr;
	bios = nullptr;
	pix = nullptr;
	oam = nullptr;
	ioMem = nullptr;
}

void RomCleanup()
{
	cartridgeType = CARTRIDGE_NONE;
	GBAROMCleanup(); // cleanup GBA memory
	gbCleanUp(); // cleanup GB memory
	ResetCheats();
	gbRom = nullptr;
	rom = nullptr;
	#ifdef HW_DOL
	VMPager_CloseFile();
	#endif
	srcWidth = 0;
	srcHeight = 0;

	ResetGameBorder();
}

static bool GBAROMAlloc()
{
	workRAM = (uint8_t *)memalign(32, 0x40000);
	bios = (uint8_t *)memalign(32,0x4000);
	internalRAM = (uint8_t *)memalign(32,0x8000);
	paletteRAM = (uint8_t *)memalign(32,0x400);
	vram = (uint8_t *)memalign(32, 0x20000);
	oam = (uint8_t *)memalign(32, 0x400);
	pix = (uint8_t *)memalign(32, 4 * 241 * 162);
	ioMem = (uint8_t *)memalign(32, 0x400);

	if(workRAM == nullptr || bios == nullptr || internalRAM == nullptr ||
		paletteRAM == nullptr || vram == nullptr || oam == nullptr ||
		pix == nullptr || ioMem == nullptr)
	{
		ErrorPrompt("Out of memory!");
		return false;
	}
	return true;
}

static int GBAROMLoad()
{
	GBAROMSize = 0;
	rom = romPtr;

	if(!inSz)
	{
		char filepath[MAXPATHLEN];

		if(!MakeFilePath(filepath, FILE_ROM))
			return 0;

		#ifdef HW_DOL
		GBAROMSize = LoadROMToVM(filepath);
		#else
		GBAROMSize = LoadFile ((char *)rom, filepath, 0, MAX_GBA_ROM_SIZE, NOTSILENT);
		#endif
	}
	else
	{
		GBAROMSize = LoadSzFile(szpath, (unsigned char *)rom);
	}

	if(GBAROMSize == 0)
		return 0;

	if(gb_first_rom(rom, GBAROMSize)) {
		int r = YesNoPrompt("This file contains uncompressed Game Boy (Color) ROMs. Do you want to run these?", true);
		if (r) {
			GBAROMSize = 0;
			rom = nullptr;
			return 2;
		}
	}

	if(!GBAROMAlloc()) {
		return 0;
	}

	flashInit();
	eepromInit();
	CPUUpdateRenderBuffers(true);
	return 1;
}

void InitGBGame() {
	gbEmulatorType = EmuSettings.gbHardware;
	gbGetHardwareType();
	gbApplyPerImagePreferences();

	gbSoundReset();
	gbSoundSetDeclicking(true);
	gbReset();
}

bool LoadVBAROM()
{
	int newCartridgeType = CARTRIDGE_NONE;

	// image type (checks file extension)
	if(utilIsGBAImage(browserList[browser.selIndex].filename))
		newCartridgeType = CARTRIDGE_GBA;
	else if(utilIsGBImage(browserList[browser.selIndex].filename))
		newCartridgeType = CARTRIDGE_GB;
	else if(utilIsZipFile(browserList[browser.selIndex].filename))
	{
		// we need to check the file extension of the first file in the archive
		char * zippedFilename = GetFirstZipFilename ();

		if(zippedFilename == nullptr)
			return false;

		if(utilIsGBAImage(zippedFilename))
		{
			newCartridgeType = CARTRIDGE_GBA;
		}
		else if(utilIsGBImage(zippedFilename))
		{
			newCartridgeType = CARTRIDGE_GB;
		}
		else
		{
			ErrorPrompt("Unrecognized file extension!");
			free(zippedFilename);
			return false;
		}
		free(zippedFilename);
	}

	// leave before we do anything
	if(newCartridgeType != CARTRIDGE_GB && newCartridgeType != CARTRIDGE_GBA)
	{
		// Not zip gba agb gbc cgb sgb gb mb bin elf or dmg!
		ErrorPrompt("Unrecognized file extension!");
		return false;
	}

	RomCleanup();

	cartridgeType = newCartridgeType;
	int loaded = 0;

	if(cartridgeType == CARTRIDGE_GBA)
	{
		emulator = GBASystem;
		loaded = GBAROMLoad();
		cpuSaveType = 0;
		if (loaded == 2) {
			loaded = 0;
			cartridgeType = CARTRIDGE_GB; // GB ROM within GBA rom - falls through to load below
		}
	}

	if (cartridgeType == CARTRIDGE_GB)
	{
		emulator = GBSystem;
		loaded = LoadGBROM();
	}

	if(!loaded) {
		RomCleanup();
		return false;
	}

	LoadPatch();
	soundInit();

	if (cartridgeType == CARTRIDGE_GB)
	{
		InitGBGame();
	}
	else
	{
		// Set defaults
		cpuSaveType = 0; // automatic
		flashSetSize(0x10000); // 64K saves
		rtcEnable(false);
		rtcEnableWarioRumble(false);
		mirroringEnable = false;

		// Apply preferences specific to this game
		ApplyPerImagePreferences();
		doMirroring(mirroringEnable);
		soundReset();
		CPUInit(nullptr, false);
		CPUReset();
	}

	soundInit();

	emulating = 1;
	// Start system clock
	start = SystemTime::now();
	return true;
}

/****************************************************************************
* Palette
****************************************************************************/

void InitialisePalette()
{
	int i;
	// Build GBPalette
	for( i = 0; i < 24; )
	{
		if (EmuSettings.basicPalette == BASICPALETTE_GREEN) //Greenish color
		{
			systemGbPalette[i++] = (0x1c) | (0x1e << 5) | (0x1c << 10);
			systemGbPalette[i++] = (0x10) | (0x17 << 5) | (0x0b << 10);
			systemGbPalette[i++] = (0x27) | (0x0c << 5) | (0x0a << 10);
		}
		else	// Monochrome color
		{
			systemGbPalette[i++] = (0x1f) | (0x1f << 5) | (0x1f << 10);
			systemGbPalette[i++] = (0x15) | (0x15 << 5) | (0x15 << 10);
			systemGbPalette[i++] = (0x0c) | (0x0c << 5) | (0x0c << 10);
		}
		systemGbPalette[i++] = 0;
	}
	// Set palette mapping - Configured for RGB555 / GX_TF_RGB5A3 (MSB = 1)
	systemRedShift = 10;
	systemGreenShift = 5;
	systemBlueShift = 0;
	for(i = 0; i < 0x10000; i++)
	{
		systemColorMap16[i] =
			((i & 0x1f) << systemRedShift) |
			(((i & 0x3e0) >> 5) << systemGreenShift) |
			(((i & 0x7c00) >> 10) << systemBlueShift);
	}
}
