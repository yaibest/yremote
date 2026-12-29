/* A film as the host's screen (host --src FILE.mp4 --size WxH, the film's own size): the website's takes show a desktop
 * made for them, never a person's (site/README.md). It starts when the first viewer comes, runs in real time and stands
 * still on its last picture; YREMOTE_LAB_CLOCK names a file with a take's clock (src/app/take.h) to run by instead, so a
 * window recorded slower than it runs shows it at its own speed. YREMOTE_LAB_AGAIN: from its beginning each time the host
 * wants a picture again (a take with several connections, longer than the film). Decoded by ffmpeg (a program of this computer's), read through a pipe. */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/capture.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#define PIPE_READ "rb"
#else
#define PIPE_READ "r"
#endif

typedef struct {
    yr_source *src;
    const char *file;
    int w, h, fps;
    uint64_t born;        /* the film's start: a restart (another viewer's size) goes on where it is */
    uv_thread_t t;
    uv_mutex_t lock;
    bool run;
    yr_source_fn fn;
    void *u;
} play;

static bool running(play *p) {
    uv_mutex_lock(&p->lock);
    bool r = p->run;
    uv_mutex_unlock(&p->lock);
    return r;
}

/* the time the film runs by, in us: this computer's, or the take's (a double of seconds) */
static uint64_t film_now(void) {
    const char *c = getenv("YREMOTE_LAB_CLOCK");
    if (!c) return yr_now_us();
    double t = 0;
    FILE *f = fopen(c, "rb");
    if (f) {
        if (fread(&t, sizeof t, 1, f) != 1) t = 0;
        fclose(f);
    }
    return (uint64_t)(t * 1e6) + 1;
}

static void play_run(void *arg) {
    play *p = arg;
    size_t n = (size_t)p->w * (size_t)p->h * 4;
    uint8_t *px = yb_calloc(1, n);
    void *img[4];
    for (int i = 0; i < 4; i++) img[i] = yr_image_from_bgra(px, p->w, p->h, p->w * 4);
    if (!p->born || getenv("YREMOTE_LAB_AGAIN")) p->born = film_now();
    const char *later = getenv("YREMOTE_LAB_FROM");   /* (seconds into the film to start at) */
    double from = (double)(film_now() - p->born) / 1e6 + (later ? atof(later) : 0);
    char cmd[1400];
    yb_snprintf(cmd, sizeof cmd, "ffmpeg -nostdin -v error -i \"%s\" -ss %.3f -r %d -f rawvideo -pix_fmt bgra -", p->file, from, p->fps);
    FILE *f = popen(cmd, PIPE_READ);
    bool more = f != NULL;
    uint64_t next = film_now(), moved = yr_now_us(), given = moved;
    for (unsigned k = 0; running(p);) {
        if (more) {
            next += 1000000u / (unsigned)p->fps;
            more = fread(px, 1, n, f) == n;
            if (!more) continue;
            uint64_t now;
            while ((now = film_now()) < next && running(p)) yr_sleep_us(next - now < 2000 ? next - now : 2000);
            if (now > next + 200000u) next = now;   /* (the first picture's wait) */
            moved = yr_now_us();
        } else {   /* (still: again when the host wants it sharper, else twice a second, as the captures do) */
            yr_sleep_us(20000);
            uint64_t now = yr_now_us();
            bool ask = now - moved < YR_SHARPEN_MAX_US && now - given >= YR_SHARPEN_EVERY_US && p->src->more && p->src->more(p->u);
            if (!ask && now - given < 500000u) continue;
        }
        given = yr_now_us();
        void *im = img[k++ % 4];
        if (im && yr_image_write(im, px, p->w * 4)) p->fn(p->u, im, given);
    }
    if (f) pclose(f);
    for (int i = 0; i < 4; i++) yr_image_release(img[i]);
    free(px);
}

static int p_start(yr_source *src, int display, uint16_t max_w, uint16_t max_h, uint16_t fps, yr_source_fn fn, void *u, char *err,
                   size_t cap) {
    play *p = src->impl;
    (void)display; (void)max_w; (void)max_h; (void)err; (void)cap;
    p->fn = fn;
    p->u = u;
    p->fps = fps ? fps : 60;
    p->run = true;
    return uv_thread_create(&p->t, play_run, p) == 0 ? 0 : -1;
}

static int p_resize(yr_source *src, uint16_t max_w, uint16_t max_h) { (void)src; (void)max_w; (void)max_h; return 0; }   /* (always its own size) */

static void p_stop(yr_source *src) {
    play *p = src->impl;
    uv_mutex_lock(&p->lock);
    bool was = p->run;
    p->run = false;
    uv_mutex_unlock(&p->lock);
    if (was) uv_thread_join(&p->t);
}

static int p_displays(yr_source *src, yr_display *out, int max) {
    play *p = src->impl;
    if (max < 1) return 0;
    out[0] = (yr_display){ 1, 0, 0, (uint16_t)p->w, (uint16_t)p->h, 1, true };
    return 1;
}

static void p_size(yr_source *src, uint16_t *w, uint16_t *h) {
    play *p = src->impl;
    *w = (uint16_t)p->w;
    *h = (uint16_t)p->h;
}

yr_source *lab_play_source(const char *file, int w, int h) {
    yr_source *s = yb_calloc(1, sizeof *s);
    play *p = yb_calloc(1, sizeof *p);
    p->src = s;
    p->file = file;
    p->w = w;
    p->h = h;
    uv_mutex_init(&p->lock);
    s->impl = p;
    s->start = p_start;
    s->resize = p_resize;
    s->stop = p_stop;
    s->displays = p_displays;
    s->size = p_size;
    return s;
}
