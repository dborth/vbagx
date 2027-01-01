/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2008-2026
 *
 * vbagx.h
 *
 * This file controls overall program flow. Most things start and end here!
 ***************************************************************************/
#ifndef _VBAGX_H_
#define _VBAGX_H_

#include <unistd.h>
#include <sys/param.h>

#include "drivers/InputDriver.h"
#include "drivers/FileSystemDriver.h"
#include "filelist.h"

#define APPNAME 		"Visual Boy Advance GX"
#define APPVERSION 		"3.1.0"
#define APPFOLDER 		"vbagx"
#define PREF_FILE_NAME 	"settings.xml"
#define PAL_FILE_NAME 	"palettes.xml"

#define NOTSILENT 0
#define SILENT 1
#define MAX_GBA_ROM_SIZE (1024*1024*32)

enum {
    SAVEFOLDER_SAVES = 0,
	SAVEFOLDER_CHEATS,
    SAVEFOLDER_LENGTH
};

enum {
    LOADFOLDER_ROMS = 0,
    LOADFOLDER_SCREENSHOTS,
    LOADFOLDER_COVERS,
    LOADFOLDER_ARTWORK,
	LOADFOLDER_BORDERS,
    LOADFOLDER_LENGTH
};

typedef struct {
    int id;
    const char *name;
} FolderDef;

const FolderDef saveFolder[] = {
    { SAVEFOLDER_SAVES,  "saves" },
    { SAVEFOLDER_CHEATS, "cheats" }
};

const FolderDef loadFolder[] = {
    { LOADFOLDER_ROMS,        "roms" },
    { LOADFOLDER_SCREENSHOTS, "screenshots" },
    { LOADFOLDER_COVERS,      "covers" },
    { LOADFOLDER_ARTWORK,     "artwork" },
	{ LOADFOLDER_BORDERS,     "borders" }
};

enum 
{
	FILE_SRAM,
	FILE_STATE,
	FILE_ROM,
	FILE_CHEAT,
	FILE_BORDER_PNG
};

// What is saved and loaded without being asked (see savemode.h)
enum {
	SAVEMODE_SNAPSHOT = 0,	// resume exactly where you left off
	SAVEMODE_GAMESAVE,		// keep the game's own save file; every start is a fresh boot
	SAVEMODE_MANUAL,		// nothing is saved or loaded unless asked
	SAVEMODE_LENGTH
};

enum {
	BROWSERVIEW_LIST = 0,		// the game list as rows (always available)
	BROWSERVIEW_COVERFLOW,		// covers in a flow; needs the cover memory (coverflow/CoverMemory.h)
	BROWSERVIEW_GRID,			// covers in a grid; same
	BROWSERVIEW_LENGTH
};

enum {
	PREVIEWIMAGE_SCREENSHOT = 0,
	PREVIEWIMAGE_COVER,
	PREVIEWIMAGE_ARTWORK,
	PREVIEWIMAGE_LENGTH
};

enum {
	FRAMERATE_OFF = 0,
	FRAMERATE_ACTUAL,
	FRAMERATE_CORE,
	FRAMERATE_LENGTH
};

enum {
	VIDEOMODE_AUTO = 0,
	VIDEOMODE_NTSC,
	VIDEOMODE_PROGRESSIVE,
	VIDEOMODE_PAL,
	VIDEOMODE_EURGB,
	VIDEOMODE_240P,
	VIDEOMODE_EURGB_240P,
	VIDEOMODE_LENGTH
};

// The shape of the TV, which only a GameCube has to be told
enum {
	TV_SHAPE_4_3 = 0,
	TV_SHAPE_16_9,
	TV_SHAPE_LENGTH
};

enum {
	SCALING_MAINTAIN_ASPECT = 0,
	SCALING_PARTIAL_STRETCH,
	SCALING_STRETCH_TO_FIT,
	SCALING_WIDESCREEN_CORRECTION, // only read from older settings: now TV Shape
	SCALING_LENGTH
};

enum {
	VIDEO_HW_SOFTEN_OFF = 0,
	VIDEO_HW_SOFTEN_AUTO,
	VIDEO_HW_SOFTEN_SHARP,
	VIDEO_HW_SOFTEN_SOFT,
	VIDEO_HW_SOFTEN_LENGTH
};

enum {
	GBHARDWARE_AUTO = 0,
	GBHARDWARE_GBC,
	GBHARDWARE_SGB,
	GBHARDWARE_GB,
	GBHARDWARE_GBA,
	GBHARDWARE_SGB2,
	GBHARDWARE_LENGTH
};

enum {
	SGBBORDER_OFF = 0,
	SGBBORDER_FROMGAME,
	SGBBORDER_FROMPNG,
	SGBBORDER_LENGTH
};

enum {
	BASICPALETTE_GREEN = 0,
	BASICPALETTE_MONOCHROME,
	BASICPALETTE_LENGTH
};

enum {
	LANG_JAPANESE = 0,
	LANG_ENGLISH,
	LANG_GERMAN,
	LANG_FRENCH,
	LANG_SPANISH,
	LANG_ITALIAN,
	LANG_DUTCH,
	LANG_SIMP_CHINESE,
	LANG_TRAD_CHINESE,
	LANG_KOREAN,
	LANG_PORTUGUESE,
	LANG_BRAZILIAN_PORTUGUESE,
	LANG_CATALAN,
	LANG_TURKISH,
	LANG_SWEDISH,
	LANG_LENGTH
};

enum {
	GAMEPAD_MENU_TOGGLE_DEFAULT = 0,
	GAMEPAD_MENU_TOGGLE_HOME_RIGHTSTICK,
	GAMEPAD_MENU_TOGGLE_LRSTART_12PLUS,
	GAMEPAD_MENU_TOGGLE_L3R3,
	GAMEPAD_MENU_TOGGLE_PLUSMINUS,
	GAMEPAD_MENU_TOGGLE_ZLZR,
	GAMEPAD_MENU_TOGGLE_LENGTH
};

enum {
	TURBO_BUTTON_RSTICK = 0,
	TURBO_BUTTON_A,
	TURBO_BUTTON_B,
	TURBO_BUTTON_X,
	TURBO_BUTTON_Y,
	TURBO_BUTTON_L,
	TURBO_BUTTON_R,
	TURBO_BUTTON_ZL,
	TURBO_BUTTON_ZR,
	TURBO_BUTTON_Z,
	TURBO_BUTTON_C,
	TURBO_BUTTON_1,
	TURBO_BUTTON_2,
	TURBO_BUTTON_PLUS,
	TURBO_BUTTON_MINUS,
	TURBO_BUTTON_L3,
	TURBO_BUTTON_R3,
	TURBO_BUTTON_LENGTH
};

struct SEmuSettings
{
	int		saveMode;
	int		loadDevice;    // For ROMS: Auto, SD, DVD, USB, Network Share
	int		saveDevice;    // For Cartridge Saves, Snapshots, Prefs: Auto, SD, USB, Network Share

	int		videoMode;
	int		videoAspectRatioCorrection;
	int		tvShape; // GameCube only
	bool	videoBilinearFilter;
	int		videoHardwareSoften;
	bool	videoScanlines;
	int		videoUpscalingFilter;
	int		videoXshift;
	int		videoYshift;
	float	gbaZoomHor;    // GBA horizontal zoom amount
	float	gbaZoomVert;   // GBA vertical zoom amount
	float	gbZoomHor;     // GB horizontal zoom amount
	float	gbZoomVert;    // GB vertical zoom amount
	int		gbFixed;
	int		gbaFixed;

	bool	colorize;      // colorize Mono Gameboy games
	bool	dynamicRecompilation;
	int		displayFrameRate;
	bool	gbaFrameSkip;  // turn on auto-frameskip for GBA games
	bool	wiiControls;   // Match Wii Game
	int		wiimoteOrientation;
	int		exitAction;
	int		musicVolume;
	int		sfxVolume;
	bool	rumble;
	bool	stickPointer; // the left stick moves a pointer in the menu
	int 	language;
	int		previewImage;
	int		browserView;	// BROWSERVIEW_*
	bool	turboModeEnabled; // 0 - disabled, 1 - enabled
	int		turboModeButton;
	int		gamepadMenuToggle;
	bool	mapAbxyRightStick;
	bool	autoloadGame;
	
	int		offsetMinutesUtc; // Used for clock on MBC3 and TAMA5
	int 	gbHardware;    // Mapped to gbEmulatorType in VBA
	int 	sgbBorder;
	int		basicPalette;	// 0 - Green   1 - Monochrome
	
	char	loadFolder[MAXPATHLEN];  // Path to game files
	char	lastFileLoaded[MAXPATHLEN]; //Last file loaded filename
	char	saveFolder[MAXPATHLEN];  // Path to save files
	char	cheatFolder[MAXPATHLEN]; 	// Path to cheat files
	char	screenshotsFolder[MAXPATHLEN]; //Path to screenshots files
	char	coverFolder[MAXPATHLEN]; 	//Path to cover files
	char	artworkFolder[MAXPATHLEN]; 	//Path to artwork files
	char	borderFolder[MAXPATHLEN];  // Path to Super Game Boy border files

	SmbShareInfo smbShare; // host/share/user/password for DEVICE_SMB

	int		gbPrinterMode;  // GBPRINT_*: where Game Boy Printer output goes
	int		gbPrinterPaper; // PRN_LETTER or PRN_A4
	char	gbPrinterAddress[16]; // IP of the printer; empty: search for one
};

void ExitApp();
extern struct SEmuSettings EmuSettings;
enum class AppRequest { NONE, MENU };
extern AppRequest appRequest;
extern char appPath[];

#endif
