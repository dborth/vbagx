/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2008-2026
 *
 * vbagx.cpp
 *
 * This file controls overall program flow. Most things start and end here!
 ***************************************************************************/

#include "vbagx.h"
#include "vbasupport.h"
#include "gbprint.h"
#include "savemode.h"
#include "preferences.h"
#include "bundle.h"
#include "filebrowser.h"
#include "fileop.h"
#include "menu/menu.h"
#include "input.h"
#include "video.h"
#include "gamesettings.h"
#include "memmanager.h"
#include "font_ttf.h"
#include "libgui/Gui.h"
#include "drivers/Platform.h"
#include "drivers/Thread.h"
#include "drivers/EmulatorVideoDriver.h"

#include "vba/gba/Globals.h"
#include "vba/gba/Sound.h"
#include <limits.h>
#include "vba/gba/JIT.h"

#if defined(HW_RVL) || defined(HW_DOL)
#include "drivers/ogc/videofilters.h"
#endif

#ifdef HW_DOL
#include "drivers/ogc/gamecube/vm/vmpager.h"
#endif

#ifdef LIBGUI_HOST // the menu preview on a PC (test/preview)
#include "HostPlatform.h"
static HostPlatform platformInstance;
#elif defined(HW_DOL)
#include "drivers/ogc/gamecube/GameCubePlatform.h"
static GameCubePlatform platformInstance;
#elif HW_RVL
#include "drivers/ogc/wii/WiiPlatform.h"
static WiiPlatform platformInstance;
#elif __WIIU__
#include "drivers/wut/WutPlatform.h"
static WutPlatform platformInstance;
#elif __SWITCH__
#include "drivers/nx/NxPlatform.h"
static NxPlatform platformInstance;
#elif defined(__linux__)
#include "drivers/sdl/SdlPlatform.h"
static SdlPlatform platformInstance;
#endif
Platform* platform = &platformInstance;

extern int emulating;
void StopColorizing();
void gbSetPalette(u32 RRGGBB[]);

AppRequest appRequest = AppRequest::NONE;
char appPath[1024] = { 0 };
static bool autoboot = false;
static void SaveAppDataBeforeRelease();

/****************************************************************************
* main
*
* Program entry
****************************************************************************/
#if defined(HW_RVL) || defined(__linux__)
int main(int argc, char *argv[]) // the Wii's loader and Linux pass the game to start
#else
int main(int, char *[])
#endif
{
	PlatformConfig platformConfig;
#if defined(__WIIU__) || defined(__SWITCH__) || defined(__linux__)
	platformConfig.assetScale = 2.25f; // data/images_hd, drawn for 1080p
#endif
	platformConfig.appFolder = APPFOLDER;
	platformConfig.appName = APPNAME;
	platformConfig.appVersion = APPVERSION;
	platform->init(platformConfig);
	platform->setSaveHandler(SaveAppDataBeforeRelease);

	InitFileOpThreads();

	InitMemManager();
	SwitchMemoryModeMenu();
	platform->getVideo()->getEmulatorVideo()->initFPSFontData();

	fontSystem = new GuiTextRenderer(font_ttf, font_ttf_size, platform->getVideo()->getGlyphRenderer(),
		platform->getVideo()->getTextScaleX(), platform->getVideo()->getTextScaleY());

	DefaultSettings();
	ApplySettings();
	platform->getVideo()->startMenuVideo();
	
	#ifdef HW_RVL
	// store path app was loaded from
	if(argc > 0 && argv[0] != nullptr)
		CreateAppPath(argv[0]);
	#elif defined(__SWITCH__) || defined(__linux__)
	// the app's own folder, whatever folder the .nro was started from
	if(platform->getFileSystem()->getPath(appPath, sizeof(appPath), platform->getFileSystem()->getAppDevice(), APPFOLDER))
		CreateDirectory(appPath);
	#endif

	InitGUI();

#ifdef HW_RVL
	if(argc > 2 && argv[1] != nullptr && argv[2] != nullptr) {
		LoadPrefs();
		if(strncmp(argv[1], "sd", 2) == 0)
		{
			EmuSettings.saveDevice = DEVICE_SD;
			EmuSettings.loadDevice = DEVICE_SD;
		}
		else if(strncmp(argv[1], "usb", 3) == 0)
		{
			EmuSettings.saveDevice = DEVICE_USB;
			EmuSettings.loadDevice = DEVICE_USB;
		}
		SavePrefs();

		EmuSettings.autoloadGame = AutoloadGame(argv[1], argv[2]);
		autoboot = EmuSettings.autoloadGame;
	}
#endif

#ifdef __linux__
	// vbagx-linux <game>: start straight into the game, as Steam launch options and "Open With" pass it.
	// The game has to be on Home or a removable drive, since those are the places the file browser knows
	if(argc > 1 && argv[1] != nullptr && argv[1][0] != '\0')
	{
		char resolved[PATH_MAX];
		char * name = nullptr;
		if(realpath(argv[1], resolved) != nullptr)
			name = strrchr(resolved, '/');

		char folder[PATH_MAX + 2];
		int device;
		if(name == nullptr)
		{
			fprintf(stderr, "vbagx: cannot open %s\n", argv[1]);
		}
		else if(*name = '\0', snprintf(folder, sizeof(folder), "%s/", resolved) >= (int)sizeof(folder) || !FindDevice(folder, &device))
		{
			fprintf(stderr, "vbagx: %s is not on the home folder or a removable drive\n", argv[1]);
		}
		else
		{
			// The first run has no settings yet: set up what the menu would have (see FirstRunTask)
			if(!LoadPrefs())
			{
				AutoDetectDevices();
				CreateMissingDirectories();
				SavePrefs();
			}
			EmuSettings.loadDevice = device; // where the game is, whatever the settings say
			EmuSettings.autoloadGame = AutoloadGame(folder, name + 1);
			autoboot = EmuSettings.autoloadGame;
		}
	}
#endif

	#ifdef __WIIU__
	InitJitWiiU();
	EnforceJitSetting(); // codegen availability is now known; clear the (default-on) setting if it's unavailable
	#endif

#ifdef __WIIU__
	// A game bundled in this .wuhb (bundle.h): start straight into it. The Wii U has no launch
	// arguments, so the game travels inside the app. The menu then has Exit where it has Main Menu.
	if(LoadBundledGame())
	{
		EmuSettings.autoloadGame = true;
		autoboot = true;
	}
#endif

	while (!platform->shouldExit()) // main loop
	{
		if(!autoboot) {
			SwitchMemoryModeMenu();
			platform->getAudio()->startMenuAudio();

			SetStickPointerEnabled(EmuSettings.stickPointer); // In the menu the left stick can move the pointer; in the game it never does

			if(!ROMLoaded)
				MainMenu(MENU_GAMESELECTION);
			else
				MainMenu(MENU_GAME);

			SetStickPointerEnabled(false);
		}

		platform->getAudio()->stopMenuAudio();

		if(platform->shouldExit()) {
			break;
		}

		WaitForBackgroundTasks(15000);

		autoboot = false;
		appRequest = AppRequest::NONE;
		MarkLiveStateChanged();
		InitGameDimensionsAndBorder();
		SwitchMemoryModeGame();
		EnforceJitSettingForGame();
		platform->getAudio()->startEmulatorAudio();
#if defined(HW_RVL) || defined(HW_DOL)
		SelectFilterMethod(EmuSettings.videoUpscalingFilter); // Initialize / Re-evaluate active filter
#endif

		ResetTiltAndCursor();
		platform->getVideo()->getEmulatorVideo()->resetVideo();

		// GB colorizing - set palette
		if(IsGameboyGame())
		{
			if(EmuSettings.colorize && strcmp(RomTitle, "MEGAMAN") != 0)
				gbSetPalette(CurrentPalette.palette);
			else
				StopColorizing();
		}
		DEBUG_RESET_LOGS();

		systemResetPacer();
		while (emulating && appRequest == AppRequest::NONE) // emulation loop
		{
			SystemEvent event = platform->getSystemEvent(); // poll exactly once per iteration - see WiiPlatform::getSystemEvent()
			if(platform->isExiting() || event == SystemEvent::ShutdownRequested)
				break;

			emulator.emuMain(emulator.emuCount);

			if(event == SystemEvent::ResetRequested)
				emulator.emuReset(); // reset game
		} // emulation loop

		platform->getAudio()->stopEmulatorAudio();
		// snapshotFrame() must run before the mode switch - it may otherwise
		// be reading out of memory that switch is about to tear down
		platform->getVideo()->getEmulatorVideo()->snapshotFrame();
		SwitchMemoryModeMenu();
		TakeScreenshot();
		MarkScreenshotCurrent();

		// Left for the menu (not for good, which ExitApp() saves for): the first time, there is no Auto Snapshot yet
		if(appRequest == AppRequest::MENU && !platform->isExiting())
			AutoSnapshotOnFirstMenuReturn();

		platform->getVideo()->startMenuVideo();

		#ifdef HW_DOL
		VMPager_Pause();
		#endif

		DEBUG_OUTPUT_LOGS();
	} // main loop
	ExitApp();
}

// Everything that has to reach storage before we can go away
// screenshotIsCurrent: the game isn't still running, so its last screenshot is up to date
static void SaveAppData(bool screenshotIsCurrent)
{
	SavePrefsAndWait(); // exit is the one time we wait for settings to reach the device

	GbPrintSavePngs();
	AutoSaveOnQuit(screenshotIsCurrent);
}

// Wii U: the OS is about to take the foreground away (HOME menu, power
// button, closing the app) - the last chance to write to storage.
static void SaveAppDataBeforeRelease()
{
	if (platform->isExiting())
		return; // ExitApp() has the foreground and saves for itself

	SaveAppData(false); // the game may still be running
}

void ExitApp()
{
	platform->getInput()->haltRumble();
	SwitchMemoryModeMenu();

	// Closed by the OS from the background: SaveAppDataBeforeRelease() has saved, and we can't write any more
	if (platform->getStatus() != Status::Closed)
		SaveAppData(true);

	// Generic safety net: stop and join every Thread still outstanding
	Thread::JoinAll();

	platform->requestExit(EmuSettings.exitAction, autoboot);
}
