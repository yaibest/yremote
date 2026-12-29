/* take.h: as ycode's src/ui/test/record.c. The first frame's size goes to <path>.size ("W H FPS") before the first frame;
 * the FIFO's back pressure keeps the take whole (a slow encoder slows the window, no frame is dropped), and writing on
 * the UI thread is this tool's exception. A window that changes size ends the take. */
#include "app/take.h"
#include "cui/cui_render.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/files.h"
#include "yremote/os/time.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#endif

#define RIPPLE_S 0.4f    /* a click's ring grows and fades over this */
#define RIPPLE_R 20.0f   /* points, at its widest */

static struct {
    int state;           /* 0 not looked yet, 1 taking, -1 no take (or it broke) */
    bool on, seen, was_down, hidden;
    int fps, w, h;
    long frames;
    char still[64];      /* the picture asked for: this frame's */
    uint64_t first_us;
    FILE *out;
    unsigned char *px;
    float rx, ry, age, lx, ly;   /* the ring (age < 0 none); the pointer last frame */
} K = { .age = -1 };

static bool taking(void) {
    if (!K.state) {
        const char *p = getenv("YREMOTE_TAKE"), *f = getenv("YREMOTE_TAKE_FPS");
        K.state = p && *p ? 1 : -1;
        K.fps = f ? atoi(f) : 60;
        if (K.fps < 1 || K.fps > 120) K.fps = 60;
#ifndef _WIN32
        if (K.state > 0) signal(SIGPIPE, SIG_IGN);   /* (a reader gone is a write error, not this program's end) */
#endif
    }
    return K.state > 0;
}

/* the film's time so far, for what must keep to it (YREMOTE_TAKE_CLOCK; tools/lab/play.c): one write of 8 bytes, in place */
static void tell_clock(void) {
    static FILE *f;
    static long n;
    const char *p = getenv("YREMOTE_TAKE_CLOCK");
    if (!p || (!f && !(f = yr_fopen(p, "wb")))) return;
    double t = (double)++n / K.fps;
    rewind(f);
    fwrite(&t, sizeof t, 1, f);
    fflush(f);
}

bool take_unseen(void) {
    const char *t = getenv("YREMOTE_TAKE"), *s = getenv("YREMOTE_TAKE_STILLS");
    return (t && *t) || (s && *s);
}
float take_dt(void) { return taking() ? 1.0f / (float)K.fps : 0; }
void take_set(bool on) {
    if (K.on && !on && K.out)
        fprintf(stderr, "take: %ld frames, %.1f s of film in %.1f s\n", K.frames, (double)K.frames / K.fps, (double)(yr_now_us() - K.first_us) / 1e6);
    K.on = on;
}

/* the pointer, in points, its tip at 0,0 */
static const float ARROW[7][2] = { { 0, 0 }, { 0, 16.5f }, { 4.2f, 12.6f }, { 6.9f, 18.6f }, { 9.4f, 17.5f }, { 6.8f, 11.7f }, { 12.2f, 11.7f } };

/* how far x,y is from the arrow's edge, negative inside */
static float arrow_dist(float x, float y) {
    bool in = false;
    float best = 1e9f;
    for (int i = 0, j = 6; i < 7; j = i++) {
        float xi = ARROW[i][0], yi = ARROW[i][1], xj = ARROW[j][0], yj = ARROW[j][1];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
        float dx = xi - xj, dy = yi - yj, t = ((x - xj) * dx + (y - yj) * dy) / (dx * dx + dy * dy);
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        float d = hypotf(xj + t * dx - x, yj + t * dy - y);
        if (d < best) best = d;
    }
    return in ? -best : best;
}

static void blend(int x, int y, int rgb, float a) {
    if (a <= 0 || x < 0 || y < 0 || x >= K.w || y >= K.h) return;
    if (a > 1) a = 1;
    unsigned char *p = K.px + ((size_t)y * (size_t)K.w + (size_t)x) * 4;
    for (int i = 0; i < 3; i++) p[i] = (unsigned char)((float)p[i] + ((float)(rgb >> (16 - 8 * i) & 255) - (float)p[i]) * a);
}

static float clamp1(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void draw_pointer(float mx, float my, float s) {
    if (K.age >= 0) {
        float k = K.age / RIPPLE_S, rad = (6 + (RIPPLE_R - 6) * (1 - (1 - k) * (1 - k))) * s, ring = 2.2f * s, a = 0.55f * (1 - k);
        int m = (int)(rad + ring + 2), cx = (int)(K.rx * s), cy = (int)(K.ry * s);
        for (int y = cy - m; y <= cy + m; y++)
            for (int x = cx - m; x <= cx + m; x++) {
                float d = hypotf((float)x + .5f - K.rx * s, (float)y + .5f - K.ry * s), e = 1 - fabsf(d - rad) / ring;
                blend(x, y, 0x6aa5ff, a * ((d < rad ? 0.18f : 0) + (e > 0 ? e : 0)));
            }
        if ((K.age += 1.0f / (float)K.fps) > RIPPLE_S) K.age = -1;
    }
    for (int y = (int)(my * s - 3 * s); y <= (int)(my * s + 23 * s); y++)
        for (int x = (int)(mx * s - 3 * s); x <= (int)(mx * s + 16 * s); x++) {
            float ux = ((float)x + .5f) / s - mx, uy = ((float)y + .5f) / s - my, d = arrow_dist(ux, uy);
            blend(x, y, 0, 0.28f * clamp1(1 - arrow_dist(ux - 0.5f, uy - 1.2f) / 2));   /* (its shadow) */
            blend(x, y, 0xffffff, clamp1(0.5f - (d - 0.3f) * s));
            blend(x, y, 0x101216, clamp1(0.5f - (d + 1.05f) * s));
        }
}

static bool begin(int w, int h) {
    const char *path = getenv("YREMOTE_TAKE");
    char size[1100], tmp[1110];
    yb_snprintf(size, sizeof size, "%s.size", path);
    yb_snprintf(tmp, sizeof tmp, "%s.tmp", size);
    FILE *f = yr_fopen(tmp, "wb");
    bool ok = f && fprintf(f, "%d %d %d\n", w, h, K.fps) > 0;
    if (f) ok = fclose(f) == 0 && ok;
    if (!ok || yr_rename(tmp, size) != 0) return false;
    K.w = w;
    K.h = h;
    K.px = yb_malloc((size_t)w * (size_t)h * 4);
    K.out = yr_fopen(path, "wb");   /* (a FIFO: waits here for its reader) */
    K.first_us = yr_now_us();
    return K.out != NULL;
}

void take_pointer(bool shown) { K.hidden = !shown; }
void take_still(const char *name) { yb_snprintf(K.still, sizeof K.still, "%s", name); }

static void still(cui_ctx *ui, cui_app *app, const char *name) {
    const char *dir = getenv("YREMOTE_TAKE_STILLS");
    const cui_draw_data *dd = cui_get_draw_data(ui);
    if (!dir || dd->width_px <= 0 || dd->height_px <= 0) return;
    char path[1200];
    yb_snprintf(path, sizeof path, "%s/%s.png", dir, name);
    unsigned char *px = yb_malloc((size_t)dd->width_px * (size_t)dd->height_px * 4);
    if (!cui_app_screenshot(app, px, dd->width_px, dd->height_px) || !cui_write_png(path, px, dd->width_px, dd->height_px, dd->width_px * 4))
        fprintf(stderr, "take: no still %s\n", path);
    free(px);
}

void take_frame(cui_ctx *ui, cui_app *app) {
    if (K.still[0]) { still(ui, app, K.still); K.still[0] = 0; }
    if (!taking()) return;
    tell_clock();
    cui_request_redraw(ui);   /* (every frame, also when nothing moves) */
    cui_vec2 m = cui_mouse_pos(ui);
    if (m.x != K.lx || m.y != K.ly) { K.seen = true; K.lx = m.x; K.ly = m.y; }   /* (none drawn before it first moves) */
    bool down = cui_mouse_down(ui, CUI_MOUSE_LEFT);
    if (down && !K.was_down) { K.rx = m.x; K.ry = m.y; K.age = 0; }
    K.was_down = down;
    const cui_draw_data *dd = cui_get_draw_data(ui);
    if (!K.on || dd->width_px <= 0 || dd->height_px <= 0) return;
    if (!K.out && !begin(dd->width_px, dd->height_px)) { fprintf(stderr, "take: cannot write\n"); K.state = -1; return; }
    if (dd->width_px != K.w || dd->height_px != K.h) { fprintf(stderr, "take: the window changed size\n"); take_end(); return; }
    if (!cui_app_screenshot(app, K.px, K.w, K.h)) return;
    if (K.seen && !K.hidden) draw_pointer(m.x, m.y, (float)K.w / cui_viewport_size(ui).x);
    size_t n = (size_t)K.w * (size_t)K.h * 4;
    if (fwrite(K.px, 1, n, K.out) != n) { fprintf(stderr, "take: the reader went away\n"); take_end(); return; }
    K.frames++;
}

void take_end(void) {
    if (K.out) {
        take_set(false);
        fclose(K.out);
    }
    K.out = NULL;
    free(K.px);
    K.px = NULL;
    K.state = -1;
}
