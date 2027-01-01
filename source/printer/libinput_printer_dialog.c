/* The print dialog's logic: printer selector and job settings. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "input_printer.h"

#define MAX_COPIES 20

/* asks the chosen printer what it takes, once */
static void ask(PRN_Dialog *d)
{
    PRN_Printer *p;
    if (d->sel < 0 || d->sel >= d->count) return;
    p = &d->printers[d->sel];
    if (!p->formats && PRN_Query(p) != PRN_OK) p->formats = 0;
}

void PRN_DialogInit(PRN_Dialog *d, int pages, int page)
{
    memset(d, 0, sizeof(*d));
    d->pages = pages > 0 ? pages : 1;
    d->page = page >= 0 && page < d->pages ? page : 0;
    d->options.color = PRN_COLOR;
    d->options.paper = PRN_LETTER;
    d->options.copies = 1;
}

int PRN_DialogSearch(PRN_Dialog *d, int timeout_ms)
{
    PRN_Printer found[PRN_DIALOG_MAX];
    int n = PRN_Discover(found, PRN_DIALOG_MAX, timeout_ms);
    if (n < 0) return d->count ? d->count : n;
    for (int i = 0; i < n && d->count < PRN_DIALOG_MAX; i++) {
        int k = 0;
        while (k < d->count && strcmp(d->printers[k].ip, found[i].ip))
            k++;
        if (k == d->count) d->printers[d->count++] = found[i];
    }
    ask(d);
    return d->count;
}

int PRN_DialogAdd(PRN_Dialog *d, const char *address)
{
    char ip[32];
    unsigned q[4];
    char *colon;
    PRN_Printer p;
    int k = 0, port = 0, err;

    snprintf(ip, sizeof(ip), "%s", address ? address : "");
    colon = strchr(ip, ':');
    if (colon) {
        *colon = 0;
        port = atoi(colon + 1);
    }
    if (sscanf(ip, "%u.%u.%u.%u", &q[0], &q[1], &q[2], &q[3]) != 4 || (q[0] | q[1] | q[2] | q[3]) > 255)
        return PRN_ERR_ARG;
    PRN_Init(&p, ip);
    if (port > 0 && port < 65536) p.port = (uint16_t)port;
    err = PRN_Query(&p);
    /* a PCL printer need not speak IPP: keep it */
    if (err != PRN_OK) {
        p.formats = PRN_FMT_PCL;
        p.color = 1;
    }
    while (k < d->count && strcmp(d->printers[k].ip, p.ip))
        k++;
    if (k == PRN_DIALOG_MAX) k--;
    d->printers[k] = p;
    if (k == d->count) d->count++;
    d->sel = k;
    return PRN_OK;
}

void PRN_DialogChange(PRN_Dialog *d, int item, int dir)
{
    int step = dir < 0 ? -1 : 1;
    switch (item) {
    case PRN_ITEM_PRINTER:
        if (d->count) {
            d->sel = (d->sel + step + d->count) % d->count;
            ask(d);
        }
        break;
    case PRN_ITEM_COLOR:
        d->options.color = !d->options.color;
        break;
    case PRN_ITEM_PAPER:
        d->options.paper = d->options.paper == PRN_A4 ? PRN_LETTER : PRN_A4;
        break;
    case PRN_ITEM_COPIES:
        d->options.copies = (d->options.copies - 1 + step + MAX_COPIES) % MAX_COPIES + 1;
        break;
    case PRN_ITEM_PAGES:
        if (d->pages > 1) d->current_only = !d->current_only;
        break;
    }
}

void PRN_DialogText(const PRN_Dialog *d, int item, char *buf, size_t cap)
{
    const PRN_Printer *p = d->count ? &d->printers[d->sel] : NULL;
    switch (item) {
    case PRN_ITEM_PRINTER:
        if (p)
            snprintf(buf, cap, "Printer: %s (%d of %d)", p->name, d->sel + 1, d->count);
        else
            snprintf(buf, cap, "Printer: none found");
        break;
    case PRN_ITEM_COLOR:
        snprintf(buf, cap, "Color: %s",
                 p && p->formats && !p->color ? "Black and white only"
                 : d->options.color           ? "Color"
                                              : "Black and white");
        break;
    case PRN_ITEM_PAPER:
        snprintf(buf, cap, "Paper: %s", d->options.paper == PRN_A4 ? "A4" : "Letter");
        break;
    case PRN_ITEM_COPIES:
        snprintf(buf, cap, "Copies: %d", d->options.copies);
        break;
    case PRN_ITEM_PAGES:
        if (d->pages == 1)
            snprintf(buf, cap, "Pages: 1");
        else if (d->current_only)
            snprintf(buf, cap, "Pages: current (%d of %d)", d->page + 1, d->pages);
        else
            snprintf(buf, cap, "Pages: all %d", d->pages);
        break;
    default:
        if (cap) buf[0] = 0;
    }
}

void PRN_DialogPageSize(const PRN_Dialog *d, int *width, int *height)
{
    PRN_PageSize(d->count ? &d->printers[d->sel] : NULL, &d->options, width, height);
}

typedef struct {
    PRN_PageFn row;
    void *user;
    int first, count;
} job_t;

static int job_row(void *user, int page, int y, uint8_t *rgb, int width)
{
    const job_t *j = user;
    return j->row(j->user, j->first + page % j->count, y, rgb, width);
}

int PRN_DialogPrint(PRN_Dialog *d, PRN_PageFn row, void *user)
{
    job_t j = {row, user, 0, d->pages};
    PRN_Options o = d->options;
    int err, copies = o.copies > 0 ? o.copies : 1;

    if (!d->count || !row) return PRN_ERR_ARG;
    ask(d);
    if (d->current_only) {
        j.first = d->page;
        j.count = 1;
    }
    /* many printers ignore the copies attribute: send the pages again */
    o.copies = 1;
    for (int i = 0;; i++) {
        err = PRN_PrintPages(&d->printers[d->sel], &o, j.count * copies, job_row, &j);
        /* 0x0507: busy with the job before */
        if (err != PRN_ERR_REFUSED || PRN_LastStatus() != 0x0507 || i >= 12) return err;
        sleep(5);
    }
}

const char *PRN_ErrorText(int err)
{
    switch (err) {
    case PRN_OK:
        return "Sent to the printer.";
    case PRN_ERR_ARG:
        return "No printer chosen.";
    case PRN_ERR_NET:
        return "Could not reach the printer.";
    case PRN_ERR_REPLY:
        return "The printer's reply made no sense.";
    case PRN_ERR_REFUSED:
        return "The printer refused the job.";
    case PRN_ERR_FORMAT:
        return "This printer takes no format we can send.";
    case PRN_ERR_MEM:
        return "Out of memory.";
    default:
        return "The page could not be drawn.";
    }
}
