/****************************************************************************
 * Visual Boy Advance GX
 *
 * gbprint.cpp
 *
 * Game Boy Printer output. A game prints in strips: one whose bottom margin is
 * zero is continued by the next, so strips are joined into one printout until
 * a margin (or the menu) ends it.
 ***************************************************************************/
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "vbagx.h"
#include "gbprint.h"
#include "fileop.h"
#include "filebrowser.h"
#include "memmanager.h"
#include "drivers/Platform.h"
#include "utils/pngcodec.h"
#include "printer/input_printer.h"
#include "vba/gb/gbPrinter.h" // brings the core's types, so first
#include "vba/gb/gbGlobals.h"

#ifdef HW_RVL
#include "drivers/ogc/wii/WiiNetwork.h"
#endif
#ifdef HW_DOL
#include "drivers/ogc/gamecube/GameCubeNetwork.h"
#endif

#define MAX_PAGES 16
#define MAX_HEIGHT 2048 // rows in one printout

struct Page {
	uint8_t * gray; // GB_PRINTER_WIDTH x height, 8 bit
	int height;
	bool saved;
	bool printed;
	char game[128];
};

static Page pages[MAX_PAGES];
static int pageCount = 0;
static Page strip; // the printout still being received

static void FreePage(Page & p)
{
	free(p.gray);
	memset(&p, 0, sizeof(p));
}

//! Moves the unfinished printout to the queue
static void FinishStrip()
{
	if(!strip.gray)
		return;

	if(pageCount < MAX_PAGES)
		pages[pageCount++] = strip;
	else
		free(strip.gray); // a game stuck printing must not eat the memory

	memset(&strip, 0, sizeof(strip));
}

//! Called by the printer emulation: height rows of shades, 0 white to 3 black
void systemGbPrint(const u8 * shades, int height, int margins)
{
	if(height > MAX_HEIGHT)
		height = MAX_HEIGHT;

	if(height > 0) {
		if(strip.height + height > MAX_HEIGHT)
			FinishStrip();

		uint8_t * grown = (uint8_t *)realloc(strip.gray, (strip.height + height) * GB_PRINTER_WIDTH);
		if(!grown)
			return;

		if(!strip.gray) {
			const char * dot = strrchr(ROMFilename, '.');
			int len = dot ? (int)(dot - ROMFilename) : (int)strlen(ROMFilename);
			snprintf(strip.game, sizeof(strip.game), "%.*s", len, ROMFilename);
		}

		strip.gray = grown;
		uint8_t * out = strip.gray + strip.height * GB_PRINTER_WIDTH;
		for(int i = 0; i < height * GB_PRINTER_WIDTH; i++)
			out[i] = 255 - (shades[i] & 3) * 85;
		strip.height += height;
	}

	if(margins & 0x0f) // paper fed after it: the printout is complete
		FinishStrip();
}

void GbPrintApplySettings()
{
	gbSerialFunction = EmuSettings.gbPrinterMode == GBPRINT_OFF ? nullptr : gbPrinterSend;
}

void GbPrintReset()
{
	FinishStrip();
	gbPrinterReset();
	GbPrintApplySettings();
}

int GbPrintPending()
{
	return pageCount + (strip.gray ? 1 : 0);
}

void GbPrintDiscard()
{
	for(int i = 0; i < pageCount; i++)
		FreePage(pages[i]);
	pageCount = 0;
	FreePage(strip);
}

//! Frees the printouts that have gone everywhere the settings ask for
static void DropDelivered()
{
	int mode = EmuSettings.gbPrinterMode;
	int kept = 0;

	for(int i = 0; i < pageCount; i++) {
		bool done = (!(mode & GBPRINT_PNG) || pages[i].saved)
		         && (!(mode & GBPRINT_PRINTER) || pages[i].printed);
		if(done)
			FreePage(pages[i]);
		else
			pages[kept++] = pages[i];
	}

	for(int i = kept; i < pageCount; i++)
		memset(&pages[i], 0, sizeof(pages[i])); // moved or freed above
	pageCount = kept;
}

static bool SavePng(Page & p)
{
	int device = EmuSettings.loadDevice == DEVICE_DVD ? EmuSettings.saveDevice : EmuSettings.loadDevice;
	char folder[MAXPATHLEN];
	char path[MAXPATHLEN];
	char name[192];
	struct stat info;

	if(!MakeFilePathForFolderPath(folder, device, EmuSettings.screenshotsFolder))
		return false;
	int found;
	if(!FindDevice(folder, &found) || !ChangeInterface(found, SILENT))
		return false;
	CreateDirectory(folder);

	// the first number not taken, so nothing is overwritten
	int n = 1;
	for(;; n++) {
		if(n > 999)
			return false;
		snprintf(name, sizeof(name), "%s print %03d.png", p.game, n);
		if(!platform->getFileSystem()->getPath(path, device, EmuSettings.screenshotsFolder, name))
			return false;
		if(stat(path, &info) != 0)
			break;
	}

	uint8_t * rgb = (uint8_t *)malloc(GB_PRINTER_WIDTH * p.height * 3);
	if(!rgb)
		return false;
	for(int i = 0; i < GB_PRINTER_WIDTH * p.height; i++)
		rgb[i * 3] = rgb[i * 3 + 1] = rgb[i * 3 + 2] = p.gray[i];

	uint32_t size = 0;
	uint8_t * png = EncodePNGFromRGB24(GB_PRINTER_WIDTH, p.height, rgb, 0, &size);
	free(rgb);
	if(!png)
		return false;

	bool written = SaveFile((char *)png, path, size, SILENT) == size;
	memspace_free(png);
	return written;
}

bool GbPrintSavePngs()
{
	if(!(EmuSettings.gbPrinterMode & GBPRINT_PNG))
		return true;

	FinishStrip();
	bool ok = true;
	for(int i = 0; i < pageCount; i++) {
		if(!pages[i].saved)
			pages[i].saved = SavePng(pages[i]);
		ok = ok && pages[i].saved;
	}
	DropDelivered();
	return ok;
}

struct Job {
	Page * list[MAX_PAGES];
	int scale, pageHeight;
};

//! One row of a sheet: the printout enlarged by a whole factor, centered
static int JobRow(void * user, int page, int y, uint8_t * rgb, int width)
{
	const Job * job = (const Job *)user;
	const Page * p = job->list[page];
	int w = GB_PRINTER_WIDTH * job->scale;
	int left = (width - w) / 2;
	int top = (job->pageHeight - p->height * job->scale) / 2;

	memset(rgb, 255, width * 3);
	if(y < top || y >= top + p->height * job->scale)
		return 0;

	const uint8_t * src = p->gray + (y - top) / job->scale * GB_PRINTER_WIDTH;
	for(int x = 0; x < w; x++) {
		if(left + x >= 0 && left + x < width)
			memset(rgb + (left + x) * 3, src[x / job->scale], 3);
	}
	return 0;
}

bool GbPrintSendToPrinter(char * error, size_t errorSize)
{
	if(!(EmuSettings.gbPrinterMode & GBPRINT_PRINTER))
		return true;

	FinishStrip();

	Job job;
	int count = 0;
	int tallest = 0;
	for(int i = 0; i < pageCount; i++) {
		if(!pages[i].printed) {
			job.list[count++] = &pages[i];
			if(pages[i].height > tallest)
				tallest = pages[i].height;
		}
	}
	if(count == 0)
		return true;

	#ifdef HW_RVL
	if(!WiiNetwork::ensureUp()) {
		snprintf(error, errorSize, "No network connection.");
		return false;
	}
	#endif
	#ifdef HW_DOL
	if(!GameCubeNetwork::ensureUp()) {
		snprintf(error, errorSize, "No network connection.");
		return false;
	}
	#endif

	PRN_Printer printer;
	int result;
	if(EmuSettings.gbPrinterAddress[0]) {
		PRN_Init(&printer, EmuSettings.gbPrinterAddress);
	} else {
		result = PRN_Discover(&printer, 1, 3000);
		if(result <= 0) {
			snprintf(error, errorSize, "No printer found. Enter its IP address in the emulation settings.");
			return false;
		}
	}

	result = PRN_Query(&printer);
	if(result == PRN_OK) {
		PRN_Options options;
		memset(&options, 0, sizeof(options));
		options.color = PRN_MONO;
		options.format = PRN_FMT_AUTO;
		options.paper = EmuSettings.gbPrinterPaper;
		options.copies = 1;

		int width, height;
		PRN_PageSize(&printer, &options, &width, &height);

		// as large as fits inside a half inch margin
		int margin = width / 17;
		int scale = (width - 2 * margin) / GB_PRINTER_WIDTH;
		if(scale * tallest > height - 2 * margin)
			scale = (height - 2 * margin) / tallest;
		job.scale = scale > 0 ? scale : 1;
		job.pageHeight = height;

		result = PRN_PrintPages(&printer, &options, count, JobRow, &job);
	}

	if(result != PRN_OK) {
		snprintf(error, errorSize, "Printing failed: %s", PRN_ErrorText(result));
		return false;
	}

	for(int i = 0; i < count; i++)
		job.list[i]->printed = true;
	DropDelivered();
	return true;
}
