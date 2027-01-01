/*
 * Network printing, black and white or color.
 *
 * The page is streamed a row at a time, so a full 300 dpi sheet needs only a
 * few kilobytes of memory.  Printers are reached over IPP (PWG or Apple
 * raster, what IPP Everywhere and AirPrint printers take) or raw port 9100
 * (PCL, what most lasers take).  The app brings the network up first
 * (net_init on the Wii; the Wii U's
 * network is already up in a wut app).  Calls block; run them off the render loop.
 * The same source builds for the Wii, the Wii U and a PC.
 */
#ifndef INPUT_PRINTER_H
#define INPUT_PRINTER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* what PRN_Printer.formats can hold */
#define PRN_FMT_AUTO    0
#define PRN_FMT_PWG     1 /* image/pwg-raster over IPP */
#define PRN_FMT_URF     2 /* image/urf over IPP */
#define PRN_FMT_PCL     4 /* PCL on raw port 9100 */
#define PRN_FMT_PDF     8 /* takes PDF files as they are, for PRN_SendFile */

#define PRN_MONO        0
#define PRN_COLOR       1

#define PRN_LETTER      0
#define PRN_A4          1

#define PRN_OK          0
#define PRN_ERR_ARG     (-1)
#define PRN_ERR_NET     (-2) /* no connection, or it broke */
#define PRN_ERR_REPLY   (-3) /* the reply made no sense */
#define PRN_ERR_REFUSED (-4) /* the printer said no; see PRN_LastStatus() */
#define PRN_ERR_FORMAT  (-5) /* nothing this printer takes */
#define PRN_ERR_MEM     (-6)
#define PRN_ERR_RENDER  (-7) /* the row callback gave up */

typedef struct {
    char name[64]; /* service or model name */
    char ip[16];   /* dotted quad */
    uint16_t port; /* IPP port, usually 631 */
    char path[64]; /* IPP resource, without the leading slash */
    int formats;   /* PRN_FMT_* bits; filled by PRN_Query */
    int color;     /* 1 when it prints color; filled by PRN_Query */
    int dpi;       /* raster resolution to use; filled by PRN_Query */
} PRN_Printer;

typedef struct {
    int color;  /* PRN_MONO or PRN_COLOR */
    int format; /* PRN_FMT_AUTO or one PRN_FMT_* */
    int paper;  /* PRN_LETTER or PRN_A4 */
    int dpi;    /* 0: the printer's, else 300 */
    int copies; /* 0 or 1: one */
} PRN_Options;

/*
 * Fills rgb with row y of the page: width pixels of 8-bit R, G, B, also for
 * black and white jobs (the library converts).  Return 0, or non-zero to
 * abort the job.  Rows are asked for once, top to bottom.
 */
typedef int (*PRN_RowFn)(void *user, int y, uint8_t *rgb, int width);

/* Looks for printers with mDNS.  Returns how many were stored, or PRN_ERR_*. */
int PRN_Discover(PRN_Printer *out, int max, int timeout_ms);

/* A printer at a known address: port 631, path "ipp/print". */
void PRN_Init(PRN_Printer *p, const char *ip);

/* Asks the printer what it takes (IPP Get-Printer-Attributes). */
int PRN_Query(PRN_Printer *p);

/* Page size in pixels for these options. */
void PRN_PageSize(const PRN_Printer *p, const PRN_Options *o, int *width, int *height);

/* Prints one page. */
int PRN_Print(const PRN_Printer *p, const PRN_Options *o, PRN_RowFn row, void *user);

/* Like PRN_RowFn, for a document: page counts from 0. */
typedef int (*PRN_PageFn)(void *user, int page, int y, uint8_t *rgb, int width);

/*
 * Prints a document of several pages as one job, so the printer keeps them
 * together and in order.  Rows are asked for page by page, top to bottom.
 */
int PRN_PrintPages(const PRN_Printer *p, const PRN_Options *o, int pages, PRN_PageFn row, void *user);

/* Prints a picture (RGB, 3 bytes a pixel) centered and scaled to fit the page. */
int PRN_PrintImage(const PRN_Printer *p, const PRN_Options *o, const uint8_t *rgb, int width, int height);

/*
 * The print dialog, without the drawing: a printer selector and the job's
 * settings.  An app shows one line per item (PRN_DialogText), moves a cursor
 * over them and calls PRN_DialogChange with left (-1) or right (+1).
 */
#define PRN_DIALOG_MAX 8

enum {
    PRN_ITEM_PRINTER,
    PRN_ITEM_COLOR,
    PRN_ITEM_PAPER,
    PRN_ITEM_COPIES,
    PRN_ITEM_PAGES, /* all of them, or the current one */
    PRN_ITEMS
};

typedef struct {
    PRN_Printer printers[PRN_DIALOG_MAX];
    int count, sel;      /* printers found, and the chosen one */
    PRN_Options options; /* color, paper and copies as chosen */
    int pages, page;     /* the document's pages and the one on screen */
    int current_only;
} PRN_Dialog;

/* A document of pages pages, showing page number page (from 0). */
void PRN_DialogInit(PRN_Dialog *d, int pages, int page);

/* Looks for printers; keeps ones added by hand.  Returns d->count or PRN_ERR_*. */
int PRN_DialogSearch(PRN_Dialog *d, int timeout_ms);

/* Adds a printer by address (ip or ip:port) and selects it. */
int PRN_DialogAdd(PRN_Dialog *d, const char *address);

void PRN_DialogChange(PRN_Dialog *d, int item, int dir);

/* One line for an item, such as "Color: Black and white". */
void PRN_DialogText(const PRN_Dialog *d, int item, char *buf, size_t cap);

/* The page size the row callback will be asked to fill. */
void PRN_DialogPageSize(const PRN_Dialog *d, int *width, int *height);

/*
 * Prints as chosen.  row is asked for document pages (page counts from 0),
 * again for every copy, and the printer being busy is waited out.
 */
int PRN_DialogPrint(PRN_Dialog *d, PRN_PageFn row, void *user);

/* What went wrong, for a message box. */
const char *PRN_ErrorText(int err);

/* Reads up to cap bytes; returns how many, 0 at the end, negative to abort. */
typedef int (*PRN_ReadFn)(void *user, void *buf, int cap);

/*
 * Sends a file the printer understands itself, such as "application/pdf" to
 * one with PRN_FMT_PDF, over IPP.
 */
int PRN_SendFile(const PRN_Printer *p, const PRN_Options *o, const char *mime, PRN_ReadFn read, void *user);

/* IPP status code of the last reply (0 is success). */
int PRN_LastStatus(void);

#ifdef __cplusplus
}
#endif

#endif
