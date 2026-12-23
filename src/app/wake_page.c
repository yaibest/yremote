/* A computer that is off started from its card (docs/design/tools.md "远程开机"): the packet from here when this computer
 * is in the same network, else from a computer there with a session open here now. Which network each is in was said in
 * its welcome the last time (recent.json). */
#include <ykit/kit.h>   /* (first: Windows' headers define `small`) */
#include "app/app.h"
#include "app/strings.h"
#include "os/wake.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/time.h"
#include "yremote/os/wol.h"
#include "yremote/proto/msg.h"

#include <stdlib.h>
#include <string.h>

#define ANSWER_US 5000000u   /* a session's computer asked to send it: its answer waited for this long */

static struct {
    char target[128];
    yr_lan lan[YR_LANS_MAX];
    int n;
    bool going, here_done;   /* (A.prompt_lock) here_done: looked and sent from here, or not in its network */
    int here;                /* packets sent from here */
    int slot;                /* asked of that session; -1 none */
    uint64_t asked_at;
} W = { .slot = -1 };

static bool same_net(const yr_lan *a, int n, const yr_lan *b, int m) {
    for (int i = 0; i < n; i++) for (int k = 0; k < m; k++) if (!memcmp(a[i].net, b[k].net, sizeof a[i].net)) return true;
    return false;
}

static void from_here(void *u) {   /* (its own thread: the system asked, 40 ms between the packets) */
    (void)u;
    yr_lan l[YR_LANS_MAX];
    int n = yr_lans_here(l, YR_LANS_MAX), sent = 0;
    for (int i = 0; i < W.n; i++) if (W.lan[i].wired && same_net(&W.lan[i], 1, l, n)) sent += yr_wake_send(W.lan[i].mac) == 0;
    uv_mutex_lock(&A.prompt_lock);
    W.here = sent;
    W.here_done = true;
    uv_mutex_unlock(&A.prompt_lock);
    yb_wake_ui();
}

bool app_wake_can(int recent) {
    const yr_recent *e = recent >= 0 && recent < A.recent.n ? &A.recent.e[recent] : NULL;
    for (int i = 0; e && i < e->nlan; i++) if (e->lan[i].wired) return true;
    return false;
}

void app_wake(int recent) {
    uv_thread_t t;
    if (!app_wake_can(recent) || W.going) return;
    const yr_recent *e = &A.recent.e[recent];
    yb_snprintf(W.target, sizeof W.target, "%s", e->target);
    memcpy(W.lan, e->lan, sizeof W.lan);
    W.n = e->nlan;
    W.here_done = false;
    W.here = 0;
    W.slot = -1;
    W.going = uv_thread_create(&t, from_here, NULL) == 0;
    if (W.going) uv_thread_detach(&t);
}

/* each frame: what became of it, said */
void app_wake_frame(cui_ctx *ui) {
    static bool test_done;   /* (tests: YREMOTE_TEST_WAKE: the newest recent one, as from its menu) */
    if (getenv("YREMOTE_TEST_WAKE") && !test_done && cui_time(ui) > 1) { test_done = true; app_wake(0); }
    if (!W.going) return;
    uv_mutex_lock(&A.prompt_lock);
    bool done = W.here_done;
    uv_mutex_unlock(&A.prompt_lock);
    cui_request_wakeup(ui, 0.2f);
    if (!done) return;
    if (W.here) { W.going = false; kit_toast(ui, S(STR_wake_sent), 1); return; }
    if (W.slot >= 0) {
        yr_viewer *v = A.desk.conns[W.slot].used ? A.desk.conns[W.slot].v : NULL;
        int s = v ? yr_viewer_wake_get(v) : YR_WK_FAILED;
        if (s == YR_WK_ASKED && yr_now_us() - W.asked_at < ANSWER_US) return;
        W.going = false;
        kit_toast(ui, S(s == YR_WK_SENT ? STR_wake_sent : STR_wake_failed), s == YR_WK_SENT ? 1 : 2);
        return;
    }
    for (int i = 0; i < CONNS_MAX && W.slot < 0; i++) {
        conn_ui *c = &A.desk.conns[i];
        yr_lan l[YR_LANS_MAX];
        if (!c->used || !c->v || c->state != YR_VS_LIVE || !strcmp(c->target, W.target)) continue;
        if (!same_net(W.lan, W.n, l, yr_viewer_lans(c->v, l))) continue;
        for (int k = 0; k < W.n && W.slot < 0; k++)   /* (its first wired card: the system names one a computer, mostly) */
            if (W.lan[k].wired) { yr_viewer_wake(c->v, W.lan[k].mac); W.slot = i; W.asked_at = yr_now_us(); }
    }
    if (W.slot >= 0) return;
    /* nobody to send it: which computer would do, by name */
    W.going = false;
    char t[300];
    for (int i = 0; i < A.recent.n; i++) {
        const yr_recent *e = &A.recent.e[i];
        if (!strcmp(e->target, W.target) || !same_net(W.lan, W.n, e->lan, e->nlan)) continue;
        const char *note = yr_cards_note(&A.cards, e->target);
        SF(t, sizeof t, STR_wake_via, KIT_TS("name", note[0] ? note : e->name));
        kit_toast(ui, t, 0);
        return;
    }
    kit_toast(ui, S(STR_wake_nobody), 2);
}
