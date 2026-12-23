/* Recording and power in the lab (docs/plans/13-remote-tools.md T6). Host: --power fake: this computer is not restarted,
 * what would have been is printed; in --dir the files pw-no (the system has not allowed it) and pw-fail play the system's
 * answers. View: --record DIR: the picture recorded there from the first one on, what came of it printed; --wake MAC: that card started from the host. --power
 * restart|shutdown|logout[,back=S]: asked for 1 s after live, taken back after S seconds; what the host says printed. */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/files.h"
#include "yremote/os/wol.h"
#include "yremote/viewer/viewer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *dir = ".";
static const char *const WHAT[YR_PW_END] = { "none", "restart", "shutdown", "logout" };
static bool file(const char *name) {
    char p[1100];
    yb_snprintf(p, sizeof p, "%s/%s", dir, name);
    return yr_exists(p);
}
static bool can(void) { return true; }
static int allowed(bool ask) { (void)ask; return file("pw-no") ? -1 : 1; }
static int run(int what) {
    printf("lab host: power %s%s\n", WHAT[what], file("pw-fail") ? " failed" : "");
    fflush(stdout);
    return file("pw-fail") ? -1 : 0;
}
static int wake(const uint8_t mac[6]) {
    printf("lab host: wake %02x:%02x:%02x:%02x:%02x:%02x\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    fflush(stdout);
    return 0;
}
const void *lab_power(const char *d) {
    static const yr_power_ops ops = { can, allowed, run, wake };
    dir = d;
    return &ops;
}

static double since(uint64_t t) { return (double)(yr_now_us() - t) / 1e6; }

static void power_tick(yr_viewer *v, const char *how, uint64_t live) {
    static const char *const st[YR_PWS_END] = { "nothing", "counting", "doing", "stopped", "denied", "failed", "not allowed", "busy" };
    static int asked, s0 = -1;
    static uint8_t n0;
    const char *b = strstr(how, "back=");
    if (!asked && since(live) > 1) {
        asked = 1;
        for (int i = 1; i < YR_PW_END; i++) if (!strncmp(how, WHAT[i], strlen(WHAT[i]))) yr_viewer_power(v, i);
    }
    if (asked == 1 && b && since(live) > 1 + atof(b + 5)) { asked = 2; yr_viewer_power(v, YR_PW_NONE); }
    uint8_t s = 0, n = 0;
    int what = yr_viewer_power_get(v, &s, &n);
    if (s != s0 || n != n0) { printf("lab view: power %s: %s %u\n", WHAT[what], st[s], n); fflush(stdout); }
    s0 = s;
    n0 = n;
}

/* another computer started from the host (--wake MAC), where the host said it is printed */
static void wake_tick(yr_viewer *v, const char *mac) {
    static const char *const st[] = { "none", "asked", "sent", "denied", "failed" };
    static int s0 = -2;
    uint8_t m[6];
    if (s0 == -2) {
        yr_lan l[YR_LANS_MAX];
        printf("lab view: networks %d\n", yr_viewer_lans(v, l));
        if (yr_mac_text(mac, m)) yr_viewer_wake(v, m);
    }
    int s = yr_viewer_wake_get(v);
    if (s != s0) { printf("lab view: wake %s\n", st[s + 1]); fflush(stdout); }
    s0 = s;
}

static int m_state = -1, m_files;
static void movie_say(yr_viewer *v) {
    static const char *const st[] = { "off", "waiting", "on", "ending", "done", "failed" }, *const why[] = { "", ": the disk", ": too slow", ": the codec" };
    yr_movie_looks l;
    if (!yr_viewer_movie_look(v, &l)) return;
    if (l.state != m_state || l.files != m_files) {
        printf("lab view: recording %s%s, %.2f s, %llu bytes, %d files: %s\n", st[l.state], why[l.why], l.secs, (unsigned long long)l.bytes, l.files, l.path);
        fflush(stdout);
    }
    m_state = l.state;
    m_files = l.files;
}

void lab_keep_tick(yr_viewer *v, const lab_opts *o, uint64_t live) {
    static bool started;
    if (o->power && live) power_tick(v, o->power, live);
    if (o->wake && live) wake_tick(v, o->wake);
    if (!o->record) return;
    if (!started && live) { started = true; if (!yr_viewer_movie(v, o->record, "lab / host")) printf("lab view: cannot record\n"); }
    movie_say(v);
}

void lab_keep_end(yr_viewer *v, const lab_opts *o) {   /* (the recording's end written, before the viewer goes) */
    if (!o->record) return;
    yr_viewer_movie(v, NULL, NULL);
    for (int i = 0; i < 100 && m_state != YR_MV_DONE && m_state != YR_MV_FAILED && m_state != YR_MV_OFF; i++) { movie_say(v); yr_sleep_us(50000); }
}
