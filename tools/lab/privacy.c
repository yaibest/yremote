/* The privacy screen in the lab (docs/plans/13-remote-tools.md T5). Host: --privacy fake: none on this screen, what was
 * asked of it printed, the person's Esc and the system's own screen played by files in --dir (pv-esc, pv-hole, pv-not);
 * system: this computer's, for real; system,stuck=S: after S seconds its owner's thread hangs, so the watch must end the
 * process. View: --privacy: wanted from the start, what the host says printed; asked once more 1 s after a
 * no. */
#include "lab.h"
#include "yremote/base/yrutil.h"
#include "yremote/host/host.h"
#include "yremote/os/files.h"
#include "yremote/os/time.h"
#include "yremote/viewer/viewer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *dir = ".";
static double stuck;
static uint64_t since;
static bool on;
static int st, told = -1;

static double clock_s(void) { return (double)yr_now_us() / 1e6; }   /* (this computer's: both sides' lines compared) */
static bool file(const char *name) {
    char p[1100];
    yb_snprintf(p, sizeof p, "%s/%s", dir, name);
    return yr_exists(p);
}
static void say(int s) {
    static const char *const n[] = { "off", "starting", "on", "hole", "not here", "not allowed", "ended" };
    if (s != told) { printf("lab host: privacy %s at %.2f\n", n[s], clock_s()); fflush(stdout); }
    told = s;
}

static bool fake_can(void) { return true; }
static void fake_set(const yr_privacy_words *w) {
    if (w && !on) { since = yr_now_us(); st = YR_PS_STARTING; printf("lab host: it says: %s / %s\n", w->title, w->hint); }
    if (!w) st = YR_PS_OFF;
    on = w != NULL;
    say(st);
}
static int fake_state(void) {
    if (on && st < YR_PS_NOT_HERE) st = file("pv-esc") ? YR_PS_ENDED : file("pv-not") ? YR_PS_NOT_HERE : file("pv-hole") ? YR_PS_HOLE : yr_now_us() - since > 300000u ? YR_PS_ON : YR_PS_STARTING;
    say(st);
    return st;
}
static void fake_alive(void) {}

static int real_state(void) { int s = yr_privacy_state(); say(s); return s; }
static void real_set(const yr_privacy_words *w) { if (w && !since) since = yr_now_us(); yr_privacy_set(w); real_state(); }
static void real_alive(void) {
    if (stuck && since && (double)(yr_now_us() - since) / 1e6 >= stuck) {   /* (its owner's thread hangs, for real) */
        printf("lab host: the tick's thread hangs at %.2f\n", clock_s());
        fflush(stdout);
        for (;;) yr_sleep_us(1000000);
    }
    yr_privacy_alive();
}

const void *lab_privacy(const char *how, const char *d) {
    static const yr_privacy_ops fake = { fake_can, fake_set, fake_state, fake_alive }, real = { yr_privacy_can, real_set, real_state, real_alive };
    dir = d;
    const char *s = strstr(how, "stuck=");
    if (s) stuck = atof(s + 6);
    return !strncmp(how, "system", 6) ? &real : &fake;
}

void lab_privacy_tick(yr_viewer *v) {
    static const char *const n[YR_PV_END] = { "off", "starting", "on", "hole" }, *const no[YR_PVW_END] = { "", ": ended there", ": not on that computer", ": not allowed by its system", ": denied" };
    static uint8_t s0 = 255, w0;
    static uint64_t no_at;
    static int asked;
    uint8_t s, w;
    if (yr_viewer_state(v) != YR_VS_LIVE) return;
    if (!asked) { asked = 1; yr_viewer_privacy(v, true); }
    bool want = yr_viewer_privacy_get(v, &s, &w);
    if (s != s0 || w != w0) { printf("lab view: privacy %s%s at %.2f\n", n[s], no[w], clock_s()); fflush(stdout); }
    s0 = s;
    w0 = w;
    uint64_t now = yr_now_us();
    if (!want && !no_at) no_at = now;
    if (!want && asked == 1 && now - no_at > 1000000u) { asked = 2; yr_viewer_privacy(v, true); }
}
