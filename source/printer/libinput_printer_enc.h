/* The portable half of printing: page encoders, IPP and mDNS messages. */
#ifndef LIBINPUT_PRINTER_ENC_H
#define LIBINPUT_PRINTER_ENC_H

#include "input_printer.h"

/* returns 0, or non-zero when the bytes could not be sent */
typedef int (*prn_sink)(void *ctx, const void *data, size_t len);

/* Encodes a whole document of pages in format (a single PRN_FMT_*) into the sink. */
int prn_encode(int format, int color, int paper, int dpi, int width, int height, int copies, int pages, PRN_PageFn row,
               void *user, prn_sink sink, void *ctx);

/* IPP requests; return the length, or 0 when buf is too small. */
size_t prn_ipp_get_attributes(uint8_t *buf, size_t cap, const PRN_Printer *p);
size_t prn_ipp_print_job(uint8_t *buf, size_t cap, const PRN_Printer *p, const char *mime, int color, int copies);

/* Reads an IPP reply; updates p when it carries printer attributes. */
int prn_ipp_parse(const uint8_t *buf, size_t len, PRN_Printer *p, int *status);

/* mDNS: a query for IPP services, and reading the answers into out[]. */
size_t prn_mdns_query(uint8_t *buf, size_t cap);
int prn_mdns_parse(const uint8_t *buf, size_t len, const char *from_ip, PRN_Printer *out, int count, int max);

#endif
