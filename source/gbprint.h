/****************************************************************************
 * Visual Boy Advance GX
 *
 * gbprint.h
 *
 * What happens to Game Boy Printer output: it is collected while the game
 * runs, then saved as PNG and/or printed on a network printer from the menu.
 ***************************************************************************/
#ifndef _GBPRINT_H_
#define _GBPRINT_H_

#include <stddef.h>

// EmuSettings.gbPrinterMode; PNG and PRINTER are bits
enum {
	GBPRINT_OFF = 0,
	GBPRINT_PNG = 1,
	GBPRINT_PRINTER = 2,
	GBPRINT_BOTH = 3,
	GBPRINT_LENGTH
};

//! Connects the printer to the link port, or takes it off, as the settings say
void GbPrintApplySettings();

//! For a game that is starting: forgets a half received printout
void GbPrintReset();

//! Number of printouts still to be saved or printed, including an unfinished one
int GbPrintPending();

//! Writes the PNGs not yet written. Returns false if one could not be.
bool GbPrintSavePngs();

//! Prints what is not yet printed, as one job. On failure fills error.
//! Blocks on the network, so call it from a worker thread.
bool GbPrintSendToPrinter(char * error, size_t errorSize);

//! Drops everything pending
void GbPrintDiscard();

#endif
