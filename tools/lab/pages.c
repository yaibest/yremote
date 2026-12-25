/* New pages (docs/lab.md "翻到新的一页", tools/lab/page-check.sh): the synthetic source's motion 5 shows a page, still, and
 * another one every LAB_PAGE_US: two of small text, then a photograph (detail of every size). Which one it is says the
 * monotonic clock, so a viewer on this machine (view --motion 5 --same-clock, the same --size) knows what it should see and
 * since when; it paints the same one and tells how long until the first picture of a page was there, how close it was, and
 * how long until it was sharp. */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/video.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>

static uint32_t mix(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
    return x;
}

/* how much ink (0..256) at distance d (1/16 pixel) from a stroke's middle: soft edges, as letters have */
static int ink(int d, int half) {
    d = abs(d) - half;
    return d <= 0 ? 256 : d >= 16 ? 0 : 256 - d * 16;
}

static void text(uint8_t *px, int w, int h, uint32_t page) {
    bool dark = page % 3 == 1;
    int k = w >= 2400 ? 2 : 1, gw = 8 * k, gh = 19 * k;   /* (a display of twice the pixels an inch has letters twice as large) */
    int paper = dark ? 28 : 250, print = dark ? 215 : 25;
    for (int y = 0; y < h; y++) {
        uint8_t *q = px + (size_t)y * w * 4;
        int line = y / gh, gy = y % gh * 16;
        uint32_t lh = mix(page * 7919u + (uint32_t)line);
        int cols = w / gw, from = 4 + (int)(lh % 4) * 2, to = lh % 7 ? from + cols / 4 + (int)((lh >> 8) % (uint32_t)(cols / 2)) : 0;
        bool body = gy >= 48 * k && gy < 208 * k;
        for (int x = 0; x < w; x++, q += 4) {
            int col = x / gw, v = 0;
            uint32_t ch = mix(page * 104729u + (uint32_t)line * 4096u + (uint32_t)col);
            if (body && col >= from && col < to && ch % 6) {   /* (a letter: a stem, and a bar or a slanted stroke) */
                int gx = x % gw * 16, half = 7 * k, a, b, c;
                a = ink(gx - (16 + (int)(ch >> 4) % 72) * k, half);
                b = ink(gy - (56 + (int)(ch >> 11) % 140) * k, half);
                c = ink(gx - (8 + (int)(ch >> 18) % 80) * k + (gy - 128 * k) * ((int)(ch >> 25) % 5 - 2) / 6, half);
                v = ch >> 31 ? b : c;
                if (a > v) v = a;
            }
            int red = (lh >> 20) % 5 ? print : dark ? 120 : 190;   /* (a line in five coloured: a link, a keyword) */
            q[0] = q[1] = (uint8_t)(paper + (print - paper) * v / 256);
            q[2] = (uint8_t)(paper + (red - paper) * v / 256);
            q[3] = 255;
        }
    }
}

static void photo(uint8_t *px, int w, int h, uint32_t page) {   /* (noise of cells of 256, 64, 16 and 4 pixels, one on the other) */
    static const int cell[4] = { 256, 64, 16, 4 }, amp[4] = { 90, 55, 45, 50 };
    int *row = yb_malloc(sizeof(int) * (size_t)(w / 4 + 3) * 4);
    for (int y = 0; y < h; y++) {
        for (int o = 0; o < 4; o++) {
            int c = cell[o], gy = y / c, f = y % c * 256 / c, *r = row + (w / 4 + 3) * o;
            for (int g = 0; g <= w / c + 1; g++) {
                uint32_t s = page * 15485863u + (uint32_t)(o * 32452843 + g * 8191);
                r[g] = (int)(mix(s + (uint32_t)gy * 131071u) & 255) * (256 - f) + (int)(mix(s + (uint32_t)(gy + 1) * 131071u) & 255) * f;
            }
        }
        uint8_t *q = px + (size_t)y * w * 4;
        for (int x = 0; x < w; x++, q += 4) {
            int v[4];
            for (int o = 0; o < 4; o++) {
                int c = cell[o], *r = row + (w / 4 + 3) * o, f = x % c * 256 / c;
                v[o] = (((r[x / c] >> 8) * (256 - f) + (r[x / c + 1] >> 8) * f) >> 8) * amp[o] / 256;
            }
            int l = 10 + v[0] + v[1] + v[2] + v[3];
            q[0] = (uint8_t)(l - v[0] / 3); q[1] = (uint8_t)(l > 255 ? 255 : l); q[2] = (uint8_t)(l - v[1] / 2); q[3] = 255;
        }
    }
    free(row);
}

void lab_page_paint(uint8_t *px, int w, int h, uint32_t page) {
    if (page % 3 == 2) photo(px, w, h, page);
    else text(px, w, h, page);
}

/* ---- the viewer's side ---- */

#define PAGES_N 512
#define SHARP_DB 44.0            /* the picture is as good as the page to the eye (docs/lab.md) */
#define LOOK_EVERY_US 80000u     /* one picture in this long is compared (each until the page's first was) */
typedef struct { uint32_t page; uint64_t shown, sharp; double first_db, last_db; bool whole; } seen;   /* (us after the page came) */
static struct {
    uv_mutex_t lock;
    uv_cond_t cv;
    uv_thread_t th;
    bool on, have, stop;
    int w, h;
    yr_vpic pic;                 /* the one being compared (its thread releases it) */
    uint32_t pic_page;
    uint64_t pic_dec, looked;
    seen s[PAGES_N];             /* the pages by their first picture; past it no more are kept */
    int n;
} P;

/* how close a (RGBA) is to b (BGRA): the brightness's PSNR, every other row */
static double closeness(const uint8_t *a, const uint8_t *b, int w, int h) {
    double e = 0;
    uint64_t k = 0;
    for (int y = 0; y < h; y += 2) {
        const uint8_t *x = a + (size_t)y * w * 4, *z = b + (size_t)y * w * 4;
        int64_t sum = 0;
        for (int i = 0; i < w; i++, x += 4, z += 4) {
            int d = 54 * ((int)x[0] - z[2]) + 183 * ((int)x[1] - z[1]) + 19 * ((int)x[2] - z[0]);
            sum += (int64_t)d * d;
        }
        e += (double)sum / 65536.0;
        k += (uint64_t)w;
    }
    return 10 * log10(65025.0 / (e / (double)k + 1e-6));
}

static void look(void *arg) {
    (void)arg;
    size_t cap = (size_t)P.w * P.h * 4;
    uint8_t *got = yb_malloc(cap), *want = yb_malloc(cap);
    uint32_t painted = 0;
    for (;;) {
        uv_mutex_lock(&P.lock);
        while (!P.have && !P.stop) uv_cond_wait(&P.cv, &P.lock);
        if (!P.have) { uv_mutex_unlock(&P.lock); break; }
        yr_vpic p = P.pic;
        uint32_t page = P.pic_page;
        uint64_t dec = P.pic_dec;
        uv_mutex_unlock(&P.lock);
        bool whole = p.w == P.w && p.h == P.h && yr_vpic_rgba(&p, got, cap);   /* (shrunk for a slow path: never sharp) */
        if (whole && painted != page) { lab_page_paint(want, P.w, P.h, page); painted = page; }
        double db = whole ? closeness(got, want, P.w, P.h) : 0;
        yr_vdec_release(&p);
        uv_mutex_lock(&P.lock);
        P.have = false;
        seen *s = P.n ? &P.s[P.n - 1] : NULL;
        if (s && s->page == page) {
            if (!s->whole) { s->first_db = db; s->whole = true; }
            s->last_db = db;
            if (db >= SHARP_DB && !s->sharp) s->sharp = dec - (uint64_t)page * LAB_PAGE_US;
        }
        uv_mutex_unlock(&P.lock);
        if (page + 1 != painted) {   /* (the next page painted ahead: that takes longer than it stays blurred) */
            uint64_t left = (uint64_t)(page + 1) * LAB_PAGE_US;
            if (s && s->sharp && yr_now_us() < left) { lab_page_paint(want, P.w, P.h, page + 1); painted = page + 1; }
        }
    }
    free(got);
    free(want);
}

void lab_pages_start(int w, int h) {
    P.w = w;
    P.h = h;
    uv_mutex_init(&P.lock);
    uv_cond_init(&P.cv);
    P.on = uv_thread_create(&P.th, look, NULL) == 0;
}

bool lab_pages_picture(const yr_vpic *pic, uint64_t captured, uint64_t decoded) {
    if (!P.on) return false;
    uint32_t page = (uint32_t)(captured / LAB_PAGE_US);
    bool take = false;
    uv_mutex_lock(&P.lock);
    seen *s = P.n ? &P.s[P.n - 1] : NULL;
    bool fresh = !s || page > s->page;
    if (fresh && P.n < PAGES_N) {
        s = &P.s[P.n++];
        memset(s, 0, sizeof *s);
        s->page = page;
        s->shown = decoded - (uint64_t)page * LAB_PAGE_US;
    }
    if (!P.have && s && page == s->page && !s->sharp && (!s->whole || decoded - P.looked >= LOOK_EVERY_US)) {
        take = P.have = true;
        P.pic = *pic;
        P.pic_page = page;
        P.pic_dec = P.looked = decoded;
        uv_cond_signal(&P.cv);
    }
    uv_mutex_unlock(&P.lock);
    return take;
}

static int by_ms(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

/* (the first page came while the connection did, the last one's time is not over: neither counts) */
void lab_pages_end(void) {
    if (!P.on) return;
    uv_mutex_lock(&P.lock);
    P.stop = true;
    uv_cond_signal(&P.cv);
    uv_mutex_unlock(&P.lock);
    uv_thread_join(&P.th);
    P.on = false;
    static double shown[PAGES_N], sharp[PAGES_N];
    int n = 0, ns = 0, missed = 0, wrong = 0;
    printf("=== pages ===\n");
    for (int i = 1; i + 1 < P.n; i++) {
        const seen *s = &P.s[i];
        missed += (int)(s->page - P.s[i - 1].page) - 1;   /* (pages no picture of which came in their time) */
        wrong += s->whole && s->first_db < 15;
        printf("  page %u, %-6s shown after %4.0f ms at %4.1f dB, ", s->page, s->page % 3 == 2 ? "photo" : "text", (double)s->shown / 1000, s->first_db);
        if (s->sharp) printf("sharp (%.0f dB) after %4.0f ms\n", SHARP_DB, (double)s->sharp / 1000);
        else printf("not sharp: %.1f dB at the last\n", s->last_db);
        shown[n++] = (double)s->shown / 1000;
        if (s->sharp) sharp[ns++] = (double)s->sharp / 1000;
    }
    qsort(shown, (size_t)n, sizeof shown[0], by_ms);
    qsort(sharp, (size_t)ns, sizeof sharp[0], by_ms);
    printf("  new pages   %d, shown after p50 %.0f max %.0f ms, sharp %d after p50 %.0f max %.0f ms, missed %d, wrong %d\n", n,
           n ? shown[n / 2] : 0, n ? shown[n - 1] : 0, ns, ns ? sharp[ns / 2] : 0, ns ? sharp[ns - 1] : 0, missed, wrong);
}
