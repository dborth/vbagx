#ifndef GBPRINTER_H
#define GBPRINTER_H

#include "../System.h"

#define GB_PRINTER_WIDTH 160

void gbPrinterReset();

/* One byte of a serial transfer the Game Boy clocks; returns the printer's. */
u8 gbPrinterSend(u8 b);

#endif // GBPRINTER_H
