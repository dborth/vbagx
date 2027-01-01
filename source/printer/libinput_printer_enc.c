/* Page encoders (PWG raster, Apple raster, PCL), IPP and mDNS messages. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libinput_printer_enc.h"

#define OUTSIZE 4096

typedef struct {
    prn_sink sink;
    void *ctx;
    int err;
    size_t n;
    uint8_t buf[OUTSIZE];
} out_t;

static void out_flush(out_t *o)
{
    if (o->n && !o->err && o->sink(o->ctx, o->buf, o->n)) o->err = PRN_ERR_NET;
    o->n = 0;
}

static void out_put(out_t *o, const void *data, size_t len)
{
    const uint8_t *s = data;
    while (len) {
        size_t k = OUTSIZE - o->n;
        if (k > len) k = len;
        memcpy(o->buf + o->n, s, k);
        o->n += k;
        s += k;
        len -= k;
        if (o->n == OUTSIZE) out_flush(o);
    }
}

static void out_byte(out_t *o, int v)
{
    uint8_t b = (uint8_t)v;
    out_put(o, &b, 1);
}

static void out_str(out_t *o, const char *s)
{
    out_put(o, s, strlen(s));
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

static uint8_t gray_of(const uint8_t *rgb)
{
    return (uint8_t)((77 * rgb[0] + 150 * rgb[1] + 29 * rgb[2]) >> 8);
}

/* one raster line, run-length coded as PWG and Apple raster both do */
static void rle_line(out_t *o, const uint8_t *line, int width, int bpp)
{
    int x = 0;
    while (x < width) {
        int run = 1;
        while (x + run < width && run < 128 && !memcmp(line + x * bpp, line + (x + run) * bpp, bpp))
            run++;
        if (run > 1 || x + 1 == width) {
            out_byte(o, run - 1);
            out_put(o, line + x * bpp, bpp);
        } else {
            /* literals, up to where the next repeat starts */
            while (x + run < width && run < 128 &&
                   (x + run + 1 >= width || memcmp(line + (x + run) * bpp, line + (x + run + 1) * bpp, bpp)))
                run++;
            if (run == 1) {
                out_byte(o, 0);
            } else {
                out_byte(o, 257 - run);
            }
            out_put(o, line + x * bpp, (size_t)run * bpp);
        }
        x += run;
    }
}

static const struct {
    const char *pwg;
    int w_pt, h_pt, pcl;
} papers[] = {
    {"na_letter_8.5x11in", 612, 792, 2},
    {"iso_a4_210x297mm", 595, 842, 26},
};

static void pwg_header(out_t *o, int color, int paper, int dpi, int w, int h, int copies, int total)
{
    static uint8_t hd[1796];
    memset(hd, 0, sizeof(hd));
    strcpy((char *)hd, "PwgRaster");
    be32(hd + 276, dpi);
    be32(hd + 280, dpi);
    be32(hd + 340, copies);
    be32(hd + 352, papers[paper].w_pt);
    be32(hd + 356, papers[paper].h_pt);
    be32(hd + 372, w);
    be32(hd + 376, h);
    be32(hd + 384, 8);
    be32(hd + 388, color ? 24 : 8);
    be32(hd + 392, (uint32_t)w * (color ? 3 : 1));
    be32(hd + 400, color ? 19 : 18); /* sRGB, sGray */
    be32(hd + 420, color ? 3 : 1);
    be32(hd + 452, total);
    be32(hd + 456, 1); /* cross feed and feed transform */
    be32(hd + 460, 1);
    strcpy((char *)hd + 1732, papers[paper].pwg);
    out_put(o, hd, sizeof(hd));
}

static void urf_header(out_t *o, int color, int dpi, int w, int h)
{
    uint8_t hd[32] = {0};
    hd[0] = color ? 24 : 8;
    hd[1] = color ? 1 : 0; /* sRGB, sGray */
    hd[2] = 1;             /* one side */
    hd[3] = 4;             /* normal quality */
    be32(hd + 12, w);
    be32(hd + 16, h);
    be32(hd + 20, dpi);
    out_put(o, hd, sizeof(hd));
}

/* PWG and Apple raster: equal lines are sent once with a repeat count */
static int encode_raster(out_t *o, int color, int w, int h, int page, PRN_PageFn row, void *user)
{
    int bpp = color ? 3 : 1, y, err = 0, repeat = 0;
    uint8_t *rgb = malloc((size_t)w * 3);
    uint8_t *cur = malloc((size_t)w * bpp), *prev = malloc((size_t)w * bpp);
    if (!rgb || !cur || !prev) err = PRN_ERR_MEM;
    for (y = 0; !err && y < h && !o->err; y++) {
        if (row(user, page, y, rgb, w)) {
            err = PRN_ERR_RENDER;
            break;
        }
        if (color)
            memcpy(cur, rgb, (size_t)w * 3);
        else
            for (int x = 0; x < w; x++)
                cur[x] = gray_of(rgb + x * 3);
        if (y && repeat < 256 && !memcmp(cur, prev, (size_t)w * bpp)) {
            repeat++;
            continue;
        }
        if (y) {
            out_byte(o, repeat - 1);
            rle_line(o, prev, w, bpp);
        }
        memcpy(prev, cur, (size_t)w * bpp);
        repeat = 1;
    }
    if (!err && repeat) {
        out_byte(o, repeat - 1);
        rle_line(o, prev, w, bpp);
    }
    free(rgb);
    free(cur);
    free(prev);
    return err;
}

/* PCL: one bit a dot, so each ink is error diffused (Floyd-Steinberg) */
static int encode_pcl(out_t *o, int color, int paper, int dpi, int w, int h, int copies, int pages, PRN_PageFn row,
                      void *user)
{
    int planes = color ? 3 : 1, stride = (w + 7) / 8, y, p, x, err = 0;
    uint8_t *rgb = malloc((size_t)w * 3), *bits = malloc(stride);
    int16_t *carry = calloc((size_t)planes * 2 * (w + 2), sizeof(*carry));
    char esc[48];

    if (!rgb || !bits || !carry) err = PRN_ERR_MEM;
    if (!err) {
        snprintf(esc, sizeof(esc), "\033E\033&l%dA\033&l%dX\033&l0E\033*t%dR", papers[paper].pcl, copies, dpi);
        out_str(o, esc);
        if (color) out_str(o, "\033*r-3U");
        snprintf(esc, sizeof(esc), "\033*r%dS", w);
        out_str(o, esc);
    }
    for (int page = 0; !err && page < pages; page++) {
        memset(carry, 0, (size_t)planes * 2 * (w + 2) * sizeof(*carry));
        out_str(o, "\033*r0A");
        for (y = 0; !err && y < h && !o->err; y++) {
            if (row(user, page, y, rgb, w)) {
                err = PRN_ERR_RENDER;
                break;
            }
            for (p = 0; p < planes; p++) {
                int16_t *now = carry + (size_t)(p * 2 + (y & 1)) * (w + 2) + 1;
                int16_t *next = carry + (size_t)(p * 2 + !(y & 1)) * (w + 2) + 1;
                memset(next - 1, 0, (size_t)(w + 2) * sizeof(*next));
                memset(bits, 0, stride);
                for (x = 0; x < w; x++) {
                    /* how much of this ink the dot wants */
                    int want = 255 - (color ? rgb[x * 3 + p] : gray_of(rgb + x * 3));
                    int v = want + now[x] / 16, put = v > 127 ? 255 : 0, e = v - put;
                    if (put) bits[x / 8] |= 0x80 >> (x & 7);
                    now[x + 1] += e * 7;
                    next[x - 1] += e * 3;
                    next[x] += e * 5;
                    next[x + 1] += e;
                }
                /* V: more planes of this row follow; W: the last one */
                snprintf(esc, sizeof(esc), "\033*b%d%c", stride, p + 1 < planes ? 'V' : 'W');
                out_str(o, esc);
                out_put(o, bits, stride);
            }
        }
        if (!err) out_str(o, "\033*rC\f");
    }
    if (!err) out_str(o, "\033E");
    free(rgb);
    free(bits);
    free(carry);
    return err;
}

int prn_encode(int format, int color, int paper, int dpi, int width, int height, int copies, int pages, PRN_PageFn row,
               void *user, prn_sink sink, void *ctx)
{
    int err;
    out_t *o;
    if (!row || !sink || pages <= 0 || width <= 0 || height <= 0 || dpi <= 0 ||
        (paper != PRN_LETTER && paper != PRN_A4))
        return PRN_ERR_ARG;
    o = malloc(sizeof(*o));
    if (!o) return PRN_ERR_MEM;
    o->sink = sink;
    o->ctx = ctx;
    o->err = 0;
    o->n = 0;
    if (copies < 1) copies = 1;
    if (format == PRN_FMT_PCL) {
        err = encode_pcl(o, color, paper, dpi, width, height, copies, pages, row, user);
    } else if (format == PRN_FMT_PWG || format == PRN_FMT_URF) {
        uint8_t n[4];
        /* one stream header, then every page with a header of its own */
        if (format == PRN_FMT_PWG) {
            out_str(o, "RaS2");
        } else {
            be32(n, pages);
            out_put(o, "UNIRAST", 8);
            out_put(o, n, 4);
        }
        err = 0;
        for (int page = 0; !err && page < pages && !o->err; page++) {
            if (format == PRN_FMT_PWG)
                pwg_header(o, color, paper, dpi, width, height, copies, pages);
            else
                urf_header(o, color, dpi, width, height);
            err = encode_raster(o, color, width, height, page, row, user);
        }
    } else {
        err = PRN_ERR_FORMAT;
    }
    if (!err) {
        out_flush(o);
        err = o->err;
    }
    free(o);
    return err;
}

/* IPP (RFC 8010) */

typedef struct {
    uint8_t *p;
    size_t n, cap;
    int full;
} msg_t;

static void msg_put(msg_t *m, const void *d, size_t len)
{
    if (m->full || m->n + len > m->cap) {
        m->full = 1;
        return;
    }
    memcpy(m->p + m->n, d, len);
    m->n += len;
}

static void msg_u8(msg_t *m, int v)
{
    uint8_t b = (uint8_t)v;
    msg_put(m, &b, 1);
}

static void msg_u16(msg_t *m, int v)
{
    msg_u8(m, v >> 8);
    msg_u8(m, v);
}

static void msg_u32(msg_t *m, uint32_t v)
{
    msg_u16(m, v >> 16);
    msg_u16(m, v);
}

static void ipp_attr(msg_t *m, int tag, const char *name, const void *val, size_t len)
{
    msg_u8(m, tag);
    msg_u16(m, (int)strlen(name));
    msg_put(m, name, strlen(name));
    msg_u16(m, (int)len);
    msg_put(m, val, len);
}

static void ipp_str(msg_t *m, int tag, const char *name, const char *val)
{
    ipp_attr(m, tag, name, val, strlen(val));
}

static void ipp_begin(msg_t *m, int op, const PRN_Printer *p)
{
    char uri[128];
    snprintf(uri, sizeof(uri), "ipp://%s:%u/%s", p->ip, p->port, p->path);
    msg_u16(m, 0x0200); /* version 2.0 */
    msg_u16(m, op);
    msg_u32(m, 1);
    msg_u8(m, 0x01); /* operation attributes */
    ipp_str(m, 0x47, "attributes-charset", "utf-8");
    ipp_str(m, 0x48, "attributes-natural-language", "en");
    ipp_str(m, 0x45, "printer-uri", uri);
    ipp_str(m, 0x42, "requesting-user-name", "wii");
}

size_t prn_ipp_get_attributes(uint8_t *buf, size_t cap, const PRN_Printer *p)
{
    static const char *const want[] = {"document-format-supported", "color-supported", "printer-make-and-model",
                                       "pwg-raster-document-resolution-supported", "urf-supported"};
    msg_t m = {buf, 0, cap, 0};
    ipp_begin(&m, 0x000b, p);
    for (unsigned i = 0; i < sizeof(want) / sizeof(want[0]); i++)
        ipp_str(&m, 0x44, i ? "" : "requested-attributes", want[i]);
    msg_u8(&m, 0x03);
    return m.full ? 0 : m.n;
}

size_t prn_ipp_print_job(uint8_t *buf, size_t cap, const PRN_Printer *p, const char *mime, int color, int copies)
{
    msg_t m = {buf, 0, cap, 0};
    uint8_t n[4];
    ipp_begin(&m, 0x0002, p);
    ipp_str(&m, 0x42, "job-name", "Wii print");
    ipp_str(&m, 0x49, "document-format", mime);
    msg_u8(&m, 0x02); /* job attributes */
    be32(n, copies < 1 ? 1 : copies);
    ipp_attr(&m, 0x21, "copies", n, 4);
    ipp_str(&m, 0x44, "print-color-mode", color ? "color" : "monochrome");
    msg_u8(&m, 0x03);
    return m.full ? 0 : m.n;
}

int prn_ipp_parse(const uint8_t *buf, size_t len, PRN_Printer *p, int *status)
{
    size_t i = 8;
    char name[64] = "";
    int res = 0;
    if (len < 9) return PRN_ERR_REPLY;
    if (status) *status = buf[2] << 8 | buf[3];
    while (i < len) {
        int tag = buf[i++];
        size_t nl, vl;
        const uint8_t *v;
        if (tag == 0x03) return PRN_OK;
        if (tag < 0x10) continue;
        if (i + 2 > len) break;
        nl = buf[i] << 8 | buf[i + 1];
        i += 2;
        if (i + nl + 2 > len) break;
        if (nl) { /* else: one more value of the same attribute */
            size_t k = nl < sizeof(name) - 1 ? nl : sizeof(name) - 1;
            memcpy(name, buf + i, k);
            name[k] = 0;
        }
        i += nl;
        vl = buf[i] << 8 | buf[i + 1];
        i += 2;
        if (i + vl > len) break;
        v = buf + i;
        i += vl;
        if (!p) continue;
#define IS(s) (vl == sizeof(s) - 1 && !memcmp(v, s, vl))
        if (!strcmp(name, "document-format-supported")) {
            if (IS("image/pwg-raster"))
                p->formats |= PRN_FMT_PWG;
            else if (IS("image/urf"))
                p->formats |= PRN_FMT_URF;
            else if (IS("application/vnd.hp-PCL") || IS("application/PCL") || IS("application/vnd.hp-pcl"))
                p->formats |= PRN_FMT_PCL;
            else if (IS("application/pdf"))
                p->formats |= PRN_FMT_PDF;
        } else if (!strcmp(name, "color-supported") && tag == 0x22 && vl == 1) {
            p->color = v[0] != 0;
        } else if (!strcmp(name, "printer-make-and-model")) {
            size_t k = vl < sizeof(p->name) - 1 ? vl : sizeof(p->name) - 1;
            memcpy(p->name, v, k);
            p->name[k] = 0;
        } else if (!strcmp(name, "pwg-raster-document-resolution-supported") && tag == 0x32 && vl == 9 && v[8] == 3) {
            int x = v[2] << 8 | v[3], y = v[6] << 8 | v[7];
            /* 300 when offered, else the lowest square one */
            if (x == y && x && (x == 300 || !res || (x < res && res != 300))) res = p->dpi = x;
        } else if (!strcmp(name, "urf-supported") && vl > 2 && !res && !memcmp(v, "RS", 2)) {
            /* "RS300-600": the first value is the lowest */
            int x = 0;
            for (size_t k = 2; k < vl && v[k] >= '0' && v[k] <= '9'; k++)
                x = x * 10 + v[k] - '0';
            if (x) p->dpi = x;
        }
#undef IS
    }
    return PRN_ERR_REPLY;
}

/* mDNS (RFC 6762 and DNS-SD) */

size_t prn_mdns_query(uint8_t *buf, size_t cap)
{
    msg_t m = {buf, 0, cap, 0};
    msg_u32(&m, 0); /* id, flags */
    msg_u16(&m, 1); /* one question */
    msg_u16(&m, 0);
    msg_u32(&m, 0);
    msg_put(&m, "\4_ipp\4_tcp\5local", 17);
    msg_u16(&m, 12);     /* PTR */
    msg_u16(&m, 0x8001); /* IN, answer by unicast */
    return m.full ? 0 : m.n;
}

/* reads a possibly compressed name; returns the offset past it, or 0 */
static size_t dns_name(const uint8_t *b, size_t len, size_t i, char *out, size_t cap)
{
    size_t end = 0, n = 0;
    int jumps = 0;
    while (i < len) {
        int l = b[i];
        if (!l) {
            out[n] = 0;
            return end ? end : i + 1;
        }
        if ((l & 0xc0) == 0xc0) {
            if (i + 1 >= len || ++jumps > 16) return 0;
            if (!end) end = i + 2;
            i = (size_t)(l & 0x3f) << 8 | b[i + 1];
            continue;
        }
        if ((l & 0xc0) || i + 1 + l > len) return 0;
        if (n && n + 1 < cap) out[n++] = '.';
        for (int k = 0; k < l && n + 1 < cap; k++)
            out[n++] = (char)b[i + 1 + k];
        i += 1 + l;
    }
    return 0;
}

int prn_mdns_parse(const uint8_t *b, size_t len, const char *from_ip, PRN_Printer *out, int count, int max)
{
    PRN_Printer p;
    int records, found = 0;
    size_t i = 12;
    char name[256];

    if (len < 12 || !(b[2] & 0x80)) return count;
    PRN_Init(&p, from_ip);
    for (int q = b[4] << 8 | b[5]; q > 0; q--) {
        i = dns_name(b, len, i, name, sizeof(name));
        if (!i) return count;
        i += 4;
    }
    records = (b[6] << 8 | b[7]) + (b[8] << 8 | b[9]) + (b[10] << 8 | b[11]);
    while (records-- > 0 && i < len) {
        int type;
        size_t rl, r;
        i = dns_name(b, len, i, name, sizeof(name));
        if (!i || i + 10 > len) break;
        type = b[i] << 8 | b[i + 1];
        rl = b[i + 8] << 8 | b[i + 9];
        r = i + 10;
        if (r + rl > len) break;
        i = r + rl;
        if (type == 12 && !strcmp(name, "_ipp._tcp.local")) {
            char inst[256];
            if (dns_name(b, len, r, inst, sizeof(inst))) {
                char *cut = strstr(inst, "._ipp._tcp");
                if (cut) *cut = 0;
                snprintf(p.name, sizeof(p.name), "%.63s", inst);
                found = 1;
            }
        } else if (type == 33 && rl >= 6) { /* SRV */
            p.port = b[r + 4] << 8 | b[r + 5];
        } else if (type == 16) { /* TXT */
            for (size_t k = r; k < r + rl && k + 1 + b[k] <= r + rl; k += 1 + b[k])
                if (b[k] > 3 && !memcmp(b + k + 1, "rp=", 3))
                    snprintf(p.path, sizeof(p.path), "%.*s", b[k] - 3, (const char *)b + k + 4);
        }
        /* A records are not needed: the answer comes from the printer itself */
    }
    if (!found) return count;
    for (int k = 0; k < count; k++)
        if (!strcmp(out[k].ip, p.ip)) return count;
    if (count < max) out[count++] = p;
    return count;
}
