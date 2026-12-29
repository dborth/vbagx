/****************************************************************************
 * Visual Boy Advance GX host preview
 *
 * Stand-ins for what the menus reach in the GBA/GB core and the emulator's
 * video and audio drivers. Nothing is emulated. When a menu change calls
 * something new, the link fails: add it here.
 ***************************************************************************/
#include <string.h>
#include <strings.h>
#include "HostPlatform.h"
#include "drivers/EmulatorAudioDriver.h"
#include "drivers/EmulatorVideoDriver.h"
#include "drivers/sdl/SdlUpscaleFilters.h"
#include "vba/System.h"
#include "vba/Util.h"
#include "vba/common/Patch.h"
extern "C" {
#include "vba/common/memgzio.h"
}
#include "vba/gb/gb.h"
#include "vba/gb/gbCheats.h"
#include "vba/gb/gbGlobals.h"
#include "vba/gb/gbSound.h"
#include "vba/gba/Cheats.h"
#include "vba/gba/EEprom.h"
#include "vba/gba/Flash.h"
#include "vba/gba/GBA.h"
#include "vba/gba/GBAcpu.h"
#include "vba/gba/Globals.h"
#include "vba/gba/JIT.h"
#include "vba/gba/RTC.h"
#include "vba/gba/Sound.h"

namespace {
struct Video : EmulatorVideoDriver
{
	void init(VideoDriver *) override {}
	void resetVideo() override {}
	void initFPSFontData() override {}
	void presentFrame(int, int) override { HostGameFrame(); }
	void snapshotFrame() override {}
	void renderInit(int, int) override {}
	// the screenshot the menus show behind themselves: flat gray
	void readFrameRGB24(int width, int height, uint8_t * dst) override { memset(dst, 0x60, (size_t)width * height * 3); }
} video;

struct Audio : EmulatorAudioDriver
{
	void init() override {}
	void resetAudio() override {}
	int getUnplayed() override { return 0; }
	double getDynamicRate() override { return 1.0; }
	bool canWrite() override { return false; }
	u16 * getWriteBuffer() override { return nullptr; }
	void commitWrite() override {}
} audio;

// the cores are reached through these tables; running a "game" presents one frame
// as the real core does each frame: present, then ask the app for the pads (which is where it asks for the menu)
void Run(int) { HostGameFrame(); systemReadJoypads(); systemReadJoypad(-1); }
void Nothing() {}
bool ReadState(char *, int) { return false; }
bool WriteState(char *, int) { return false; } // no snapshots

EmulatedSystem HostSystem()
{
	EmulatedSystem s = {};
	s.emuMain = Run;
	s.emuReset = Nothing;
	s.emuCleanUp = Nothing;
	s.emuReadMemState = ReadState;
	s.emuWriteMemState = WriteState;
	s.emuUpdateCPSR = Nothing;
	s.emuCount = 1;
	return s;
}

bool HasExtension(const char * name, const char * extension)
{
	const char * dot = strrchr(name, '.');
	return dot && strcasecmp(dot + 1, extension) == 0;
}
}

EmulatorVideoDriver * HostEmulatorVideo() { return &video; }
EmulatorAudioDriver * HostEmulatorAudio() { return &audio; }

const char * GetUpscaleFilterName(int filter)
{
	return filter == UPSCALE_SCALEFX ? "ScaleFX" : filter == UPSCALE_SHARP_BILINEAR ? "Sharp Bilinear" : "None";
}

// ---- the GBA / GB core
struct EmulatedSystem GBASystem = HostSystem();
// resetting a Game Boy game picks its hardware again, which is how "Switch and reset" takes effect
void gbReset();
static EmulatedSystem HostGbSystem()
{
	EmulatedSystem s = HostSystem();
	s.emuReset = gbReset;
	return s;
}
struct EmulatedSystem GBSystem = HostGbSystem();
bool utilIsGBAImage(const char * name) { return HasExtension(name, "gba") || HasExtension(name, "agb"); }
bool utilIsGBImage(const char * name) { return HasExtension(name, "gb") || HasExtension(name, "gbc"); }
int gbaSaveType = 0;
int gbBattery = 0;
u8 gbReadMemory(u16) { return 0; }
void gbSetPalette(u32 *) {}
void gbSetSpritePal(u8, u32, u32, u32) {}
void gbSgbAllocate() {}
void StopColorizing();
void StopColorizing() {}
u16 DISPCNT;
u8 *bios;
bool cheatsEnabled;
int cheatsNumber;
bool cpuEEPROMEnabled;
bool cpuFlashEnabled;
int cpuNextEvent;
void (*cpuSaveGameFunc)(u32,u8);
int cpuSaveType;
bool cpuSramEnabled;
int cpuTotalTicks;
u8 eepromData[0x2000];
bool eepromInUse;
int eepromSize;
u8 *flashSaveMemory;
int flashSize;
int gbBorderColumnSkip;
int gbBorderLineSkip;
int gbBorderOn;
int gbBorderRowSkip;
int gbCgbMode;
int gbCheatNumber;
int gbEmulatorType;
int gbHardware;
u8 *gbRom;
int gbRomSize;
int gbSgbMode;
int gbSgbMultiplayer;
int gbSgbFourPlayers;
GBAReadPageTable gbaReadTable;
u8* gbaWritePagePtrs[256];
bool holdState;
int holdType;
u8 *internalRAM;
u8 *ioMem;
JITCache::JITCache() {}
JITCache::~JITCache() {}
JITCache jitCache;
bool mirroringEnable;
u8 *oam;
extern const u32 objTilesAddress[3] = {};
u8 *paletteRAM;
u8 *pix;
u8 *rom;
int saveType;
bool stopState;
u8 *vram;
u8 *workRAM;
void CPUInit(const char *,bool) {}
void CPUReset() {}
void CPUUpdateRegister(u32, u16) {}
void CPUUpdateRenderBuffers(bool) {}
bool MemgbReadBatteryFile(char * membuffer, int read) { return {}; }
int MemgbWriteBatteryFile(char * membuffer) { return {}; }
void cheatsAddCBACode(const char *code, const char *desc) {}
void cheatsAddGSACode(const char *code, const char *desc, bool v3) {}
void cheatsDelete(int number, bool restore) {}
void cheatsDeleteAll(bool restore) {}
void cheatsEnable(int number) {}
void doMirroring(bool) {}
void eepromInit() {}
void eepromWrite(u32 address, u8 value) {}
void flashAllocate() {}
void flashInit() {}
void flashSetSize(int size) {}
bool gbAddGgCheat(const char *, const char*) { return {}; }
bool gbAddGsCheat(const char *, const char*) { return {}; }
void gbCheatEnable(int) {}
void gbCheatRemove(int) {}
void gbCheatRemoveAll() {}
void gbCheatsAllocate() {}
void gbCleanUp() {}
void gbColorFilterAllocate() {}
void gbGetHardwareType() {}
// picks the hardware from the cartridge header and the setting, as the core's gbGetHardwareType() does
void gbReset()
{
	const bool header = gbRom && gbRomSize > 0x146;
	gbCgbMode = header && (gbRom[0x143] & 0x80) && (gbEmulatorType == 0 || gbEmulatorType == 1 || gbEmulatorType == 4);
	gbSgbMode = header && !gbCgbMode && gbRom[0x146] == 0x03 &&
		(gbEmulatorType == 0 || gbEmulatorType == 2 || gbEmulatorType == 5);
}
void gbSoundReset() {}
void gbSoundSetDeclicking( bool enable ) {}
bool gbUpdateSizes() { return true; }
void gbWriteMemory(u16, u8) {}
int memfclose(MFILE * src) { return {}; }
MFILE * memfopen(char * buffer, int size) { return nullptr; }
int memgzDataSize(const char *memory) { return {}; }
bool patchApplyIPS(MFILE * f, u8 **r, int *s) { return {}; }
bool patchApplyUPS(MFILE * f, u8 **rom, int *size) { return {}; }
void rtcEnable(bool) {}
void rtcEnableWarioRumble(bool) {}
bool rtcWrite(u32 address, u16 value) { return {}; }
void soundEvent( u32 addr, u8  data ) {}
bool soundInit() { return {}; }
void soundReset() {}
