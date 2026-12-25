/* The lab's synthetic source: an editor-like desktop (from the P0 spike) painted at the frame rate on a thread of its
 * own, handed to the host engine as system images. motion 0: a little (cursor, a small window), 1: the editor scrolls
 * three pixels a frame (every frame changes), 2: everything moves, 3: it scrolls by the wheel, 4: two scenes in turn,
 * 5: a new page every two seconds, still in between (pages.c). */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/capture.h"
#include "yremote/os/video.h"
#include "yremote/os/time.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>

/* ---- synthetic desktop ---- */

#define GW 9
#define GH 18
static uint8_t glyphs[64][GH][GW];
static int glyphs_ready;

static uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
    return x;
}

static void make_glyphs(void) {
    for (int g = 0; g < 64; g++)
        for (int y = 0; y < GH; y++)
            for (int x = 0; x < GW; x++) {
                /* a glyph-ish blob: strokes in the middle rows, nothing at the edges */
                bool in = y >= 4 && y < 15 && x >= 1 && x < 8;
                uint32_t h = hash32((uint32_t)(g * 977 + y * 31 + x));
                glyphs[g][y][x] = in && (h & 3) == 0 ? (uint8_t)(160 + (h >> 8) % 96) : 0;
            }
    glyphs_ready = 1;
}

static inline void put(uint8_t *p, uint8_t r, uint8_t g, uint8_t b) { p[0] = b; p[1] = g; p[2] = r; p[3] = 255; }

/* motion 0: an editor and a sidebar, a blinking cursor, a small window moving; 1: the editor scrolls a line every
 * frame; 2: everything moves (a video) */
static void synth_paint(uint8_t *px, int w, int h, int stride, uint32_t seq, int motion);
void lab_paint(uint8_t *px, int w, int h, int stride, uint32_t seq, int motion);
/* motion 3: the editor scrolls by the wheel only (plans/10 X1): LAB_WHEEL_PX pixels a notch, the viewer's wheels given
 * by the lab host's inject hook (lab_synth_wheel); one frame late, as an app redraws */
#define LAB_WHEEL_PX 54
static volatile int lab_wheel_scroll;   /* (the inject hook writes, the painter reads: an int, torn reads harmless) */
static int lab_paint_scroll;            /* the one this picture is painted at (the painter's) */
void lab_synth_wheel(int dy);
void lab_synth_wheel(int dy) { lab_wheel_scroll -= dy * LAB_WHEEL_PX / 120; }
static void synth_paint(uint8_t *px, int w, int h, int stride, uint32_t seq, int motion) {
    if (!glyphs_ready) make_glyphs();
    int side = w / 6, top = 40;
    int scroll = motion == 3 ? lab_paint_scroll + 100000 : motion >= 1 ? (int)(seq * 3) : 0;
    for (int y = 0; y < h; y++) {
        uint8_t *row = px + (size_t)y * stride;
        if (y < top) {   /* title bar */
            for (int x = 0; x < w; x++) put(row + x * 4, 38, 40, 46);
            continue;
        }
        int ly = y - top + scroll, line = ly / GH, gy = ly % GH;
        uint32_t lh = hash32((uint32_t)line);
        int indent = (int)(lh % 6) * 2, len = 10 + (int)((lh >> 4) % 70);
        for (int x = 0; x < w; x++) {
            uint8_t *p = row + x * 4;
            if (motion == 2) {
                int v = (x + y + (int)seq * 4) & 255;
                put(p, (uint8_t)v, (uint8_t)((x * 3 + seq * 2) & 255), (uint8_t)((y * 2 - seq * 3) & 255));
                continue;
            }
            if (x < side) {   /* sidebar: a file list, never scrolls */
                int sl = (y - top) / 24, col = x / GW;
                uint32_t sh = hash32((uint32_t)sl * 131u);
                bool txt = col >= 2 && col < 4 + (int)(sh % 18);
                uint8_t gl = txt ? glyphs[hash32((uint32_t)(sl * 64 + col)) & 63][(y - top) % 24 < GH ? (y - top) % 24 : 0][x % GW] : 0;
                if (gl) put(p, gl, gl, gl); else put(p, 30, 32, 38);
                continue;
            }
            int col = (x - side) / GW - 5;   /* (a gutter of five cells: line numbers) */
            uint8_t gl = 0;
            if (col < 0) {
                if (col >= -4 && col <= -2) gl = glyphs[hash32((uint32_t)(line * 7 + col)) & 63][gy][(x - side) % GW] / 2;
            } else if (col >= indent && col < indent + len) {
                uint32_t ch = hash32((uint32_t)(line * 4096 + col));
                if ((ch & 7) != 0) gl = glyphs[ch & 63][gy][(x - side) % GW];
            }
            if (gl) {
                uint32_t hue = hash32((uint32_t)(line * 4096 + col / 6)) % 4;
                static const uint8_t pal[4][3] = { { 220, 220, 220 }, { 120, 180, 250 }, { 230, 160, 90 }, { 150, 210, 120 } };
                put(p, (uint8_t)(pal[hue][0] * gl / 255), (uint8_t)(pal[hue][1] * gl / 255), (uint8_t)(pal[hue][2] * gl / 255));
            } else put(p, 24, 25, 30);
        }
    }
    if (motion == 2) return;
    /* the cursor blinks every 30 frames */
    if ((seq / 30) % 2 == 0) {
        int cx = side + 20 * GW, cy = top + 12 * GH;
        for (int y = cy; y < cy + GH && y < h; y++)
            for (int x = cx; x < cx + 2 && x < w; x++) put(px + (size_t)y * stride + x * 4, 240, 240, 240);
    }
    /* a small window wanders (a dialog, a preview) */
    int ww = w / 8, wh = h / 8;
    int wx = side + (int)((seq * 4) % (unsigned)(w - side - ww)), wy = top + 100 + (int)(40 * ((seq / 60) % 4));
    for (int y = wy; y < wy + wh && y < h; y++)
        for (int x = wx; x < wx + ww && x < w; x++) {
            bool edge = y == wy || x == wx || y == wy + wh - 1 || x == wx + ww - 1;
            put(px + (size_t)y * stride + x * 4, edge ? 90 : 52, edge ? 140 : 56, edge ? 220 : 66);
        }
}

/* more displays for the multi-display check (tools/lab/displays-check.sh): YREMOTE_LAB_DISPLAYS=N (1..3; the second
 * 1280x720, the third 1024x768, each with its own title bar's color), YREMOTE_LAB_UNPLUG_S=T: after T seconds only the
 * first is left (a display unplugged); YREMOTE_LAB_RESIZE_S=T: after T seconds the first is 1600x900 (a new resolution) */
static bool lab_resized(uint64_t born) {
    const char *r = getenv("YREMOTE_LAB_RESIZE_S");
    return r && yr_now_us() - born > (uint64_t)atoi(r) * 1000000u;
}
static const struct { int w, h; uint8_t r, g, b; } extra[2] = { { 1280, 720, 170, 40, 40 }, { 1024, 768, 40, 140, 60 } };

typedef struct {
    yr_source *src;
    int w, h, motion;               /* the pictures handed out; painted at pw x ph (the display's) */
    int pw, ph;
    int base_w, base_h, display;
    yr_dmode put[3];                /* (the host's tick) a viewer's resolution on each display, 0 none */
    uint64_t born;
    uv_thread_t t;
    uv_mutex_t lock;
    bool run;
    uint16_t fps;
    yr_source_fn fn;
    void *u;
    yr_move moves[1];   /* motion 3: the editor's part moved into the picture being handed out */
    int nmoves;
    int painted_scroll;
} synth;

/* YREMOTE_LAB_IMAGE=<file>: a real page instead of the drawing ("W H\n" then W x H BGRA, tools/lab/page-image.py makes
 * it from a screenshot): the frame a window into it, scrolled YREMOTE_LAB_SCROLL_PX a frame (28) down and back; the
 * offset in a barcode at the top left (16 blocks of 12 x 12: 1 white, 0 black) so a viewer's picture is matched to its
 * source (tools/lab/quality.py) */
#define BAR_N 16
#define BAR_PX 12
typedef struct { uint8_t *px; int w, h; } page_img;

static page_img page_load(void) {
    page_img p = { 0 };
    const char *f = getenv("YREMOTE_LAB_IMAGE");
    FILE *fp = f ? fopen(f, "rb") : NULL;
    if (!fp) return p;
    if (fscanf(fp, "%d %d", &p.w, &p.h) == 2 && fgetc(fp) == '\n' && p.w > 0 && p.h > 0 && p.w <= 8192 && p.h <= 65536) {
        p.px = malloc((size_t)p.w * p.h * 4);
        if (p.px && fread(p.px, 4, (size_t)p.w * p.h, fp) != (size_t)p.w * p.h) { free(p.px); p.px = NULL; }
    }
    fclose(fp);
    return p;
}

static void page_paint(const page_img *pg, uint8_t *px, int w, int h, uint32_t seq) {
    int step = getenv("YREMOTE_LAB_SCROLL_PX") ? atoi(getenv("YREMOTE_LAB_SCROLL_PX")) : 28;
    int span = pg->h - h > 0 ? pg->h - h : 1;
    int t = (int)((uint64_t)seq * (uint64_t)step % (uint64_t)(2 * span));
    int off = t < span ? t : 2 * span - t;   /* (down, then back up) */
    for (int y = 0; y < h; y++) {
        uint8_t *row = px + (size_t)y * w * 4;
        if (y + off < pg->h) {
            int cw = w < pg->w ? w : pg->w;
            memcpy(row, pg->px + ((size_t)(y + off) * pg->w) * 4, (size_t)cw * 4);
            if (cw < w) memset(row + (size_t)cw * 4, 0, (size_t)(w - cw) * 4);
        } else memset(row, 0, (size_t)w * 4);
    }
    for (int b = 0; b < BAR_N; b++) {
        uint8_t v = ((off >> b) & 1) ? 255 : 0;
        for (int y = 0; y < BAR_PX && y < h; y++)
            for (int x = b * BAR_PX; x < (b + 1) * BAR_PX && x < w; x++) {
                uint8_t *q = px + ((size_t)y * w + x) * 4;
                q[0] = q[1] = q[2] = v;
                q[3] = 255;
            }
    }
}

void lab_paint(uint8_t *px, int w, int h, int stride, uint32_t seq, int motion) {   /* (bench: one thread) */
    static page_img page;
    static bool tried;
    if (!tried) { tried = true; page = page_load(); }
    if (page.px && stride == w * 4) page_paint(&page, px, w, h, seq);
    else synth_paint(px, w, h, stride, seq, motion);
}

/* px (w x h BGRA) into out (ow x oh, smaller): each pixel the mean of the four around its place */
static void shrink(const uint8_t *px, int w, int h, uint8_t *out, int ow, int oh) {
    for (int y = 0; y < oh; y++) {
        int sy = (int)((int64_t)y * h / oh), sy2 = sy + 1 < h ? sy + 1 : sy;
        const uint8_t *a = px + (size_t)sy * w * 4, *b = px + (size_t)sy2 * w * 4;
        uint8_t *o = out + (size_t)y * ow * 4;
        for (int x = 0; x < ow; x++, o += 4) {
            int sx = (int)((int64_t)x * w / ow) * 4, sx2 = sx + 4 < w * 4 ? sx + 4 : sx;
            for (int c = 0; c < 3; c++) o[c] = (uint8_t)((a[sx + c] + a[sx2 + c] + b[sx + c] + b[sx2 + c] + 2) / 4);
            o[3] = 255;
        }
    }
}

typedef struct { uint8_t *px; int w, h; uint32_t page; } paint_job;
static void paint_ahead(void *arg) {
    paint_job *j = arg;
    lab_page_paint(j->px, j->w, j->h, j->page);
}

static void synth_run(void *arg) {
    synth *s = arg;
    static page_img page;   /* (loaded once for the process) */
    static bool page_tried;
    if (!page_tried) { page_tried = true; page = page_load(); }
    uint8_t *px = yb_malloc((size_t)s->pw * s->ph * 4);
    uint8_t *out = s->w == s->pw && s->h == s->ph ? NULL : yb_malloc((size_t)s->w * s->h * 4);   /* (fitted: y_start) */
    /* four images in turn: the encoder may still hold the last one or two (a new IOSurface a frame costs ~10 ms) */
    void *imgs[4];
    synth_paint(px, s->pw, s->ph, s->pw * 4, 0, s->motion);
    if (out) shrink(px, s->pw, s->ph, out, s->w, s->h);
    for (int i = 0; i < 4; i++) imgs[i] = yr_image_from_bgra(out ? out : px, s->w, s->h, s->w * 4);
    uint64_t moved_at = 0, given_at = 0;   /* when the page last moved and a picture was last given (yr_source.more) */
    uint64_t period = 1000000u / (s->fps ? s->fps : 60), next = yr_now_us();
    /* YREMOTE_LAB_STILL_S=N: the first N seconds still (a picture every 0.5 s, as ScreenCaptureKit repeats one), then
     * the motion: a screen left alone, then scrolled (the rate controller's start from nothing) */
    const char *st = getenv("YREMOTE_LAB_STILL_S");
    uint64_t still_until = st ? s->born + (uint64_t)atoi(st) * 1000000u : 0;
    /* YREMOTE_LAB_BURSTS=S:A: over and over, S seconds still (a picture every 0.5 s), then A seconds scrolling a page
     * never seen before (a jump far down the editor): a person reading, then opening a new page and scrolling it (the
     * first frame after a still spell: the pacer and the rate both low, 2026-12-22) */
    int burst_s = 0, burst_a = 0;
    const char *bu = getenv("YREMOTE_LAB_BURSTS");
    if (bu && sscanf(bu, "%d:%d", &burst_s, &burst_a) != 2) burst_s = burst_a = 0;
    uint32_t painted = 0;
    /* motion 5: the page shown, and the next one painted ahead on a thread of its own (a photograph takes a quarter of a second) */
    bool pages = s->motion == 5 && !page.px;
    paint_job ahead = { NULL, s->pw, s->ph, (uint32_t)(yr_now_us() / LAB_PAGE_US) };
    uv_thread_t ahead_t;
    if (pages) {
        lab_page_paint(px, s->pw, s->ph, ahead.page++);
        ahead.px = yb_malloc((size_t)s->pw * s->ph * 4);
        uv_thread_create(&ahead_t, paint_ahead, &ahead);
    }
    for (uint32_t seq = 1;; seq++) {
        uv_mutex_lock(&s->lock);
        bool run = s->run;
        uv_mutex_unlock(&s->lock);
        if (!run) break;
        next += period;
        uint64_t now = yr_now_us();
        if (next > now) yr_sleep_us(next - now);
        else next = now;
        bool still = now < still_until;
        if (pages) {   /* (a picture of a page when it comes; then, as of any still screen, one every 0.5 s and when asked for) */
            uint32_t pg = (uint32_t)(now / LAB_PAGE_US);
            still = pg < ahead.page;
            if (!still) {
                uv_thread_join(&ahead_t);
                if (ahead.page != pg) lab_page_paint(ahead.px, s->pw, s->ph, pg);   /* (this machine was slow) */
                uint8_t *was = px;
                px = ahead.px;
                ahead.px = was;
                ahead.page = pg + 1;
                uv_thread_create(&ahead_t, paint_ahead, &ahead);
            }
        }
        uint32_t jump = 0;
        if (burst_s > 0 && burst_a > 0) {
            uint64_t cyc = (uint64_t)(burst_s + burst_a) * 1000000u, in = (now - s->born) % cyc;
            still = in < (uint64_t)burst_s * 1000000u;
            jump = (uint32_t)((now - s->born) / cyc) * 7919u * 40u;   /* (a new page each burst: far from the last) */
        }
        if (still && seq % 30) {   /* (a still screen: once more soon when the host asks, as the captures do) */
            uint64_t t = yr_now_us(), since = t - moved_at;
            if (!moved_at || since < YR_SHARPEN_FROM_US || since >= YR_SHARPEN_MAX_US || t - given_at < YR_SHARPEN_EVERY_US ||
                !s->src->more || getenv("YREMOTE_LAB_NO_SHARPEN") || !s->src->more(s->u)) continue;
        }
        given_at = yr_now_us();
        if (!still) moved_at = given_at;
        uint32_t pseq = still ? (burst_s ? painted : 0) : ++painted;
        if (burst_s) pseq += jump;
        int sc = lab_wheel_scroll;   /* (one read: painted at it, and its move said) */
        lab_paint_scroll = sc;
        if (pages) { }   /* (painted already) */
        else if (page.px) page_paint(&page, px, s->pw, s->ph, pseq);
        else if (s->motion == 4) {   /* (two scenes a second each, as Alt+Tab between two windows: plans/10 X3) */
            if (((yr_now_us() - s->born) / 1000000u) % 2) synth_paint(px, s->pw, s->ph, s->pw * 4, 1234, 2);
            else synth_paint(px, s->pw, s->ph, s->pw * 4, pseq, 0);
        } else synth_paint(px, s->pw, s->ph, s->pw * 4, pseq, still && !burst_s ? 0 : s->motion);
        if (s->display > 0)   /* (another display: its title bar in its own color) */
            for (int y = 0; y < 40 && y < s->ph; y++)
                for (int x = 0; x < s->pw; x++) put(px + (size_t)y * s->pw * 4 + (size_t)x * 4, extra[s->display - 1].r, extra[s->display - 1].g, extra[s->display - 1].b);
        s->nmoves = 0;
        if (s->motion == 3 && !page.px) {   /* (as Desktop Duplication says: the editor's part, moved by the scroll's change) */
            int d = sc - s->painted_scroll;
            s->painted_scroll = sc;
            int side = s->pw / 6, top = 40;
            if (d) {
                s->moves[0] = (yr_move){ (uint16_t)(side * 65535 / s->pw), (uint16_t)(top * 65535 / s->ph),
                                         (uint16_t)((s->pw - side) * 65535 / s->pw), (uint16_t)((s->ph - top) * 65535 / s->ph),
                                         (int32_t)((int64_t)-d * 65535 / s->ph) };
                s->nmoves = 1;
            }
        }
        if (out) shrink(px, s->pw, s->ph, out, s->w, s->h);
        void *img = imgs[seq % 4];
        if (img && yr_image_write(img, out ? out : px, s->w * 4)) s->fn(s->u, img, pages ? now : yr_now_us());   /* (the page is now's) */
    }
    if (pages) uv_thread_join(&ahead_t);
    free(ahead.px);
    for (int i = 0; i < 4; i++) yr_image_release(imgs[i]);
    free(px);
    free(out);
}

static int y_start(yr_source *src, int display, uint16_t max_w, uint16_t max_h, uint16_t fps, yr_source_fn fn, void *u, char *err,
                   size_t cap) {
    synth *s = src->impl;
    (void)err; (void)cap;
    s->display = display > 0 && display <= 2 ? display : 0;
    s->pw = s->display ? extra[s->display - 1].w : lab_resized(s->born) ? 1600 : s->base_w;
    s->ph = s->display ? extra[s->display - 1].h : lab_resized(s->born) ? 900 : s->base_h;
    if (s->put[s->display].w) { s->pw = s->put[s->display].w; s->ph = s->put[s->display].h; }
    s->w = s->pw;
    s->h = s->ph;
    if (getenv("YREMOTE_LAB_FIT")) {   /* (fitted into the viewers' box, as the captures do; else always the whole size) */
        double k = 1;
        if (max_w && s->pw > max_w) k = (double)max_w / s->pw;
        if (max_h && s->ph * k > max_h) k = (double)max_h / s->ph;
        s->w = (int)(s->pw * k) & ~1;
        s->h = (int)(s->ph * k) & ~1;
    }
    s->fn = fn;
    s->u = u;
    s->fps = fps;
    s->run = true;
    return uv_thread_create(&s->t, synth_run, s);
}

static void y_stop(yr_source *src) {
    synth *s = src->impl;
    uv_mutex_lock(&s->lock);
    s->run = false;
    uv_mutex_unlock(&s->lock);
    uv_thread_join(&s->t);
}

static int y_displays(yr_source *src, yr_display *out, int max) {
    synth *s = src->impl;
    if (max < 1) return 0;
    int n = getenv("YREMOTE_LAB_DISPLAYS") ? atoi(getenv("YREMOTE_LAB_DISPLAYS")) : 1;
    n = n < 1 ? 1 : n > 3 ? 3 : n;
    const char *u = getenv("YREMOTE_LAB_UNPLUG_S");
    if (u && yr_now_us() - s->born > (uint64_t)atoi(u) * 1000000u) n = 1;
    if (n > max) n = max;
    bool rz = lab_resized(s->born);
    out[0] = (yr_display){ 10, 0, 0, (uint16_t)(rz ? 1600 : s->base_w), (uint16_t)(rz ? 900 : s->base_h), 1, true };
    for (int i = 1; i < n; i++)
        out[i] = (yr_display){ (uint8_t)(10 + i), s->base_w + (i - 1) * 1280, 0, (uint16_t)extra[i - 1].w, (uint16_t)extra[i - 1].h, 1, false };
    for (int i = 0; i < n; i++) if (s->put[i].w) { out[i].w = s->put[i].w; out[i].h = s->put[i].h; }
    return n;
}

/* the resolutions its displays take (dmode-check.sh) */
static const yr_dmode takes[] = { { 1920, 1080 }, { 1600, 900 }, { 1280, 800 }, { 1280, 720 }, { 1024, 768 } };
static bool y_modes(yr_source *src, uint8_t id, yr_dmodes *out) {
    synth *s = src->impl;
    yr_display d[YR_DISPLAYS_MAX];
    int n = y_displays(src, d, YR_DISPLAYS_MAX), i = id - 10;
    if (i < 0 || i >= n || i > 2) return false;
    memset(out, 0, sizeof *out);
    out->display = id;
    out->key = 1000u + (unsigned)i;
    out->set = s->put[i].w != 0;
    out->now = (yr_dmode){ d[i].w, d[i].h };
    out->own = i ? (yr_dmode){ (uint16_t)extra[i - 1].w, (uint16_t)extra[i - 1].h } : (yr_dmode){ (uint16_t)s->base_w, (uint16_t)s->base_h };
    for (size_t k = 0; k < sizeof takes / sizeof takes[0]; k++) yr_dmodes_add(out, takes[k].w, takes[k].h);
    yr_dmodes_add(out, out->own.w, out->own.h);
    return true;
}
static int y_mode(yr_source *src, uint8_t id, uint16_t w, uint16_t h) {
    synth *s = src->impl;
    yr_dmodes m;
    if (!y_modes(src, id, &m) || (w && !yr_dmodes_has(&m, w, h))) return -1;
    s->put[id - 10] = (yr_dmode){ w, h };
    return 0;
}

static int y_moves(yr_source *src, yr_move *out, int max) {
    synth *s = src->impl;
    if (!s->nmoves || max < 1) return 0;
    out[0] = s->moves[0];
    return 1;
}

static void y_size(yr_source *src, uint16_t *w, uint16_t *h) {
    synth *s = src->impl;
    *w = (uint16_t)s->w;
    *h = (uint16_t)s->h;
}

yr_source *lab_synth_source(int w, int h, int motion) {
    yr_source *src = yb_calloc(1, sizeof *src);
    synth *s = yb_calloc(1, sizeof *s);
    s->w = s->pw = s->base_w = w;
    s->h = s->ph = s->base_h = h;
    s->motion = motion;
    s->born = yr_now_us();
    uv_mutex_init(&s->lock);
    src->impl = s;
    s->src = src;
    src->start = y_start;
    src->stop = y_stop;
    src->displays = y_displays;
    src->size = y_size;
    src->moves = y_moves;
    src->modes = y_modes;
    src->mode = y_mode;
    return src;
}

/* ---- a tone (the lab's sound): 440 Hz on the left, 660 Hz on the right, at 0.3, in 10 ms pieces on its own thread ---- */

#include <math.h>

typedef struct {
    yr_audio_fn fn;
    void *u;
    uv_thread_t th;
    bool running;
    volatile int stop;
} tone;

static void tone_run(void *arg) {
    tone *t = arg;
    static float pcm[480 * 2];
    uint64_t start = yr_now_us(), n = 0;
    bool gaps = getenv("YREMOTE_LAB_TONE_GAPS") != NULL;   /* (1 s of tone, 2 s of digital silence: plans/09 B3) */
    while (!t->stop) {
        bool quiet = gaps && (n / 48000u) % 3 != 0;
        for (int i = 0; i < 480; i++, n++) {
            double s = (double)n / 48000.0;
            pcm[i * 2] = quiet ? 0.0f : (float)(0.3 * sin(2 * 3.14159265358979 * 440 * s));
            pcm[i * 2 + 1] = quiet ? 0.0f : (float)(0.3 * sin(2 * 3.14159265358979 * 660 * s));
        }
        uint64_t due = start + n * 1000000u / 48000u;
        t->fn(t->u, pcm, 480, due - 10000u);
        uint64_t now = yr_now_us();
        if (due > now) yr_sleep_us(due - now);
    }
}

static int tone_start(yr_audio_source *s, yr_audio_fn fn, void *u, char *err, size_t cap) {
    (void)err; (void)cap;
    tone *t = s->impl;
    t->fn = fn;
    t->u = u;
    t->stop = 0;
    t->running = uv_thread_create(&t->th, tone_run, t) == 0;
    return t->running ? 0 : -1;
}

static void tone_stop(yr_audio_source *s) {
    tone *t = s->impl;
    if (!t->running) return;
    t->stop = 1;
    uv_thread_join(&t->th);
    t->running = false;
}

yr_audio_source *lab_tone_source(void) {
    yr_audio_source *s = yb_calloc(1, sizeof *s);
    s->start = tone_start;
    s->stop = tone_stop;
    s->impl = yb_calloc(1, sizeof(tone));
    return s;
}
