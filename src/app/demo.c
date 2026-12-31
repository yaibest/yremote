/* YREMOTE_DEMO=1: made-up devices and sessions, to look at the window's design without other computers
 * (docs/design/device-home.md). Nothing is saved (app_cards_save and app_recent_save do nothing), no viewer is opened:
 * a demo session's picture is painted by window.c, its numbers are these. Use it with YREMOTE_DATA_DIR set to a
 * temporary folder.
 * YREMOTE_DEMO_REAL="NUMBER=ADDRESS:PORT KEY PASSWORD;..." (site/tools/take.sh): opening those made-up computers connects
 * for real, to the lab's hosts on this computer, and no session is open at the start.
 * The names are the interface's language's. */
#include "app/app.h"
#include "app/strings.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/time.h"
#include "yremote/proto/policy.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DEMO_DEVS 5
static yr_device demo_dev[DEMO_DEVS];

const yr_device *app_demo_devices(int *n) {
    *n = A.demo ? DEMO_DEVS : 0;
    return demo_dev;
}

static int demo_slot(void) {
    for (int i = 0; i < CONNS_MAX; i++) if (!A.desk.conns[i].used) return i;
    return -1;
}

/* a made-up computer with a real host behind it: connected to it; false when it has none */
static bool demo_real(const char *target, const char *name, int slot) {
    size_t n = strlen(target);
    for (const char *p = getenv("YREMOTE_DEMO_REAL"); p && *p; p = strchr(p, ';') ? strchr(p, ';') + 1 : NULL) {
        if (strncmp(p, target, n) || p[n] != '=') continue;
        if (sscanf(p + n + 1, "%127[^ ;] %63[^ ;] %127[^ ;]", A.target, A.secret, A.access) != 3) return false;
        A.remember = A.remember_key = A.save_card_now = false;
        app_connect();
        conn_ui *c = &A.desk.conns[slot];
        if (!c->used) return false;
        yb_snprintf(c->target, sizeof c->target, "%s", target);   /* (its card knows it by its number) */
        uv_mutex_lock(&A.desk.lock);
        yb_snprintf(c->name, sizeof c->name, "%s", name);
        uv_mutex_unlock(&A.desk.lock);
        A.cx[slot].in_recent = true;
        A.page = PAGE_CONN;
        return true;
    }
    return false;
}

void app_demo_open(const char *target, const char *name) {
    int slot = demo_slot();
    if (slot < 0 || demo_real(target, name, slot)) return;
    conn_ui *c = &A.desk.conns[slot];
    memset(c, 0, sizeof *c);
    yr_remote_view_init(&c->view);
    c->view.keymap = &A.keymap;
    c->view.control = true;
    c->used = c->demo = true;
    c->tabs = c->page = YR_DTAB_PIC;
    A.cx[slot].in_recent = true;   /* (never into recent.json) */
    yb_snprintf(c->name, sizeof c->name, "%s", name && name[0] ? name : target);
    yb_snprintf(c->target, sizeof c->target, "%s", target);
    c->file_pct = -1;
    c->want_display = -1;
    c->volume = 1;
    unsigned h = 0;
    for (const char *q = target; *q; q++) h = h * 31u + (unsigned char)*q;
    c->demo_look = (int)(h % 5);
    c->demo_path = strchr(target, ':') ? YR_PATH_P2P : h % 3 == 0 ? YR_PATH_UDP_RELAY : YR_PATH_P2P;
    c->demo_rtt = c->demo_path == YR_PATH_P2P ? 8 + (int)(h % 30) : 40 + (int)(h % 30);
    c->state = YR_VS_CONNECTING;
    c->demo_live_at = (double)yr_now_us() / 1e6 + 0.8;
    app_front_set(slot);
    A.page = PAGE_CONN;
}

/* each frame: a demo session's connecting ends */
void app_demo_frame(void) {
    static bool asked;   /* (tests: YREMOTE_TEST_ASK: a made-up computer asking to connect here, for the prompt's screenshot) */
    if (getenv("YREMOTE_TEST_ASK") && !asked) {
        asked = true;
        uv_mutex_lock(&A.prompt_lock);
        A.prompt_open = true;
        A.prompt_done = false;
        yb_snprintf(A.prompt_who, sizeof A.prompt_who, "%s · 821 670 453", A.recent.e[A.recent.n - 1].name);
        yb_snprintf(A.prompt_peer, sizeof A.prompt_peer, "demo");
        uv_mutex_unlock(&A.prompt_lock);
    }
    double now = (double)yr_now_us() / 1e6;
    for (int i = 0; i < CONNS_MAX; i++) {
        conn_ui *c = &A.desk.conns[i];
        if (c->used && c->demo && c->state == YR_VS_CONNECTING && now >= c->demo_live_at) {
            c->state = YR_VS_LIVE;
            c->was_live = true;
        }
    }
}

void app_demo_init(void) {
    A.demo = true;
    int64_t now = (int64_t)time(NULL);
    memset(&A.recent, 0, sizeof A.recent);
    memset(&A.cards, 0, sizeof A.cards);
    const bool zh = !strncmp(kit_tr_locale(), "zh", 2);
    const struct { const char *name, *target; int64_t ago; int path; } rec[] = {
        { zh ? "办公室工作站" : "Office workstation", "381642905", 12 * 60, YR_PATH_P2P },
        { zh ? "家里的 Mac mini" : "Home Mac mini", "618204736", 5 * 3600, YR_PATH_P2P },
        { zh ? "会议室电脑" : "Meeting room", "192.168.1.28:7300", 7 * 3600, YR_PATH_P2P },
        { zh ? "设计笔记本" : "Design laptop", "257106338", 26 * 3600, YR_PATH_UDP_RELAY },
        { zh ? "渲染节点 02" : "Render node 02", "736412862", 30 * 3600, YR_PATH_UDP_RELAY },
        { zh ? "小陈的电脑" : "Alex's PC", "821670453", 4 * 86400, YR_PATH_P2P },
    };
    for (int i = (int)YR_COUNT(rec) - 1; i >= 0; i--) yr_recent_touch(&A.recent, rec[i].name, rec[i].target, now - rec[i].ago, rec[i].path);
    yr_cards_add(&A.cards, "381642905", zh ? "办公室工作站" : "Office workstation", now - 20 * 86400);
    yr_cards_add(&A.cards, "618204736", zh ? "家里的 Mac mini" : "Home Mac mini", now - 15 * 86400);
    yr_cards_add(&A.cards, "257106338", zh ? "设计笔记本" : "Design laptop", now - 9 * 86400);
    yb_snprintf(A.cards.e[0].note, sizeof A.cards.e[0].note, "%s", zh ? "办公室工作站" : "Office workstation");
    const struct { uint64_t number; const char *name; bool online; } dev[DEMO_DEVS] = {
        { 381642905, zh ? "办公室工作站" : "Office workstation", true }, { 257106338, zh ? "设计笔记本" : "Design laptop", false }, { 412803926, zh ? "测试机 · Windows" : "Test bench · Windows", true },
        { 618204736, zh ? "家里的 Mac mini" : "Home Mac mini", true }, { 736412862, zh ? "渲染节点 02" : "Render node 02", true },
    };
    for (int i = 0; i < DEMO_DEVS; i++) {
        memset(&demo_dev[i], 0, sizeof demo_dev[i]);
        demo_dev[i].number = dev[i].number;
        yb_snprintf(demo_dev[i].name, sizeof demo_dev[i].name, "%s", dev[i].name);
        demo_dev[i].online = dev[i].online;
        demo_dev[i].online_known = true;
    }
    if (getenv("YREMOTE_DEMO_REAL")) { A.page = PAGE_HOME; return; }
    app_demo_open("381642905", zh ? "办公室工作站" : "Office workstation");
    app_demo_open("618204736", zh ? "家里的 Mac mini" : "Home Mac mini");
    app_demo_open("736412862", zh ? "渲染节点 02" : "Render node 02");
    for (int i = 0; i < CONNS_MAX; i++) if (A.desk.conns[i].used) { A.desk.conns[i].state = YR_VS_LIVE; A.desk.conns[i].was_live = true; }
    A.desk.conns[0].live_since = 0;
    app_front_set(0);
    A.page = PAGE_HOME;
}
