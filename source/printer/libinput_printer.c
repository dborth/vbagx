/* Printing over the network: sockets, HTTP and the public calls. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libinput_printer_enc.h"

#ifdef GEKKO
#include <network.h>
#include <ogc/lwp_watchdog.h>
#define sk_socket(t)     net_socket(AF_INET, (t), IPPROTO_IP)
#define sk_connect(s, a) net_connect((s), (struct sockaddr *)(a), sizeof(*(a)))
#define sk_send(s, d, n) net_send((s), (d), (n), 0)
#define sk_recv(s, d, n) net_recv((s), (d), (n), 0)
#define sk_close(s)      net_close(s)

/* devkitPro's libogc has net_poll but no names for its events */
#ifndef POLLIN
#define POLLIN 0x0001
#endif

static int sk_wait(int s, int ms)
{
    struct pollsd sd = {s, POLLIN, 0};
    return net_poll(&sd, 1, ms) > 0;
}

static uint64_t now_ms(void)
{
    return ticks_to_millisecs(gettime());
}
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define sk_socket(t)     socket(AF_INET, (t), 0)
#define sk_connect(s, a) connect((s), (struct sockaddr *)(a), sizeof(*(a)))
#define sk_send(s, d, n) send((s), (d), (n), 0)
#define sk_recv(s, d, n) recv((s), (d), (n), 0)
#define sk_close(s)      close(s)

static int sk_wait(int s, int ms)
{
    struct pollfd pf = {s, POLLIN, 0};
    return poll(&pf, 1, ms) > 0;
}

static uint64_t now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}
#endif

#define REPLY_MAX 16384
#define REPLY_MS  30000

static int last_status;

int PRN_LastStatus(void)
{
    return last_status;
}

static int fill_addr(struct sockaddr_in *a, const char *ip, int port)
{
    unsigned q[4];
    uint32_t v;
    memset(a, 0, sizeof(*a));
    if (sscanf(ip, "%u.%u.%u.%u", &q[0], &q[1], &q[2], &q[3]) != 4 || (q[0] | q[1] | q[2] | q[3]) > 255) return -1;
    v = (uint32_t)q[0] << 24 | q[1] << 16 | q[2] << 8 | q[3];
#ifdef GEKKO
    a->sin_len = 8;
#endif
    a->sin_family = AF_INET;
    a->sin_port = htons(port);
    a->sin_addr.s_addr = htonl(v);
    return 0;
}

static int tcp_open(const char *ip, int port)
{
    struct sockaddr_in a;
    int s;
    if (fill_addr(&a, ip, port)) return PRN_ERR_ARG;
#if !defined(GEKKO) && defined(SIGPIPE)
    signal(SIGPIPE, SIG_IGN);
#endif
    s = sk_socket(SOCK_STREAM);
    if (s < 0) return PRN_ERR_NET;
    if (sk_connect(s, &a) < 0) {
        sk_close(s);
        return PRN_ERR_NET;
    }
    return s;
}

static int send_all(int s, const void *data, size_t len)
{
    const uint8_t *d = data;
    while (len) {
        /* the consoles copy each send through a small buffer: keep them short */
        int n = sk_send(s, d, len > 4096 ? 4096 : len);
        if (n <= 0) return -1;
        d += n;
        len -= n;
    }
    return 0;
}

static int raw_sink(void *ctx, const void *data, size_t len)
{
    return send_all(*(int *)ctx, data, len);
}

static int chunk_sink(void *ctx, const void *data, size_t len)
{
    char head[16];
    int s = *(int *)ctx;
    if (!len) return 0;
    snprintf(head, sizeof(head), "%x\r\n", (unsigned)len);
    return send_all(s, head, strlen(head)) || send_all(s, data, len) || send_all(s, "\r\n", 2);
}

static int http_post(const PRN_Printer *p, int *sock)
{
    char head[256];
    int s = tcp_open(p->ip, p->port);
    if (s < 0) return s;
    snprintf(head, sizeof(head),
             "POST /%s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: application/ipp\r\n"
             "Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n",
             p->path, p->ip, p->port);
    if (send_all(s, head, strlen(head))) {
        sk_close(s);
        return PRN_ERR_NET;
    }
    *sock = s;
    return PRN_OK;
}

static uint8_t *find(uint8_t *b, size_t len, const char *what)
{
    size_t n = strlen(what);
    for (size_t i = 0; i + n <= len; i++)
        if (!memcmp(b + i, what, n)) return b + i;
    return NULL;
}

/* joins a chunked body in place; returns its length */
static size_t unchunk(uint8_t *b, size_t len)
{
    size_t i = 0, out = 0;
    while (i < len) {
        size_t n = 0;
        for (; i < len && b[i] != '\r'; i++) {
            int c = b[i] | 0x20;
            if (b[i] >= '0' && b[i] <= '9')
                n = n * 16 + b[i] - '0';
            else if (c >= 'a' && c <= 'f')
                n = n * 16 + c - 'a' + 10;
            else
                break;
        }
        while (i < len && b[i] != '\n')
            i++;
        i++;
        if (!n || i >= len) break;
        if (n > len - i) n = len - i;
        memmove(b + out, b + i, n);
        out += n;
        i += n + 2;
    }
    return out;
}

/* Reads the HTTP reply and its IPP message into p and last_status. */
static int http_reply(int s, PRN_Printer *p)
{
    uint8_t *b = malloc(REPLY_MAX + 1), *body;
    size_t n = 0, blen;
    uint64_t end = now_ms() + REPLY_MS;
    int code = 0, err = PRN_ERR_REPLY;
    if (!b) return PRN_ERR_MEM;
    while (n < REPLY_MAX) {
        int left = (int)(end - now_ms()), got;
        uint8_t *h;
        if (left <= 0 || !sk_wait(s, left)) break;
        got = sk_recv(s, b + n, REPLY_MAX - n);
        if (got <= 0) break;
        n += got;
        /* stop early once a sized body is complete */
        b[n] = 0;
        h = find(b, n, "\r\n\r\n");
        if (h) {
            char *cl = strstr((char *)b, "Content-Length:");
            if (cl && (uint8_t *)cl < h && n - (size_t)(h + 4 - b) >= strtoul(cl + 15, NULL, 10) &&
                !find(b, h - b, "100 Continue"))
                break;
        }
    }
    body = b;
    /* skip "100 Continue" and take the final status */
    for (;;) {
        uint8_t *h;
        blen = n - (size_t)(body - b);
        h = find(body, blen, "\r\n\r\n");
        if (!h || blen < 12 || sscanf((char *)body, "HTTP/%*d.%*d %d", &code) != 1) goto done;
        if (code != 100) {
            int chunked;
            *h = 0;
            chunked = strstr((char *)body, "chunked") != NULL;
            blen -= (size_t)(h + 4 - body);
            body = h + 4;
            if (chunked) blen = unchunk(body, blen);
            break;
        }
        body = h + 4;
    }
    if (code != 200) {
        last_status = code;
        err = PRN_ERR_REFUSED;
        goto done;
    }
    err = prn_ipp_parse(body, blen, p, &last_status);
    if (!err && last_status >= 0x0100) err = PRN_ERR_REFUSED;
done:
    free(b);
    return err;
}

void PRN_Init(PRN_Printer *p, const char *ip)
{
    memset(p, 0, sizeof(*p));
    snprintf(p->ip, sizeof(p->ip), "%s", ip ? ip : "");
    snprintf(p->name, sizeof(p->name), "%s", p->ip);
    strcpy(p->path, "ipp/print");
    p->port = 631;
    p->dpi = 300;
}

int PRN_Query(PRN_Printer *p)
{
    uint8_t req[512];
    size_t n;
    int s, err;
    if (!p) return PRN_ERR_ARG;
    n = prn_ipp_get_attributes(req, sizeof(req), p);
    last_status = 0;
    err = http_post(p, &s);
    if (err) return err;
    p->formats = 0;
    p->color = 0;
    if (chunk_sink(&s, req, n) || send_all(s, "0\r\n\r\n", 5))
        err = PRN_ERR_NET;
    else
        err = http_reply(s, p);
    sk_close(s);
    return err;
}

void PRN_PageSize(const PRN_Printer *p, const PRN_Options *o, int *width, int *height)
{
    int dpi = o && o->dpi > 0 ? o->dpi : p && p->dpi > 0 ? p->dpi : 300;
    int a4 = o && o->paper == PRN_A4;
    /* 8.5 x 11 in, or 210 x 297 mm */
    if (width) *width = a4 ? dpi * 2100 / 254 : dpi * 85 / 10;
    if (height) *height = a4 ? dpi * 2970 / 254 : dpi * 11;
}

/* PCL printers clip the outer margin: its pages are a quarter inch smaller */
typedef struct {
    PRN_PageFn row;
    void *user;
    int dx, dy, full_w;
    uint8_t *full;
} crop_t;

static int crop_row(void *user, int page, int y, uint8_t *rgb, int width)
{
    crop_t *c = user;
    /* rows above the printable area were never asked of the caller */
    if (c->row(c->user, page, y + c->dy, c->full, c->full_w)) return 1;
    memcpy(rgb, c->full + c->dx * 3, (size_t)width * 3);
    return 0;
}

typedef struct {
    PRN_RowFn row;
    void *user;
} single_t;

static int single_row(void *user, int page, int y, uint8_t *rgb, int width)
{
    const single_t *s = user;
    (void)page;
    return s->row(s->user, y, rgb, width);
}

int PRN_Print(const PRN_Printer *p, const PRN_Options *o, PRN_RowFn row, void *user)
{
    single_t s = {row, user};
    return row ? PRN_PrintPages(p, o, 1, single_row, &s) : PRN_ERR_ARG;
}

int PRN_PrintPages(const PRN_Printer *p, const PRN_Options *o, int pages, PRN_PageFn row, void *user)
{
    int w, h, dpi, format, color, err, s;
    if (!p || !o || !row || pages <= 0) return PRN_ERR_ARG;
    last_status = 0;
    format = o->format;
    if (format == PRN_FMT_AUTO) {
        /* raster keeps the printer's own color handling; PCL is the fallback */
        format = p->formats & PRN_FMT_PWG   ? PRN_FMT_PWG
                 : p->formats & PRN_FMT_URF ? PRN_FMT_URF
                 : p->formats & PRN_FMT_PCL ? PRN_FMT_PCL
                                            : PRN_FMT_AUTO;
        if (format == PRN_FMT_AUTO) return PRN_ERR_FORMAT;
    }
    /* a queried black and white printer gets a black and white page */
    color = o->color == PRN_COLOR && (p->color || !p->formats);
    PRN_PageSize(p, o, &w, &h);
    dpi = o->dpi > 0 ? o->dpi : p->dpi > 0 ? p->dpi : 300;

    if (format == PRN_FMT_PCL) {
        crop_t c = {row, user, dpi / 4, dpi / 6, w, NULL};
        c.full = malloc((size_t)w * 3);
        if (!c.full) return PRN_ERR_MEM;
        s = tcp_open(p->ip, 9100);
        if (s < 0) {
            free(c.full);
            return s;
        }
        err = prn_encode(format, color, o->paper, dpi, w - 2 * c.dx, h - 2 * c.dy, o->copies, pages, crop_row, &c,
                         raw_sink, &s);
        sk_close(s);
        free(c.full);
        return err;
    }

    {
        uint8_t req[512];
        PRN_Printer copy = *p;
        size_t n = prn_ipp_print_job(req, sizeof(req), p, format == PRN_FMT_PWG ? "image/pwg-raster" : "image/urf",
                                     color, o->copies);
        err = http_post(p, &s);
        if (err) return err;
        if (chunk_sink(&s, req, n))
            err = PRN_ERR_NET;
        else
            err = prn_encode(format, color, o->paper, dpi, w, h, o->copies, pages, row, user, chunk_sink, &s);
        if (!err && send_all(s, "0\r\n\r\n", 5)) err = PRN_ERR_NET;
        /* a printer that refused early has usually said why */
        if (!err || err == PRN_ERR_NET) {
            int r = http_reply(s, &copy);
            if (!err || r == PRN_ERR_REFUSED) err = r;
        }
        sk_close(s);
        return err;
    }
}

int PRN_SendFile(const PRN_Printer *p, const PRN_Options *o, const char *mime, PRN_ReadFn read, void *user)
{
    uint8_t req[512], *buf;
    PRN_Printer copy;
    size_t n;
    int s, err, got = 0;
    if (!p || !o || !mime || !read) return PRN_ERR_ARG;
    copy = *p;
    n = prn_ipp_print_job(req, sizeof(req), p, mime, o->color == PRN_COLOR, o->copies);
    if (!n) return PRN_ERR_ARG;
    buf = malloc(4096);
    if (!buf) return PRN_ERR_MEM;
    last_status = 0;
    err = http_post(p, &s);
    if (err) {
        free(buf);
        return err;
    }
    if (chunk_sink(&s, req, n)) err = PRN_ERR_NET;
    while (!err && (got = read(user, buf, 4096)) > 0)
        if (chunk_sink(&s, buf, got)) err = PRN_ERR_NET;
    if (!err && got < 0) err = PRN_ERR_RENDER;
    if (!err && send_all(s, "0\r\n\r\n", 5)) err = PRN_ERR_NET;
    if (!err || err == PRN_ERR_NET) {
        int r = http_reply(s, &copy);
        if (!err || r == PRN_ERR_REFUSED) err = r;
    }
    sk_close(s);
    free(buf);
    return err;
}

typedef struct {
    const uint8_t *rgb;
    int w, h, x0, y0, dw, dh;
} image_t;

static int image_row(void *user, int y, uint8_t *out, int width)
{
    const image_t *im = user;
    memset(out, 255, (size_t)width * 3);
    if (y < im->y0 || y >= im->y0 + im->dh) return 0;
    const uint8_t *src = im->rgb + (size_t)((int64_t)(y - im->y0) * im->h / im->dh) * im->w * 3;
    for (int x = 0; x < im->dw && im->x0 + x < width; x++)
        memcpy(out + (im->x0 + x) * 3, src + (size_t)((int64_t)x * im->w / im->dw) * 3, 3);
    return 0;
}

int PRN_PrintImage(const PRN_Printer *p, const PRN_Options *o, const uint8_t *rgb, int width, int height)
{
    image_t im = {rgb, width, height, 0, 0, 0, 0};
    int pw, ph, m;
    if (!p || !o || !rgb || width <= 0 || height <= 0) return PRN_ERR_ARG;
    PRN_PageSize(p, o, &pw, &ph);
    m = pw / 17; /* about half an inch */
    im.dw = pw - 2 * m;
    im.dh = (int)((int64_t)im.dw * height / width);
    if (im.dh > ph - 2 * m) {
        im.dh = ph - 2 * m;
        im.dw = (int)((int64_t)im.dh * width / height);
    }
    im.x0 = (pw - im.dw) / 2;
    im.y0 = (ph - im.dh) / 2;
    return PRN_Print(p, o, image_row, &im);
}

int PRN_Discover(PRN_Printer *out, int max, int timeout_ms)
{
    uint8_t q[64], *b;
    struct sockaddr_in to;
    size_t qlen = prn_mdns_query(q, sizeof(q));
    int s, count = 0;
    uint64_t end;

    if (!out || max <= 0) return PRN_ERR_ARG;
    s = sk_socket(SOCK_DGRAM);
    if (s < 0) return PRN_ERR_NET;
    b = malloc(2048);
    fill_addr(&to, "224.0.0.251", 5353);
    /* from a port of our own, so printers answer straight to us */
#ifdef GEKKO
    if (!b || net_sendto(s, q, qlen, 0, (struct sockaddr *)&to, 8) < 0) {
#else
    if (!b || sendto(s, q, qlen, 0, (struct sockaddr *)&to, sizeof(to)) < 0) {
#endif
        free(b);
        sk_close(s);
        return PRN_ERR_NET;
    }
    end = now_ms() + (timeout_ms > 0 ? timeout_ms : 3000);
    while (count < max) {
        struct sockaddr_in from;
        char ip[16];
        uint32_t a;
        int left = (int)(end - now_ms()), n;
        socklen_t fl = sizeof(from);
        if (left <= 0 || !sk_wait(s, left)) break;
        memset(&from, 0, sizeof(from));
#ifdef GEKKO
        fl = 8;
        n = net_recvfrom(s, b, 2048, 0, (struct sockaddr *)&from, &fl);
#else
        n = recvfrom(s, b, 2048, 0, (struct sockaddr *)&from, &fl);
#endif
        if (n <= 0) break;
        a = ntohl(from.sin_addr.s_addr);
        snprintf(ip, sizeof(ip), "%u.%u.%u.%u", (unsigned)(a >> 24), (unsigned)(a >> 16 & 255),
                 (unsigned)(a >> 8 & 255), (unsigned)(a & 255));
        count = prn_mdns_parse(b, n, ip, out, count, max);
    }
    free(b);
    sk_close(s);
    return count;
}
