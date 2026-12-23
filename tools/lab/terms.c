/* The viewer's terminals in the lab (docs/design/tools.md "终端"):
 *   --term run:CMD   one, CMD typed, what came of it printed; over when the shell ends (CMD ends with exit)
 *   --term bench     two: how long a typed character takes to come back in one, alone and while the other runs `yes`
 *   --term outage    one, kept over an outage (netem's): its shell's variable is still there; a token changed by one bit
 *                    brings nothing back, the right one does
 * The view ends when it is over. */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/viewer/viewer.h"

#include "base/util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>

#define PROBES 400
#define TEXT (1u << 20)
#ifdef _WIN32
#define SH "powershell.exe"
#else
#define SH "/sh"
#endif

static struct {
    uv_mutex_t lock;
    yr_viewer *v;
    uint32_t a, b;
    int sh, step, opened[16], failed[16], lost;
    bool begun, shells, ended;
    char *text;                 /* b's, the newest */
    size_t len;
    uint64_t flood;             /* a's bytes */
    uint64_t t0, asked, sent_at, at;
    float ms[2][PROBES];
    int n[2];
    yr_term_kept kept;
} T;

bool lab_term_wanted(const lab_opts *o) { return o->term != NULL; }

void lab_term_event(void *u, const yr_term_ev *e) {
    (void)u;
    uint32_t ack = 0;
    uv_mutex_lock(&T.lock);
    switch (e->kind) {
    case YR_TV_SHELLS:
        for (int i = e->shells->n - 1; i >= 0; i--) {
            const char *n = e->shells->name[i];
            size_t l = strlen(n), k = strlen(SH);
            if (l >= k && !strcmp(n + l - k, SH)) T.sh = i;
        }
        T.shells = true;
        break;
    case YR_TV_OPENED: T.opened[e->term & 15]++; T.lost += e->lost; break;
    case YR_TV_FAILED: T.failed[e->term & 15] = e->why; break;
    case YR_TV_EXIT: T.ended = true; break;
    case YR_TV_BYTES:
        ack = (uint32_t)e->len;
        if (e->term == T.a && T.a != T.b) { T.flood += e->len; break; }
        if (T.sent_at) {
            int k = T.step >= 3;
            if (T.n[k] < PROBES) T.ms[k][T.n[k]++] = (float)(yr_now_us() - T.sent_at) / 1000;
            T.sent_at = 0;
        }
        if (T.len + e->len >= TEXT) T.len = 0;
        if (e->len < TEXT) { memcpy(T.text + T.len, e->data, e->len); T.len += e->len; T.text[T.len] = 0; }
        break;
    default: break;
    }
    uv_mutex_unlock(&T.lock);
    if (ack) yr_viewer_term_ack(T.v, e->term, ack);
}

void lab_term_init(void) {
    uv_mutex_init(&T.lock);
    T.text = yb_calloc(1, TEXT);
}

static int cmp(const void *x, const void *y) { float a = *(const float *)x, b = *(const float *)y; return a < b ? -1 : a > b; }
static void told(const char *what, int k) {
    qsort(T.ms[k], (size_t)T.n[k], sizeof(float), cmp);
    if (T.n[k]) printf("lab view: term echo %s: n %d p50 %.1f p95 %.1f max %.1f ms\n", what, T.n[k], T.ms[k][T.n[k] / 2], T.ms[k][T.n[k] * 95 / 100], T.ms[k][T.n[k] - 1]);
    else printf("lab view: term echo %s: none\n", what);
    fflush(stdout);
}
static void type(uint32_t id, const char *s) { yr_viewer_term_type(T.v, id, s, strlen(s)); }
static bool saw(const char *s) { return strstr(T.text, s) != NULL; }

static bool bench(uint64_t now) {
    double s = (double)(now - T.at) / 1e6;
    if (T.step == 1) { type(T.b, "cat\r"); T.step = 2; T.at = now; return false; }
    if (T.step >= 2 && s > 1 && !T.sent_at && now - T.asked >= 100000u) { T.asked = T.sent_at = now; type(T.b, "k"); }   /* (the terminal's own echo) */
    if (T.step == 2 && s > 7) { type(T.a, "yes\r"); T.step = 3; T.at = now; T.sent_at = 0; T.flood = 0; }
    if (T.step == 3 && s > 11) {
        type(T.a, "\003");
        told("alone", 0);
        told("beside yes", 1);
        printf("lab view: term yes: %.2f MB/s\n", (double)T.flood / 1e6 / s);
        return true;
    }
    return false;
}

static bool outage(uint64_t now) {
    double s = (double)(now - T.at) / 1e6;
    switch (T.step) {
    case 1: type(T.b, "X=kept$((40+2))\r"); T.step = 2; T.at = now; break;
    case 2:
        if (T.opened[T.b & 15] >= 2) { T.len = 0; T.text[0] = 0; type(T.b, "echo $X\r"); T.step = 3; T.at = now; }
        break;
    case 3:
        if (saw("kept42")) {
            printf("lab view: term back after the outage, its shell the same one%s\n", T.lost ? " (some of its bytes lost)" : "");
            yr_viewer_term_keep(T.v, T.b, &T.kept);
            yr_term_kept bad = T.kept;
            bad.token[31] ^= 1;
            T.a = yr_viewer_term_adopt(T.v, &bad);
            T.step = 4;
            T.at = now;
        } else if (s > 10) { printf("lab view: term: the shell is not the same one\n"); return true; }
        break;
    case 4:
        if (T.opened[T.a & 15]) { printf("lab view: term WRONG TOKEN TAKEN\n"); return true; }
        if (T.failed[T.a & 15] == YR_TS_GONE) {
            printf("lab view: term: a wrong token brings nothing back\n");
            T.a = T.b = yr_viewer_term_adopt(T.v, &T.kept);
            T.len = 0;
            T.text[0] = 0;
            T.step = 5;
        }
        break;
    case 5: if (T.opened[T.b & 15]) { type(T.b, "echo again $X\r"); T.step = 6; } break;
    default:
        if (saw("again kept42")) { printf("lab view: term: the right one does\n"); return true; }
    }
    return s > 100;
}

/* once live, every 20 ms: true when over */
bool lab_term_tick(yr_viewer *v, const lab_opts *o) {
    uint64_t now = yr_now_us();
    bool over = false;
    if (!T.begun) {
        T.begun = true;
        T.v = v;
        T.t0 = now;
        T.b = yr_viewer_term_open(v, 100, 30, 0);   /* (the first, the default one: it brings the list) */
        return false;
    }
    uv_mutex_lock(&T.lock);
    if (T.failed[T.b & 15]) { printf("lab view: term failed: %d\n", T.failed[T.b & 15]); over = true; }
    else if (T.step == 0 && T.shells && T.opened[T.b & 15]) {
        printf("lab view: term open after %.0f ms\n", (double)(now - T.t0) / 1000);
        bool run = !strncmp(o->term, "run:", 4);
        if (!run) {   /* (the plain shell: no line editor of its own) */
            yr_viewer_term_close(v, T.b);
            T.b = yr_viewer_term_open(v, 100, 30, T.sh);
            T.a = !strcmp(o->term, "bench") ? yr_viewer_term_open(v, 100, 30, T.sh) : T.b;
        } else T.a = T.b;
        T.step = run ? 9 : 8;
        T.at = now;
    } else if (T.step == 8 && T.opened[T.a & 15] && T.opened[T.b & 15] && now - T.at > 1000000u) { T.step = 1; T.at = now; }
    else if (T.step == 9 && now - T.at > 1500000u) { type(T.b, o->term + 4); type(T.b, "\r"); T.step = 10; }
    else if (T.step == 10) {
        if (T.ended || now - T.at > 20000000u) { printf("lab view: term said:\n%s\nlab view: term %s\n", T.text, T.ended ? "ended" : "did not end"); over = true; }
    } else if (T.step > 0 && T.step < 8) over = !strcmp(o->term, "bench") ? bench(now) : outage(now);
    uv_mutex_unlock(&T.lock);
    fflush(stdout);
    return over;
}
